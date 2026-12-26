#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>

#include "controls.h"
#include "oled_display.h"
#include "time_format.h"

// SCK (D18) and SDA (D23) are the ESP32's fixed hardware SPI pins,
// so only the three control pins are named here.
const int8_t TFT_CS_PIN = 5;
const int8_t TFT_DC_PIN = 2;
const int8_t TFT_RESET_PIN = 4;

// 2 = portrait (tall, like a phone). Change to 0 to turn it upside down.
const uint8_t SCREEN_ROTATION = 2;
const int16_t SCREEN_WIDTH = 128;
const int16_t SCREEN_HEIGHT = 160;

// ---- Messages from the laptop -------------------------------------------
// Each message is one text line ending in a newline, fields split by tabs:
//   S <status> <position s> <length s> <shuffle 0/1> <repeat> <title> <artist>
//                          what is playing; repeat is None, Track or Playlist
//   P <colour A> <colour B>   the visualizer's two colours, as 4 hex digits
//                             in the screen's 16-bit format
//   V <levels>             how loud each frequency band is right now: one
//                          character per band, '0' for silent
//   B <width> <height>     small blurred picture for the background follows
//                          as raw 16-bit pixels; it is enlarged to fill the screen
//   C <width> <height>     cover follows as raw 16-bit pixels
//   I                      nothing is playing
const uint32_t SERIAL_BAUD = 115200;
const size_t SERIAL_RX_BUFFER_BYTES = 4096;
const char FIELD_SEPARATOR = '\t';
const char LINE_END = '\n';
const char STATUS_COMMAND = 'S';
const char PALETTE_COMMAND = 'P';
const char LEVELS_COMMAND = 'V';
const char BACKGROUND_COMMAND = 'B';
const char COVER_COMMAND = 'C';
const char IDLE_COMMAND = 'I';
const size_t MAX_LINE_LENGTH = 300;
const uint8_t STATUS_FIELD_COUNT = 8;
const uint8_t PALETTE_FIELD_COUNT = 3;
const uint8_t LEVELS_FIELD_COUNT = 2;
const uint8_t IMAGE_FIELD_COUNT = 3;
const uint32_t IMAGE_TIMEOUT_MS = 1500;
const char *const PLAYING_STATUS = "Playing";
const char *const PAUSED_STATUS = "Paused";
// Spotify reports a pause about 0.3 s late, so the laptop's first status after
// a press can still carry the old state, and the next one comes a second
// later. The state guessed on the board is kept this long unless the laptop
// agrees with it sooner.
const uint32_t GUESSED_STATUS_HOLD_MS = 1500;
const char *const SHUFFLE_ON = "1";
const char *const REPEAT_TRACK = "Track";
const char *const REPEAT_PLAYLIST = "Playlist";
const uint8_t BAND_COUNT = 32;
const char SILENT_LEVEL_CHARACTER = '0';
const uint8_t MAX_LEVEL = 63;

// ---- Screen layout (128 x 160 pixels, portrait) --------------------------
const int16_t COVER_SIZE = 92;
const int16_t COVER_X = 18;
const int16_t COVER_Y = 5;
const float COVER_CORNER_RADIUS = 9.0f;
// Width of the strip along the cover's edge where it fades into the background.
const float COVER_FEATHER = 5.0f;
// While a cover downloads, the screen is refreshed each time this many more
// rows have arrived, so the cover appears to roll in.
const int16_t COVER_REVEAL_ROWS = 8;
const int16_t TEXT_X = 6;
const int16_t TITLE_Y = 106;
const int16_t ARTIST_Y = 117;
const int16_t TIME_Y = 131;

// ---- The face on the message screens ------------------------------------
const int16_t FACE_TOP = 36;
const int16_t FACE_HEIGHT = 53;
const int16_t FACE_HALF_WIDTH = 28;
const int16_t FACE_CORNER_RADIUS = 12;
// The height of the ears: the headband curves around this line and the ear
// cups are centred on it.
const int16_t FACE_EAR_Y = 62;
const int16_t FACE_BAND_RADIUS = 37;
const int16_t EAR_CUP_WIDTH = 11;
const int16_t EAR_CUP_HEIGHT = 27;
const int16_t EAR_CUP_CORNER_RADIUS = 4;
const int16_t EYE_OFFSET_X = 12;
const int16_t EYE_Y = 60;
const int16_t EYE_RADIUS = 4;
const int16_t MOUTH_Y = 76;
const int16_t MOUTH_HALF_WIDTH = 5;
const int16_t BUBBLE_TOP = 106;
const int16_t BUBBLE_HEIGHT = 21;
const int16_t BUBBLE_PADDING_X = 9;
const int16_t BUBBLE_CORNER_RADIUS = 7;
const int16_t BUBBLE_TAIL_HEIGHT = 9;
const int16_t BUBBLE_TAIL_HALF_WIDTH = 4;
const uint32_t BLINK_EVERY_MS = 3200;
const uint32_t BLINK_LENGTH_MS = 160;
const int16_t TIME_SIDE_MARGIN = 2;
const int16_t BAR_X = 36;
const int16_t BAR_CENTER_Y = 135;
const int16_t BAR_HEIGHT = 3;
const int16_t KNOB_RADIUS = 3;
const int16_t CONTROLS_CENTER_Y = 150;
const int16_t CONTROL_SPACING = 24;
const int16_t PLAY_BUTTON_RADIUS = 7;
const char *const CUT_TEXT_MARK = "..";

