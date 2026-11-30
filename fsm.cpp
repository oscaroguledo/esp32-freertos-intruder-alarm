#include "fsm.h"
#include "config.h"

static const char* STATES[] = {"DISARMED", "ARMED", "ALARM", "FAULT"};
static const char* EVENTS[] = {"SWITCH_ON", "SWITCH_OFF", "PIR_HIGH", "PIR_LOW", "BEAM",
                               "SONAR_FAULT", "SONAR_OK", "TASK_FAULT", "TASK_OK", "TICK"};

const char* stateName(State s) { return STATES[s]; }
const char* eventName(EventType e) { return EVENTS[e]; }

void fsmInit(Fsm& f, bool sw, bool pir, bool alarmLatched, uint32_t now) {
  f.sw = sw;
  f.pir = pir;
  f.pirLowAt = now;
  f.faults = (sw && pir && !alarmLatched) ? F_PIR_BUSY : 0;
  if (!sw) f.state = DISARMED;
  else if (alarmLatched) f.state = ALARM;   // software restart during an alarm
  else f.state = f.faults ? FAULT : ARMED;
}

bool fsmStep(Fsm& f, EventType e, uint32_t now) {
  State old = f.state;
  switch (e) {
    case EV_SWITCH_ON: f.sw = true; break;
    case EV_SWITCH_OFF: f.sw = false; break;
    case EV_PIR_HIGH: f.pir = true; break;
    case EV_PIR_LOW: f.pir = false; f.pirLowAt = now; break;
    case EV_SONAR_FAULT: f.faults |= F_SONAR; break;
    case EV_SONAR_OK: f.faults &= ~F_SONAR; break;
    case EV_TASK_FAULT: f.faults |= F_TASK; break;
    case EV_TASK_OK: f.faults &= ~F_TASK; break;
    default: break;
  }

  bool busy = f.faults & F_PIR_BUSY;
  bool intrusion = e == EV_PIR_HIGH || (e == EV_BEAM && !(f.faults & F_SONAR));

  // Guards are checked in priority order: switch OFF, latched alarm, intrusion, faults.
  if (!f.sw) {
    f.faults &= ~F_PIR_BUSY;
    f.state = f.faults ? FAULT : DISARMED;
  } else if (f.state == ALARM) {
    // latched until the switch is turned OFF
  } else if (intrusion && (f.state == ARMED || (f.state == FAULT && !busy))) {
    f.state = ALARM;
  } else {
    if (e == EV_SWITCH_ON && f.pir) f.faults |= F_PIR_BUSY;   // zone not clear: refuse to arm
    if ((f.faults & F_PIR_BUSY) && !f.pir && now - f.pirLowAt >= PIR_CLEAR_MS) f.faults &= ~F_PIR_BUSY;
    f.state = f.faults ? FAULT : ARMED;
  }
  return f.state != old;
}

Outputs fsmOutputs(State s, uint32_t t) {
  Outputs o = {false, false, false, 0};
  switch (s) {
    case DISARMED: o.green = true; break;
    case ARMED: o.red = true; break;
    case ALARM:
      o.red = (t % 250) < 125;                  // 4 Hz blink
      o.tone = ((t / 250) & 1) ? 1300 : 900;    // tone changes every 250 ms
      o.relay = true;
      break;
    case FAULT:
      o.red = (t % 1000) < 500;                 // red/green alternate at 1 Hz
      o.green = !o.red;
      o.tone = (t % 2000) < 60 ? 2000 : 0;      // short chirp every 2 s
      break;
  }
  return o;
}
