"""Physical ↔ logical slider binding helpers."""

from __future__ import annotations

from .constants import LOGICAL_MASTER, NUM_CHANNELS, NUM_PHYSICAL


class BindingMap:
    def __init__(self) -> None:
        self.logical_for_physical: list[int] = [-1] * NUM_PHYSICAL

    def logical_from_physical(self, phys: int) -> int:
        if 0 <= phys < NUM_PHYSICAL:
            return self.logical_for_physical[phys]
        return -1

    def physical_from_logical(self, logical: int) -> int:
        for phys in range(NUM_PHYSICAL):
            if self.logical_for_physical[phys] == logical:
                return phys
        return -1

    def clear_physical(self, phys: int) -> int:
        """Clear mapping at phys; returns previous logical or -1."""
        if not (0 <= phys < NUM_PHYSICAL):
            return -1
        old = self.logical_for_physical[phys]
        self.logical_for_physical[phys] = -1
        return old

    def clear_logical(self, logical: int) -> int:
        """Clear mapping for logical; returns previous physical or -1."""
        phys = self.physical_from_logical(logical)
        if phys >= 0:
            self.logical_for_physical[phys] = -1
        return phys

    def set(self, logical: int, physical: int) -> tuple[int, int]:
        """Assign logical to physical. Returns (old_logical_at_phys, old_phys_for_logical)."""
        old_at_phys = self.clear_physical(physical)
        old_phys_for_logical = self.clear_logical(logical)
        self.logical_for_physical[physical] = logical
        return old_at_phys, old_phys_for_logical

    def effective_hw_binding(self, phys: int, channel_bound: list[bool]) -> int:
        logical = self.logical_for_physical[phys]
        if logical < 0:
            return -1
        if logical == LOGICAL_MASTER:
            return LOGICAL_MASTER
        if logical < NUM_CHANNELS:
            if not channel_bound[logical]:
                return -1
            return logical
        return -1

    def apply_defaults(self) -> list[tuple[int, int]]:
        self.logical_for_physical = [-1] * NUM_PHYSICAL
        return [
            (LOGICAL_MASTER, 0),
            (0, 1),
            (1, 2),
        ]
