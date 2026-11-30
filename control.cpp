#include "app.h"
#include "hal.h"
#include "config.h"
#include <esp_system.h>
#include <esp_attr.h>

// Control task (runs the state machine) and output task (drives LEDs, buzzer, relay).

QueueHandle_t eventQueue, commandBox;
TaskHandle_t controlTask, outputTask;
volatile bool stallControl = false;

RTC_NOINIT_ATTR static uint32_t alarmLatch;   // survives a software restart, not a power cut
static const uint32_t LATCH_MAGIC = 0xA1A2A3A4;

void postEvent(EventType type, uint32_t t0) {
  if (!eventQueue) return;
  Event ev = {type, t0};
  bool sent = xQueueSend(eventQueue, &ev, pdMS_TO_TICKS(5)) == pdTRUE;
  uint32_t depth = uxQueueMessagesWaiting(eventQueue);
  xSemaphoreTake(statsLock, portMAX_DELAY);
  if (!sent) stats.queueDrops++;
  if (depth > stats.queuePeak) stats.queuePeak = depth;
  xSemaphoreGive(statsLock);
}

void publish(const Command& c) {
  xQueueOverwrite(commandBox, &c);
  xTaskNotifyGive(outputTask);
}

static bool restartedInAlarm() {
  esp_reset_reason_t r = esp_reset_reason();
  bool soft = r == ESP_RST_SW || r == ESP_RST_PANIC || r == ESP_RST_TASK_WDT || r == ESP_RST_INT_WDT;
  return soft && alarmLatch == LATCH_MAGIC;
}

static void controlLoop(void*) {
  Fsm fsm;
  fsmInit(fsm, readSwitchOn(), readPir(), restartedInAlarm(), millis());
  publish({fsm.state, fsm.faults, EV_TICK, nowUs(), (uint32_t)millis()});
  logLine("control: start in %s (reset reason %d)", stateName(fsm.state), (int)esp_reset_reason());

  Event ev;
  for (;;) {
    if (xQueueReceive(eventQueue, &ev, pdMS_TO_TICKS(CONTROL_TICK_MS)) != pdTRUE) ev = {EV_TICK, nowUs()};
    xEventGroupSetBits(heartbeats, HB_CONTROL);

    if (stallControl) {
      stallControl = false;
      logLine("control: stalling 5 s (injected)");
      vTaskDelay(pdMS_TO_TICKS(5000));
    }

    uint32_t start = nowUs();
    State old = fsm.state;
    uint8_t oldFaults = fsm.faults;
    if (fsmStep(fsm, ev.type, millis())) {
      publish({fsm.state, fsm.faults, ev.type, ev.t0, (uint32_t)millis()});
      alarmLatch = fsm.state == ALARM ? LATCH_MAGIC : 0;
    }
    if (fsm.state != old)
      logLine("%s --%s--> %s (faults 0x%x)", stateName(old), eventName(ev.type), stateName(fsm.state), fsm.faults);
    else if (fsm.faults != oldFaults)
      logLine("%s: faults 0x%x -> 0x%x after %s", stateName(fsm.state), oldFaults, fsm.faults, eventName(ev.type));
    else if (ev.type != EV_TICK)
      logLine("%s: %s (no change)", stateName(fsm.state), eventName(ev.type));

    // Includes log formatting: it runs before the lower-priority output task can apply the state
    record(stats.controlExec, nowUs() - start);
  }
}

static void recordLatency(const Command& c) {
  uint32_t us = nowUs() - c.t0;
  if (c.cause == EV_SWITCH_ON || c.cause == EV_SWITCH_OFF) record(stats.switchLatency, us);
  else if (c.cause == EV_PIR_HIGH) record(stats.pirLatency, us);
  else if (c.cause == EV_BEAM) record(stats.beamLatency, us);
}

// Released every OUTPUT_PERIOD_MS for blink/tone patterns, and at once when notified.
static void outputLoop(void*) {
  Command cmd, shown;
  xQueuePeek(commandBox, &shown, portMAX_DELAY);
  const TickType_t period = pdMS_TO_TICKS(OUTPUT_PERIOD_MS);
  TickType_t next = xTaskGetTickCount() + period;
  uint32_t lastRelease = nowUs();
  for (;;) {
    int32_t left = (int32_t)(next - xTaskGetTickCount());
    ulTaskNotifyTake(pdTRUE, left > 0 ? left : 0);
    if ((int32_t)(next - xTaskGetTickCount()) <= 0) {
      uint32_t now = nowUs();
      record(stats.outputPeriod, now - lastRelease);
      lastRelease = now;
      next += period;
      if ((int32_t)(next - xTaskGetTickCount()) <= 0) next = xTaskGetTickCount() + period;   // overrun
    }

    xQueuePeek(commandBox, &cmd, 0);
    bool fresh = cmd.state != shown.state || cmd.enteredMs != shown.enteredMs;
    Outputs o = fsmOutputs(cmd.state, millis() - cmd.enteredMs);
    writeOutputs(o.red, o.green, o.relay, o.tone);
    if (fresh) recordLatency(cmd);
    shown = cmd;
    xEventGroupSetBits(heartbeats, HB_OUTPUT);
  }
}

void startControl() {
  eventQueue = xQueueCreate(EVENT_QUEUE_LEN, sizeof(Event));
  commandBox = xQueueCreate(1, sizeof(Command));
  xTaskCreatePinnedToCore(outputLoop, "output", STACK_BYTES, NULL, PRIO_OUTPUT, &outputTask, APP_CORE);
  xTaskCreatePinnedToCore(controlLoop, "control", STACK_BYTES, NULL, PRIO_CONTROL, &controlTask, APP_CORE);
}
