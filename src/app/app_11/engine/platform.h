// Minimal platform seam for the Lyrebird scheduler.
#pragma once
#include <stdint.h>
#if defined(ARDUINO)
#include <Arduino.h>
#else
uint32_t millis();
uint32_t esp_random();
#endif
