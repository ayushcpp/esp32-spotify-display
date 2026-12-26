# ESP32 Spotify Display

A small screen that shows the song playing in Spotify on your Linux laptop:
album cover, title, artist, timeline, and music bars that move with the sound.
A small second screen can show the song's time, and three buttons can control
the music.

The laptop reads the song from Spotify and sends it to the ESP32 over the USB
cable. No Wi-Fi and no Spotify account setup are needed.

## What you need

Hardware:

- ESP32 development board (30-pin DOIT DevKit V1)
- 1.8 inch TFT screen, 128x160, ST7735
- USB data cable

Optional, the display works without them:

- 0.96 inch OLED screen, 128x64, SSD1306, 4-pin I2C
- 3 push buttons

Software, on a Linux laptop:

- [PlatformIO](https://platformio.org/install/cli) to upload the ESP32 program
- [uv](https://docs.astral.sh/uv/) to run the laptop program
- `playerctl` and `cava` from your package manager
- The Spotify desktop app

## Wiring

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

### OLED screen (optional)

| OLED pin | ESP32 pin |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SCL | D22 |
| SDA | D21 |

Go by the labels printed on your OLED. The order of the pins is not the same on
every board.

### Buttons (optional)

Each button goes between its ESP32 pin and GND. No resistor is needed.

| Button | ESP32 pin |
|---|---|
| Previous song | D32 |
| Play / pause | D33 |
| Next song | D25 |

A push button has four legs. Use two legs that are diagonally opposite: one to
the ESP32 pin, the other to GND.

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

## The OLED screen

The OLED shows the time of the song: "NOW PLAYING" or "PAUSED" at the top, the
time played in large digits, a progress bar, and the time left and the total
length at the bottom.

There is nothing to switch on. The ESP32 looks for the OLED all the time, so it
starts working as soon as it is wired, even while the program is running.

## The buttons

| Button | What it does |
|---|---|
| D32 | Goes to the previous song |
| D33 | Plays or pauses |
| D25 | Goes to the next song |

A press is sent to the laptop over the USB cable, and the laptop tells Spotify.
So the buttons only work while the laptop program is running.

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

## License

MIT. See [LICENSE](LICENSE).
