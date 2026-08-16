# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Muhan Li (iffi/iffiX)
"""The sensor window: what the creature sees and what it feels.

Two panels in one window. On top, the frame its eye gathered, which is the
world as traced through the tinted cover over that eye. Under it, the body
drawn as its own voxels from the side, each one shaded by how hard it is
being pressed right now, so a foot on the ground or a stone on the back
lights up where it touches.
"""

from typing import Optional, Tuple

import numpy as np
from PySide6 import QtCore, QtGui, QtWidgets

# The window's own colors.
PANEL_COLOR = "#0a1420"
TEXT_COLOR = "#8bdcff"
QUIET_COLOR = (36, 62, 92)

# The pressure the hottest color stands for (unit: kPa).
PRESSURE_FULL_KPA = 30.0

# The scale is bent so the small readings a body carries all day open out
# across the middle colors, and only a real press reaches the top.
PRESSURE_BEND = 0.35

# The color the scale runs through, from quiet to hottest.
HEAT_STOPS = (
    (0.00, (36, 62, 92)),
    (0.25, (32, 130, 160)),
    (0.50, (70, 190, 110)),
    (0.75, (235, 205, 70)),
    (1.00, (225, 70, 55)),
)

# Strain read as pressure through this modulus (unit: kPa).
PRESSURE_MODULUS_KPA = 100.0

# How often the window repaints itself (unit: ms).
PAINT_MS = 90


