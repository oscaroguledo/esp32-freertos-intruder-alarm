// Host unit tests for the alarm state machine (no ESP32 needed).
// Build: c++ -std=c++17 -I.. fsm_test.cpp ../fsm.cpp -o fsm_test && ./fsm_test
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include "fsm.h"

static int passed = 0, failed = 0;

static void check(bool ok, const char* name) {
  printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
  ok ? passed++ : failed++;
}

static Fsm start(bool sw, bool pir = false, bool latched = false) {
  Fsm f;
  fsmInit(f, sw, pir, latched, 0);
  return f;
}

static State run(Fsm& f, std::initializer_list<EventType> events, uint32_t now = 0) {
  for (EventType e : events) fsmStep(f, e, now);
  return f.state;
}

int main() {
  // Power-up (FR-7)
  check(start(false).state == DISARMED, "T01 power-up, switch OFF -> DISARMED");
  check(start(true).state == ARMED, "T02 power-up, switch ON -> ARMED");
  check(start(true, true).state == FAULT, "T03 power-up, switch ON + PIR active -> FAULT (not ready)");
  check(start(true, false, true).state == ALARM, "T04 software restart during ALARM -> ALARM");
  check(start(false, false, true).state == DISARMED, "T05 restart during ALARM, switch OFF -> DISARMED");

  // Arm / disarm and intrusion (FR-2..FR-5)
  { Fsm f = start(false); check(run(f, {EV_PIR_HIGH, EV_BEAM}) == DISARMED, "T06 DISARMED ignores PIR and beam"); }
  { Fsm f = start(false); check(run(f, {EV_SWITCH_ON}) == ARMED, "T07 DISARMED + SWITCH_ON -> ARMED"); }
  { Fsm f = start(true); check(run(f, {EV_SWITCH_OFF}) == DISARMED, "T08 ARMED + SWITCH_OFF -> DISARMED"); }
  { Fsm f = start(true); check(run(f, {EV_PIR_HIGH}) == ALARM, "T09 ARMED + PIR -> ALARM"); }
  { Fsm f = start(true); check(run(f, {EV_BEAM}) == ALARM, "T10 ARMED + beam -> ALARM"); }
  { Fsm f = start(true); check(run(f, {EV_PIR_HIGH, EV_PIR_LOW, EV_TICK}, 99999) == ALARM, "T11 ALARM latched after motion stops"); }
  { Fsm f = start(true); check(run(f, {EV_PIR_HIGH, EV_SWITCH_OFF}) == DISARMED, "T12 ALARM + SWITCH_OFF -> DISARMED"); }

  // Arming refused while the PIR is active (FR-8)
  {
    Fsm f = start(false);
    run(f, {EV_PIR_HIGH, EV_SWITCH_ON});
    check(f.state == FAULT && (f.faults & F_PIR_BUSY), "T13 SWITCH_ON with PIR active -> FAULT (not ready)");
    check(run(f, {EV_BEAM}) == FAULT, "T14 not-ready FAULT does not alarm on beam");
    fsmStep(f, EV_PIR_LOW, 1000);
    check(run(f, {EV_TICK}, 2999) == FAULT, "T15 still FAULT 1.999 s after PIR clears");
    check(run(f, {EV_TICK}, 3000) == ARMED, "T16 ARMED 2 s after PIR clears");
  }
  { Fsm f = start(false); run(f, {EV_PIR_HIGH, EV_SWITCH_ON, EV_SWITCH_OFF});
    check(f.state == DISARMED && f.faults == 0, "T17 not-ready FAULT + SWITCH_OFF -> DISARMED, cleared"); }

  // Sensor and task faults (FR-9..FR-11)
  { Fsm f = start(true); check(run(f, {EV_SONAR_FAULT}) == FAULT, "T18 ARMED + sonar fault -> FAULT"); }
  { Fsm f = start(true); check(run(f, {EV_SONAR_FAULT, EV_PIR_HIGH}) == ALARM, "T19 FAULT (sonar) + PIR, switch ON -> ALARM (degraded)"); }
  { Fsm f = start(true); check(run(f, {EV_SONAR_FAULT, EV_BEAM}) == FAULT, "T20 FAULT (sonar) ignores beam"); }
  { Fsm f = start(true); check(run(f, {EV_SONAR_FAULT, EV_SONAR_OK}) == ARMED, "T21 sonar recovers, switch ON -> ARMED"); }
  { Fsm f = start(false); check(run(f, {EV_SONAR_FAULT}) == FAULT, "T22 DISARMED + sonar fault -> FAULT"); }
  { Fsm f = start(false); check(run(f, {EV_SONAR_FAULT, EV_SONAR_OK}) == DISARMED, "T23 sonar recovers, switch OFF -> DISARMED"); }
  { Fsm f = start(false); check(run(f, {EV_SONAR_FAULT, EV_SWITCH_ON}) == FAULT, "T24 cannot arm while sonar faulty"); }
  { Fsm f = start(true); check(run(f, {EV_TASK_FAULT}) == FAULT, "T25 ARMED + task fault -> FAULT"); }
  { Fsm f = start(true); check(run(f, {EV_TASK_FAULT, EV_BEAM}) == ALARM, "T26 FAULT (task) + beam -> ALARM"); }
  { Fsm f = start(true); check(run(f, {EV_TASK_FAULT, EV_TASK_OK}) == ARMED, "T27 task fault clears -> ARMED"); }
  { Fsm f = start(true); run(f, {EV_PIR_HIGH, EV_SONAR_FAULT});
    check(f.state == ALARM, "T28 fault during ALARM keeps ALARM");
    check(run(f, {EV_SWITCH_OFF}) == FAULT, "T29 SWITCH_OFF with fault still active -> FAULT");
    check(run(f, {EV_SONAR_OK}) == DISARMED, "T30 fault clears, switch OFF -> DISARMED"); }

  // Competing conditions: the final state does not depend on event order
  { Fsm a = start(true), b = start(true);
    check(run(a, {EV_PIR_HIGH, EV_SWITCH_OFF}) == DISARMED && run(b, {EV_SWITCH_OFF, EV_PIR_HIGH}) == DISARMED,
          "T31 motion and SWITCH_OFF together -> DISARMED either order"); }
  { Fsm a = start(true), b = start(true);
    check(run(a, {EV_SONAR_FAULT, EV_PIR_HIGH}) == ALARM && run(b, {EV_PIR_HIGH, EV_SONAR_FAULT}) == ALARM,
          "T32 motion and sonar fault together -> ALARM either order"); }
  { Fsm a = start(true), b = start(true);
    check(run(a, {EV_BEAM, EV_SONAR_FAULT}) == ALARM && run(b, {EV_SONAR_FAULT, EV_BEAM}) == FAULT,
          "T33 beam then fault -> ALARM; fault then beam -> FAULT (beam no longer trusted)"); }

  // Output actions
  { Outputs d = fsmOutputs(DISARMED, 0), a = fsmOutputs(ARMED, 0);
    check(d.green && !d.red && !d.relay && !d.tone && a.red && !a.green && !a.tone, "T34 DISARMED/ARMED outputs"); }
  { Outputs a0 = fsmOutputs(ALARM, 0), a1 = fsmOutputs(ALARM, 130), a2 = fsmOutputs(ALARM, 260);
    check(a0.red && !a1.red && a0.relay && a0.tone == 900 && a2.tone == 1300, "T35 ALARM: 4 Hz blink, two tones, relay on"); }
  { Outputs f0 = fsmOutputs(FAULT, 0), f1 = fsmOutputs(FAULT, 600);
    check(f0.red && !f0.green && f1.green && !f1.red && f0.tone == 2000 && f1.tone == 0 && !f0.relay,
          "T36 FAULT: red/green alternate, chirp, relay off"); }

  // Invariants over random event sequences
  srand(1);
  long bad = 0;
  for (int r = 0; r < 2000; r++) {
    Fsm f = start(rand() & 1, rand() & 1);
    for (int i = 0; i < 200; i++) {
      fsmStep(f, (EventType)(rand() % 10), r * 100000 + i * 150);
      bool ok = (f.state != DISARMED || (!f.sw && !f.faults)) &&
                (f.state != ARMED || (f.sw && !f.faults)) &&
                (f.state != ALARM || f.sw) &&
                (f.sw || !(f.faults & F_PIR_BUSY));
      if (!ok) bad++;
    }
  }
  check(bad == 0, "T37 invariants hold over 400,000 random events");

  printf("\n%d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
