# MS_02_OGULEDO_101395378: ESP32 Intruder Alarm on FreeRTOS

[![C++](https://img.shields.io/badge/C%2B%2B-Arduino-00599C?logo=cplusplus&logoColor=white)](https://docs.arduino.cc/language-reference/)
[![FreeRTOS](https://img.shields.io/badge/FreeRTOS-6%20tasks-3E8E41)](https://www.freertos.org/)
[![Arduino](https://img.shields.io/badge/Arduino-ESP32%20core-00878F?logo=arduino&logoColor=white)](https://github.com/espressif/arduino-esp32)
[![ESP32](https://img.shields.io/badge/ESP32-DevKitC%20V4-E7352C?logo=espressif&logoColor=white)](https://www.espressif.com/en/products/socs/esp32)
[![Wokwi](https://img.shields.io/badge/Simulated%20in-Wokwi-6C3FC5)](https://wokwi.com/projects/477718463383841793)
[![Tests](https://img.shields.io/badge/unit%20tests-37%20passing-2EA44F)](test/fsm_test.cpp)

EGEN5201F Milestone 2. Oscar Oguledo (101395378).

Wokwi project: https://wokwi.com/projects/477718463383841793

## File structure

```
MS_02_OGULEDO_101395378/
├── MS_02_OGULEDO_101395378.ino   Main sketch (sketch.ino in Wokwi): setup() starts the modules
├── config.h                      Pins, periods, thresholds, task priorities, queue sizes
├── fsm.h / fsm.cpp               State machine and output actions (pure logic, no hardware/RTOS)
├── hal.h / hal.cpp               Hardware layer: GPIO, interrupts, PWM tone, ultrasonic trigger
├── app.h                         Shared types (Event, Command, Stats) and RTOS handles
├── sensors.cpp                   ISRs, input task (switch + PIR), sonar task (HC-SR04)
├── control.cpp                   Control task (runs the state machine), output task
├── monitor.cpp                   Logging, statistics, supervisor task, serial console task
├── diagram.json                  Wokwi circuit
├── test/fsm_test.cpp             Host unit tests for the state machine (37 cases)
├── logs/                         Wokwi serial logs of test runs 1-4 (see report section 11)
└── report/MS_02_OGULEDO_101395378.pdf   Milestone 2 report
```

The `.ino` file needs the `.h` and `.cpp` files next to it. The folder is a complete
Arduino sketch folder, because the folder name matches the `.ino` name. If you cloned the GitHub
repository, rename the folder to `MS_02_OGULEDO_101395378` first, because Arduino needs the names to match.

## Run it in Wokwi

1. Open the project link above. Or create a new **ESP32** Arduino project on wokwi.com and:
   - paste `MS_02_OGULEDO_101395378.ino` into `sketch.ino`,
   - add every `.h` and `.cpp` file from the root of this folder with the same names
     (in the file tab menu, use "New file..."),
   - replace `diagram.json` with the one in this folder.
2. Press **Start**. No libraries are needed, because FreeRTOS is built into the ESP32 Arduino core.
3. Use the serial monitor at 115200 baud. Every state change is printed with a millisecond timestamp.

Controls in the simulation:

| Part | Action |
|---|---|
| Slide switch | ON = arm, OFF = disarm / silence |
| PIR sensor | Click it to simulate motion |
| HC-SR04 | Click it and set distance below 100 cm to simulate someone in the doorway (300 cm = clear) |

Serial console commands (type them into the serial monitor):

| Key | Effect |
|---|---|
| `s` | Print timing statistics (latencies, periods, control work, stack, queue) |
| `r` | Reset the statistics |
| `u` | Unplug / replug the ultrasonic sensor (stops trigger pulses → sensor fault) |
| `h` | Stall the sonar task for 3 s (task-heartbeat fault) |
| `c` | Stall the control task for 5 s (supervisor forces FAULT, then restarts) |
| `?` | Help |

Section 11 of the report lists the test plan: normal (N1–N6), boundary (B1–B4), timing (M1–M5),
injected fault (F1–F6) and simultaneous/stress (S1–S4) cases, each with a pass criterion.

## Run on hardware (optional)

Arduino IDE 2.x or arduino-cli with the **esp32** board package (Espressif, 2.x or 3.x).
Board: *ESP32 Dev Module*. Wiring is in Table 7 of the report. The HC-SR04 ECHO pin outputs 5 V, so
it needs a 1 kΩ / 2 kΩ divider before GPIO32.

## Run the unit tests (any PC with a C++17 compiler)

```
cd test
c++ -std=c++17 -I.. fsm_test.cpp ../fsm.cpp -o fsm_test && ./fsm_test
```

Expected output: `37 passed, 0 failed`.
