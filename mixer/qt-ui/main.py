#!/usr/bin/env python3
"""Arduino Mixer — Qt Quick GPU UI."""

from __future__ import annotations

import sys
from pathlib import Path

from PySide6.QtCore import QUrl
from PySide6.QtGui import QGuiApplication
from PySide6.QtQml import QQmlApplicationEngine

from backend.constants import APP_VERSION
from backend.icon_service import AppIconProvider
from backend.mixer_backend import MixerBackend


def main() -> int:
    app = QGuiApplication(sys.argv)
    app.setApplicationName("Arduino Mixer")
    app.setApplicationVersion(APP_VERSION)
    app.setOrganizationName("ArduinoMixer")

    engine = QQmlApplicationEngine()
    backend = MixerBackend()
    engine.addImageProvider("appicons", AppIconProvider(backend.icons))
    engine.rootContext().setContextProperty("Mixer", backend)

    app.aboutToQuit.connect(backend.shutdown)

    qml_dir = Path(__file__).resolve().parent / "qml"
    engine.addImportPath(str(qml_dir))

    engine.load(QUrl.fromLocalFile(str(qml_dir / "Main.qml")))
    if not engine.rootObjects():
        backend.shutdown()
        return 1

    code = app.exec()
    backend.shutdown()
    return code


if __name__ == "__main__":
    sys.exit(main())
