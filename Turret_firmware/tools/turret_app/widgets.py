"""Reusable views with no device or file access."""
import collections
import math

import numpy as np
import pyqtgraph as pg
from PySide6.QtCore import Qt
from PySide6.QtGui import QFont
from PySide6.QtWidgets import QFrame, QGridLayout, QLabel, QVBoxLayout, QWidget

HISTORY_SECONDS = 120


class KeyValueGrid(QWidget):
    """A grid of small titled values, like the status card of the page. `wrap`: long ones go on on the next
    line, the grid does not get wider for them."""

    def __init__(self, keys, columns=4, wrap=False):
        super().__init__()
        self.values = {}
        grid = QGridLayout(self)
        grid.setContentsMargins(0, 0, 0, 0)
        for i, (key, title) in enumerate(keys):
            tile = QFrame()
            tile.setObjectName("metricTile")
            box = QVBoxLayout(tile)
            box.setContentsMargins(10, 6, 10, 6)
            box.setSpacing(3)
            caption = QLabel(title)
            caption.setObjectName("metricCaption")
            caption.setTextFormat(Qt.TextFormat.PlainText)
            value = QLabel("–")
            value.setObjectName("metricValue")
            value.setAccessibleName(title)
            value.setTextFormat(Qt.TextFormat.PlainText)
            value.setTextInteractionFlags(Qt.TextSelectableByMouse)
            value.setWordWrap(wrap)
            font = value.font()
            font.setWeight(QFont.Weight.DemiBold)
            if font.pointSizeF() > 0:
                font.setPointSizeF(font.pointSizeF() * 1.2)
            else:
                font.setPixelSize(round(font.pixelSize() * 1.2))
            value.setFont(font)
            box.addWidget(caption)
            box.addWidget(value)
            grid.addWidget(tile, i // columns, i % columns)
            grid.setColumnStretch(i % columns, int(wrap))  # the same width for all, whatever they hold
            self.values[key] = value

    def set(self, key, text, bad=False):
        value = self.values[key]
        value.setText(str(text))
        # A value refresh should not reapply the entire style unless its role changed.
        if bool(value.property("problem")) != bool(bad):
            value.setProperty("problem", bool(bad))
            value.style().unpolish(value)
            value.style().polish(value)
            value.update()


class TimeSeries(pg.PlotWidget):
    """Rolling plot of a few named series over the last HISTORY_SECONDS."""

    def __init__(self, title, unit, names, colors, y_range=None):
        super().__init__(title=title)
        self.setLabel("left", unit)
        self.setLabel("bottom", "s ago")
        self.showGrid(x=True, y=True, alpha=0.2)
        self.addLegend(offset=(10, 10))
        if y_range:
            self.setYRange(*y_range)
        self.setXRange(-HISTORY_SECONDS, 0)
        self.curves = {}
        self.data = {}
        self.replaying = False
        for name, color in zip(names, colors):
            self.curves[name] = self.plot([], [], pen=pg.mkPen(color, width=2), name=name)
            self.data[name] = collections.deque(maxlen=HISTORY_SECONDS + 5)

    def push(self, now, values, window=None):
        window = window or HISTORY_SECONDS
        if self.replaying:
            self.setXRange(-window, 0)
            self.replaying = False
        for name, value in values.items():
            self.data[name].append((now, math.nan if value is None else value))
            points = [(t - now, v) for t, v in self.data[name] if now - t <= window]
            self.curves[name].setData([p[0] for p in points], [p[1] for p in points])

    def replay(self, rows, names):
        """rows: [(t, {name: value})] of a recording: shown over its whole length."""
        if not rows:
            return
        span = max(1.0, rows[-1][0] - rows[0][0])
        self.replaying = True
        self.setXRange(-span, 0)
        end = rows[-1][0]
        # Dense curves can share the same numeric time axis. A sparse series
        # must still skip both coordinates of each missing sample.
        offsets = np.fromiter((t - end for t, _ in rows), dtype=np.float64, count=len(rows))
        for name in names:
            values = np.fromiter((v[name] for _, v in rows if name in v), dtype=np.float64)
            times = offsets
            if len(values) != len(rows):
                times = np.fromiter((t - end for t, v in rows if name in v), dtype=np.float64, count=len(values))
            self.curves[name].setData(times, values)


class ScreenView(QLabel):
    """The six lines of the debug screen, like on the OLED."""

    def __init__(self):
        super().__init__()
        self.setFont(QFont("Consolas, Menlo, monospace", 12))
        self.setStyleSheet("background: #000; color: #9fe8ff; padding: 8px; border-radius: 6px")
        self.setMinimumWidth(260)
        self.set_lines(["" for _ in range(6)], -1)

    def set_lines(self, lines, highlight):
        rows = []
        for i, line in enumerate(lines):
            text = (line or " ").replace("&", "&amp;").replace("<", "&lt;").ljust(21)
            if i == 0 or i == highlight:
                rows.append(f'<span style="background:#9fe8ff;color:#000">{text}</span>')
            else:
                rows.append(text)
        self.setText("<pre style='margin:0'>" + "\n".join(rows) + "</pre>")
