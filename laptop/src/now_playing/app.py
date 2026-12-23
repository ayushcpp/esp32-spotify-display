"""Command-line program: keeps the ESP32 screen in step with the media player."""

import argparse
import logging
import signal
import threading
import time

from now_playing.cover import BACKGROUND_SIZE, COVER_SIZE, load_cover
from now_playing.link import DisplayLink
from now_playing.player import Track, read_track, send_command
from now_playing.protocol import (
    encode_background,
    encode_cover,
    encode_idle,
    encode_levels,
    encode_palette,
    encode_status,
)
from now_playing.visualizer import Visualizer

logger = logging.getLogger(__name__)

DEFAULT_PORT = "/dev/ttyUSB0"
DEFAULT_PLAYER = "spotify"
UPDATE_INTERVAL_S = 1.0
RECONNECT_INTERVAL_S = 3.0
# A restart announcement is ignored if the cover was sent this recently, so a
# board that repeats itself cannot make us resend the cover every second.
MIN_COVER_RESEND_GAP_S = 5.0
# How often the board is asked for button presses between screen updates.
COMMAND_POLL_INTERVAL_S = 0.05
# Time the player needs to act on a command before its new state is read.
COMMAND_SETTLE_S = 0.15


def parse_arguments() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default=DEFAULT_PORT, help="serial port of the ESP32")
    parser.add_argument(
        "--player", default=DEFAULT_PLAYER, help="player name as shown by `playerctl -l`"
    )
    parser.add_argument("--verbose", action="store_true", help="show debug messages")
    return parser.parse_args()


def send_update(link: DisplayLink, track: Track | None, shown_song: tuple | None) -> tuple | None:
    """Sends the current state and returns the song whose cover is on the screen."""
    if track is None:
        link.send(encode_idle())
        return None

    if not link.send(encode_status(track)):
        return shown_song

    if track.song_key != shown_song:
        logger.info("Now showing: %s - %s", track.title, track.artist)
        art = load_cover(track.art_url)
        # Smallest first: the colours and background change at once, and the
        # cover, which takes a second or two, fills in last.
        link.send(encode_palette(art.palette))
        link.send(encode_background(art.background, BACKGROUND_SIZE))
        if not link.send(encode_cover(art.pixels, COVER_SIZE)):
            return shown_song

    return track.song_key


def stop_on_terminate(signal_number, frame) -> None:
    """Makes `kill` end the program the same tidy way Ctrl+C does."""
    raise KeyboardInterrupt


def run(port: str, player: str) -> None:
    link = DisplayLink(port)
    # The bars are only drawn on the song screen, so frames are held back otherwise.
    song_is_shown = threading.Event()

    def send_frame(levels: bytes) -> None:
        if song_is_shown.is_set():
            link.send_if_free(encode_levels(levels))

    visualizer = Visualizer(send_frame)
    visualizer.start()
    try:
        update_forever(link, player, song_is_shown)
    finally:
        visualizer.stop()
        link.close()


def wait_for_board(link: DisplayLink, player: str, deadline: float) -> bool:
    """Waits until `deadline`, passing button presses on to the player.

    It returns early after a press, so the screen shows the result at once
    instead of up to a second later. The return value says whether the board
    announced a restart meanwhile.
    """
    restarted = False
    while True:
        events = link.read_events()
        restarted = restarted or events.restarted

        for command in events.commands:
            logger.info("Board asked for: %s", command)
            send_command(player, command)
        if events.commands:
            time.sleep(COMMAND_SETTLE_S)
            return restarted

        remaining = deadline - time.monotonic()
        if remaining <= 0:
            return restarted
        time.sleep(min(COMMAND_POLL_INTERVAL_S, remaining))


def update_forever(link: DisplayLink, player: str, song_is_shown: threading.Event) -> None:
    shown_song: tuple | None = None
    cover_sent_at = 0.0
    board_restarted = False

    while True:
        if not link.is_connected:
            song_is_shown.clear()
            if not link.connect():
                time.sleep(RECONNECT_INTERVAL_S)
                continue
            shown_song = None

        tick_started = time.monotonic()

        # After a restart the board has forgotten the cover, so send it again.
        cover_is_recent = tick_started - cover_sent_at < MIN_COVER_RESEND_GAP_S
        if board_restarted and not cover_is_recent:
            shown_song = None

        track = read_track(player)
        previous_song = shown_song
        shown_song = send_update(link, track, shown_song)
        if shown_song is not None and shown_song != previous_song:
            cover_sent_at = time.monotonic()
        if shown_song is None:
            song_is_shown.clear()
        else:
            song_is_shown.set()

        board_restarted = wait_for_board(link, player, tick_started + UPDATE_INTERVAL_S)


def main() -> None:
    arguments = parse_arguments()
    logging.basicConfig(
        level=logging.DEBUG if arguments.verbose else logging.INFO,
        format="%(asctime)s %(levelname)s %(message)s",
        datefmt="%H:%M:%S",
    )

    signal.signal(signal.SIGTERM, stop_on_terminate)
    logger.info("Watching %s, sending to %s. Press Ctrl+C to stop.", arguments.player, arguments.port)
    try:
        run(arguments.port, arguments.player)
    except KeyboardInterrupt:
        logger.info("Stopped.")
