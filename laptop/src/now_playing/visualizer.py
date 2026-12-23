"""Listens to the laptop's sound output and reports how loud each band is.

The listening and the maths are done by `cava`, a visualizer tool already
installed on this laptop. It is started here with its own settings file and
told to write plain numbers instead of drawing in a terminal.
"""

import logging
import shutil
import subprocess
import tempfile
import threading
from collections.abc import Callable
from pathlib import Path

from now_playing.protocol import BAND_COUNT, MAX_LEVEL

logger = logging.getLogger(__name__)

FRAMES_PER_SECOND = 25
CAVA_MAX_VALUE = 255
# Silent frames sent after the sound stops, so the bars can sink to nothing.
SILENT_TAIL_FRAMES = FRAMES_PER_SECOND
STOP_TIMEOUT_S = 2

CAVA_CONFIG = f"""
[general]
framerate = {FRAMES_PER_SECOND}
bars = {BAND_COUNT}
autosens = 1

[output]
method = raw
raw_target = /dev/stdout
data_format = binary
bit_format = 8bit
channels = mono
mono_option = average

[smoothing]
noise_reduction = 60
"""


def scale_levels(raw_frame: bytes) -> bytes:
    """Converts cava's 0-255 values to the 0-MAX_LEVEL range the board expects."""
    return bytes(value * MAX_LEVEL // CAVA_MAX_VALUE for value in raw_frame)


class SilenceFilter:
    """Decides which frames are worth sending.

    Frames with sound always are. When the sound stops, a short tail of
    silent frames is still sent so the bars sink smoothly, and after that
    silence is held back so the cable is not kept busy with nothing.
    """

    def __init__(self, tail_frames: int = SILENT_TAIL_FRAMES) -> None:
        self._tail_frames = tail_frames
        self._silent_frames_sent = tail_frames

    def should_send(self, levels: bytes) -> bool:
        if any(levels):
            self._silent_frames_sent = 0
            return True
        if self._silent_frames_sent < self._tail_frames:
            self._silent_frames_sent += 1
            return True
        return False


class Visualizer:
    """Runs cava in the background and passes each frame of levels to `on_frame`."""

    def __init__(self, on_frame: Callable[[bytes], None]) -> None:
        self._on_frame = on_frame
        self._process: subprocess.Popen[bytes] | None = None
        self._config_path: Path | None = None
        self._thread: threading.Thread | None = None

    def start(self) -> bool:
        """Starts listening. Returns False if cava is not installed."""
        if shutil.which("cava") is None:
            logger.warning("cava is not installed, so the visualizer is off")
            return False

        with tempfile.NamedTemporaryFile(
            "w", prefix="now-playing-cava-", suffix=".conf", delete=False
        ) as config:
            config.write(CAVA_CONFIG)
            self._config_path = Path(config.name)

        self._process = subprocess.Popen(
            ["cava", "-p", str(self._config_path)],
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
        )
        self._thread = threading.Thread(target=self._read_frames, name="visualizer", daemon=True)
        self._thread.start()
        return True

    def stop(self) -> None:
        if self._process is not None:
            self._process.terminate()
            try:
                self._process.wait(timeout=STOP_TIMEOUT_S)
            except subprocess.TimeoutExpired:
                self._process.kill()
            self._process = None
        if self._config_path is not None:
            self._config_path.unlink(missing_ok=True)
            self._config_path = None

    def _read_frames(self) -> None:
        process = self._process
        if process is None or process.stdout is None:
            return

        silence = SilenceFilter()
        while True:
            raw_frame = process.stdout.read(BAND_COUNT)
            if len(raw_frame) < BAND_COUNT:
                logger.warning("cava stopped, so the visualizer is off")
                return

            levels = scale_levels(raw_frame)
            if silence.should_send(levels):
                self._on_frame(levels)
