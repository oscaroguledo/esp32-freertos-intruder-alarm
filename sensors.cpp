#include "app.h"
#include "hal.h"
#include "config.h"

// Input task (switch + PIR, interrupt driven) and sonar task (periodic ultrasonic).

TaskHandle_t inputTask, sonarTask;
volatile bool sonarUnplugged = false, stallSonar = false;

static const uint32_t BIT_SWITCH = 1, BIT_PIR = 2;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool switchBusy = false;
static volatile uint32_t switchFirst, switchLast, switchEdges, pirEdgeAt, echoRise, echoFall;
static SemaphoreHandle_t echoDone;

static void IRAM_ATTR notifyInput(uint32_t bit) {
  BaseType_t woken = pdFALSE;
  xTaskNotifyFromISR(inputTask, bit, eSetBits, &woken);
  if (woken) portYIELD_FROM_ISR();
}

static void IRAM_ATTR onSwitch() {
  uint32_t t = nowUs();
  portENTER_CRITICAL_ISR(&mux);
  if (!switchBusy) { switchBusy = true; switchFirst = t; }
  switchLast = t;
  switchEdges++;
  portEXIT_CRITICAL_ISR(&mux);
  notifyInput(BIT_SWITCH);
}

static void IRAM_ATTR onPir() {
  pirEdgeAt = nowUs();
  notifyInput(BIT_PIR);
}

static void IRAM_ATTR onEcho() {
  uint32_t t = nowUs();
  if (readEcho()) { echoRise = t; return; }
  echoFall = t;
  BaseType_t woken = pdFALSE;
  xSemaphoreGiveFromISR(echoDone, &woken);
  if (woken) portYIELD_FROM_ISR();
}

static void inputLoop(void*) {
  bool sw = readSwitchOn(), pir = readPir();
  uint32_t edgesSeen = 0;
  for (;;) {
    uint32_t wait = INPUT_POLL_MS;
    if (switchBusy) {
      int32_t quiet = (int32_t)(nowUs() - switchLast) / 1000;
      wait = quiet >= (int32_t)DEBOUNCE_MS ? 0 : DEBOUNCE_MS - (quiet > 0 ? quiet : 0);
    }
    uint32_t bits = 0;
    xTaskNotifyWait(0, UINT32_MAX, &bits, pdMS_TO_TICKS(wait));
    xEventGroupSetBits(heartbeats, HB_INPUT);
    uint32_t now = nowUs();

    // Switch: accept the level once quiet for DEBOUNCE_MS. Check and clear atomically with the ISR,
    // otherwise an edge between reading the clock and switchLast makes the difference wrap.
    bool settled = false;
    uint32_t first = 0, edges = 0;
    portENTER_CRITICAL(&mux);
    if (switchBusy && (int32_t)(nowUs() - switchLast) >= (int32_t)(DEBOUNCE_MS * 1000)) {
      settled = true;
      switchBusy = false;
      first = switchFirst;
      edges = switchEdges;
    }
    bool busy = switchBusy;
    portEXIT_CRITICAL(&mux);

    if (settled) {
      bool level = readSwitchOn();
      uint32_t burst = edges - edgesSeen;
      edgesSeen = edges;
      uint32_t extra = (level != sw) ? burst - 1 : burst;
      if (extra) { xSemaphoreTake(statsLock, portMAX_DELAY); stats.bounces += extra; xSemaphoreGive(statsLock); }
      if (level != sw) { sw = level; postEvent(sw ? EV_SWITCH_ON : EV_SWITCH_OFF, first); }
    } else if (!busy && !(bits & BIT_SWITCH) && readSwitchOn() != sw && !switchBusy) {
      sw = !sw;   // polling backstop: only on a quiet wake with no switch edge pending
      postEvent(sw ? EV_SWITCH_ON : EV_SWITCH_OFF, now);
    }

    // PIR: the module filters and holds its output, so no debounce is needed
    bool p = readPir();
    if (p != pir) {
      pir = p;
      postEvent(p ? EV_PIR_HIGH : EV_PIR_LOW, (bits & BIT_PIR) ? pirEdgeAt : now);
    }
  }
}

static void sonarLoop(void*) {
  TickType_t last = xTaskGetTickCount();
  uint32_t prevWake = nowUs(), nearAt = 0;
  uint8_t bad = 0, good = 0, near = 0;
  bool faulty = false, broken = false;
  for (;;) {
    vTaskDelayUntil(&last, pdMS_TO_TICKS(SONAR_PERIOD_MS));
    uint32_t wake = nowUs();
    record(stats.sonarPeriod, wake - prevWake);
    prevWake = wake;
    xEventGroupSetBits(heartbeats, HB_SONAR);

    if (stallSonar) {
      stallSonar = false;
      logLine("sonar: stalling 3 s (injected)");
      vTaskDelay(pdMS_TO_TICKS(3000));
      last = xTaskGetTickCount();
      prevWake = nowUs();
      continue;
    }

    xSemaphoreTake(echoDone, 0);   // drop a stale echo
    if (!sonarUnplugged) sonarTrigger();
    float cm = -1;
    if (xSemaphoreTake(echoDone, pdMS_TO_TICKS(ECHO_TIMEOUT_MS)) == pdTRUE) cm = (echoFall - echoRise) / US_PER_CM;
    bool ok = cm >= SONAR_MIN_CM && cm <= SONAR_MAX_CM;

    xSemaphoreTake(statsLock, portMAX_DELAY);
    stats.distance = cm;
    xSemaphoreGive(statsLock);

    // Fault detection: missing or out-of-range echoes
    if (!ok) {
      good = 0;
      if (bad < 255) bad++;
      if (bad == SONAR_BAD_LIMIT && !faulty) { faulty = true; postEvent(EV_SONAR_FAULT, wake); }
      continue;
    }
    bad = 0;
    if (faulty && ++good >= SONAR_GOOD_LIMIT) { faulty = false; good = 0; postEvent(EV_SONAR_OK, wake); }

    // Beam: someone closer than BEAM_CM for BEAM_SAMPLES readings in a row
    if (cm < BEAM_CM) {
      if (near == 0) nearAt = wake;
      if (near < 255) near++;
      if (near >= BEAM_SAMPLES && !broken) { broken = true; postEvent(EV_BEAM, nearAt); }
    } else {
      near = 0;
      broken = false;
    }
  }
}

void startSensors() {
  echoDone = xSemaphoreCreateBinary();
  xTaskCreatePinnedToCore(inputLoop, "input", STACK_BYTES, NULL, PRIO_INPUT, &inputTask, APP_CORE);
  xTaskCreatePinnedToCore(sonarLoop, "sonar", STACK_BYTES, NULL, PRIO_SONAR, &sonarTask, APP_CORE);
  halAttach(onSwitch, onPir, onEcho);
}
