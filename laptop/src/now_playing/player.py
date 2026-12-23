"""Reads what a media player is playing, through the `playerctl` tool."""

import logging
import subprocess
from dataclasses import dataclass

logger = logging.getLogger(__name__)

FIELD_SEPARATOR = "\t"
MICROSECONDS_PER_SECOND = 1_000_000
PLAYERCTL_TIMEOUT_S = 2

# The title goes last so that a tab inside it cannot shift the other fields.
METADATA_FORMAT = FIELD_SEPARATOR.join(
    [
        "{{status}}",
        "{{position}}",
        "{{mpris:length}}",
        "{{shuffle}}",
        "{{loop}}",
        "{{mpris:artUrl}}",
        "{{artist}}",
        "{{title}}",
    ]
)
METADATA_FIELD_COUNT = 8
SHUFFLE_ON = "true"


@dataclass(frozen=True)
class Track:
    """One reading of the player. `repeat` is None, Track or Playlist."""

    status: str
    position_s: int
    length_s: int
    is_shuffle_on: bool
    repeat: str
    art_url: str
    artist: str
    title: str

    @property
    def song_key(self) -> tuple[str, str, str]:
        """Identifies the song, ignoring how far into it we are."""
        return (self.title, self.artist, self.art_url)


def _microseconds_to_seconds(value: str) -> int:
    try:
        return max(0, int(float(value)) // MICROSECONDS_PER_SECOND)
    except ValueError:
        return 0


def parse_metadata(output: str) -> Track | None:
    """Turns one line of playerctl output into a Track, or None if it is unusable."""
    fields = output.rstrip("\n").split(FIELD_SEPARATOR, METADATA_FIELD_COUNT - 1)
    if len(fields) != METADATA_FIELD_COUNT:
        return None

    status, position, length, shuffle, repeat, art_url, artist, title = fields
    if not title:
        return None

    return Track(
        status=status,
        position_s=_microseconds_to_seconds(position),
        length_s=_microseconds_to_seconds(length),
        is_shuffle_on=shuffle == SHUFFLE_ON,
        repeat=repeat,
        art_url=art_url,
        artist=artist,
        title=title,
    )


def send_command(player: str, command: str) -> None:
    """Tells the player to do something, such as "next" or "play-pause"."""
    try:
        subprocess.run(
            ["playerctl", "--player", player, command],
            capture_output=True,
            timeout=PLAYERCTL_TIMEOUT_S,
            check=False,
        )
    except subprocess.TimeoutExpired:
        logger.warning("playerctl did not answer within %s s", PLAYERCTL_TIMEOUT_S)


def read_track(player: str) -> Track | None:
    """Returns the player's current track, or None when it is closed or has no song."""
    command = ["playerctl", "--player", player, "metadata", "--format", METADATA_FORMAT]
    try:
        result = subprocess.run(
            command, capture_output=True, text=True, timeout=PLAYERCTL_TIMEOUT_S, check=False
        )
    except subprocess.TimeoutExpired:
        logger.warning("playerctl did not answer within %s s", PLAYERCTL_TIMEOUT_S)
        return None

    # playerctl exits with an error when the player is not running.
    if result.returncode != 0:
        return None
    return parse_metadata(result.stdout)
