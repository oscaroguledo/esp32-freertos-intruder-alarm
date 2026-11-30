#include "app.h"
#include "hal.h"
#include "config.h"
#include <stdarg.h>
#include <esp_system.h>

// Logging, statistics, the supervisor (task heartbeats) and the serial console.

QueueHandle_t logQueue;
SemaphoreHandle_t statsLock;
EventGroupHandle_t heartbeats;
TaskHandle_t supervisorTask, consoleTask;
Stats stats;

void logLine(const char* fmt, ...) {
  char line[LOG_LEN];
  int n = snprintf(line, sizeof line, "[%8lu ms] ", (unsigned long)millis());
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(line + n, sizeof line - n, fmt, ap);
  va_end(ap);
  if (xQueueSend(logQueue, line, 0) == pdTRUE) return;   // never block a real-time task
  xSemaphoreTake(statsLock, portMAX_DELAY);
  stats.logDrops++;
  xSemaphoreGive(statsLock);
}

void record(Stat& s, uint32_t v) {
  xSemaphoreTake(statsLock, portMAX_DELAY);
  s.add(v);
  xSemaphoreGive(statsLock);
}

static void supervisorLoop(void*) {
  static const char* NAMES[] = {"input", "sonar", "control", "output"};
  TickType_t last = xTaskGetTickCount();
  bool reported = false;
  uint8_t controlSilent = 0;
  xEventGroupClearBits(heartbeats, HB_ALL);
  for (;;) {
    vTaskDelayUntil(&last, pdMS_TO_TICKS(SUPERVISOR_PERIOD_MS));
    EventBits_t missing = HB_ALL & ~xEventGroupClearBits(heartbeats, HB_ALL);

    if (missing && !reported) {
      reported = true;
      for (int i = 0; i < 4; i++)
        if (missing & (1 << i)) logLine("supervisor: no heartbeat from %s task", NAMES[i]);
      postEvent(EV_TASK_FAULT, nowUs());
    } else if (!missing && reported) {
      reported = false;
      logLine("supervisor: all tasks alive again");
      postEvent(EV_TASK_OK, nowUs());
    }

    // Control silent: force safe FAULT outputs, then restart (switch decides the mode on boot)
    if (!(missing & HB_CONTROL)) { controlSilent = 0; continue; }
    if (controlSilent++ == 0) publish({FAULT, F_TASK, EV_TASK_FAULT, nowUs(), (uint32_t)millis()});
    if (controlSilent >= RESTART_WINDOWS) {
      logLine("supervisor: control task stuck, restarting");
      vTaskDelay(pdMS_TO_TICKS(200));
      esp_restart();
    }
  }
}

static void printStat(const char* name, const Stat& s) {
  if (!s.n) { Serial.printf("  %-26s no samples\n", name); return; }
  Serial.printf("  %-26s n=%-5lu min=%-7lu avg=%-7lu max=%lu us\n", name, (unsigned long)s.n,
                (unsigned long)s.min, (unsigned long)(s.sum / s.n), (unsigned long)s.max);
}

static void printStats() {
  xSemaphoreTake(statsLock, portMAX_DELAY);
  Stats s = stats;   // copy, then print without holding the lock
  xSemaphoreGive(statsLock);

  Serial.println("---------------- STATS ----------------");
  printStat("switch -> outputs", s.switchLatency);
  printStat("PIR -> outputs", s.pirLatency);
  printStat("beam -> outputs", s.beamLatency);
  printStat("control work per event", s.controlExec);
  printStat("output period (20 ms)", s.outputPeriod);
  printStat("sonar period (100 ms)", s.sonarPeriod);
  Serial.printf("  distance %.1f cm, switch bounces filtered %lu\n", s.distance, (unsigned long)s.bounces);
  Serial.printf("  event queue peak %lu/%u, event drops %lu, log drops %lu\n", (unsigned long)s.queuePeak,
                EVENT_QUEUE_LEN, (unsigned long)s.queueDrops, (unsigned long)s.logDrops);

  TaskHandle_t tasks[] = {inputTask, controlTask, outputTask, sonarTask, supervisorTask, consoleTask};
  Serial.print("  stack unused (bytes of 4096):");
  for (TaskHandle_t t : tasks) Serial.printf(" %s=%lu", pcTaskGetName(t), (unsigned long)uxTaskGetStackHighWaterMark(t));
  Serial.printf("\n  free heap %lu bytes, uptime %lu ms\n", (unsigned long)ESP.getFreeHeap(), millis());
  Serial.println("---------------------------------------");
}

static void printHelp() {
  Serial.println("Commands: s=stats  r=reset stats  u=unplug/replug ultrasonic  "
                 "h=stall sonar task 3 s  c=stall control task 5 s  ?=help");
}

static void handle(char c) {
  switch (c) {
    case 's': printStats(); break;
    case 'r':
      xSemaphoreTake(statsLock, portMAX_DELAY);
      stats = Stats();
      xSemaphoreGive(statsLock);
      Serial.println("stats reset");
      break;
    case 'u':
      sonarUnplugged = !sonarUnplugged;
      logLine("inject: ultrasonic %s", sonarUnplugged ? "unplugged" : "plugged in");
      break;
    case 'h': stallSonar = true; break;
    case 'c': stallControl = true; break;
    case '?': printHelp(); break;
    default: break;
  }
}

static void consoleLoop(void*) {
  char line[LOG_LEN];
  printHelp();
  for (;;) {
    if (xQueueReceive(logQueue, line, pdMS_TO_TICKS(20)) == pdTRUE) Serial.println(line);
    while (Serial.available()) handle(Serial.read());
  }
}

void startMonitor() {
  logQueue = xQueueCreate(LOG_QUEUE_LEN, LOG_LEN);
  statsLock = xSemaphoreCreateMutex();
  heartbeats = xEventGroupCreate();
  xTaskCreatePinnedToCore(consoleLoop, "console", STACK_BYTES, NULL, PRIO_CONSOLE, &consoleTask, APP_CORE);
  xTaskCreatePinnedToCore(supervisorLoop, "supervisor", STACK_BYTES, NULL, PRIO_SUPERVISOR, &supervisorTask, APP_CORE);
}
