#include "oled_display.h"

#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Wire.h>

#include "time_format.h"

namespace {

const uint8_t OLED_WIDTH = 128;
const uint8_t OLED_HEIGHT = 64;
const uint8_t OLED_ADDRESS = 0x3C;
const int8_t NO_RESET_PIN = -1;
const uint8_t FIRST_I2C_ADDRESS = 0x08;
const uint8_t LAST_I2C_ADDRESS = 0x77;

// The built-in font is 6x8 pixels per character at text size 1.
const int16_t FONT_WIDTH = 6;
const int16_t FONT_HEIGHT = 8;

const int16_t STATUS_Y = 0;
const uint8_t BIG_TEXT_SIZE = 3;
const int16_t BIG_TIME_Y = 14;
const int16_t BAR_Y = 43;
const int16_t BAR_HEIGHT = 5;
const int16_t BOTTOM_TEXT_Y = 55;

Adafruit_SSD1306 oled(OLED_WIDTH, OLED_HEIGHT, &Wire, NO_RESET_PIN);
bool isStarted = false;
bool hasReportedMissing = false;

bool isAnswering() {
  Wire.beginTransmission(OLED_ADDRESS);
  return Wire.endTransmission() == 0;
}

// The OLED's pins are a loose press fit, so it can drop off the wires and
// come back. Checking before every update lets it recover by itself.
bool prepare() {
  if (!isAnswering()) {
    if (!hasReportedMissing) {
      Serial.println("ERROR OLED not answering (check SDA on D21, SCL on D22, power)");
      hasReportedMissing = true;
    }
    isStarted = false;
    return false;
  }

  if (!isStarted) {
    const bool resetDisplay = true;
    const bool startWire = false;
    isStarted = oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS, resetDisplay, startWire);
    if (isStarted) {
      Serial.println("INFO OLED found");
      hasReportedMissing = false;
    }
  }
  return isStarted;
}

// Tells a wrong address (something else answers) from no contact (nothing does).
void reportDevicesOnTheWires() {
  String found;
  for (uint8_t address = FIRST_I2C_ADDRESS; address <= LAST_I2C_ADDRESS; address++) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() == 0) {
      found += " 0x" + String(address, HEX);
    }
  }
  Serial.println(found.length() > 0 ? "INFO devices answering on D21/D22:" + found
                                    : "INFO nothing answers on D21/D22");
}

int16_t centeredX(size_t characters, uint8_t textSize) {
  return (OLED_WIDTH - static_cast<int16_t>(characters) * FONT_WIDTH * textSize) / 2;
}

}  // namespace

void oledBegin() {
  Wire.begin();
  if (!prepare()) {
    reportDevicesOnTheWires();
  }
}

void oledShowMessage(const char *message) {
  if (!prepare()) {
    return;
  }

  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setCursor(centeredX(strlen(message), 1), (OLED_HEIGHT - FONT_HEIGHT) / 2);
  oled.print(message);
  oled.display();
}

void oledShowProgress(bool isPlaying, uint32_t positionSeconds, uint32_t lengthSeconds) {
  if (!prepare()) {
    return;
  }

  const uint32_t position = min(positionSeconds, lengthSeconds);

  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);

  oled.setTextSize(1);
  oled.setCursor(0, STATUS_Y);
  oled.print(isPlaying ? "NOW PLAYING" : "PAUSED");

  const String elapsed = formatTime(positionSeconds);
  oled.setTextSize(BIG_TEXT_SIZE);
  oled.setCursor(centeredX(elapsed.length(), BIG_TEXT_SIZE), BIG_TIME_Y);
  oled.print(elapsed);

  oled.drawRect(0, BAR_Y, OLED_WIDTH, BAR_HEIGHT, SSD1306_WHITE);
  if (lengthSeconds > 0) {
    const int16_t filledWidth = static_cast<int16_t>(position * OLED_WIDTH / lengthSeconds);
    oled.fillRect(0, BAR_Y, filledWidth, BAR_HEIGHT, SSD1306_WHITE);
  }

  oled.setTextSize(1);
  oled.setCursor(0, BOTTOM_TEXT_Y);
  oled.print("-" + formatTime(lengthSeconds - position));

  const String total = formatTime(lengthSeconds);
  oled.setCursor(OLED_WIDTH - total.length() * FONT_WIDTH, BOTTOM_TEXT_Y);
  oled.print(total);

  oled.display();
}
