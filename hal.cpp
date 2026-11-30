#include <Arduino.h>
#include "hal.h"
#include "config.h"

static uint16_t lastTone = 0;

void halInit() {
  pinMode(PIN_PIR, INPUT);
  pinMode(PIN_SWITCH, INPUT_PULLUP);
  pinMode(PIN_ECHO, INPUT);
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_LED_GREEN, OUTPUT);
  pinMode(PIN_RELAY, OUTPUT);
  digitalWrite(PIN_TRIG, LOW);
  writeOutputs(false, false, false, 0);
}

void halAttach(void (*onSwitch)(), void (*onPir)(), void (*onEcho)()) {
  attachInterrupt(digitalPinToInterrupt(PIN_SWITCH), onSwitch, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_PIR), onPir, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ECHO), onEcho, CHANGE);
}

bool readSwitchOn() { return digitalRead(PIN_SWITCH) == LOW; }
bool readPir() { return digitalRead(PIN_PIR) == HIGH; }
bool IRAM_ATTR readEcho() { return digitalRead(PIN_ECHO) == HIGH; }

void sonarTrigger() {
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
}

void writeOutputs(bool red, bool green, bool relay, uint16_t toneHz) {
  digitalWrite(PIN_LED_RED, red);
  digitalWrite(PIN_LED_GREEN, green);
  digitalWrite(PIN_RELAY, relay);
  if (toneHz == lastTone) return;
  lastTone = toneHz;
  if (toneHz) tone(PIN_BUZZER, toneHz);
  else noTone(PIN_BUZZER);
}
