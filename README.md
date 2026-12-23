# ESP32 Spotify Display

A small screen that shows the song playing in Spotify on your Linux laptop:
album cover, title, artist, timeline, and music bars that move with the sound.
Optional buttons let you skip and pause songs.

The laptop reads the song from Spotify and sends it to the ESP32 over the USB
cable. No Wi-Fi and no Spotify account setup are needed.

## What you need

Hardware:

- ESP32 development board (30-pin DOIT DevKit V1)
- 1.8 inch TFT screen, 128x160, ST7735
- USB data cable
- Optional: 0.96 inch OLED (SSD1306, I2C), 3 push buttons, IR obstacle sensor, active buzzer

Software, on a Linux laptop:

- [PlatformIO](https://platformio.org/install/cli) to upload the ESP32 program
- [uv](https://docs.astral.sh/uv/) to run the laptop program
- `playerctl` and `cava` from your package manager
- The Spotify desktop app

## Wiring

TFT screen (required):

| Screen pin | ESP32 pin |
|---|---|
| VCC | 3V3 |
| LED | 3V3 |
| GND | GND |
| SCK | D18 |
| SDA | D23 |
| CS | D5 |
| A0 / DC | D2 |
| RESET | D4 |

Optional parts. Anything you leave out is simply ignored.

| Part | ESP32 pin |
|---|---|
| OLED SDA | D21 |
| OLED SCL | D22 |
| Previous button | D32 and GND |
| Play / pause button | D33 and GND |
| Next button | D25 and GND |
| IR sensor OUT | D27 |
| Buzzer + | D26 |

With the IR sensor, a quick wave of the hand is play / pause, and holding the
hand there skips to the next song.

## Run it

1. Get the code:

   ```
   git clone https://github.com/ayushcpp/esp32-spotify-display.git
   cd esp32-spotify-display
   ```

2. Plug in the ESP32 and upload its program:

   ```
   pio run --target upload
   ```

3. Open Spotify, play a song, and start the laptop program:

   ```
   cd laptop
   uv run now-playing
   ```

Press Ctrl+C to stop it.

## Options

```
uv run now-playing --port /dev/ttyUSB1    # the board is on another port
uv run now-playing --player vlc           # another player, as named by `playerctl -l`
uv run now-playing --help
```

## Good to know

- The laptop program keeps the USB port busy. Stop it before you upload the
  ESP32 program again.
- If the upload fails with a permission error, your user needs access to the
  serial port. On Arch that is the `uucp` group, on Debian and Ubuntu it is
  `dialout`.
- If Spotify on the laptop is mirroring your phone, the display follows the
  phone, but the music bars stay flat because the sound is not on the laptop.

## Folders

| Path | What is in it |
|---|---|
| `src/` | The ESP32 program (C++, Arduino framework) |
| `laptop/` | The laptop program (Python) and its tests |
| `platformio.ini` | Board and library settings |

To run the laptop program's tests: `cd laptop && uv run pytest`.
