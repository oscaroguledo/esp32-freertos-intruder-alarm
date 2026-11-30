#pragma once
#include <stdint.h>

// Alarm state machine. Pure logic: no hardware or RTOS calls (NFR-4).

enum State : uint8_t { DISARMED, ARMED, ALARM, FAULT };

enum EventType : uint8_t {
  EV_SWITCH_ON, EV_SWITCH_OFF, EV_PIR_HIGH, EV_PIR_LOW, EV_BEAM,
  EV_SONAR_FAULT, EV_SONAR_OK, EV_TASK_FAULT, EV_TASK_OK, EV_TICK
};

// Reasons for being in FAULT
enum : uint8_t { F_SONAR = 1, F_TASK = 2, F_PIR_BUSY = 4 };

struct Fsm {
  State state;
  bool sw;           // switch ON
  bool pir;          // PIR output HIGH
  uint8_t faults;
  uint32_t pirLowAt; // ms
};

struct Outputs {
  bool red, green, relay;
  uint16_t tone;     // Hz, 0 = silent
};

void fsmInit(Fsm& f, bool sw, bool pir, bool alarmLatched, uint32_t now);
bool fsmStep(Fsm& f, EventType e, uint32_t now);   // true if the state changed
Outputs fsmOutputs(State s, uint32_t msInState);
const char* stateName(State s);
const char* eventName(EventType e);