// The built-in font is 6x8 pixels per character.
const int16_t FONT_WIDTH = 6;
const int16_t FONT_HEIGHT = 8;

// ---- Background -----------------------------------------------------------
// The laptop sends a half-size, lightly softened, darkened copy of the cover.
// Stretching it over the whole screen keeps it gentle on the eye while the
// picture stays recognisable, and half size arrives four times faster.
const int16_t BACKGROUND_SOURCE_WIDTH = 64;
const int16_t BACKGROUND_SOURCE_HEIGHT = 80;
// The background darkens gradually from this row down to the bottom, so the
// text and controls stay readable over a busy picture without a box behind them.
const int16_t SHADE_START_Y = 92;
const uint8_t SHADE_MAX_PERCENT = 50;

// ---- Visualizer -----------------------------------------------------------
// One see-through bar per frequency band, low notes on the left.
const int16_t BAR_PITCH = SCREEN_WIDTH / BAND_COUNT;
const int16_t BAR_GAP = 1;
const int16_t BARS_MAX_HEIGHT = 100;
const uint8_t BAR_TIP_OPACITY_PERCENT = 88;
const uint8_t BAR_FOOT_OPACITY_PERCENT = 40;
// Share of the remaining distance covered per frame. Rising faster than
// falling makes beats snap up and then melt away.
const float BAR_RISE_SHARE = 0.65f;
const float BAR_FALL_SHARE = 0.22f;
// Size of one levels message: "V", a tab, the bands and the newline.
const int LEVELS_MESSAGE_BYTES = BAND_COUNT + 3;
// The drawing time is reported once, after this many frames, as a health check.
const uint16_t FRAMES_BEFORE_SPEED_REPORT = 100;

// Colours in the screen's 16-bit format: 5 bits red, 6 green, 5 blue.
const uint16_t COLOR_BACKGROUND = ST77XX_BLACK;
const uint16_t COLOR_TITLE = ST77XX_WHITE;
const uint16_t COLOR_SPOTIFY_GREEN = 0x1EAC;
// The message screens are coloured with one gradient that runs from the left
// edge to the right: pink, through violet, to blue.
const uint16_t GRADIENT_LEFT_COLOR = 0xFA74;
const uint16_t GRADIENT_MIDDLE_COLOR = 0x8AFE;
const uint16_t GRADIENT_RIGHT_COLOR = 0x3DFF;
// How much white is mixed over the background for the quieter elements.
const uint8_t SOFT_TEXT_WHITE_PERCENT = 72;
const uint8_t DIM_ICON_WHITE_PERCENT = 38;
const uint8_t TIMELINE_TRACK_WHITE_PERCENT = 25;
const uint8_t FULLY_OPAQUE_PERCENT = 100;
const uint16_t DEFAULT_BAR_COLOR_A = 0x1EAC;
const uint16_t DEFAULT_BAR_COLOR_B = 0x249F;
const uint8_t RED_MAX = 31;
const uint8_t GREEN_MAX = 63;
const uint8_t BLUE_MAX = 31;

enum class Screen { Message, Track };
enum class ReceiveMode { Line, Cover, Background };
enum class RepeatMode { Off, Playlist, Track };

struct Track {
  String status;
  uint32_t positionSeconds = 0;
  uint32_t lengthSeconds = 0;
  bool isShuffleOn = false;
  RepeatMode repeatMode = RepeatMode::Off;
  String title;
  String artist;
};

Adafruit_ST7735 tft(TFT_CS_PIN, TFT_DC_PIN, TFT_RESET_PIN);

// Every frame is drawn here in memory first and then sent to the screen in
// one go. Drawing the moving bars straight onto the screen would flicker.
GFXcanvas16 canvas(SCREEN_WIDTH, SCREEN_HEIGHT);

Screen currentScreen = Screen::Message;
bool areEyesClosed = false;
const char *currentMessage = "";
Track currentTrack;
bool isStatusGuessed = false;
uint32_t statusGuessedMs = 0;

// The cover is kept so it can be redrawn over the bars on every frame.
uint16_t coverPixels[COVER_SIZE * COVER_SIZE];
int16_t coverRowsReceived = 0;
// For every cover pixel, how solid it is in percent: 100 in the middle,
// falling to 0 at the rounded, faded edge. Worked out once in setup().
uint8_t coverSolidity[COVER_SIZE * COVER_SIZE];

// The small picture as it arrives, and the full-screen version made from it.
// The large one is created in setup() because it is too big to reserve here.
uint16_t backgroundSource[BACKGROUND_SOURCE_WIDTH * BACKGROUND_SOURCE_HEIGHT];
uint16_t *backgroundPixels = nullptr;
// Colours derived from the background's average, so the quieter text and
// icons look like white seen through the same tinted glass.
uint16_t backgroundAverageColor = COLOR_BACKGROUND;
uint16_t softTextColor = 0xAD55;
uint16_t dimIconColor = 0x6B4D;

uint16_t barColorA = DEFAULT_BAR_COLOR_A;
uint16_t barColorB = DEFAULT_BAR_COLOR_B;
float barLevels[BAND_COUNT] = {};
uint16_t framesTimed = 0;
uint32_t frameDrawingMs = 0;

