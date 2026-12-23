#pragma once

#include <Arduino.h>

// Formats a number of seconds as minutes:seconds, for example 83 -> "1:23".
inline String formatTime(uint32_t totalSeconds) {
  char text[12];
  snprintf(text, sizeof(text), "%lu:%02lu",
           static_cast<unsigned long>(totalSeconds / 60),
           static_cast<unsigned long>(totalSeconds % 60));
  return String(text);
}
