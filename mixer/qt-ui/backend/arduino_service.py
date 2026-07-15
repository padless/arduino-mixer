"""Serial link to Arduino mixer controller."""

from __future__ import annotations

import threading
import time
from typing import Optional

import serial
import serial.tools.list_ports
from PySide6.QtCore import QObject, Signal

from .constants import NUM_PHYSICAL


class ArduinoBridge(QObject):
    """Qt signals marshalled to the GUI thread."""

    volumeReceived = Signal(int, int)
    muteReceived = Signal(int, bool)
    assignReceived = Signal(int)
    ledReceived = Signal(list)
    connectionChanged = Signal(bool, str)


class ArduinoService:
    def __init__(self, bridge: ArduinoBridge) -> None:
        self._bridge = bridge
        self._port: Optional[serial.Serial] = None
        self._thread: Optional[threading.Thread] = None
        self._running = False
        self._port_name = ""

    @property
    def connected(self) -> bool:
        return self._port is not None and self._port.is_open

    @property
    def port_name(self) -> str:
        return self._port_name

    def _find_port(self) -> Optional[str]:
        for p in serial.tools.list_ports.comports():
            desc = (p.description or "").lower()
            if "arduino" in desc or "ch340" in desc or "usb-serial" in desc:
                return p.device
        ports = list(serial.tools.list_ports.comports())
        return ports[0].device if ports else None

    def start(self) -> None:
        if self._running:
            return
        self._running = True
        self._thread = threading.Thread(target=self._loop, name="arduino-serial", daemon=True)
        self._thread.start()

    def stop(self) -> None:
        self._running = False
        if self._thread and self._thread.is_alive():
            self._thread.join(timeout=1.5)
        self._thread = None
        if self._port and self._port.is_open:
            try:
                self._port.close()
            except Exception:
                pass
        self._port = None
        self._port_name = ""

    def _connect(self) -> bool:
        name = self._find_port()
        if not name:
            return False
        try:
            port = serial.Serial(name, 115200, timeout=0)
            port.reset_input_buffer()
            self._port = port
            self._port_name = name
            port.write(b"HELLO\n")
            port.flush()
            time.sleep(0.15)
            return True
        except Exception:
            self._port = None
            self._port_name = ""
            return False

    def _write(self, data: str) -> None:
        if not self._port or not self._port.is_open:
            return
        try:
            self._port.write(data.encode("ascii"))
            self._port.flush()
        except Exception:
            pass

    def send_channel(self, phys: int, volume: float, muted: bool) -> None:
        pct = int(volume * 100 + 0.5)
        self._write(f"S,{phys},{pct},{1 if muted else 0}\n")

    def send_binding(self, phys: int, logical: int) -> None:
        self._write(f"B,{phys},{logical}\n")

    def send_assign(self, on: bool) -> None:
        self._write("ASSIGN\n" if on else "ASSIGN,OFF\n")

    def _parse_line(self, line: str) -> None:
        line = line.strip()
        if not line:
            return
        if line.startswith("V") and ":" in line:
            try:
                phys_s, val_s = line[1:].split(":", 1)
                self._bridge.volumeReceived.emit(int(phys_s), int(val_s))
            except ValueError:
                pass
        elif line.startswith("M") and ":" in line:
            try:
                phys_s, val_s = line[1:].split(":", 1)
                self._bridge.muteReceived.emit(int(phys_s), val_s == "1")
            except ValueError:
                pass
        elif line.startswith("A:"):
            try:
                self._bridge.assignReceived.emit(int(line[2:]))
            except ValueError:
                pass
        elif line.startswith("LS,"):
            parts = line.split(",")
            if len(parts) >= 4:
                self._bridge.ledReceived.emit([int(parts[1]), int(parts[2]), int(parts[3])])

    def _loop(self) -> None:
        buf = ""
        was_connected = False
        while self._running:
            if not self.connected:
                ok = self._connect()
                if ok != was_connected:
                    self._bridge.connectionChanged.emit(ok, self._port_name if ok else "")
                was_connected = ok
                if not ok:
                    time.sleep(0.5)
                    continue

            try:
                waiting = self._port.in_waiting
                if waiting > 0:
                    chunk = self._port.read(waiting)
                    if chunk:
                        buf += chunk.decode("ascii", errors="ignore")
                        while "\n" in buf:
                            line, buf = buf.split("\n", 1)
                            self._parse_line(line)
                    continue
                time.sleep(0.001)
            except Exception:
                if self._port:
                    try:
                        self._port.close()
                    except Exception:
                        pass
                self._port = None
                if was_connected:
                    self._bridge.connectionChanged.emit(False, "")
                was_connected = False
                time.sleep(0.5)