struct IncomingImage {
  uint16_t *pixels = nullptr;
  int16_t width = 0;
  int16_t height = 0;
  int16_t row = 0;
  int16_t column = 0;
};

ReceiveMode receiveMode = ReceiveMode::Line;
String incomingLine;
IncomingImage incomingImage;
bool hasPendingHighByte = false;
uint8_t pendingHighByte = 0;
uint32_t lastImageByteMs = 0;

// ---- Colour helpers -------------------------------------------------------

uint16_t packColor(uint8_t red, uint8_t green, uint8_t blue) {
  return static_cast<uint16_t>(red << 11 | green << 5 | blue);
}

// Lays one colour over another. 0 percent leaves `under` untouched and 100
// percent hides it completely; in between, the lower colour shows through.
uint16_t blendColors(uint16_t under, uint16_t over, uint8_t overPercent) {
  const uint8_t underPercent = 100 - overPercent;
  const uint8_t red =
      ((under >> 11 & RED_MAX) * underPercent + (over >> 11 & RED_MAX) * overPercent) / 100;
  const uint8_t green =
      ((under >> 5 & GREEN_MAX) * underPercent + (over >> 5 & GREEN_MAX) * overPercent) / 100;
  const uint8_t blue = ((under & BLUE_MAX) * underPercent + (over & BLUE_MAX) * overPercent) / 100;
  return packColor(red, green, blue);
}

// ---- Drawing (everything draws into the canvas) ---------------------------

// Draws one line starting at x. Text too long for `width` pixels is cut and
// ends in "..".
void drawTextLine(const String &text, int16_t x, int16_t y, int16_t width, uint16_t color) {
  const size_t charsPerLine = width / FONT_WIDTH;

  String line = text;
  if (line.length() > charsPerLine) {
    line = line.substring(0, charsPerLine - strlen(CUT_TEXT_MARK));
    line.trim();
    line += CUT_TEXT_MARK;
  }

  canvas.setTextSize(1);
  canvas.setTextWrap(false);
  canvas.setTextColor(color);
  canvas.setCursor(x, y);
  canvas.print(line);
}

void drawFace(bool areEyesClosed) {
  const int16_t centerX = SCREEN_WIDTH / 2;

  // The headband is the top half of a circle around the ear line, two pixels
  // thick. Its ends are hidden behind the ear cups, which are drawn after it.
  const uint8_t topLeftAndTopRight = 0x1 | 0x2;
  for (int16_t radius = FACE_BAND_RADIUS - 1; radius <= FACE_BAND_RADIUS; radius++) {
    canvas.drawCircleHelper(centerX, FACE_EAR_Y, radius, topLeftAndTopRight, COLOR_TITLE);
    // The helper leaves out the single pixel at the very top of the circle.
    canvas.drawPixel(centerX, FACE_EAR_Y - radius, COLOR_TITLE);
  }

  canvas.drawRoundRect(centerX - FACE_HALF_WIDTH, FACE_TOP, 2 * FACE_HALF_WIDTH + 1, FACE_HEIGHT,
                       FACE_CORNER_RADIUS, COLOR_TITLE);

  for (const int16_t side : {-1, 1}) {
    const int16_t cupCenterX = centerX + side * FACE_BAND_RADIUS;
    canvas.fillRoundRect(cupCenterX - EAR_CUP_WIDTH / 2, FACE_EAR_Y - EAR_CUP_HEIGHT / 2,
                         EAR_CUP_WIDTH, EAR_CUP_HEIGHT, EAR_CUP_CORNER_RADIUS, COLOR_TITLE);

    const int16_t eyeX = centerX + side * EYE_OFFSET_X;
    if (areEyesClosed) {
      canvas.drawFastHLine(eyeX - EYE_RADIUS, EYE_Y, 2 * EYE_RADIUS + 1, COLOR_TITLE);
    } else {
      canvas.fillCircle(eyeX, EYE_Y, EYE_RADIUS, COLOR_TITLE);
    }

    // The two pixels that turn each end of the mouth upwards into a smile.
    canvas.drawPixel(centerX + side * (MOUTH_HALF_WIDTH + 1), MOUTH_Y - 1, COLOR_TITLE);
    canvas.drawPixel(centerX + side * (MOUTH_HALF_WIDTH + 2), MOUTH_Y - 2, COLOR_TITLE);
  }
  canvas.drawFastHLine(centerX - MOUTH_HALF_WIDTH, MOUTH_Y, 2 * MOUTH_HALF_WIDTH + 1, COLOR_TITLE);
}

void drawSpeechBubble(const char *words) {
  const int16_t centerX = SCREEN_WIDTH / 2;
  const int16_t textWidth = static_cast<int16_t>(strlen(words)) * FONT_WIDTH;
  const int16_t width = textWidth + 2 * BUBBLE_PADDING_X;
  const int16_t left = centerX - width / 2;

  canvas.drawRoundRect(left, BUBBLE_TOP, width, BUBBLE_HEIGHT, BUBBLE_CORNER_RADIUS, COLOR_TITLE);

  // The tail is two lines meeting at a tip; the piece of the bubble's top edge
  // between them is erased so the tail opens into the bubble.
  const int16_t tipY = BUBBLE_TOP - BUBBLE_TAIL_HEIGHT;
  canvas.drawFastHLine(centerX - BUBBLE_TAIL_HALF_WIDTH + 1, BUBBLE_TOP,
                       2 * BUBBLE_TAIL_HALF_WIDTH - 1, COLOR_BACKGROUND);
  canvas.drawLine(centerX - BUBBLE_TAIL_HALF_WIDTH, BUBBLE_TOP, centerX, tipY, COLOR_TITLE);
  canvas.drawLine(centerX + BUBBLE_TAIL_HALF_WIDTH, BUBBLE_TOP, centerX, tipY, COLOR_TITLE);

  canvas.setTextSize(1);
  canvas.setTextColor(COLOR_TITLE);
  canvas.setCursor(centerX - textWidth / 2, BUBBLE_TOP + (BUBBLE_HEIGHT - FONT_HEIGHT) / 2 + 1);
  canvas.print(words);
}

