"""QML-facing channel and master models."""

from __future__ import annotations

from PySide6.QtCore import Property, QObject, Signal, Slot


class ChannelModel(QObject):
    changed = Signal()

    def __init__(self, index: int, parent=None) -> None:
        super().__init__(parent)
        self._index = index
        self._label = f"CH {index + 1}"
        self._volume = 0.75
        self._muted = False
        self._bound = False
        self._display_name = ""
        self._process_name = ""
        self._process_id = 0
        self._icon_source = ""
        self._meter_level = 0.0
        self._meter_peak = 0.0
        self._physical_slider = -1
        self._phys_led = 0
        self._monitoring = False
        self._monitor_dim = False
        self._hover_picker = False
        self._hover_assign = False
        self._hover_mute = False

    @Property(int, constant=True)
    def index(self) -> int:
        return self._index

    @Property(str, constant=True)
    def label(self) -> str:
        return self._label

    @Property(float, notify=changed)
    def volume(self) -> float:
        return self._volume

    @volume.setter
    def volume(self, v: float) -> None:
        v = max(0.0, min(1.0, v))
        if abs(self._volume - v) > 0.0001:
            self._volume = v
            self.changed.emit()

    @Property(bool, notify=changed)
    def muted(self) -> bool:
        return self._muted

    @muted.setter
    def muted(self, v: bool) -> None:
        if self._muted != v:
            self._muted = v
            self.changed.emit()

    @Property(bool, notify=changed)
    def bound(self) -> bool:
        return self._bound

    @bound.setter
    def bound(self, v: bool) -> None:
        if self._bound != v:
            self._bound = v
            self.changed.emit()

    @Property(str, notify=changed)
    def displayName(self) -> str:
        return self._display_name if self._bound else "Select source"

    @Property(str, notify=changed)
    def processName(self) -> str:
        return self._process_name

    @Property(int, notify=changed)
    def processId(self) -> int:
        return self._process_id

    @Property(str, notify=changed)
    def iconSource(self) -> str:
        return self._icon_source

    @Property(float, notify=changed)
    def meterLevel(self) -> float:
        return self._meter_level

    @Property(float, notify=changed)
    def meterPeak(self) -> float:
        return self._meter_peak

    @Property(int, notify=changed)
    def physicalSlider(self) -> int:
        return self._physical_slider

    @Property(int, notify=changed)
    def physLed(self) -> int:
        return self._phys_led

    @Property(bool, notify=changed)
    def monitoring(self) -> bool:
        return self._monitoring

    @Property(bool, notify=changed)
    def monitorDim(self) -> bool:
        return self._monitor_dim

    @Property(bool, notify=changed)
    def unassigned(self) -> bool:
        if self._physical_slider < 0:
            return True
        if not self._bound:
            return True
        return False

    @Property(int, notify=changed)
    def displayLed(self) -> int:
        if self.unassigned:
            return 1  # orange
        if self._monitoring:
            return 4  # cyan listen
        if self._monitor_dim:
            return self._phys_led if self._phys_led in (3, 5) else 3
        if self._phys_led in (0, 1):
            return 2  # green fallback
        return self._phys_led

    @Property(str, notify=changed)
    def muteLabel(self) -> str:
        if not self._bound:
            return "MUTE"
        if self._monitoring:
            return "MON"
        if self._monitor_dim:
            return "SOLO"
        if self._muted:
            return "MUTED"
        return "MUTE"

    @Property(bool, notify=changed)
    def muteIndication(self) -> bool:
        return self._bound and self._muted and not self._monitoring and not self._monitor_dim

    def set_binding(
        self,
        display: str,
        process: str,
        bound: bool,
        icon_source: str = "",
        process_id: int = 0,
    ) -> None:
        self._display_name = display
        self._process_name = process
        self._process_id = process_id
        self._icon_source = icon_source
        self._bound = bound
        self.changed.emit()

    def set_meter(self, level: float, peak: float) -> None:
        self._meter_level = level
        self._meter_peak = peak
        self.changed.emit()

    def set_monitoring(self, active: bool, dim: bool = False) -> None:
        if self._monitoring != active or self._monitor_dim != dim:
            self._monitoring = active
            self._monitor_dim = dim
            self.changed.emit()

    def set_physical(self, slider: int, led: int) -> None:
        self._physical_slider = slider
        self._phys_led = led
        self.changed.emit()


class MasterModel(QObject):
    changed = Signal()

    def __init__(self, parent=None) -> None:
        super().__init__(parent)
        self._volume = 0.75
        self._muted = False
        self._meter_level = 0.0
        self._meter_peak = 0.0
        self._physical_slider = -1
        self._phys_led = 0

    @Property(float, notify=changed)
    def volume(self) -> float:
        return self._volume

    @volume.setter
    def volume(self, v: float) -> None:
        v = max(0.0, min(1.0, v))
        if abs(self._volume - v) > 0.0001:
            self._volume = v
            self.changed.emit()

    @Property(bool, notify=changed)
    def muted(self) -> bool:
        return self._muted

    @muted.setter
    def muted(self, v: bool) -> None:
        if self._muted != v:
            self._muted = v
            self.changed.emit()

    @Property(float, notify=changed)
    def meterLevel(self) -> float:
        return self._meter_level

    @Property(float, notify=changed)
    def meterPeak(self) -> float:
        return self._meter_peak

    @Property(int, notify=changed)
    def physicalSlider(self) -> int:
        return self._physical_slider

    @Property(int, notify=changed)
    def physLed(self) -> int:
        return self._phys_led

    @Property(int, notify=changed)
    def displayLed(self) -> int:
        if self._physical_slider < 0:
            return 1
        if self._phys_led in (0, 1):
            return 2
        return self._phys_led

    def set_meter(self, level: float, peak: float) -> None:
        self._meter_level = level
        self._meter_peak = peak
        self.changed.emit()

    def set_physical(self, slider: int, led: int) -> None:
        self._physical_slider = slider
        self._phys_led = led
        self.changed.emit()


class SessionListModel(QObject):
    changed = Signal()

    def __init__(self, parent=None) -> None:
        super().__init__(parent)
        self._items: list[dict] = [{"title": "(none)", "icon": ""}]

    @Property(list, notify=changed)
    def items(self) -> list:
        return self._items

    def set_sessions(self, sessions: list[dict]) -> None:
        self._items = [{"title": "(none)", "icon": ""}] + sessions
        self.changed.emit()
