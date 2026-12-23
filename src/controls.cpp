#include "controls.h"

namespace {

const uint8_t PREVIOUS_BUTTON_PIN = 32;
const uint8_t PLAY_PAUSE_BUTTON_PIN = 33;
const uint8_t NEXT_BUTTON_PIN = 25;
const uint8_t HAND_SENSOR_PIN = 27;
const uint8_t BUZZER_PIN = 26;

// The words after "KEY" are the ones the laptop's player tool understands.
const char *const COMMAND_PREFIX = "KEY ";
const char *const PREVIOUS_COMMAND = "previous";
const char *const PLAY_PAUSE_COMMAND = "play-pause";
const char *const NEXT_COMMAND = "next";

// A reading must stay the same this long before it is believed. Button
// contacts bounce for a few milliseconds, which would look like many presses.
const uint32_t SETTLE_MS = 30;
const uint32_t HAND_HOLD_MS = 800;
const unsigned int BEEP_FREQUENCY_HZ = 2700;
const unsigned long BEEP_MS = 25;

// Buttons and the hand sensor all pull their pin to ground when triggered.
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
  const char *command;
};

Button buttons[] = {
    {Input(PREVIOUS_BUTTON_PIN), PREVIOUS_COMMAND},
    {Input(PLAY_PAUSE_BUTTON_PIN), PLAY_PAUSE_COMMAND},
    {Input(NEXT_BUTTON_PIN), NEXT_COMMAND},
};

Input handSensor(HAND_SENSOR_PIN);
uint32_t handArrivedMs = 0;
bool hasSkippedForThisHand = false;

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

void sendCommand(const char *command) {
  Serial.print(COMMAND_PREFIX);
  Serial.println(command);
  tone(BUZZER_PIN, BEEP_FREQUENCY_HZ, BEEP_MS);
}

void updateButtons(uint32_t nowMs) {
  for (Button &button : buttons) {
    if (hasChanged(button.input, nowMs) && button.input.isTriggered) {
      sendCommand(button.command);
    }
  }
}

// A hand that leaves quickly is a wave: play / pause. A hand that stays is a
// skip, sent once while it is still there, and then its leaving means nothing.
void updateHandSensor(uint32_t nowMs) {
  if (hasChanged(handSensor, nowMs)) {
    if (handSensor.isTriggered) {
      handArrivedMs = nowMs;
      hasSkippedForThisHand = false;
    } else if (!hasSkippedForThisHand) {
      sendCommand(PLAY_PAUSE_COMMAND);
    }
  }

  const bool hasHeldLongEnough = nowMs - handArrivedMs >= HAND_HOLD_MS;
  if (handSensor.isTriggered && !hasSkippedForThisHand && hasHeldLongEnough) {
    sendCommand(NEXT_COMMAND);
    hasSkippedForThisHand = true;
  }
}

}  // namespace

void controlsBegin() {
  for (Button &button : buttons) {
    pinMode(button.input.pin, INPUT_PULLUP);
  }
  pinMode(HAND_SENSOR_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
}

void controlsUpdate() {
  const uint32_t nowMs = millis();
  updateButtons(nowMs);
  updateHandSensor(nowMs);
}
