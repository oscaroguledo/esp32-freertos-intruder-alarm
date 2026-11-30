#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/event_groups.h>
#include "fsm.h"

// Shared types, RTOS objects and services used by the task modules.

struct Event {
  EventType type;
  uint32_t t0;   // time of the physical cause (us)
};

// Control -> output task, through a one-slot mailbox
struct Command {
  State state;
  uint8_t faults;
  EventType cause;
  uint32_t t0;
  uint32_t enteredMs;
};

struct Stat {
  uint32_t n = 0, min = UINT32_MAX, max = 0;
  uint64_t sum = 0;
  void add(uint32_t v) { n++; sum += v; if (v < min) min = v; if (v > max) max = v; }
};

struct Stats {
  Stat switchLatency, pirLatency, beamLatency;   // cause -> outputs written (us)
  Stat controlExec;                              // control work per event (us)
  Stat outputPeriod, sonarPeriod;                // release-to-release interval (us)
  uint32_t queueDrops = 0, logDrops = 0, queuePeak = 0, bounces = 0;
  float distance = -1;
};

enum : EventBits_t { HB_INPUT = 1, HB_SONAR = 2, HB_CONTROL = 4, HB_OUTPUT = 8, HB_ALL = 15 };

extern QueueHandle_t eventQueue, commandBox, logQueue;
extern SemaphoreHandle_t statsLock;
extern EventGroupHandle_t heartbeats;
extern TaskHandle_t inputTask, sonarTask, controlTask, outputTask, supervisorTask, consoleTask;
extern Stats stats;
extern volatile bool sonarUnplugged, stallSonar, stallControl;   // fault injection

void logLine(const char* fmt, ...);
void record(Stat& s, uint32_t v);
void postEvent(EventType type, uint32_t t0);
void publish(const Command& c);

void startMonitor();
void startControl();
void startSensors();