uint16_t gradientColorAt(int16_t column) {
  const int16_t middle = SCREEN_WIDTH / 2;
  if (column < middle) {
    return blendColors(GRADIENT_LEFT_COLOR, GRADIENT_MIDDLE_COLOR, column * 100 / middle);
  }
  return blendColors(GRADIENT_MIDDLE_COLOR, GRADIENT_RIGHT_COLOR,
                     (column - middle) * 100 / (SCREEN_WIDTH - 1 - middle));
}

// Recolours everything drawn so far with the gradient and leaves the
// background alone. Drawing in one colour first and tinting afterwards keeps
// the shapes simple: none of them needs to know about the gradient.
void tintCanvasWithGradient() {
  uint16_t columnColors[SCREEN_WIDTH];
  for (int16_t column = 0; column < SCREEN_WIDTH; column++) {
    columnColors[column] = gradientColorAt(column);
  }

  uint16_t *const pixels = canvas.getBuffer();
  for (int16_t row = 0; row < SCREEN_HEIGHT; row++) {
    for (int16_t column = 0; column < SCREEN_WIDTH; column++) {
      uint16_t &pixel = pixels[row * SCREEN_WIDTH + column];
      if (pixel != COLOR_BACKGROUND) {
        pixel = columnColors[column];
      }
    }
  }
}

// `message` is what the face says, so it must be short enough for one line.
void drawMessage(const char *message) {
  drawFace(areEyesClosed);
  drawSpeechBubble(message);
  tintCanvasWithGradient();
}

// Fills the canvas with the blurred cover. Before the first one arrives the
// buffer is all zeros, which is black.
void drawBackground() {
  if (backgroundPixels == nullptr) {
    canvas.fillScreen(COLOR_BACKGROUND);
    return;
  }
  memcpy(canvas.getBuffer(), backgroundPixels, SCREEN_WIDTH * SCREEN_HEIGHT * sizeof(uint16_t));
}

void blendRect(int16_t x, int16_t y, int16_t width, int16_t height, uint16_t color, uint8_t percent) {
  uint16_t *const canvasPixels = canvas.getBuffer();
  const int16_t right = min<int16_t>(x + width, SCREEN_WIDTH);
  const int16_t bottom = min<int16_t>(y + height, SCREEN_HEIGHT);

  for (int16_t row = max<int16_t>(y, 0); row < bottom; row++) {
    uint16_t *const pixels = canvasPixels + row * SCREEN_WIDTH;
    for (int16_t column = max<int16_t>(x, 0); column < right; column++) {
      pixels[column] = blendColors(pixels[column], color, percent);
    }
  }
}

void drawBars() {
  for (uint8_t band = 0; band < BAND_COUNT; band++) {
    const int16_t height = static_cast<int16_t>(barLevels[band] * BARS_MAX_HEIGHT);
    const uint16_t color = blendColors(barColorA, barColorB, band * 100 / (BAND_COUNT - 1));
    const int16_t top = SCREEN_HEIGHT - height;

    for (int16_t row = 0; row < height; row++) {
      const uint8_t opacity = BAR_TIP_OPACITY_PERCENT -
                              (BAR_TIP_OPACITY_PERCENT - BAR_FOOT_OPACITY_PERCENT) * row / height;
      blendRect(band * BAR_PITCH, top + row, BAR_PITCH - BAR_GAP, 1, color, opacity);
    }
  }
}

void buildCoverSolidity() {
  for (int16_t y = 0; y < COVER_SIZE; y++) {
    for (int16_t x = 0; x < COVER_SIZE; x++) {
      const float fromSide = min(x, static_cast<int16_t>(COVER_SIZE - 1 - x)) + 0.5f;
      const float fromTop = min(y, static_cast<int16_t>(COVER_SIZE - 1 - y)) + 0.5f;

      float depth = min(fromSide, fromTop);
      const bool isInCorner = fromSide < COVER_CORNER_RADIUS && fromTop < COVER_CORNER_RADIUS;
      if (isInCorner) {
        depth = COVER_CORNER_RADIUS -
                hypotf(COVER_CORNER_RADIUS - fromSide, COVER_CORNER_RADIUS - fromTop);
      }

      const float solidity = constrain(depth / COVER_FEATHER, 0.0f, 1.0f);
      coverSolidity[y * COVER_SIZE + x] = static_cast<uint8_t>(solidity * FULLY_OPAQUE_PERCENT);
    }
  }
}

