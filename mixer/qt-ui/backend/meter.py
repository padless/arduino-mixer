"""Meter ballistics helpers."""

from __future__ import annotations

SILENCE_THRESHOLD = 0.008
LEVEL_DECAY = 0.84
PEAK_DECAY = 0.96


def step_meter(level: float, peak_hold: float, peak: float) -> tuple[float, float]:
    if peak > level:
        level = peak
    else:
        level *= LEVEL_DECAY

    if peak > peak_hold:
        hold = peak
    else:
        hold = peak_hold * PEAK_DECAY

    if level < SILENCE_THRESHOLD:
        level = 0.0
    if hold < SILENCE_THRESHOLD:
        hold = 0.0
    return level, hold
