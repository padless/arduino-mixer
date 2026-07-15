"""WASAPI per-app audio control via pycaw."""

from __future__ import annotations

import os
from dataclasses import dataclass, field
from typing import List, Optional

from comtypes import CLSCTX_ALL
from pycaw.api.endpointvolume import IAudioMeterInformation
from pycaw.pycaw import AudioUtilities

from .constants import NUM_CHANNELS
from .session_meta import resolve_display_name


@dataclass
class SessionInfo:
    process_id: int
    process_name: str
    display_name: str
    exe_path: str
    icon_path: str = ""
    volume: float = 0.75
    muted: bool = False
    session: object = field(default=None, repr=False)


class AudioService:
    def __init__(self) -> None:
        self._device = AudioUtilities.GetSpeakers()
        self._endpoint_volume = self._device.EndpointVolume
        self._endpoint_meter = self._activate_endpoint_meter()
        self._bindings: list[Optional[SessionInfo]] = [None] * NUM_CHANNELS

    def _activate_endpoint_meter(self):
        try:
            iface = self._device._dev.Activate(
                IAudioMeterInformation._iid_, CLSCTX_ALL, None
            )
            return iface.QueryInterface(IAudioMeterInformation)
        except Exception:
            return None

    def _session_peak(self, session) -> float:
        if not session:
            return 0.0
        try:
            meter = session._ctl.QueryInterface(IAudioMeterInformation)
            peak = float(meter.GetPeakValue())
            if peak < 0.0:
                return 0.0
            if peak > 1.0:
                return 1.0
            return peak
        except Exception:
            return 0.0

    def list_sessions(self) -> List[SessionInfo]:
        sessions = AudioUtilities.GetAllSessions()
        result: List[SessionInfo] = []
        seen: set[int] = set()

        for s in sessions:
            if s.Process is None:
                continue
            pid = s.Process.pid
            if pid in seen:
                continue
            seen.add(pid)

            try:
                exe = s.Process.exe()
            except Exception:
                exe = ""
            name = os.path.basename(exe) if exe else ""

            session_name = ""
            icon_path = ""
            try:
                session_name = s._ctl.GetDisplayName() or ""
                icon_path = s._ctl.GetIconPath() or ""
            except Exception:
                pass

            display = resolve_display_name(pid, exe, session_name)

            vol = 0.75
            muted = False
            try:
                vol = s.SimpleAudioVolume.GetMasterVolume()
                muted = bool(s.SimpleAudioVolume.GetMute())
            except Exception:
                pass

            result.append(
                SessionInfo(
                    process_id=pid,
                    process_name=name,
                    display_name=display,
                    exe_path=exe or "",
                    icon_path=icon_path or "",
                    volume=vol,
                    muted=muted,
                    session=s,
                )
            )

        result.sort(key=lambda x: x.display_name.lower())
        return result

    def read_master(self) -> tuple[float, bool]:
        vol = self._endpoint_volume.GetMasterVolumeLevelScalar()
        muted = bool(self._endpoint_volume.GetMute())
        return vol, muted

    def apply_master(self, volume: float, muted: bool) -> None:
        self._endpoint_volume.SetMasterVolumeLevelScalar(max(0.0, min(1.0, volume)), None)
        self._endpoint_volume.SetMute(1 if muted else 0, None)

    def read_master_peak(self) -> float:
        if not self._endpoint_meter:
            return 0.0
        try:
            peak = float(self._endpoint_meter.GetPeakValue())
            if peak < 0.008:
                return 0.0
            return min(1.0, peak)
        except Exception:
            return 0.0

    def bind_channel(self, ch: int, info: Optional[SessionInfo]) -> None:
        if ch < 0 or ch >= NUM_CHANNELS:
            return
        self._bindings[ch] = info

    def is_bound(self, ch: int) -> bool:
        return self._bindings[ch] is not None

    def read_channel(self, ch: int) -> tuple[float, bool]:
        info = self._bindings[ch]
        if not info or not info.session:
            return 0.75, False
        try:
            vol = info.session.SimpleAudioVolume.GetMasterVolume()
            muted = bool(info.session.SimpleAudioVolume.GetMute())
            info.volume = vol
            info.muted = muted
            return vol, muted
        except Exception:
            return info.volume, info.muted

    def apply_channel(self, ch: int, volume: float, muted: bool) -> None:
        info = self._bindings[ch]
        if not info or not info.session:
            return
        try:
            info.session.SimpleAudioVolume.SetMasterVolume(max(0.0, min(1.0, volume)), None)
            info.session.SimpleAudioVolume.SetMute(1 if muted else 0, None)
            info.volume = volume
            info.muted = muted
        except Exception:
            pass

    def _find_live_session(self, pid: int):
        for s in AudioUtilities.GetAllSessions():
            try:
                if s.Process and s.Process.pid == pid:
                    return s
            except Exception:
                continue
        return None

    def read_peak(self, ch: int) -> float:
        info = self._bindings[ch]
        if not info or not info.session:
            return 0.0
        peak = self._session_peak(info.session)
        if peak < 0.008:
            return 0.0
        return peak

    def refresh_bound_sessions(self) -> None:
        """Re-resolve live WASAPI sessions without doing it on the hot path."""
        for ch in range(NUM_CHANNELS):
            info = self._bindings[ch]
            if not info or not info.process_id:
                continue
            live = self._find_live_session(info.process_id)
            if live is not None:
                info.session = live

    def binding_info(self, ch: int) -> Optional[SessionInfo]:
        return self._bindings[ch]