// Rows of the cover that have not arrived yet are left as background.
void drawCover() {
  uint16_t *const canvasPixels = canvas.getBuffer();

  for (int16_t row = 0; row < coverRowsReceived; row++) {
    uint16_t *const target = canvasPixels + (COVER_Y + row) * SCREEN_WIDTH + COVER_X;
    const uint16_t *const source = coverPixels + row * COVER_SIZE;
    const uint8_t *const solidity = coverSolidity + row * COVER_SIZE;

    for (int16_t column = 0; column < COVER_SIZE; column++) {
      if (solidity[column] == FULLY_OPAQUE_PERCENT) {
        target[column] = source[column];
      } else if (solidity[column] > 0) {
        target[column] = blendColors(target[column], source[column], solidity[column]);
      }
    }
  }
}

void drawTitleAndArtist(const Track &track) {
  const int16_t textWidth = SCREEN_WIDTH - 2 * TEXT_X;

  drawTextLine(track.title, TEXT_X, TITLE_Y, textWidth, COLOR_TITLE);
  drawTextLine(track.artist, TEXT_X, ARTIST_Y, textWidth, softTextColor);
}

void drawTimeline(const Track &track) {
  const int16_t barWidth = SCREEN_WIDTH - 2 * BAR_X;

  int16_t filledWidth = 0;
  if (track.lengthSeconds > 0) {
    const uint32_t position = min(track.positionSeconds, track.lengthSeconds);
    filledWidth = static_cast<int16_t>(position * barWidth / track.lengthSeconds);
  }

  const int16_t barY = BAR_CENTER_Y - BAR_HEIGHT / 2;
  blendRect(BAR_X, barY, barWidth, BAR_HEIGHT, COLOR_TITLE, TIMELINE_TRACK_WHITE_PERCENT);
  canvas.fillRect(BAR_X, barY, filledWidth, BAR_HEIGHT, COLOR_TITLE);
  canvas.fillCircle(BAR_X + filledWidth, BAR_CENTER_Y, KNOB_RADIUS, COLOR_TITLE);
}

void drawTimes(const Track &track) {
  canvas.setTextSize(1);
  canvas.setTextColor(softTextColor);

  canvas.setCursor(TIME_SIDE_MARGIN, TIME_Y);
  canvas.print(formatTime(track.positionSeconds));

  const String length = formatTime(track.lengthSeconds);
  canvas.setCursor(SCREEN_WIDTH - TIME_SIDE_MARGIN - length.length() * FONT_WIDTH, TIME_Y);
  canvas.print(length);
}

void drawShuffleIcon(int16_t centerX, int16_t centerY, uint16_t color) {
  canvas.drawLine(centerX - 7, centerY - 3, centerX + 3, centerY + 3, color);
  canvas.drawLine(centerX - 7, centerY + 3, centerX + 3, centerY - 3, color);
  canvas.fillTriangle(centerX + 4, centerY - 5, centerX + 4, centerY - 1, centerX + 7, centerY - 3, color);
  canvas.fillTriangle(centerX + 4, centerY + 1, centerX + 4, centerY + 5, centerX + 7, centerY + 3, color);
}

void drawRepeatIcon(int16_t centerX, int16_t centerY, RepeatMode mode) {
  const uint16_t color = mode == RepeatMode::Off ? dimIconColor : COLOR_SPOTIFY_GREEN;
  canvas.drawRoundRect(centerX - 7, centerY - 4, 15, 9, 3, color);
  // The arrowhead sits right of centre, which leaves room for the "1".
  canvas.fillTriangle(centerX + 1, centerY - 7, centerX + 1, centerY - 1, centerX + 5, centerY - 4, color);

  if (mode == RepeatMode::Track) {
    // Drawn by hand: the built-in font's digit is too tall to fit in the loop.
    canvas.drawFastVLine(centerX - 2, centerY - 2, 5, color);
    canvas.drawPixel(centerX - 3, centerY - 1, color);
  }
}

void drawSkipIcon(int16_t centerX, int16_t centerY, bool pointsRight) {
  const int16_t direction = pointsRight ? 1 : -1;
  canvas.fillTriangle(centerX - direction * 5, centerY - 5, centerX - direction * 5, centerY + 5,
                      centerX + direction * 3, centerY, COLOR_TITLE);
  canvas.fillRect(pointsRight ? centerX + 4 : centerX - 5, centerY - 5, 2, 11, COLOR_TITLE);
}

void drawPlayButton(int16_t centerX, int16_t centerY, bool isPlaying) {
  canvas.fillCircle(centerX, centerY, PLAY_BUTTON_RADIUS, COLOR_SPOTIFY_GREEN);

  if (isPlaying) {
    canvas.fillRect(centerX - 4, centerY - 4, 3, 9, COLOR_BACKGROUND);
    canvas.fillRect(centerX + 1, centerY - 4, 3, 9, COLOR_BACKGROUND);
  } else {
    canvas.fillTriangle(centerX - 3, centerY - 5, centerX - 3, centerY + 5,
                        centerX + 5, centerY, COLOR_BACKGROUND);
  }
}

void drawControls(const Track &track) {
  const int16_t centerX = SCREEN_WIDTH / 2;
  const int16_t y = CONTROLS_CENTER_Y;

  drawShuffleIcon(centerX - 2 * CONTROL_SPACING, y,
                  track.isShuffleOn ? COLOR_SPOTIFY_GREEN : dimIconColor);
  drawSkipIcon(centerX - CONTROL_SPACING, y, false);
  drawPlayButton(centerX, y, track.status == PLAYING_STATUS);
  drawSkipIcon(centerX + CONTROL_SPACING, y, true);
  drawRepeatIcon(centerX + 2 * CONTROL_SPACING, y, track.repeatMode);
}

