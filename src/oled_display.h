#pragma once

#include <Arduino.h>

// The small second screen (128 x 64, one colour), wired to SDA D21 and SCL D22.
// Every function is safe to call when the OLED is missing: it then does nothing.

void oledBegin();
void oledShowMessage(const char *message);
void oledShowProgress(bool isPlaying, uint32_t positionSeconds, uint32_t lengthSeconds);