class CreatureSensorPanel(QtWidgets.QWidget):
    """One window carrying a creature's eye frame and its touch map."""

    def __init__(self, title: str = "creature senses") -> None:
        """Build the window and start its repaint timer.

        Args:
            title: The window title.
        """
        super().__init__()
        self.eye_frame: Optional[np.ndarray] = None
        self.touch_positions: Optional[np.ndarray] = None
        self.touch_values: Optional[np.ndarray] = None
        self.note = "waiting for the creature"

        self.setWindowTitle(title)
        self.resize(420, 760)
        self.setStyleSheet(
            f"background-color: {PANEL_COLOR}; color: {TEXT_COLOR};"
            "font-family: 'Rajdhani', 'DejaVu Sans', sans-serif; font-size: 13px;"
        )
        self._timer = QtCore.QTimer(self)
        self._timer.timeout.connect(self.update)
        self._timer.start(PAINT_MS)

    def set_eye_frame(self, frame: np.ndarray) -> None:
        """Take the newest frame the creature's eye gathered.

        Args:
            frame: An ``(height, width, 3)`` uint8 array.
        """
        self.eye_frame = frame

    def set_touch(self, positions: np.ndarray, values: np.ndarray) -> None:
        """Take the newest pressure reading off the creature's body.

        Args:
            positions: An ``(n, 3)`` array of voxel positions, in meters.
            values: An ``(n,)`` array of pressures, in kilopascals.
        """
        self.touch_positions = positions
        self.touch_values = values

    def set_note(self, note: str) -> None:
        """Replace the line printed under the panels.

        Args:
            note: The new line.
        """
        self.note = note

    def paintEvent(self, event) -> None:  # noqa: N802 - Qt's own name
        """Draw the eye frame over the touch map."""
        del event
        painter = QtGui.QPainter(self)
        painter.fillRect(self.rect(), QtGui.QColor(PANEL_COLOR))
        width = self.width()
        eye_side = min(width - 24, 380)
        self._paint_title(painter, 16, 24, "EYE  ·  through the tinted cover")
        self._paint_eye(painter, QtCore.QRect(12, 34, eye_side, eye_side))
        top = 34 + eye_side + 18
        self._paint_title(painter, 16, top, "TOUCH  ·  pressure on the body")
        # The body is drawn from two ways at once, from the side and from
        # the front, so a reading is placed on it without turning anything.
        half = (width - 30) // 2
        height = self.height() - top - 46
        self._paint_touch(painter, QtCore.QRect(12, top + 10, half, height), 0, "side")
        self._paint_touch(
            painter, QtCore.QRect(18 + half, top + 10, half, height), 1, "front"
        )
        painter.setPen(QtGui.QColor(120, 150, 175))
        painter.drawText(16, self.height() - 14, self.note)
        painter.end()

    def _paint_title(self, painter, x: int, y: int, text: str) -> None:
        """Draw one small heading."""
        font = QtGui.QFont()
        font.setPointSize(9)
        font.setBold(True)
        painter.setFont(font)
        painter.setPen(QtGui.QColor(TEXT_COLOR))
        painter.drawText(x, y, text)

    def _paint_eye(self, painter, box: QtCore.QRect) -> None:
        """Draw the eye frame, or a waiting box when none has arrived."""
        painter.setPen(QtGui.QColor(22, 41, 60))
        painter.drawRect(box)
        if self.eye_frame is None:
            painter.setPen(QtGui.QColor(90, 120, 145))
            painter.drawText(box, QtCore.Qt.AlignmentFlag.AlignCenter, "no frame yet")
            return
        frame = np.ascontiguousarray(self.eye_frame)
        height, width, _ = frame.shape
        image = QtGui.QImage(
            frame.data, width, height, 3 * width, QtGui.QImage.Format.Format_RGB888
        )
        painter.drawImage(box, image)

    def _paint_touch(self, painter, box: QtCore.QRect, flat: int, name: str) -> None:
        """Draw the body one way on, each voxel shaded by its pressure.

        Args:
            painter: The painter the body is drawn with.
            box: The rectangle the body is fitted into.
            flat: Which way is drawn: 0 puts x across, 1 puts y across.
            name: The word printed in the corner of the box.
        """
        painter.setPen(QtGui.QColor(22, 41, 60))
        painter.drawRect(box)
        painter.setPen(QtGui.QColor(70, 100, 125))
        painter.drawText(box.left() + 6, box.bottom() - 6, name)
        if self.touch_positions is None or len(self.touch_positions) == 0:
            painter.setPen(QtGui.QColor(90, 120, 145))
            painter.drawText(box, QtCore.Qt.AlignmentFlag.AlignCenter, "no body yet")
            return
        points = np.asarray(self.touch_positions, dtype=np.float64)
        values = np.asarray(self.touch_values, dtype=np.float64)
        # A record can hand back voxels with no position yet, and one of
        # those would take the whole panel down on the next paint.
        is_read = np.isfinite(points).all(axis=1) & np.isfinite(values)
        points, values = points[is_read], values[is_read]
        if points.shape[0] == 0:
            painter.setPen(QtGui.QColor(90, 120, 145))
            painter.drawText(box, QtCore.Qt.AlignmentFlag.AlignCenter, "no touch yet")
            return
        flat_x = points[:, flat]
        flat_y = points[:, 2]
        span_x = max(1e-3, float(flat_x.max() - flat_x.min()))
        span_y = max(1e-3, float(flat_y.max() - flat_y.min()))
        # The body is fitted by its bounds rather than its middle of mass,
        # and the marker's own width comes off the room first, so no voxel
        # is ever drawn past the edge of the box.
        scale = min((box.width() - 24) / span_x, (box.height() - 24) / span_y)
        size = max(2, int(round(scale * 0.05)))
        scale = min(
            (box.width() - 24 - size) / span_x, (box.height() - 24 - size) / span_y
        )
        middle_x = 0.5 * float(flat_x.max() + flat_x.min())
        middle_y = 0.5 * float(flat_y.max() + flat_y.min())
        for index in range(points.shape[0]):
            screen_x = box.center().x() + (flat_x[index] - middle_x) * scale
            screen_y = box.center().y() - (flat_y[index] - middle_y) * scale
            painter.fillRect(
                int(screen_x),
                int(screen_y),
                size,
                size,
                CreatureSensorPanel._make_heat(values[index]),
            )

    @staticmethod
    def _make_heat(value: float) -> QtGui.QColor:
        """Return the color one pressure reading is drawn in."""
        share = float(np.clip(value / PRESSURE_FULL_KPA, 0.0, 1.0)) ** PRESSURE_BEND
        if share <= 0.005:
            return QtGui.QColor(*QUIET_COLOR)
        for index in range(len(HEAT_STOPS) - 1):
            low, low_color = HEAT_STOPS[index]
            high, high_color = HEAT_STOPS[index + 1]
            if share > high:
                continue
            part = (share - low) / max(1e-6, high - low)
            return QtGui.QColor(
                *(
                    int(low_color[band] + (high_color[band] - low_color[band]) * part)
                    for band in range(3)
                )
            )
        return QtGui.QColor(*HEAT_STOPS[-1][1])

    @staticmethod
    def make_touch_reading(record) -> Tuple[np.ndarray, np.ndarray]:
        """Return the surface voxels of a body record and their pressures.

        Args:
            record: A structure voxel record carrying voxel readings.
        """
        voxels = record.voxels
        if voxels.size() < 1:
            return np.zeros((0, 3)), np.zeros((0,))
        positions = np.asarray(voxels.position(), dtype=np.float32)
        strain = np.asarray(voxels.poissons_strain(), dtype=np.float32)
        surface = np.asarray(voxels.is_surface(), dtype=bool)
        compression = np.maximum(0.0, -np.min(strain, axis=1))
        pressure = compression * PRESSURE_MODULUS_KPA
        keep = surface & np.isfinite(pressure)
        return positions[keep], pressure[keep]
