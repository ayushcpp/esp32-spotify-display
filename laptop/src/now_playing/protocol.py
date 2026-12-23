"""Builds the messages the ESP32 program understands.

Every message is one text line ending in a newline, with fields split by tabs.
A cover or background message is followed by the raw pixel bytes.
"""

import unicodedata

from now_playing.player import Track

FIELD_SEPARATOR = "\t"
LINE_END = "\n"
STATUS_COMMAND = "S"
PALETTE_COMMAND = "P"
LEVELS_COMMAND = "V"
BACKGROUND_COMMAND = "B"
COVER_COMMAND = "C"
IDLE_COMMAND = "I"
READY_LINE = "READY"
# The board reports a button press or hand wave as "KEY <command>".
COMMAND_PREFIX = "KEY "
PLAYER_COMMANDS = frozenset({"play-pause", "next", "previous"})
UNKNOWN_CHARACTER = "?"
MAX_TEXT_LENGTH = 100

# The visualizer: how many frequency bands, and the loudest value of one.
BAND_COUNT = 32
MAX_LEVEL = 63
# Levels travel as one printable character each, counted up from "0", so a
# level can never look like the tab or newline that structure a message.
SILENT_LEVEL_CHARACTER = ord("0")


def to_display_text(text: str) -> str:
    """Reduces text to what the screen's built-in font can draw: plain ASCII.

    Accented letters lose their accent (é becomes e). Anything else that is
    not ASCII, such as Hindi script, becomes a question mark.
    """
    decomposed = unicodedata.normalize("NFKD", text)
    without_accents = "".join(char for char in decomposed if not unicodedata.combining(char))

    cleaned = "".join(
        char if char.isascii() and char.isprintable() else UNKNOWN_CHARACTER
        for char in without_accents.replace(FIELD_SEPARATOR, " ").replace(LINE_END, " ")
    )
    return cleaned.strip()[:MAX_TEXT_LENGTH]


def parse_command(line: str) -> str | None:
    """Returns the player command in a line from the board, or None.

    Only the known commands are accepted, so nothing else the board prints
    can ever be passed on to the player.
    """
    if not line.startswith(COMMAND_PREFIX):
        return None
    command = line[len(COMMAND_PREFIX) :].strip()
    return command if command in PLAYER_COMMANDS else None


def encode_status(track: Track) -> bytes:
    fields = [
        STATUS_COMMAND,
        to_display_text(track.status),
        str(track.position_s),
        str(track.length_s),
        "1" if track.is_shuffle_on else "0",
        to_display_text(track.repeat),
        to_display_text(track.title),
        to_display_text(track.artist),
    ]
    return (FIELD_SEPARATOR.join(fields) + LINE_END).encode("ascii")


def encode_idle() -> bytes:
    return (IDLE_COMMAND + LINE_END).encode("ascii")


def encode_palette(palette: tuple[int, int]) -> bytes:
    """The visualizer's two colours, each as 4 hex digits in 16-bit format."""
    first, second = palette
    fields = [PALETTE_COMMAND, f"{first:04x}", f"{second:04x}"]
    return (FIELD_SEPARATOR.join(fields) + LINE_END).encode("ascii")


def encode_levels(levels: bytes) -> bytes:
    """One frame of the visualizer: a level from 0 to MAX_LEVEL per band."""
    if len(levels) != BAND_COUNT:
        raise ValueError(f"expected {BAND_COUNT} levels, got {len(levels)}")

    characters = bytes(SILENT_LEVEL_CHARACTER + min(level, MAX_LEVEL) for level in levels)
    header = (LEVELS_COMMAND + FIELD_SEPARATOR).encode("ascii")
    return header + characters + LINE_END.encode("ascii")


def _encode_picture(command: str, pixels: bytes, width: int, height: int) -> bytes:
    header = FIELD_SEPARATOR.join([command, str(width), str(height)]) + LINE_END
    return header.encode("ascii") + pixels


def encode_cover(pixels: bytes, size: int) -> bytes:
    return _encode_picture(COVER_COMMAND, pixels, size, size)


def encode_background(pixels: bytes, size: tuple[int, int]) -> bytes:
    width, height = size
    return _encode_picture(BACKGROUND_COMMAND, pixels, width, height)