// Builds the whole picture in memory, back to front, then shows it.
void render() {
  if (currentScreen == Screen::Track) {
    drawBackground();
    drawBars();
    drawCover();
    drawTitleAndArtist(currentTrack);
    drawTimeline(currentTrack);
    drawTimes(currentTrack);
    drawControls(currentTrack);
  } else {
    canvas.fillScreen(COLOR_BACKGROUND);
    drawMessage(currentMessage);
  }

  tft.drawRGBBitmap(0, 0, canvas.getBuffer(), SCREEN_WIDTH, SCREEN_HEIGHT);
}

void updateBlink() {
  if (currentScreen != Screen::Message) {
    return;
  }
  const bool shouldBeClosed = millis() % BLINK_EVERY_MS < BLINK_LENGTH_MS;
  if (shouldBeClosed != areEyesClosed) {
    areEyesClosed = shouldBeClosed;
    render();
  }
}

void showMessage(const char *message) {
  if (currentScreen == Screen::Message && currentMessage == message) {
    return;
  }
  currentScreen = Screen::Message;
  currentMessage = message;
  render();
}

bool isSameSong(const Track &first, const Track &second) {
  return first.title == second.title && first.artist == second.artist;
}

bool looksTheSame(const Track &first, const Track &second) {
  return isSameSong(first, second) && first.status == second.status &&
         first.positionSeconds == second.positionSeconds &&
         first.lengthSeconds == second.lengthSeconds &&
         first.isShuffleOn == second.isShuffleOn && first.repeatMode == second.repeatMode;
}

void showTrack(const Track &track) {
  const bool wasShowingTrack = currentScreen == Screen::Track;
  if (wasShowingTrack && looksTheSame(track, currentTrack)) {
    return;
  }

  if (!wasShowingTrack || !isSameSong(track, currentTrack)) {
    // The laptop sends the real cover right after a new song's first status.
    coverRowsReceived = 0;
  }

  currentScreen = Screen::Track;
  currentTrack = track;
  render();
}

// Flips the play button the moment it is pressed instead of when the laptop
// confirms it. If the player did not follow, the laptop's status puts it back.
void showPlayPausePressed() {
  if (currentScreen != Screen::Track) {
    return;
  }
  const bool wasPlaying = currentTrack.status == PLAYING_STATUS;
  currentTrack.status = wasPlaying ? PAUSED_STATUS : PLAYING_STATUS;
  isStatusGuessed = true;
  statusGuessedMs = millis();
  render();
  oledShowProgress(!wasPlaying, currentTrack.positionSeconds, currentTrack.lengthSeconds);
}

// Returns the status to show: the laptop's, unless a fresh guess disagrees.
String statusToShow(const String &reported) {
  if (!isStatusGuessed) {
    return reported;
  }
  const bool isConfirmed = reported == currentTrack.status;
  const bool isExpired = millis() - statusGuessedMs >= GUESSED_STATUS_HOLD_MS;
  if (isConfirmed || isExpired) {
    isStatusGuessed = false;
    return reported;
  }
  return currentTrack.status;
}

// ---- Receiving ------------------------------------------------------------

// Splits a line into at most maxFields parts. The last part keeps any
// separators that are left, so a title with a tab in it cannot shift fields.
uint8_t splitFields(const String &line, String fields[], uint8_t maxFields) {
  uint8_t count = 0;
  int start = 0;

  while (count < maxFields - 1) {
    const int separator = line.indexOf(FIELD_SEPARATOR, start);
    if (separator < 0) {
      break;
    }
    fields[count++] = line.substring(start, separator);
    start = separator + 1;
  }

  fields[count++] = line.substring(start);
  return count;
}

RepeatMode parseRepeatMode(const String &text) {
  if (text == REPEAT_TRACK) {
    return RepeatMode::Track;
  }
  if (text == REPEAT_PLAYLIST) {
    return RepeatMode::Playlist;
  }
  return RepeatMode::Off;
}

void handleStatusLine(const String &line) {
  String fields[STATUS_FIELD_COUNT];
  if (splitFields(line, fields, STATUS_FIELD_COUNT) != STATUS_FIELD_COUNT) {
    Serial.printf("ERROR status needs %d fields\n", STATUS_FIELD_COUNT);
    return;
  }

  Track track;
  track.status = statusToShow(fields[1]);
  track.positionSeconds = static_cast<uint32_t>(fields[2].toInt());
  track.lengthSeconds = static_cast<uint32_t>(fields[3].toInt());
  track.isShuffleOn = fields[4] == SHUFFLE_ON;
  track.repeatMode = parseRepeatMode(fields[5]);
  track.title = fields[6];
  track.artist = fields[7];
  showTrack(track);

  // Redrawn on every status, not only on a change, so the OLED catches up by
  // itself after its loose pins lose contact.
  oledShowProgress(track.status == PLAYING_STATUS, track.positionSeconds, track.lengthSeconds);
}

void handlePaletteLine(const String &line) {
  String fields[PALETTE_FIELD_COUNT];
  if (splitFields(line, fields, PALETTE_FIELD_COUNT) != PALETTE_FIELD_COUNT) {
    Serial.println("ERROR palette needs two colours");
    return;
  }

  const int hexadecimal = 16;
  barColorA = static_cast<uint16_t>(strtoul(fields[1].c_str(), nullptr, hexadecimal));
  barColorB = static_cast<uint16_t>(strtoul(fields[2].c_str(), nullptr, hexadecimal));
}

