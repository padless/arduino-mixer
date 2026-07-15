"""Friendly session titles from WASAPI metadata and exe version info."""

from __future__ import annotations

import ctypes
import os
from ctypes import byref, c_void_p
from ctypes.wintypes import UINT, USHORT

_AUDIODG_DISPLAY = "@%SystemRoot%\\system32\\audiodg.exe,-202"


def _trim(text: str) -> str:
    return " ".join(text.replace("\r", " ").replace("\n", " ").split())


def friendly_name_from_exe(exe_path: str) -> str:
    if not exe_path or not os.path.isfile(exe_path):
        return ""

    size = ctypes.windll.version.GetFileVersionInfoSizeW(exe_path, None)
    if not size:
        return ""

    buf = ctypes.create_string_buffer(size)
    if not ctypes.windll.version.GetFileVersionInfoW(exe_path, 0, size, buf):
        return ""

    trans = c_void_p()
    trans_len = UINT()
    lang, codepage = 0x0409, 0x04B0
    if ctypes.windll.version.VerQueryValueW(
        buf, "\\VarFileInfo\\Translation", byref(trans), byref(trans_len)
    ):
        arr = ctypes.cast(trans, ctypes.POINTER(USHORT))
        lang, codepage = int(arr[0]), int(arr[1])

    for field in ("FileDescription", "ProductName"):
        subblock = f"\\StringFileInfo\\{lang:04X}{codepage:04X}\\{field}"
        val = c_void_p()
        vlen = UINT()
        if ctypes.windll.version.VerQueryValueW(buf, subblock, byref(val), byref(vlen)):
            text = _trim(ctypes.wstring_at(val.value))
            if text:
                return text
    return ""


def resolve_display_name(pid: int, exe_path: str, session_name: str) -> str:
    display = _trim(session_name or "")
    if display in ("", _AUDIODG_DISPLAY):
        display = ""

    if display and exe_path:
        exe = os.path.basename(exe_path)
        if display.lower() == exe.lower():
            display = ""

    if not display and exe_path:
        display = friendly_name_from_exe(exe_path)

    if not display and exe_path:
        exe = os.path.basename(exe_path)
        if exe.lower().endswith(".exe"):
            exe = exe[:-4]
        display = exe

    if not display and pid:
        return f"Process {pid}"
    if not display:
        return "System Sounds"
    return display
