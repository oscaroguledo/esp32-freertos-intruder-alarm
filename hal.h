#pragma once
#include <stdint.h>
#include <esp_timer.h>

// Hardware layer: the only module that touches GPIO, PWM and interrupts.

inline uint32_t nowUs() { return (uint32_t)esp_timer_get_time(); }

void halInit();
void halAttach(void (*onSwitch)(), void (*onPir)(), void (*onEcho)());
bool readSwitchOn();
bool readPir();
bool readEcho();
void sonarTrigger();
void writeOutputs(bool red, bool green, bool relay, uint16_t toneHz);