void reportFrameSpeed(uint32_t frameMs) {
  if (framesTimed >= FRAMES_BEFORE_SPEED_REPORT) {
    return;
  }

  frameDrawingMs += frameMs;
  framesTimed++;
  if (framesTimed == FRAMES_BEFORE_SPEED_REPORT) {
    Serial.printf("INFO a frame takes %lu ms to draw\n",
                  static_cast<unsigned long>(frameDrawingMs / framesTimed));
  }
}

void handleLevelsLine(const String &line) {
  String fields[LEVELS_FIELD_COUNT];
  const bool hasLevels = splitFields(line, fields, LEVELS_FIELD_COUNT) == LEVELS_FIELD_COUNT;
  if (!hasLevels || fields[1].length() != BAND_COUNT) {
    Serial.printf("ERROR levels need %d bands\n", BAND_COUNT);
    return;
  }

  for (uint8_t band = 0; band < BAND_COUNT; band++) {
    const int rawLevel = constrain(fields[1][band] - SILENT_LEVEL_CHARACTER, 0, MAX_LEVEL);
    const float target = static_cast<float>(rawLevel) / MAX_LEVEL;
    const float share = target > barLevels[band] ? BAR_RISE_SHARE : BAR_FALL_SHARE;
    barLevels[band] += (target - barLevels[band]) * share;
  }

  // When the next frame is already waiting, this one is out of date. Skipping
  // it keeps the bars in time with the music if drawing ever falls behind.
  const bool isLatestFrame = Serial.available() < LEVELS_MESSAGE_BYTES;
  if (currentScreen == Screen::Track && isLatestFrame) {
    const uint32_t startedMs = millis();
    render();
    reportFrameSpeed(millis() - startedMs);
  }
}

void startImage(const String &line, ReceiveMode mode, uint16_t *pixels, int16_t width, int16_t height) {
  String fields[IMAGE_FIELD_COUNT];
  const bool hasAllFields = splitFields(line, fields, IMAGE_FIELD_COUNT) == IMAGE_FIELD_COUNT;
  if (!hasAllFields || fields[1].toInt() != width || fields[2].toInt() != height) {
    Serial.printf("ERROR picture %c must be %d x %d\n", line[0], width, height);
    return;
  }

  receiveMode = mode;
  incomingImage.pixels = pixels;
  incomingImage.width = width;
  incomingImage.height = height;
  incomingImage.row = 0;
  incomingImage.column = 0;
  hasPendingHighByte = false;
  lastImageByteMs = millis();
}

void handleLine(const String &line) {
  if (line.length() == 0) {
    return;
  }

  switch (line[0]) {
    case STATUS_COMMAND:
      handleStatusLine(line);
      break;
    case PALETTE_COMMAND:
      handlePaletteLine(line);
      break;
    case LEVELS_COMMAND:
      handleLevelsLine(line);
      break;
    case BACKGROUND_COMMAND:
      startImage(line, ReceiveMode::Background, backgroundSource,
                 BACKGROUND_SOURCE_WIDTH, BACKGROUND_SOURCE_HEIGHT);
      break;
    case COVER_COMMAND:
      coverRowsReceived = 0;
      startImage(line, ReceiveMode::Cover, coverPixels, COVER_SIZE, COVER_SIZE);
      break;
    case IDLE_COMMAND:
      showMessage("play a song");
      oledShowMessage("Spotify is closed");
      break;
    default:
      Serial.println("ERROR unknown command");
      break;
  }
}

void handleLineByte(uint8_t received) {
  if (received == LINE_END) {
    handleLine(incomingLine);
    incomingLine = "";
  } else if (received != '\r' && incomingLine.length() < MAX_LINE_LENGTH) {
    incomingLine += static_cast<char>(received);
  }
}

// Reads one colour part of the small background picture at a position that
// falls between its pixels, by mixing the four pixels around it. This is
// what makes the enlarged picture smooth instead of blocky.
float sampleBackground(float sourceX, float sourceY, uint8_t shift, uint8_t mask) {
  const float x = constrain(sourceX, 0.0f, BACKGROUND_SOURCE_WIDTH - 1.0f);
  const float y = constrain(sourceY, 0.0f, BACKGROUND_SOURCE_HEIGHT - 1.0f);
  const int16_t left = static_cast<int16_t>(x);
  const int16_t top = static_cast<int16_t>(y);
  const int16_t right = min<int16_t>(left + 1, BACKGROUND_SOURCE_WIDTH - 1);
  const int16_t bottom = min<int16_t>(top + 1, BACKGROUND_SOURCE_HEIGHT - 1);
  const float shareRight = x - left;
  const float shareBottom = y - top;

  const auto part = [shift, mask](int16_t column, int16_t row) {
    return static_cast<float>(backgroundSource[row * BACKGROUND_SOURCE_WIDTH + column] >> shift & mask);
  };
  const float upper = part(left, top) * (1 - shareRight) + part(right, top) * shareRight;
  const float lower = part(left, bottom) * (1 - shareRight) + part(right, bottom) * shareRight;
  return upper * (1 - shareBottom) + lower * shareBottom;
}

