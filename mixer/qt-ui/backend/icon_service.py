"""Load and cache application icons for QML image:// URLs."""

from __future__ import annotations

import hashlib
import os
import re

from PySide6.QtCore import QFileInfo, QSize
from PySide6.QtGui import QImage
from PySide6.QtQuick import QQuickImageProvider
from PySide6.QtWidgets import QFileIconProvider


def _icon_cache_key(icon_path: str, exe_path: str) -> str:
    raw = icon_path if icon_path else exe_path
    if not raw:
        return ""
    return hashlib.md5(raw.encode("utf-8", errors="ignore")).hexdigest()


class IconService:
    def __init__(self) -> None:
        self._cache: dict[str, QImage] = {}
        self._file_icons = QFileIconProvider()

    def cache_key(self, icon_path: str, exe_path: str) -> str:
        return _icon_cache_key(icon_path, exe_path)

    def icon_url(self, icon_path: str, exe_path: str) -> str:
        key = self.cache_key(icon_path, exe_path)
        if not key:
            return ""
        return f"image://appicons/{key}"

    def ensure_cached(self, icon_path: str, exe_path: str, size: int = 32) -> str:
        key = self.cache_key(icon_path, exe_path)
        if not key:
            return ""
        if key not in self._cache:
            image = self._load_image(icon_path, exe_path, size)
            if image is not None and not image.isNull():
                self._cache[key] = image
        return self.icon_url(icon_path, exe_path)

    def get_image(self, key: str) -> QImage:
        return self._cache.get(key, QImage())

    def _load_image(self, icon_path: str, exe_path: str, size: int) -> QImage | None:
        path = self._resolve_path(icon_path, exe_path)
        if not path or not os.path.isfile(path):
            return None
        pixmap = self._file_icons.icon(QFileInfo(path)).pixmap(size, size)
        if pixmap.isNull():
            return None
        return pixmap.toImage()

    @staticmethod
    def _resolve_path(icon_path: str, exe_path: str) -> str:
        if icon_path:
            match = re.match(r"^(.*?),(-?\d+)$", icon_path)
            if match:
                return match.group(1)
            return icon_path
        return exe_path


class AppIconProvider(QQuickImageProvider):
    def __init__(self, service: IconService) -> None:
        super().__init__(QQuickImageProvider.Image)
        self._service = service

    def requestImage(self, id: str, size, requestedSize):  # noqa: A002
        image = self._service.get_image(id)
        if image.isNull():
            return QImage(), QSize()
        return image, image.size()
