#pragma once

#include <Arduino.h>

// Three push buttons, a hand sensor and a buzzer. Each recognised press or
// wave is reported to the laptop as a line "KEY <command>", and the laptop
// passes the command on to Spotify.
//
//   button on D32   previous song
//   button on D33   play / pause
//   button on D25   next song
//   hand sensor     OUT on D27: a quick wave is play / pause, holding the
//                   hand there skips to the next song
//   buzzer          + on D26: a short beep confirms each command
//
// Parts that are not connected are simply never triggered.

void controlsBegin();
void controlsUpdate();
