#include "controls.h"

namespace {

const uint8_t PREVIOUS_BUTTON_PIN = 32;
const uint8_t PLAY_PAUSE_BUTTON_PIN = 33;
const uint8_t NEXT_BUTTON_PIN = 25;

// The words after "KEY" are the ones the laptop's player tool understands.
const char *const COMMAND_PREFIX = "KEY ";
const char *const PREVIOUS_WORD = "previous";
const char *const PLAY_PAUSE_WORD = "play-pause";
const char *const NEXT_WORD = "next";

// A reading must stay the same this long before it is believed. Button
// contacts bounce for a few milliseconds, which would look like many presses.
const uint32_t SETTLE_MS = 30;

// A button pulls its pin to ground when pressed.
// The pin's built-in pull-up keeps it high, meaning idle, the rest of the
// time, including when nothing is connected to it.
struct Input {
  uint8_t pin;
  bool isTriggered = false;
  bool lastReading = false;
  uint32_t lastChangeMs = 0;

  explicit Input(uint8_t inputPin) : pin(inputPin) {}
};

struct Button {
  Input input;
  ControlCommand command;
};

Button buttons[] = {
    {Input(PREVIOUS_BUTTON_PIN), ControlCommand::Previous},
    {Input(PLAY_PAUSE_BUTTON_PIN), ControlCommand::PlayPause},
    {Input(NEXT_BUTTON_PIN), ControlCommand::Next},
};

// Returns true at the moment the settled state changes.
bool hasChanged(Input &input, uint32_t nowMs) {
  const bool reading = digitalRead(input.pin) == LOW;
  if (reading != input.lastReading) {
    input.lastReading = reading;
    input.lastChangeMs = nowMs;
  }

  const bool isSettled = nowMs - input.lastChangeMs >= SETTLE_MS;
  if (reading != input.isTriggered && isSettled) {
    input.isTriggered = reading;
    return true;
  }
  return false;
}

const char *wordFor(ControlCommand command) {
  switch (command) {
    case ControlCommand::Previous:
      return PREVIOUS_WORD;
    case ControlCommand::PlayPause:
      return PLAY_PAUSE_WORD;
    case ControlCommand::Next:
      return NEXT_WORD;
    case ControlCommand::None:
      break;
  }
  return "";
}

void sendCommand(ControlCommand command) {
  Serial.print(COMMAND_PREFIX);
  Serial.println(wordFor(command));
}

ControlCommand updateButtons(uint32_t nowMs) {
  ControlCommand sent = ControlCommand::None;
  for (Button &button : buttons) {
    if (hasChanged(button.input, nowMs) && button.input.isTriggered) {
      sendCommand(button.command);
      sent = button.command;
    }
  }
  return sent;
}

}  // namespace

void controlsBegin() {
  for (Button &button : buttons) {
    pinMode(button.input.pin, INPUT_PULLUP);
  }
}

ControlCommand controlsUpdate() {
  return updateButtons(millis());
}
