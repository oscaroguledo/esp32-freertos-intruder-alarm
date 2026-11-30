// ESP32 Intruder Alarm - Milestone 2 (FreeRTOS implementation)
// EGEN5201F - Oscar Oguledo (101395378). In Wokwi this file is sketch.ino.
//
// Inputs: PIR (GPIO27), ultrasonic doorway sensor (TRIG 33 / ECHO 32), ARM switch (GPIO26).
// Outputs: red LED (14), green LED (13), buzzer (25), siren relay (23).
// Modules: fsm (state machine), hal (hardware), sensors/control/monitor (FreeRTOS tasks).

#include "app.h"
#include "hal.h"

void setup() {
  Serial.begin(115200);
  halInit();
  startMonitor();   // log queue, stats mutex, heartbeats, console + supervisor tasks
  startControl();   // event queue, mailbox, output + control tasks
  startSensors();   // input + sonar tasks, then interrupts
}

void loop() {
  vTaskDelete(NULL);   // all work runs in FreeRTOS tasks
}
