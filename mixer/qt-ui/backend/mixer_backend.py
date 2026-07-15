"""Main application backend exposed to QML."""

from __future__ import annotations

from PySide6.QtCore import Property, QObject, QTimer, Signal, Slot

from .arduino_service import ArduinoBridge, ArduinoService
from .audio_service import AudioService, SessionInfo
from .bindings import BindingMap
from .constants import APP_VERSION, LED_CYAN, LED_MONITOR_DIM, LED_RED, LOGICAL_MASTER, NUM_CHANNELS
from .icon_service import IconService
from .meter import step_meter
from .models import ChannelModel, MasterModel, SessionListModel


class MixerBackend(QObject):
    statusChanged = Signal()
    pickerChanged = Signal()
    assignChanged = Signal()

    def __init__(self, parent=None) -> None:
        super().__init__(parent)
        self._audio = AudioService()
        self._arduino_bridge = ArduinoBridge(self)
        self._arduino = ArduinoService(self._arduino_bridge)
        self._bindings = BindingMap()
        self._icons = IconService()
        self._master = MasterModel(self)
        self._channels = [ChannelModel(i, self) for i in range(NUM_CHANNELS)]
        self._sessions = SessionListModel(self)
        self._session_cache: list[SessionInfo] = []
        self._phys_led = [0, 0, 0]
        self._connected = False
        self._port = ""
        self._fps = 0
        self._fps_frames = 0
        self._assign_target = -1
        self._picker_channel = -1
        self._active_count = 0
        self._was_monitoring = False

        vol, muted = self._audio.read_master()
        self._master.volume = vol
        self._master.muted = muted

        self._arduino_bridge.volumeReceived.connect(self._on_arduino_volume)
        self._arduino_bridge.muteReceived.connect(self._on_arduino_mute)
        self._arduino_bridge.assignReceived.connect(self._on_arduino_assign)
        self._arduino_bridge.ledReceived.connect(self._on_arduino_led)
        self._arduino_bridge.connectionChanged.connect(self._on_arduino_connected)

        self._refresh_timer = QTimer(self)
        self._refresh_timer.timeout.connect(self._refresh_sessions)

        self._meter_timer = QTimer(self)
        self._meter_timer.timeout.connect(self._update_meters)

        self._fps_timer = QTimer(self)
        self._fps_timer.timeout.connect(self._tick_fps)

        self._apply_default_bindings()
        self._arduino.start()
        self._refresh_timer.start(500)
        self._meter_timer.start(33)
        self._fps_timer.start(1000)
        self._refresh_sessions()

    @Property(bool, notify=statusChanged)
    def connected(self) -> bool:
        return self._connected

    @Property(str, notify=statusChanged)
    def portName(self) -> str:
        return self._port

    @Property(int, notify=statusChanged)
    def fps(self) -> int:
        return self._fps

    @Property(int, notify=statusChanged)
    def activeChannels(self) -> int:
        return self._active_count

    @Property(QObject, constant=True)
    def master(self) -> MasterModel:
        return self._master

    @Property(list, constant=True)
    def channels(self) -> list:
        return self._channels

    @Property(QObject, constant=True)
    def sessions(self) -> SessionListModel:
        return self._sessions

    @property
    def icons(self) -> IconService:
        return self._icons

    @Property(str, constant=True)
    def version(self) -> str:
        return APP_VERSION

    @Property(int, notify=assignChanged)
    def assignTarget(self) -> int:
        return self._assign_target

    @Property(int, notify=pickerChanged)
    def pickerChannel(self) -> int:
        return self._picker_channel

    @Property(bool, notify=statusChanged)
    def monitoringActive(self) -> bool:
        return self._is_monitoring_active()

    def _channel_bound_flags(self) -> list[bool]:
        return [ch.bound for ch in self._channels]

    def _effective_binding(self, phys: int) -> int:
        return self._bindings.effective_hw_binding(phys, self._channel_bound_flags())

    def _sync_hardware_bindings(self) -> None:
        for i in range(len(self._bindings.logical_for_physical)):
            self._arduino.send_binding(i, self._effective_binding(i))
        for logical in range(NUM_CHANNELS):
            ch = self._channels[logical]
            if ch.physicalSlider >= 0 and ch.bound:
                self._arduino.send_channel(ch.physicalSlider, ch.volume, ch.muted)
        if self._master.physicalSlider >= 0:
            self._arduino.send_channel(
                self._master.physicalSlider, self._master.volume, self._master.muted
            )

    def _apply_default_bindings(self) -> None:
        for logical, physical in self._bindings.apply_defaults():
            self._set_binding(logical, physical, sync=False)
        self._sync_hardware_bindings()

    def _clear_model_physical(self, logical: int) -> None:
        if logical == LOGICAL_MASTER:
            self._master.set_physical(-1, 0)
        elif 0 <= logical < NUM_CHANNELS:
            self._channels[logical].set_physical(-1, 0)

    def _assign_model_physical(self, logical: int, physical: int) -> None:
        led = self._phys_led[physical] if 0 <= physical < len(self._phys_led) else 0
        if logical == LOGICAL_MASTER:
            self._master.set_physical(physical, led)
        elif 0 <= logical < NUM_CHANNELS:
            self._channels[logical].set_physical(physical, led)

    def _set_binding(self, logical: int, physical: int, sync: bool = True) -> None:
        old_at_phys, old_phys_for_logical = self._bindings.set(logical, physical)
        if old_at_phys >= 0:
            self._clear_model_physical(old_at_phys)
        if old_phys_for_logical >= 0 and old_phys_for_logical != physical:
            self._clear_model_physical(logical)
        self._assign_model_physical(logical, physical)
        self._arduino.send_binding(physical, self._effective_binding(physical))
        if sync:
            self._sync_hardware_bindings()

    @Slot()
    def frameRendered(self) -> None:
        self._fps_frames += 1

    def _tick_fps(self) -> None:
        self._fps = self._fps_frames
        self._fps_frames = 0
        self.statusChanged.emit()

    @Slot(bool, str)
    def _on_arduino_connected(self, ok: bool, port: str) -> None:
        self._connected = ok
        self._port = port if ok else ""
        self.statusChanged.emit()
        if ok:
            self._sync_hardware_bindings()

    @Slot(int, int)
    def _on_arduino_volume(self, phys: int, pct: int) -> None:
        logical = self._bindings.logical_from_physical(phys)
        vol = max(0.0, min(1.0, pct / 100.0))
        if logical == LOGICAL_MASTER:
            self._master.volume = vol
            self._audio.apply_master(vol, self._master.muted)
        elif 0 <= logical < NUM_CHANNELS:
            ch = self._channels[logical]
            ch.volume = vol
            self._audio.apply_channel(logical, vol, ch.muted)

    def _is_monitoring_active(self) -> bool:
        return any(st == LED_CYAN for st in self._phys_led)

    def _sync_channel_mute_display(self) -> None:
        for i, ch in enumerate(self._channels):
            if ch.bound:
                _vol, muted = self._audio.read_channel(i)
                ch.muted = muted

    @Slot(int, bool)
    def _on_arduino_mute(self, phys: int, muted: bool) -> None:
        logical = self._bindings.logical_from_physical(phys)
        monitoring = self._is_monitoring_active()
        if logical == LOGICAL_MASTER:
            if monitoring:
                return
            self._master.muted = muted
            self._audio.apply_master(self._master.volume, muted)
        elif 0 <= logical < NUM_CHANNELS:
            ch = self._channels[logical]
            self._audio.apply_channel(logical, ch.volume, muted)
            if not monitoring:
                ch.muted = muted

    @Slot(int)
    def _on_arduino_assign(self, phys: int) -> None:
        if self._assign_target >= 0:
            self._set_binding(self._assign_target, phys)
            self._assign_target = -1
            self._arduino.send_assign(False)
            self.assignChanged.emit()

    @Slot(list)
    def _on_arduino_led(self, states: list) -> None:
        if len(states) < len(self._phys_led):
            return
        self._phys_led = list(states)
        for phys, logical in enumerate(self._bindings.logical_for_physical):
            if logical == LOGICAL_MASTER:
                self._master.set_physical(phys, states[phys])
            elif 0 <= logical < NUM_CHANNELS:
                self._channels[logical].set_physical(phys, states[phys])
        self._apply_monitoring_visuals()

    def _apply_monitoring_visuals(self) -> None:
        monitoring_active = self._is_monitoring_active()
        if monitoring_active and self._master.muted:
            self._master.muted = False
            self._audio.apply_master(self._master.volume, False)

        for ch in self._channels:
            ch.set_monitoring(False, False)

        for phys, logical in enumerate(self._bindings.logical_for_physical):
            if not (0 <= logical < NUM_CHANNELS):
                continue
            led = self._phys_led[phys]
            if led == LED_CYAN:
                self._channels[logical].set_monitoring(True, False)
            elif monitoring_active and led in (LED_RED, LED_MONITOR_DIM):
                self._channels[logical].set_monitoring(False, True)

        if self._was_monitoring and not monitoring_active:
            self._sync_channel_mute_display()
        if monitoring_active != self._was_monitoring:
            self.statusChanged.emit()
        self._was_monitoring = monitoring_active

    @staticmethod
    def _session_signature(sessions: list[SessionInfo]) -> list[tuple]:
        return [(s.process_id, s.display_name, s.icon_path, s.exe_path) for s in sessions]

    def _session_items(self, sessions: list[SessionInfo]) -> list[dict]:
        return [
            {
                "title": s.display_name,
                "icon": self._icons.ensure_cached(s.icon_path, s.exe_path),
            }
            for s in sessions
        ]

    def _refresh_sessions(self) -> None:
        try:
            fresh = self._audio.list_sessions()
        except Exception:
            return
        sig = self._session_signature(fresh)
        if sig != self._session_signature(self._session_cache):
            self._session_cache = fresh
            self._sessions.set_sessions(self._session_items(fresh))
        self._audio.refresh_bound_sessions()
        self._active_count = sum(1 for c in self._channels if c.bound)
        self.statusChanged.emit()

    def _update_meters(self) -> None:
        peak = self._audio.read_master_peak()
        ml, mp = step_meter(self._master.meterLevel, self._master.meterPeak, peak)
        self._master.set_meter(ml, mp)

        for i, ch in enumerate(self._channels):
            if ch.bound:
                pk = self._audio.read_peak(i)
                lv, pp = step_meter(ch.meterLevel, ch.meterPeak, pk)
                ch.set_meter(lv, pp)
            else:
                ch.set_meter(0.0, 0.0)

    @Slot(int, float)
    def setMasterVolume(self, _idx: int, volume: float) -> None:
        volume = max(0.0, min(1.0, volume))
        self._master.volume = volume
        self._audio.apply_master(volume, self._master.muted)
        if self._master.physicalSlider >= 0:
            self._arduino.send_channel(self._master.physicalSlider, volume, self._master.muted)

    @Slot(int)
    def toggleMasterMute(self, _idx: int) -> None:
        self._master.muted = not self._master.muted
        self._audio.apply_master(self._master.volume, self._master.muted)
        if self._master.physicalSlider >= 0:
            self._arduino.send_channel(
                self._master.physicalSlider, self._master.volume, self._master.muted
            )

    @Slot(int, float)
    def setChannelVolume(self, ch: int, volume: float) -> None:
        if not (0 <= ch < NUM_CHANNELS) or not self._channels[ch].bound:
            return
        volume = max(0.0, min(1.0, volume))
        self._channels[ch].volume = volume
        self._audio.apply_channel(ch, volume, self._channels[ch].muted)
        ps = self._channels[ch].physicalSlider
        if ps >= 0:
            self._arduino.send_channel(ps, volume, self._channels[ch].muted)

    @Slot(int)
    def toggleChannelMute(self, ch: int) -> None:
        if not (0 <= ch < NUM_CHANNELS) or not self._channels[ch].bound:
            return
        c = self._channels[ch]
        c.muted = not c.muted
        self._audio.apply_channel(ch, c.volume, c.muted)
        if c.physicalSlider >= 0:
            self._arduino.send_channel(c.physicalSlider, c.volume, c.muted)

    @Slot(int)
    def startAssign(self, target: int) -> None:
        if self._assign_target == target:
            self._assign_target = -1
            self._arduino.send_assign(False)
        else:
            self._assign_target = target
            self._arduino.send_assign(True)
        self.assignChanged.emit()

    @Slot(int)
    def openPicker(self, ch: int) -> None:
        self._picker_channel = ch if self._picker_channel != ch else -1
        self._refresh_sessions()
        self.pickerChanged.emit()

    def _find_channel_with_session(
        self, process_id: int, process_name: str, skip: int = -1
    ) -> int:
        for i, ch in enumerate(self._channels):
            if i == skip or not ch.bound:
                continue
            if process_id and ch.processId == process_id:
                return i
            if (
                process_name
                and ch.processName
                and ch.processName.lower() == process_name.lower()
            ):
                return i
        return -1

    def _clear_channel(self, ch: int) -> None:
        self._audio.bind_channel(ch, None)
        self._channels[ch].set_binding("", "", False, "", 0)
        self._channels[ch].set_meter(0.0, 0.0)

    def _channel_snapshot(self, ch: int) -> dict | None:
        c = self._channels[ch]
        if not c.bound:
            return None
        return {
            "info": self._audio.binding_info(ch),
            "volume": c.volume,
            "muted": c.muted,
            "display": c._display_name,
            "process": c.processName,
            "icon": c.iconSource,
            "process_id": c.processId,
        }

    def _restore_channel_snapshot(self, ch: int, snap: dict | None) -> None:
        if snap is None:
            self._clear_channel(ch)
            return
        info = snap["info"]
        if info and info.process_id:
            info = next(
                (s for s in self._audio.list_sessions() if s.process_id == info.process_id),
                info,
            )
        self._audio.bind_channel(ch, info)
        self._channels[ch].volume = snap["volume"]
        self._channels[ch].muted = snap["muted"]
        self._channels[ch].set_binding(
            snap["display"],
            snap["process"],
            True,
            snap["icon"],
            snap["process_id"],
        )

    def _swap_channels(self, a: int, b: int) -> None:
        sa = self._channel_snapshot(a)
        sb = self._channel_snapshot(b)
        self._restore_channel_snapshot(a, sb)
        self._restore_channel_snapshot(b, sa)

    def _apply_session_to_channel(self, ch: int, live: SessionInfo) -> None:
        self._audio.bind_channel(ch, live)
        self._channels[ch].volume = live.volume
        self._channels[ch].muted = live.muted
        icon = self._icons.ensure_cached(live.icon_path, live.exe_path)
        self._channels[ch].set_binding(
            live.display_name, live.process_name, True, icon, live.process_id
        )

    @Slot(int, int)
    def selectSession(self, ch: int, item: int) -> None:
        self._picker_channel = -1
        self.pickerChanged.emit()
        if item <= 0:
            self._clear_channel(ch)
            self._sync_hardware_bindings()
            return

        info = self._session_cache[item - 1]
        live = next(
            (s for s in self._audio.list_sessions() if s.process_id == info.process_id),
            info,
        )
        duplicate = self._find_channel_with_session(
            live.process_id, live.process_name, skip=ch
        )
        if duplicate >= 0:
            if self._channels[ch].bound:
                self._swap_channels(ch, duplicate)
            else:
                self._clear_channel(duplicate)
                self._apply_session_to_channel(ch, live)
        else:
            self._apply_session_to_channel(ch, live)
        self._active_count = sum(1 for c in self._channels if c.bound)
        self.statusChanged.emit()
        self._sync_hardware_bindings()

    def shutdown(self) -> None:
        self._refresh_timer.stop()
        self._meter_timer.stop()
        self._fps_timer.stop()
        self._arduino.stop()
