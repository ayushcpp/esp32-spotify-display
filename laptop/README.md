# now-playing

Shows the song playing in Spotify on this laptop on the ESP32's TFT screen,
over the USB cable. The ESP32 program is in the folder above (`../src`).

    uv run now-playing            # start (Ctrl+C to stop)
    uv run now-playing --help     # other player or port
    uv run pytest                 # tests

The visualizer needs `cava` and the song details need `playerctl`; both are
system tools, not Python packages.

The program keeps the USB port busy. Stop it before uploading a new program
to the board.
