#pragma once
#include <stdint.h>

// Pins (ESP32 DevKitC)
const uint8_t PIN_PIR = 27;
const uint8_t PIN_SWITCH = 26;   // INPUT_PULLUP, LOW = ON (armed)
const uint8_t PIN_TRIG = 33;
const uint8_t PIN_ECHO = 32;
const uint8_t PIN_BUZZER = 25;
const uint8_t PIN_LED_RED = 14;
const uint8_t PIN_LED_GREEN = 13;
const uint8_t PIN_RELAY = 23;

// Timing (ms)
const uint32_t DEBOUNCE_MS = 20;
const uint32_t INPUT_POLL_MS = 50;
const uint32_t SONAR_PERIOD_MS = 100;
const uint32_t ECHO_TIMEOUT_MS = 30;
const uint32_t CONTROL_TICK_MS = 100;
const uint32_t OUTPUT_PERIOD_MS = 20;
const uint32_t SUPERVISOR_PERIOD_MS = 500;
const uint32_t PIR_CLEAR_MS = 2000;
const uint8_t RESTART_WINDOWS = 3;   // supervisor windows with control silent before restart

// Ultrasonic doorway sensor
const float BEAM_CM = 100;           // closer than this = someone in the doorway
const uint8_t BEAM_SAMPLES = 2;
const float US_PER_CM = 58.3f;       // round trip at 343 m/s (20 C)
const float SONAR_MIN_CM = 2;
const float SONAR_MAX_CM = 410;      // 400 cm rated range + 10 cm for timing tolerance
const uint8_t SONAR_BAD_LIMIT = 3;   // bad readings in a row -> sensor fault
const uint8_t SONAR_GOOD_LIMIT = 10; // good readings in a row -> fault cleared

// FreeRTOS (all application tasks run on the APP core)
const int APP_CORE = 1;
const uint32_t STACK_BYTES = 4096;
const uint8_t PRIO_INPUT = 5;
const uint8_t PRIO_CONTROL = 4;
const uint8_t PRIO_OUTPUT = 3;
const uint8_t PRIO_SONAR = 2;
const uint8_t PRIO_SUPERVISOR = 1;
const uint8_t PRIO_CONSOLE = 1;
const uint8_t EVENT_QUEUE_LEN = 16;
const uint8_t LOG_QUEUE_LEN = 24;
const uint8_t LOG_LEN = 96;