void deriveColorsFromBackground() {
  const uint16_t pixelCount = BACKGROUND_SOURCE_WIDTH * BACKGROUND_SOURCE_HEIGHT;
  uint32_t red = 0;
  uint32_t green = 0;
  uint32_t blue = 0;
  for (uint16_t pixel = 0; pixel < pixelCount; pixel++) {
    red += backgroundSource[pixel] >> 11 & RED_MAX;
    green += backgroundSource[pixel] >> 5 & GREEN_MAX;
    blue += backgroundSource[pixel] & BLUE_MAX;
  }

  backgroundAverageColor = packColor(red / pixelCount, green / pixelCount, blue / pixelCount);
  softTextColor = blendColors(backgroundAverageColor, COLOR_TITLE, SOFT_TEXT_WHITE_PERCENT);
  dimIconColor = blendColors(backgroundAverageColor, COLOR_TITLE, DIM_ICON_WHITE_PERCENT);
}

uint8_t shadePercentAt(int16_t y) {
  if (y <= SHADE_START_Y) {
    return 0;
  }
  return SHADE_MAX_PERCENT * (y - SHADE_START_Y) / (SCREEN_HEIGHT - 1 - SHADE_START_Y);
}

void enlargeBackground() {
  deriveColorsFromBackground();
  if (backgroundPixels == nullptr) {
    return;
  }

  const float scaleX = static_cast<float>(BACKGROUND_SOURCE_WIDTH) / SCREEN_WIDTH;
  const float scaleY = static_cast<float>(BACKGROUND_SOURCE_HEIGHT) / SCREEN_HEIGHT;

  for (int16_t y = 0; y < SCREEN_HEIGHT; y++) {
    for (int16_t x = 0; x < SCREEN_WIDTH; x++) {
      // The half-pixel offsets line the centres of the two pictures up.
      const float sourceX = (x + 0.5f) * scaleX - 0.5f;
      const float sourceY = (y + 0.5f) * scaleY - 0.5f;
      const uint16_t color =
          packColor(static_cast<uint8_t>(sampleBackground(sourceX, sourceY, 11, RED_MAX)),
                    static_cast<uint8_t>(sampleBackground(sourceX, sourceY, 5, GREEN_MAX)),
                    static_cast<uint8_t>(sampleBackground(sourceX, sourceY, 0, BLUE_MAX)));
      backgroundPixels[y * SCREEN_WIDTH + x] =
          blendColors(color, COLOR_BACKGROUND, shadePercentAt(y));
    }
  }
}

void finishImageRow() {
  if (receiveMode != ReceiveMode::Cover) {
    return;
  }

  coverRowsReceived = incomingImage.row + 1;
  const bool isRevealStep = coverRowsReceived % COVER_REVEAL_ROWS == 0;
  if (isRevealStep && currentScreen == Screen::Track) {
    render();
  }
}

void finishImage() {
  const bool wasBackground = receiveMode == ReceiveMode::Background;
  receiveMode = ReceiveMode::Line;

  if (wasBackground) {
    enlargeBackground();
  } else {
    Serial.println("OK cover");
  }
  if (currentScreen == Screen::Track) {
    render();
  }
}

// Each pixel arrives as two bytes, high byte first.
void handleImageByte(uint8_t received) {
  lastImageByteMs = millis();

  if (!hasPendingHighByte) {
    pendingHighByte = received;
    hasPendingHighByte = true;
    return;
  }

  IncomingImage &image = incomingImage;
  image.pixels[image.row * image.width + image.column] =
      static_cast<uint16_t>(pendingHighByte << 8 | received);
  hasPendingHighByte = false;

  image.column++;
  if (image.column < image.width) {
    return;
  }

  finishImageRow();
  image.column = 0;
  image.row++;
  if (image.row == image.height) {
    finishImage();
  }
}

void abandonStalledImage() {
  const bool isStalled = millis() - lastImageByteMs > IMAGE_TIMEOUT_MS;
  if (receiveMode != ReceiveMode::Line && isStalled) {
    receiveMode = ReceiveMode::Line;
    Serial.println("ERROR picture timed out");
  }
}

void setup() {
  // The default buffer is too small for a cover arriving while a frame is drawn.
  Serial.setRxBufferSize(SERIAL_RX_BUFFER_BYTES);
  Serial.begin(SERIAL_BAUD);
  incomingLine.reserve(MAX_LINE_LENGTH);

  tft.initR(INITR_BLACKTAB);
  tft.setRotation(SCREEN_ROTATION);
  buildCoverSolidity();

  backgroundPixels =
      static_cast<uint16_t *>(calloc(SCREEN_WIDTH * SCREEN_HEIGHT, sizeof(uint16_t)));
  if (canvas.getBuffer() == nullptr || backgroundPixels == nullptr) {
    Serial.println("ERROR not enough memory for the picture buffers");
  }
  showMessage("waiting...");

  oledBegin();
  oledShowMessage("Waiting for laptop");
  controlsBegin();

  // Tells the laptop to send everything again after a restart.
  Serial.println("READY");
}

void loop() {
  while (Serial.available() > 0) {
    const uint8_t received = static_cast<uint8_t>(Serial.read());
    if (receiveMode == ReceiveMode::Line) {
      handleLineByte(received);
    } else {
      handleImageByte(received);
    }
  }

  abandonStalledImage();
  if (controlsUpdate() == ControlCommand::PlayPause) {
    showPlayPausePressed();
  }
  updateBlink();
}
