#pragma once

#include <Arduino.h>

// Three push buttons. Each press is reported to the laptop as a line
// "KEY <command>", and the laptop passes the command on to Spotify.
//
//   button on D32   previous song
//   button on D33   play / pause
//   button on D25   next song
//
// Buttons that are not connected are simply never triggered.

enum class ControlCommand { None, Previous, PlayPause, Next };

void controlsBegin();

// Returns the command that was sent to the laptop during this call, so the
// screen can react to a press without waiting for the laptop's answer.
ControlCommand controlsUpdate();
