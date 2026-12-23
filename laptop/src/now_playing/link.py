"""The USB serial connection to the ESP32."""

import logging
import threading
import time
from dataclasses import dataclass, field

import serial

from now_playing.protocol import READY_LINE, parse_command

logger = logging.getLogger(__name__)

BAUD_RATE = 115200
# Opening the port can restart the board; it needs a moment before it listens.
BOARD_STARTUP_S = 2.0
WRITE_TIMEOUT_S = 5
# Guards against a board that prints without ever ending a line.
MAX_UNREAD_BYTES = 4096


@dataclass
class BoardEvents:
    """What the board has said since it was last asked."""

    restarted: bool = False
    commands: list[str] = field(default_factory=list)


class DisplayLink:
    """Sends messages to the board and reconnects when the cable is replugged."""

    def __init__(self, port: str) -> None:
        self._port = port
        self._serial: serial.Serial | None = None
        self._unread = b""
        # Song updates and visualizer frames come from different threads; the
        # lock stops one message from landing in the middle of another.
        self._write_lock = threading.Lock()

    @property
    def is_connected(self) -> bool:
        return self._serial is not None

    def connect(self) -> bool:
        """Opens the port. Returns False if the board is not there."""
        try:
            self._serial = serial.Serial(
                self._port, BAUD_RATE, timeout=0, write_timeout=WRITE_TIMEOUT_S
            )
        except serial.SerialException as error:
            logger.debug("Cannot open %s: %s", self._port, error)
            self._serial = None
            return False

        time.sleep(BOARD_STARTUP_S)
        self._serial.reset_input_buffer()
        self._unread = b""
        logger.info("Connected to the board on %s", self._port)
        return True

    def close(self) -> None:
        if self._serial is not None:
            try:
                self._serial.close()
            except serial.SerialException:
                pass
            self._serial = None

    def send(self, message: bytes) -> bool:
        """Sends a message. Returns False, and drops the connection, if it fails."""
        with self._write_lock:
            return self._write(message)

    def send_if_free(self, message: bytes) -> bool:
        """Sends a message unless another one is being sent, then it is dropped.

        For visualizer frames: a late frame is worthless, so it is better to
        skip it than to queue it behind a two-second cover.
        """
        if not self._write_lock.acquire(blocking=False):
            return False
        try:
            return self._write(message)
        finally:
            self._write_lock.release()

    def _write(self, message: bytes) -> bool:
        if self._serial is None:
            return False
        try:
            self._serial.write(message)
            self._serial.flush()
        except (serial.SerialException, OSError) as error:
            logger.warning("Lost the board: %s", error)
            self.close()
            return False
        return True

    def read_events(self) -> BoardEvents:
        """Reads what the board printed: a restart notice, and button presses."""
        events = BoardEvents()
        if self._serial is None:
            return events
        try:
            self._unread += self._serial.read(self._serial.in_waiting or 0)
        except (serial.SerialException, OSError) as error:
            logger.warning("Lost the board: %s", error)
            self.close()
            return events

        *lines, self._unread = self._unread.split(b"\n")
        self._unread = self._unread[-MAX_UNREAD_BYTES:]
        for line in lines:
            text = line.decode("ascii", errors="replace").strip()
            command = parse_command(text)
            if command is not None:
                events.commands.append(command)
            elif text == READY_LINE:
                events.restarted = True
            elif text.startswith("ERROR"):
                logger.warning("Board reported: %s", text)
            elif text.startswith("INFO"):
                logger.info("Board reported: %s", text)
        return events
