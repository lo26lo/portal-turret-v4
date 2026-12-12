"""Portal Turret desktop client: everything the web page does, plus live graphs.

    pip install -r tools/turret_app/requirements.txt
    python -m tools.turret_app [--host 192.168.4.1] [--user Admin] [--password 1234]

Works against the real turret (turret network 192.168.4.1, or
portal-turret.local on the home network) and against tools/mock_server.py
(--host 127.0.0.1:8080). The API is polled from a worker thread (client.py);
the window only draws.
"""
import argparse
import collections
import csv
import datetime
import json
import math
import os
import sys
import tempfile
import time

import pyqtgraph as pg
from PySide6.QtCore import QObject, QPointF, QRectF, QSize, QThread, QTimer, QUrl, Qt, Signal, Slot
from PySide6.QtGui import (QAction, QColor, QDesktopServices, QFont, QIcon, QImage, QPainter, QPalette, QPen, QPixmap,
                           QRadialGradient)
from PySide6.QtWidgets import (QApplication, QCheckBox, QComboBox, QDoubleSpinBox, QFileDialog, QFormLayout, QFrame,
                               QGridLayout, QGroupBox, QHBoxLayout, QLabel, QLineEdit, QMainWindow, QMessageBox,
                               QPlainTextEdit, QPushButton, QScrollArea, QSizePolicy, QSlider, QSpinBox, QStatusBar,
                               QTabWidget, QTextEdit, QTreeWidget, QTreeWidgetItem, QVBoxLayout, QWidget)

if __package__ and "." in __package__:
    from .. import turret as backup
else:
    sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    import turret as backup

if __package__:
    from .client import ApiError, SerialTurretApi, TurretApi, find_turret_port, is_serial_port, list_serial_ports
else:  # python tools/turret_app/app.py
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from client import (ApiError, SerialTurretApi, TurretApi, find_turret_port, is_serial_port,  # type: ignore
                        list_serial_ports)

ACCENT = "#e07a10"
BAD = "#d32f2f"
OK = "#2e7d32"
HISTORY_SECONDS = 120
ASSETS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "assets")
# Centre (x, y) and radius of the eye in the turret_xray_*.png pictures, as fractions of (width, height, height).
EYE = (0.514, 0.4375, 0.029)
# turret_front_open_*.png (Fusion, front view, wings 3 cm apart): the eye (x, y, radius) and the mouths of the
# four dart tubes of the canonlolo3 cannon (x = +-1.41 cm from the gun casing, z = +1.94 / -1.81 cm), as fractions
# of (width, height); the radii as fractions of the height. The turret's left wing is on the right of the picture.
FRONT_EYE = (0.4991, 0.4414, 0.0332)
FRONT_DARTS = {"leftTop": (0.7658, 0.4011), "leftBottom": (0.7658, 0.4790),
               "rightTop": (0.2324, 0.4011), "rightBottom": (0.2324, 0.4790)}
FRONT_TUBE_R = 0.0145
DART_COLOR = "#ffb300"
FLASH_SECONDS = 0.7


# ---------------------------------------------------------------- worker

class Poller(QObject):
    """Polls the status every second (and the log / screen on demand) from a thread."""
    status = Signal(dict)
    meta = Signal(dict)
    log = Signal(str)
    screen = Signal(dict)
    error = Signal(str)
    connected = Signal(bool)
    snapshot = Signal(int, str, object, object)  # session, operation, path or imported values, fresh rows
    answer = Signal(str, str)  # (what, text) for one-off requests

    def __init__(self, api):
        super().__init__()
        self.api = api
        self.want_log = False
        self.want_screen = False
        self.online = False

    @Slot()
    def tick(self):
        try:
            status = self.api.status()
            if not self.online:
                metadata = self.api.meta()
                self.online = True
                self.connected.emit(True)
                self.meta.emit(metadata)
            self.status.emit(status)
            if self.want_log:
                self.log.emit(self.api.log())
            if self.want_screen:
                screen = self.api.screen()
                if screen:
                    self.screen.emit(screen)
        except ApiError as error:
            if self.online or not hasattr(self, "_reported"):
                self._reported = True
                self.error.emit(str(error))
            self.online = False
            self.connected.emit(False)

    @Slot(str)
    def command(self, line):
        try:
            self.answer.emit("command", self.api.command_answer(line))
        except ApiError as error:
            self.error.emit(str(error))

    @Slot(str, object)
    def call(self, what, argument):
        """One-off requests named by `what`; the result comes back through `answer`."""
        try:
            if what in ("export", "import"):
                session, payload = argument
                self.snapshot.emit(session, what, payload, self.api.settings())
            elif what == "settings":
                self.answer.emit(what, json.dumps(self.api.settings()))
            elif what == "set":
                self.api.set_settings(argument)
                time.sleep(0.6)
                rows = self.api.settings()
                visible = {r["key"]: backup.setting_text(r["value"]) for r in rows
                           if not r.get("secret") and r["key"] not in backup.SECRETS}
                unconfirmed = [key for key, value in argument.items()
                               if visible.get(key) != backup.setting_text(value)]
                self.answer.emit(what, json.dumps({"rows": rows, "unconfirmed": unconfirmed}))
            elif what == "reset":
                self.api.reset_settings(argument)
                time.sleep(0.6)
                self.answer.emit("settings", json.dumps(self.api.settings()))
            elif what == "scripts":
                self.answer.emit(what, json.dumps(self.api.scripts()))
            elif what == "selftest":
                self.answer.emit(what, self.api.selftest())
            elif what == "history":
                self.answer.emit(what, self.api.history() or "")
            elif what == "crashlog":
                self.answer.emit(what, self.api.crashlog())
            elif what == "coredump":
                data = self.api.coredump()
                if data is None:
                    self.answer.emit(what, "")
                else:
                    with open(argument, "wb") as file:
                        file.write(data)
                    self.answer.emit(what, f"{len(data)} bytes saved to {argument}")
            elif what == "erase":
                self.api.erase_coredump()
                self.answer.emit(what, "core dump erase queued")
            elif what == "reboot":
                self.api.reboot()
                self.answer.emit(what, "rebooting")
            elif what == "wifiscan":
                self.answer.emit(what, json.dumps(self.api.wifi_scan()))
            elif what == "upload":
                with open(argument, "rb") as file:
                    data = file.read()
                self.answer.emit(what, self.api.upload_firmware(data))
            elif what == "meta":
                self.meta.emit(self.api.meta() or {})
            elif what == "log":
                self.log.emit(self.api.log())
            elif what == "faults":
                self.answer.emit(what, self.api.faults() or "")
            elif what == "profiles":
                self.answer.emit(what, json.dumps(self.api.profiles()))
            elif what == "scripttext":
                self.answer.emit(what, self.api.script_text(argument) or "")
            elif what == "scriptsave":
                name, text = argument
                self.api.upload_script(name, text)
                time.sleep(0.3)
                self.answer.emit("scripts", json.dumps(self.api.scripts()))
            elif what == "scriptdelete":
                self.api.delete_script(argument)
                time.sleep(0.3)
                self.answer.emit("scripts", json.dumps(self.api.scripts()))
            elif what == "voices":
                self.answer.emit(what, json.dumps(self.api.voices()))
            elif what == "voiceplay":
                data = self.api.voice_file(argument)
                if data is None:
                    self.answer.emit(what, "")
                else:
                    path = os.path.join(tempfile.gettempdir(), "turret-" + argument.strip("/").replace("/", "-"))
                    with open(path, "wb") as file:
                        file.write(data)
                    self.answer.emit(what, path)
            elif what == "voicedelete":
                self.api.delete_voice(argument)
                self.answer.emit("voices", json.dumps(self.api.voices()))
            elif what == "voiceupload":
                folder, path = argument
                with open(path, "rb") as file:
                    data = file.read()
                self.api.upload_voice(folder, os.path.basename(path), data)
                time.sleep(0.5)
                self.answer.emit("voices", json.dumps(self.api.voices()))
        except ApiError as error:
            self.error.emit(str(error))
        except OSError as error:
            self.error.emit(str(error))


# ---------------------------------------------------------------- widgets

def label_value(label):
    value = QLabel("–")
    value.setTextInteractionFlags(Qt.TextSelectableByMouse)
    font = value.font()
    font.setBold(True)
    value.setFont(font)
    return label, value


class KeyValueGrid(QWidget):
    """A grid of small titled values, like the status card of the page."""

    def __init__(self, keys, columns=4):
        super().__init__()
        self.values = {}
        grid = QGridLayout(self)
        grid.setContentsMargins(0, 0, 0, 0)
        for i, (key, title) in enumerate(keys):
            box = QVBoxLayout()
            caption = QLabel(title)
            caption.setStyleSheet("color: gray; font-size: 11px")
            value = QLabel("–")
            value.setTextInteractionFlags(Qt.TextSelectableByMouse)
            value.setStyleSheet("font-weight: bold")
            box.addWidget(caption)
            box.addWidget(value)
            grid.addLayout(box, i // columns, i % columns)
            self.values[key] = value

    def set(self, key, text, bad=False):
        value = self.values[key]
        value.setText(str(text))
        value.setStyleSheet("font-weight: bold; color: %s" % (BAD if bad else "palette(text)"))


class RadarView(pg.PlotWidget):
    """Top view: the turret at the origin, the detection zone, the targets."""

    def __init__(self):
        super().__init__()
        self.setAspectLocked(True)
        self.setLabel("bottom", "x (mm, sideways)")
        self.setLabel("left", "y (mm, ahead)")
        self.showGrid(x=True, y=True, alpha=0.2)
        self.setXRange(-4000, 4000)
        self.setYRange(0, 6500)
        self.zone = self.plot([], [], pen=pg.mkPen(ACCENT, width=2))
        self.targets = self.plot([], [], pen=None, symbol="o", symbolSize=14, symbolBrush=BAD)
        self.others = self.plot([], [], pen=None, symbol="o", symbolSize=12, symbolBrush=None,
                                symbolPen=pg.mkPen("gray", width=2))
        self.aim = self.plot([], [], pen=pg.mkPen("#1e88e5", width=2, style=Qt.DashLine))
        self.turret = self.plot([0], [0], pen=None, symbol="t", symbolSize=16, symbolBrush=ACCENT)
        self.zone_mm = 3000
        self.zone_deg = 45

    def set_zone(self, max_mm, half_angle, fit=False):
        """fit: frame the view on the zone (with a margin) instead of the whole radar range."""
        self.zone_mm, self.zone_deg = max_mm, half_angle
        if fit:
            side = max_mm * max(0.5, math.sin(math.radians(half_angle))) * 1.25
            # One call: with the aspect locked, the view widens one range so that both fit.
            self.getViewBox().setRange(xRange=(-side, side), yRange=(-0.05 * max_mm, max_mm * 1.15), padding=0)
        angle = math.radians(half_angle)
        xs = [0] + [max_mm * math.sin(a) for a in self.frange(-angle, angle, 40)] + [0]
        ys = [0] + [max_mm * math.cos(a) for a in self.frange(-angle, angle, 40)] + [0]
        self.zone.setData(xs, ys)

    @staticmethod
    def frange(start, end, steps):
        return [start + (end - start) * i / steps for i in range(steps + 1)]

    def set_targets(self, points, aim_deg=None):
        """points: [(x, y, in_zone)]"""
        inside = [(x, y) for x, y, z in points if z]
        outside = [(x, y) for x, y, z in points if not z]
        self.targets.setData([p[0] for p in inside], [p[1] for p in inside])
        self.others.setData([p[0] for p in outside], [p[1] for p in outside])
        if aim_deg is None:
            self.aim.setData([], [])
        else:
            a = math.radians(aim_deg)
            self.aim.setData([0, self.zone_mm * 1.2 * math.sin(a)], [0, self.zone_mm * 1.2 * math.cos(a)])


def read_recording(path):
    """Parse the entire recording before replacing any graph."""
    fields = ("time", "hallLeft", "hallRight", "heapKb", "imuX", "imuY", "imuZ", "targets", "framesPerS")
    rows = []
    with open(path, newline="", encoding="utf-8-sig") as file:
        reader = csv.DictReader(file, strict=True)
        for row in reader:
            for key in fields:
                try:
                    row[key] = float(row[key])
                    if not math.isfinite(row[key]):
                        raise ValueError
                except (KeyError, ValueError, TypeError):
                    raise ValueError(f"line {reader.line_num}, missing or invalid {key}") from None
            rows.append((row["time"], row))
    if not rows:
        raise ValueError("no data rows")
    return rows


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
        for name in names:
            points = [(t - end, values[name]) for t, values in rows if name in values]
            self.curves[name].setData([p[0] for p in points], [p[1] for p in points])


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


def tint_mask(mask, color, size, ratio):
    """An alpha mask scaled to size (device pixels) and filled with the colour, as a HiDPI pixmap."""
    image = mask.scaled(size[0], size[1], Qt.KeepAspectRatio, Qt.SmoothTransformation)
    image = image.convertToFormat(QImage.Format_ARGB32_Premultiplied)
    painter = QPainter(image)
    painter.setCompositionMode(QPainter.CompositionMode_SourceIn)
    painter.fillRect(image.rect(), color)
    painter.end()
    pixmap = QPixmap.fromImage(image)
    pixmap.setDevicePixelRatio(ratio)
    return pixmap


def draw_glow(painter, centre, radius, color, alpha):
    """A soft disc: the colour at `alpha` up to 40 % of the radius, fading out at the edge."""
    start, end = QColor(color), QColor(color)
    start.setAlphaF(max(0.0, min(1.0, alpha)))
    end.setAlphaF(0.0)
    gradient = QRadialGradient(centre, radius)
    gradient.setColorAt(0.0, start)
    gradient.setColorAt(0.4, start)
    gradient.setColorAt(1.0, end)
    painter.setPen(Qt.NoPen)
    painter.setBrush(gradient)
    painter.drawEllipse(centre, radius, radius)


class TurretPicture(QWidget):
    """X-ray line drawing of the turret (Fusion model), tinted with the theme text colour.

    Two alpha masks per pose in assets/: the outline (visible edges) and the inside (every
    component in thin lines), drawn fainter. The wings fade between the closed and open poses
    as the status reports them, the eye glows orange when idle and pulses red when a target is
    in the zone, and the whole picture dims while the turret is offline."""

    def __init__(self):
        super().__init__()
        self.masks = {(kind, layer): QImage(os.path.join(ASSETS, f"turret_{kind}_{layer}.png"))
                      for kind in ("closed", "open") for layer in ("outline", "inner")}
        self.available = not any(mask.isNull() for mask in self.masks.values())
        self.cache = {}
        self.open_now = 0.0     # 0 closed .. 1 open, animated
        self.open_goal = 0.0
        self.online = False
        self.alert = False
        self.phase = 0.0
        self.title, self.detail = "offline", ""
        self.timer = QTimer(self)
        self.timer.setInterval(40)
        self.timer.timeout.connect(self.animate)
        self.setMinimumSize(170, 300)
        self.setSizePolicy(QSizePolicy.Preferred, QSizePolicy.Expanding)
        if not self.available:
            self.hide()

    def sizeHint(self):
        return QSize(290, 600)

    def set_state(self, online, wings_open=None, alert=False):
        changed = online != self.online or alert != self.alert
        self.online, self.alert = online, alert
        if wings_open is not None:
            self.open_goal = 1.0 if wings_open else 0.0
        if self.open_now != self.open_goal or self.alert:
            self.timer.start()
        if changed:
            self.update()

    def animate(self):
        step = 0.08
        if self.open_now < self.open_goal:
            self.open_now = min(self.open_goal, self.open_now + step)
        elif self.open_now > self.open_goal:
            self.open_now = max(self.open_goal, self.open_now - step)
        self.phase = (self.phase + 0.04 * 2 * math.pi / 1.2) % (2 * math.pi)  # 1.2 s pulse
        if self.open_now == self.open_goal and not self.alert:
            self.timer.stop()
        self.update()

    def picture_rect(self):
        """Top-aligned, leaving room for the caption under the feet."""
        mask = self.masks[("closed", "outline")]
        ratio = mask.width() / mask.height()
        room = self.height() - self.caption_height()
        height = max(10.0, min(room, self.width() / ratio))
        width = height * ratio
        return QRectF((self.width() - width) / 2, 0, width, height)

    def caption_height(self):
        return 2.4 * self.fontMetrics().height()

    def set_caption(self, title, detail):
        if (title, detail) != (self.title, self.detail):
            self.title, self.detail = title, detail
            self.update()

    def tinted(self, kind, color, rect):
        """The mask scaled to the rect (sharp on HiDPI) and filled with the colour, cached."""
        ratio = self.devicePixelRatioF()
        size = (round(rect.width() * ratio), round(rect.height() * ratio))
        key = (kind, color.rgba(), size)
        if key not in self.cache:
            if len(self.cache) > 16:
                self.cache.clear()
            self.cache[key] = tint_mask(self.masks[kind], color, size, ratio)
        return self.cache[key]

    def paintEvent(self, event):
        if not self.available:
            return
        painter = QPainter(self)
        painter.setRenderHint(QPainter.Antialiasing)
        painter.setRenderHint(QPainter.SmoothPixmapTransform)
        rect = self.picture_rect()
        color = self.palette().color(QPalette.WindowText)
        base = 1.0 if self.online else 0.35
        dark = self.palette().color(QPalette.Window).lightness() < 128
        inner_weight = 0.55 if dark else 0.38  # thin lines read darker on a light background
        for kind, weight in (("closed", 1.0 - self.open_now), ("open", self.open_now)):
            if weight > 0.001:
                painter.setOpacity(base * weight * inner_weight)
                painter.drawPixmap(rect.topLeft(), self.tinted((kind, "inner"), color, rect))
                painter.setOpacity(base * weight)
                painter.drawPixmap(rect.topLeft(), self.tinted((kind, "outline"), color, rect))
        # the eye: a coloured lens over the lines, with a halo
        if self.online:
            cx, cy, r = EYE
            centre = QPointF(rect.left() + cx * rect.width(), rect.top() + cy * rect.height())
            pulse = 0.5 + 0.5 * math.sin(self.phase) if self.alert else 0.6
            glow = QColor(BAD if self.alert else ACCENT)
            painter.setPen(Qt.NoPen)
            for radius, alpha in ((r * rect.height() * 2.4, 0.30 + 0.30 * pulse), (r * rect.height() * 0.9, 0.55 + 0.35 * pulse)):
                start, end = QColor(glow), QColor(glow)
                start.setAlphaF(alpha)
                end.setAlphaF(0.0)
                gradient = QRadialGradient(centre, radius)
                gradient.setColorAt(0.0, start)
                gradient.setColorAt(0.4, start)
                gradient.setColorAt(1.0, end)
                painter.setOpacity(1.0)
                painter.setBrush(gradient)
                painter.drawEllipse(centre, radius, radius)
        # caption: state in bold, then wings / targets in grey
        painter.setOpacity(1.0)
        line = self.fontMetrics().height()
        top = rect.bottom() + 0.3 * line
        font = painter.font()
        font.setBold(True)
        painter.setFont(font)
        painter.setPen(QColor(BAD) if self.alert else color if self.online else QColor("gray"))
        painter.drawText(QRectF(0, top, self.width(), line), Qt.AlignCenter, self.title)
        font.setBold(False)
        font.setPointSizeF(font.pointSizeF() * 0.9)
        painter.setFont(font)
        painter.setPen(QColor("gray"))
        painter.drawText(QRectF(0, top + line, self.width(), line), Qt.AlignCenter, self.detail)
        painter.end()


class TurretFront(QWidget):
    """Front view of the open turret (Fusion model, same line drawing as TurretPicture) with
    its four darts: a loaded dart is drawn in colour in the mouth of its tube, an empty tube as
    a grey ring. A shot flashes at the tubes; a click on a tube fires that dart (fire_dart)."""
    fire_dart = Signal(str, str)  # ("top" | "bottom", "left" | "right")

    def __init__(self):
        super().__init__()
        self.masks = {layer: QImage(os.path.join(ASSETS, f"turret_front_open_{layer}.png")) for layer in ("outline", "inner")}
        self.available = not any(mask.isNull() for mask in self.masks.values())
        self.cache = {}
        self.online = False
        self.alert = False
        self.enabled = True     # GunType darts
        self.loaded = {name: False for name in FRONT_DARTS}
        self.flashes = {}       # dart name -> time of the shot, while it flashes
        self.shot_at = {}       # dart name -> time of the last shot seen
        self.phase = 0.0
        self.title, self.detail = "offline", ""
        self.timer = QTimer(self)
        self.timer.setInterval(40)
        self.timer.timeout.connect(self.animate)
        self.setMinimumSize(200, 420)
        self.setSizePolicy(QSizePolicy.Preferred, QSizePolicy.Expanding)
        self.setMouseTracking(True)
        if not self.available:
            self.hide()

    def sizeHint(self):
        return QSize(260, 700)

    def set_state(self, online, alert=False, enabled=True, loaded=None):
        self.online, self.alert, self.enabled = online, alert, enabled
        if loaded is not None:
            self.loaded = {name: bool(loaded.get(name)) for name in FRONT_DARTS}
        if self.alert:
            self.timer.start()
        self.update()

    def set_caption(self, title, detail):
        self.title, self.detail = title, detail
        self.update()

    def flash(self, names):
        """Shots seen twice (the command answer, then the next status) flash once."""
        now = time.time()
        for name in names:
            if now - self.shot_at.get(name, 0) > 2.5:
                self.flashes[name] = now
            self.shot_at[name] = now
        if self.flashes:
            self.timer.start()

    def animate(self):
        now = time.time()
        self.flashes = {name: t for name, t in self.flashes.items() if now - t < FLASH_SECONDS}
        self.phase = (self.phase + 0.04 * 2 * math.pi / 1.2) % (2 * math.pi)
        if not self.flashes and not self.alert:
            self.timer.stop()
        self.update()

    def picture_rect(self):
        mask = self.masks["outline"]
        ratio = mask.width() / mask.height()
        room = self.height() - 2.4 * self.fontMetrics().height()
        height = max(10.0, min(room, self.width() / ratio))
        width = height * ratio
        return QRectF((self.width() - width) / 2, 0, width, height)

    def dart_at(self, name, rect):
        fx, fy = FRONT_DARTS[name]
        return QPointF(rect.left() + fx * rect.width(), rect.top() + fy * rect.height())

    def dart_under(self, position):
        rect = self.picture_rect()
        reach = max(10.0, 2.2 * FRONT_TUBE_R * rect.height())
        for name in FRONT_DARTS:
            delta = self.dart_at(name, rect) - QPointF(position)
            if math.hypot(delta.x(), delta.y()) <= reach:
                return name
        return None

    def mouseMoveEvent(self, event):
        name = self.dart_under(event.position()) if self.available else None
        self.setCursor(Qt.PointingHandCursor if name else Qt.ArrowCursor)
        if name:
            side, level = ("left", name[4:]) if name.startswith("left") else ("right", name[5:])
            self.setToolTip(f"click: fire the {level.lower()} dart of the {side} wing")
        else:
            self.setToolTip("")

    def mousePressEvent(self, event):
        name = self.dart_under(event.position()) if self.available else None
        if name and event.button() == Qt.LeftButton:
            side = "left" if name.startswith("left") else "right"
            self.fire_dart.emit("top" if name.endswith("Top") else "bottom", side)

    def paintEvent(self, event):
        if not self.available:
            return
        painter = QPainter(self)
        painter.setRenderHint(QPainter.Antialiasing)
        painter.setRenderHint(QPainter.SmoothPixmapTransform)
        rect = self.picture_rect()
        color = self.palette().color(QPalette.WindowText)
        base = 1.0 if self.online else 0.35
        dark = self.palette().color(QPalette.Window).lightness() < 128
        ratio = self.devicePixelRatioF()
        size = (round(rect.width() * ratio), round(rect.height() * ratio))
        for layer, weight in (("inner", 0.55 if dark else 0.38), ("outline", 1.0)):
            key = (layer, color.rgba(), size)
            if key not in self.cache:
                if len(self.cache) > 8:
                    self.cache.clear()
                self.cache[key] = tint_mask(self.masks[layer], color, size, ratio)
            painter.setOpacity(base * weight)
            painter.drawPixmap(rect.topLeft(), self.cache[key])
        painter.setOpacity(1.0)
        if self.online:
            cx, cy, r = FRONT_EYE
            centre = QPointF(rect.left() + cx * rect.width(), rect.top() + cy * rect.height())
            pulse = 0.5 + 0.5 * math.sin(self.phase) if self.alert else 0.6
            glow = BAD if self.alert else ACCENT
            draw_glow(painter, centre, r * rect.height() * 1.8, glow, 0.30 + 0.30 * pulse)
            draw_glow(painter, centre, r * rect.height() * 0.7, glow, 0.55 + 0.35 * pulse)
        # The darts: colour when loaded, a grey ring when the tube is empty; a shot flashes.
        tube = max(5.0, FRONT_TUBE_R * rect.height())
        now = time.time()
        for name in FRONT_DARTS:
            centre = self.dart_at(name, rect)
            loaded = self.loaded[name] and self.enabled
            painter.setOpacity(base)
            if loaded:
                draw_glow(painter, centre, tube * 2.2, DART_COLOR, 0.45)
                painter.setPen(QPen(QColor(DART_COLOR).darker(150), 1.2))
                painter.setBrush(QColor(DART_COLOR))
                painter.drawEllipse(centre, tube * 0.85, tube * 0.85)
            else:
                empty = QColor("gray")
                empty.setAlphaF(0.25)
                painter.setPen(QPen(QColor("gray"), 2.0, Qt.DashLine))
                painter.setBrush(empty)
                painter.drawEllipse(centre, tube, tube)
            shot = self.flashes.get(name)
            if shot is not None:
                age = (now - shot) / FLASH_SECONDS  # 0 .. 1
                painter.setOpacity(1.0)
                draw_glow(painter, centre, tube * (1.5 + 4.0 * age), "#fff3c4", 1.0 - age)
                painter.setPen(QPen(QColor(BAD), 2.0))
                painter.setBrush(Qt.NoBrush)
                painter.setOpacity(1.0 - age)
                painter.drawEllipse(centre, tube * (1.2 + 3.0 * age), tube * (1.2 + 3.0 * age))
        # Wing names under the guns (the turret's left is on the right of the picture).
        painter.setOpacity(1.0)
        painter.setPen(QColor("gray"))
        line = self.fontMetrics().height()
        below = rect.top() + FRONT_DARTS["leftBottom"][1] * rect.height() + tube + 0.4 * line
        for name, text in (("rightBottom", "right"), ("leftBottom", "left")):
            x = self.dart_at(name, rect).x()
            painter.drawText(QRectF(x - 40, below, 80, line), Qt.AlignCenter, text)
        # Caption: state in bold, then the darts.
        top = rect.bottom() + 0.3 * line
        font = painter.font()
        font.setBold(True)
        painter.setFont(font)
        painter.setPen(QColor(BAD) if self.alert else color if self.online else QColor("gray"))
        painter.drawText(QRectF(0, top, self.width(), line), Qt.AlignCenter, self.title)
        font.setBold(False)
        painter.setFont(font)
        painter.setPen(QColor("gray"))
        painter.drawText(QRectF(0, top + line, self.width(), line), Qt.AlignCenter, self.detail)
        painter.end()


# ---------------------------------------------------------------- main window

class HostField(QComboBox):
    """Editable: an address (192.168.4.1, portal-turret.local, 127.0.0.1:8080) or a
    COM port (USB cable). The list is refreshed each time it opens."""

    NETWORK = ["192.168.4.1", "portal-turret.local"]

    def __init__(self, current):
        super().__init__()
        self.setEditable(True)
        self.setMinimumWidth(230)
        self.refresh()
        self.setEditText(current)

    def refresh(self):
        text = self.currentText()
        self.clear()
        for device, description in list_serial_ports():
            self.addItem(device, device)
            self.setItemData(self.count() - 1, description, Qt.ToolTipRole)
        for host in self.NETWORK:
            self.addItem(host, host)
        self.setEditText(text)

    def showPopup(self):
        self.refresh()
        super().showPopup()

    def text(self):
        return self.currentText().strip()


def make_api(host, user, password):
    return SerialTurretApi(host) if is_serial_port(host) else TurretApi(host, user, password)


class MainWindow(QMainWindow):
    send_command = Signal(str)
    call = Signal(str, object)

    def __init__(self, host, user, password):
        super().__init__()
        self.setWindowTitle("Portal Turret")
        self.resize(1100, 760)
        self.api = make_api(host, user, password)
        self.meta = {"faults": {}, "axes": ["off", "+X", "-X", "+Y", "-Y", "+Z", "-Z"], "voices": [], "servos": [],
                     "categories": [], "text": {}}
        self.status_data = None
        self.settings_rows = []
        self.session_id = 0
        self._closing = False
        self.setting_inputs = {}
        self.captures = {}

        self.build_ui()
        self.start_worker()

    # ---------------------------------------------------------- worker wiring
    def start_worker(self):
        self.thread = QThread(self)
        self.poller = Poller(self.api)
        self.poller.moveToThread(self.thread)
        self.poller.status.connect(self.on_status)
        self.poller.meta.connect(self.on_meta)
        self.poller.log.connect(self.on_log)
        self.poller.screen.connect(self.on_screen)
        self.poller.error.connect(self.on_error)
        self.poller.connected.connect(self.on_connected)
        self.poller.answer.connect(self.on_answer)
        self.poller.snapshot.connect(self.on_snapshot)
        self.thread.finished.connect(self.worker_finished)
        self.send_command.connect(self.poller.command)
        self.call.connect(self.poller.call)
        self.thread.start()
        self.timer = QTimer(self)
        self.timer.timeout.connect(self.poller.tick)
        self.timer.start(1000)
        QTimer.singleShot(0, self.poller.tick)

    def closeEvent(self, event):
        if not self._closing:
            self._closing = True
            self.timer.stop()
            self.setEnabled(False)
            self.thread.quit()
        if self.thread.isRunning():
            event.ignore()
            self.statusBar().showMessage("Waiting for the current request to finish…")
            return
        if self.recording:
            self.recording[0].close()
            self.recording = None
        self.api.close()
        event.accept()

    @Slot()
    def worker_finished(self):
        if self._closing:
            self.thread.wait()  # finished has already been emitted
            self.close()

    def run(self, line):
        """A console command; the answer goes to the log tab and the status bar."""
        self.send_command.emit(line)

    # ---------------------------------------------------------- UI
    def build_ui(self):
        central = QWidget()
        self.setCentralWidget(central)
        root = QVBoxLayout(central)

        # Connection bar
        bar = QHBoxLayout()
        self.host_edit = HostField(self.api.host)
        self.user_edit = QLineEdit("Admin")
        self.password_edit = QLineEdit("1234")
        self.password_edit.setEchoMode(QLineEdit.Password)
        connect_button = QPushButton("Connect")
        connect_button.clicked.connect(self.reconnect)
        self.state_label = QLabel("…")
        self.state_label.setStyleSheet(f"padding: 2px 8px; border-radius: 8px; background: {ACCENT}; color: white")
        self.faults_label = QLabel("")
        self.faults_label.setStyleSheet(f"color: {BAD}")
        for widget in (QLabel("Turret (address or COM port)"), self.host_edit, QLabel("user"), self.user_edit, QLabel("password"),
                       self.password_edit, connect_button):
            bar.addWidget(widget)
        bar.addStretch()
        bar.addWidget(self.state_label)
        bar.addWidget(self.faults_label)
        root.addLayout(bar)

        self.tabs = QTabWidget()
        root.addWidget(self.tabs)
        self.tabs.addTab(self.build_status_tab(), "Status")
        self.tabs.addTab(self.build_fire_tab(), "Fire")
        self.tabs.addTab(self.build_graphs_tab(), "Graphs")
        self.tabs.addTab(self.build_settings_tab(), "Settings")
        self.tabs.addTab(self.build_calibration_tab(), "Calibration")
        self.tabs.addTab(self.build_tests_tab(), "Tests")
        self.tabs.addTab(self.build_voices_tab(), "Voices")
        self.tabs.addTab(self.build_screen_tab(), "Screen")
        self.tabs.addTab(self.build_log_tab(), "Log")
        self.tabs.addTab(self.build_maintenance_tab(), "Maintenance")
        self.tabs.currentChanged.connect(self.on_tab)

        self.setStatusBar(QStatusBar())
        self.statusBar().showMessage("connecting…")

    def group(self, title, layout):
        box = QGroupBox(title)
        box.setLayout(layout)
        return box

    def buttons_row(self, items):
        """[(label, command or callable)] -> a row of buttons."""
        row = QHBoxLayout()
        for label, action in items:
            button = QPushButton(label)
            if callable(action):
                button.clicked.connect(action)
            else:
                button.clicked.connect(lambda _=False, c=action: self.run(c))
            row.addWidget(button)
        row.addStretch()
        return row

    def build_status_tab(self):
        page = QWidget()
        outer = QHBoxLayout(page)
        self.turret_picture = TurretPicture()
        if self.turret_picture.available:
            outer.addWidget(self.turret_picture, 0)
        layout = QVBoxLayout()
        outer.addLayout(layout, 1)
        self.status_grid = KeyValueGrid([
            ("uptime", "Uptime"), ("reset", "Reset"), ("pwrflt", "PWR_FLT"), ("mode", "Mode"),
            ("loops", "Brownouts / loops"), ("efuse", "eFuse events"), ("radar", "Radar"), ("imu", "IMU"),
            ("hall", "Hall L / R"), ("wings", "Wings"), ("amp", "Amp"), ("wifi", "WiFi"),
            ("home", "Home network"), ("time", "Time"), ("heap", "Free heap"), ("cycles", "Cycles"),
            ("firmware", "Firmware"), ("servos", "Servos (µs, – = released)"), ("sleep", "Sleep"),
            ("script", "Scenario"), ("wear", "Servo wear (moves / hours attached)"), ("friend", "Friend mode"),
        ])
        layout.addWidget(self.group("Status", self.wrap(self.status_grid)))
        sleep = self.buttons_row([("Radar sleep now", "sleep radar"), ("Deep sleep now", "sleep deep"),
                                  ("Wake up", "sleep off")])
        layout.addWidget(self.group("Sleep", sleep))
        friend = self.buttons_row([("Friend for a while (greets instead of firing)", "friend"),
                                   ("Back to normal", "friend off")])
        layout.addWidget(self.group("Friend mode", friend))
        wifi = QVBoxLayout()
        self.wifi_label = QLabel("…")
        wifi.addWidget(self.wifi_label)
        row = QHBoxLayout()
        self.networks = QComboBox()
        self.networks.setMinimumWidth(220)
        self.networks.currentTextChanged.connect(lambda text: self.ssid_edit.setText(text.split(" (")[0]) if text else None)
        scan = QPushButton("Scan")
        scan.clicked.connect(self.scan_wifi)
        self.ssid_edit = QLineEdit()
        self.ssid_edit.setPlaceholderText("network name")
        self.sta_password = QLineEdit()
        self.sta_password.setPlaceholderText("password")
        self.sta_password.setEchoMode(QLineEdit.Password)
        join = QPushButton("Connect")
        join.clicked.connect(self.join_wifi)
        for widget in (scan, self.networks, self.ssid_edit, self.sta_password, join):
            row.addWidget(widget)
        wifi.addLayout(row)
        layout.addWidget(self.group("Home WiFi", wifi))
        layout.addStretch()
        return page

    def wrap(self, widget):
        layout = QVBoxLayout()
        layout.addWidget(widget)
        return layout

    def build_fire_tab(self):
        """The dart cannon (GunType darts), three columns: front view with the four darts;
        fire, reload and wing buttons; the radar."""
        page = QWidget()
        outer = QHBoxLayout(page)
        self.front_picture = TurretFront()
        self.front_picture.fire_dart.connect(lambda level, side: self.fire(level, side))
        if self.front_picture.available:
            outer.addWidget(self.front_picture, 3)
        layout = QVBoxLayout()
        outer.addLayout(layout, 4)

        self.darts_warning = QLabel("")
        self.darts_warning.setWordWrap(True)
        self.darts_warning.setStyleSheet(f"color: {BAD}")
        layout.addWidget(self.darts_warning)
        self.darts_type_button = QPushButton("Use the dart cannon (GunType = darts)")
        self.darts_type_button.clicked.connect(lambda: self.set_values({"GunType": "1"}))
        layout.addWidget(self.darts_type_button)

        # Fire: one row per dart level, one column per wing, laid out like the picture
        # (the turret's right wing on the left).
        grid = QGridLayout()
        grid.setHorizontalSpacing(6)
        for column, text in enumerate(("◀ right", "both", "left ▶"), start=1):
            caption = QLabel(text)
            caption.setAlignment(Qt.AlignCenter)
            caption.setStyleSheet("color: gray")
            grid.addWidget(caption, 0, column)
        for row, level in enumerate(("top", "bottom", "both"), start=1):
            grid.addWidget(QLabel({"top": "Top", "bottom": "Bottom", "both": "Both"}[level]), row, 0)
            for column, side in enumerate(("right", "both", "left"), start=1):
                button = QPushButton("Fire")
                button.setMinimumSize(78, 32)
                button.setToolTip(f"fire {level} {side}")
                if level == "both" and side == "both":
                    button.setText("Fire all")
                    button.setStyleSheet(f"font-weight: bold; color: {BAD}")
                button.clicked.connect(lambda _=False, l=level, s=side: self.fire(l, s))
                grid.addWidget(button, row, column)
        fire = QVBoxLayout()
        fire.addLayout(grid)
        self.fire_force = QCheckBox("force (wing closed: cannon on the bench)")
        fire.addWidget(self.fire_force)
        self.darts_label = QLabel("–")
        self.darts_label.setWordWrap(True)
        self.darts_label.setStyleSheet("font-weight: bold")
        fire.addWidget(self.darts_label)
        hint = QLabel("No sensor: a dart counts as gone once fired, and as loaded again after Reload. "
                      "Click a tube in the picture to fire that dart. Weak supply (debug mode): one wing at a time, "
                      "or Power full.")
        hint.setWordWrap(True)
        hint.setStyleSheet("color: gray; font-size: 11px")
        fire.addWidget(hint)
        layout.addWidget(self.group("Fire", fire))

        reload = QGridLayout()
        for column, (label, command) in enumerate((("Reload all", "reload"), ("Right wing", "reload right"),
                                                   ("Left wing", "reload left"))):
            button = QPushButton(label)
            button.clicked.connect(lambda _=False, c=command: self.run(c))
            reload.addWidget(button, 0, column)
        layout.addWidget(self.group("Reload (after loading the darts by hand)", reload))
        wings = QGridLayout()
        for i, (label, command) in enumerate((("Open wings", "wings open"), ("Close wings", "wings close"),
                                              ("Power full", "power full"), ("Back to Idle", "resume"))):
            button = QPushButton(label)
            button.clicked.connect(lambda _=False, c=command: self.run(c))
            wings.addWidget(button, i // 2, i % 2)
        layout.addWidget(self.group("Wings and power", wings))
        layout.addStretch()

        radar = QVBoxLayout()
        self.fire_radar = RadarView()
        self.fire_radar.setMinimumSize(240, 240)
        self.fire_radar.set_zone(3000, 45, fit=True)  # firmware defaults until the settings are read
        radar.addWidget(self.fire_radar, 1)
        self.fire_radar_label = QLabel("–")
        self.fire_radar_label.setWordWrap(True)
        radar.addWidget(self.fire_radar_label)
        for label, command in (("Simulate a target ahead (1.5 m)", "radar sim 0 1500"),
                               ("Stop the simulation", "radar sim off")):
            button = QPushButton(label)
            button.clicked.connect(lambda _=False, c=command: self.run(c))
            radar.addWidget(button)
        outer.addWidget(self.group("Radar", radar), 4)
        return page

    def fire(self, level, side):
        line = f"fire {level} {side}" + (" force" if self.fire_force.isChecked() else "")
        if level == "both" and side == "both" and not self.confirm("Fire all four darts?"):
            return
        self.run(line)

    def update_fire_tab(self, st, in_zone, alert):
        darts = st.get("darts")
        wings = st["wings"]
        open_text = "wings open" if wings["leftOpen"] and wings["rightOpen"] else \
            "left wing open" if wings["leftOpen"] else "right wing open" if wings["rightOpen"] else "wings closed"
        if darts is None:
            self.darts_warning.setText("This firmware has no dart cannon (no \"darts\" in /api/status): update it.")
            self.darts_type_button.hide()
            self.front_picture.set_state(True, alert, enabled=False)
            self.front_picture.set_caption(st["state"], open_text)
            return
        loaded = darts.get("loaded", {})
        count = sum(1 for name in FRONT_DARTS if loaded.get(name))
        # A dart that went from loaded to gone was fired (here or by a script): flash it.
        previous = getattr(self, "last_loaded", None)
        if previous is not None:
            self.front_picture.flash([n for n in FRONT_DARTS if previous.get(n) and not loaded.get(n)])
        self.last_loaded = dict(loaded)
        enabled = bool(darts.get("enabled"))
        self.darts_warning.setText("" if enabled else "The guns are set to barrels (GunType): the fire buttons are refused.")
        self.darts_type_button.setVisible(not enabled)
        self.darts_label.setText(f"Loaded {count}/4 · fired in all {darts.get('fired', 0)} · {open_text}"
                                 + (" · shot in progress" if any(darts.get("firing", [])) else ""))
        self.front_picture.set_state(True, alert, enabled=enabled, loaded=loaded)
        self.front_picture.set_caption(st["state"], f"{count}/4 darts · {open_text}")
        targets = self.targets_from(st)
        aim = st.get("aim", {})
        self.fire_radar.set_targets(targets, aim.get("deg") if aim.get("on") else None)
        if targets:
            x, y, _ = min(targets, key=lambda t: math.hypot(t[0], t[1]))
            self.fire_radar_label.setText(f"{len(targets)} target(s), {in_zone} in the zone · nearest "
                                          f"{math.hypot(x, y) / 1000:.1f} m at {math.degrees(math.atan2(x, y)):+.0f}°")
        else:
            radar = st["radar"]
            self.fire_radar_label.setText("no target" if radar["alive"] else "radar silent")

    def on_fire_answer(self, text):
        """The answer of a fire command ("fire top left. darts ..."): flash the darts it released,
        even an empty tube. A refusal flashes nothing."""
        for line in text.splitlines():
            words = line.split()
            if len(words) < 3 or words[0] != "fire" or words[1] not in ("top", "bottom", "both"):
                continue
            side = words[2].rstrip(".")
            self.front_picture.flash([f"{s}{l}" for s in ("left", "right") if side in (s, "both")
                                      for l in ("Top", "Bottom") if words[1] in (l.lower(), "both")])

    def build_graphs_tab(self):
        page = QWidget()
        grid = QGridLayout(page)
        self.radar_view = RadarView()
        self.hall_plot = TimeSeries("Hall sensors", "ADC", ["left", "right"], [ACCENT, "#1e88e5"], (0, 4095))
        self.heap_plot = TimeSeries("Free heap", "kB", ["heap"], [OK])
        self.imu_plot = TimeSeries("IMU gravity", "m/s²", ["x", "y", "z"], [BAD, OK, "#1e88e5"], (-11, 11))
        self.targets_plot = TimeSeries("Radar", "count", ["targets", "frames/s"], [ACCENT, "gray"])
        grid.addWidget(self.group("Radar top view", self.wrap(self.radar_view)), 0, 0, 2, 1)
        grid.addWidget(self.hall_plot, 0, 1)
        grid.addWidget(self.imu_plot, 1, 1)
        grid.addWidget(self.heap_plot, 2, 0)
        grid.addWidget(self.targets_plot, 2, 1)
        # Presence clock: firing cycles per hour of the day, from the history CSV.
        self.presence_plot = pg.PlotWidget(title="Presence (cycles per hour of the day, from the history)")
        self.presence_plot.setLabel("bottom", "hour")
        self.presence_plot.setLabel("left", "cycles")
        self.presence_plot.setXRange(-0.5, 23.5)
        self.presence_bars = pg.BarGraphItem(x=list(range(24)), height=[0] * 24, width=0.8, brush=ACCENT)
        self.presence_plot.addItem(self.presence_bars)
        grid.addWidget(self.presence_plot, 3, 0)
        # Session recorder: the status at 1 Hz into a CSV, and replay of such a file.
        recorder = QVBoxLayout()
        self.record_button = QPushButton("Record session…")
        self.record_button.clicked.connect(self.toggle_recording)
        replay = QPushButton("Replay a recording…")
        replay.clicked.connect(self.replay_recording)
        presence = QPushButton("Refresh presence")
        presence.clicked.connect(lambda: self.call.emit("history", None))
        self.record_label = QLabel("not recording")
        for widget in (self.record_button, replay, presence, self.record_label):
            recorder.addWidget(widget)
        recorder.addStretch()
        grid.addWidget(self.group("Recorder", recorder), 3, 1)
        grid.setColumnStretch(0, 1)
        grid.setColumnStretch(1, 1)
        self.last_frames = None
        self.recording = None  # (file, csv writer) while recording
        self.record_rows = 0
        return page

    RECORD_FIELDS = ["time", "state", "hallLeft", "hallRight", "heapKb", "targets", "framesPerS", "imuX", "imuY",
                     "imuZ", "pwrFlt", "faults", "targetsXY"]

    def toggle_recording(self):
        if self.recording:
            self.recording[0].close()
            self.recording = None
            self.record_button.setText("Record session…")
            self.statusBar().showMessage(f"recording stopped ({self.record_rows} rows)")
            return
        path, _ = QFileDialog.getSaveFileName(self, "Record the session", "turret-session.csv", "CSV (*.csv)")
        if not path:
            return
        file = open(path, "w", newline="", encoding="utf-8")
        writer = csv.writer(file)
        writer.writerow(self.RECORD_FIELDS)
        self.recording = (file, writer)
        self.record_rows = 0
        self.record_button.setText("Stop recording")
        self.record_label.setText("recording to " + os.path.basename(path))

    def record_status(self, st, now, rate):
        if not self.recording:
            return
        hall, imu, radar = st["hall"], st["imu"], st["radar"]
        gx, gy, gz = imu.get("gravity", [0, 0, 0])
        xy = ";".join(f"{t['x']}/{t['y']}" for t in radar.get("list", []))
        self.recording[1].writerow([f"{now:.1f}", st["state"], hall["left"], hall["right"], st["freeHeap"] // 1024,
                                    radar["targets"], rate, gx, gy, gz, int(st["pwrFlt"]),
                                    " ".join(str(f) for f in st.get("faults", [])), xy])
        self.record_rows += 1
        if self.record_rows % 10 == 0:
            self.recording[0].flush()
            self.record_label.setText(f"recording: {self.record_rows} rows")

    def replay_recording(self):
        path, _ = QFileDialog.getOpenFileName(self, "Recording to replay", "", "CSV (*.csv)")
        if not path:
            return
        try:
            rows = read_recording(path)
        except (OSError, ValueError, csv.Error) as error:
            self.statusBar().showMessage(f"Cannot replay: {error}")
            return
        self.hall_plot.replay([(t, {"left": r["hallLeft"], "right": r["hallRight"]}) for t, r in rows],
                              ["left", "right"])
        self.heap_plot.replay([(t, {"heap": r["heapKb"]}) for t, r in rows], ["heap"])
        self.imu_plot.replay([(t, {"x": r["imuX"], "y": r["imuY"], "z": r["imuZ"]}) for t, r in rows],
                             ["x", "y", "z"])
        self.targets_plot.replay([(t, {"targets": r["targets"], "frames/s": r["framesPerS"]}) for t, r in rows],
                                 ["targets", "frames/s"])
        self.replaying_until = time.time() + 60  # the live data takes over again after a minute
        self.statusBar().showMessage(f"replaying {len(rows)} rows of {os.path.basename(path)} (live data resumes in 60 s)")

    def update_presence(self, csv_text):
        counts = [0] * 24
        for row in csv.DictReader(csv_text.splitlines()):
            when = row.get("time", "")
            try:
                counts[datetime.datetime.strptime(when, "%Y-%m-%d %H:%M:%S").hour] += 1
            except ValueError:
                continue
        self.presence_bars.setOpts(height=counts)

    def build_settings_tab(self):
        page = QWidget()
        layout = QVBoxLayout(page)
        profiles = QHBoxLayout()
        self.profiles_combo = QComboBox()
        load = QPushButton("Load")
        load.clicked.connect(lambda: self.run("profile load " + self.profiles_combo.currentText())
                             if self.profiles_combo.currentText() else None)
        delete = QPushButton("Delete")
        delete.clicked.connect(self.delete_profile)
        self.profile_name = QLineEdit()
        self.profile_name.setPlaceholderText("name (letters, digits, - _)")
        save = QPushButton("Save current settings as")
        save.clicked.connect(self.save_profile)
        for widget in (QLabel("Profile"), self.profiles_combo, load, delete, save, self.profile_name):
            profiles.addWidget(widget)
        profiles.addStretch()
        layout.addWidget(self.group("Settings profiles on the turret (every setting but the passwords)", profiles))
        self.settings_area = QScrollArea()
        self.settings_area.setWidgetResizable(True)
        self.settings_body = QWidget()
        self.settings_layout = QVBoxLayout(self.settings_body)
        self.settings_area.setWidget(self.settings_body)
        layout.addWidget(self.settings_area)
        return page

    def save_profile(self):
        name = self.profile_name.text().strip()
        if not name or not all(c.isalnum() or c in "-_" for c in name) or len(name) > 24:
            self.statusBar().showMessage("profile name: letters, digits, - and _ (24 at most)")
            return
        self.run("profile save " + name)
        QTimer.singleShot(800, lambda: self.call.emit("profiles", None))

    def delete_profile(self):
        name = self.profiles_combo.currentText()
        if name and self.confirm(f"Delete the profile {name}?"):
            self.run("profile delete " + name)
            QTimer.singleShot(800, lambda: self.call.emit("profiles", None))

    def build_calibration_tab(self):
        page = QWidget()
        layout = QVBoxLayout(page)
        hall = QVBoxLayout()
        self.hall_live = QLabel("left – / right –")
        hall.addWidget(self.hall_live)
        hall.addLayout(self.buttons_row([
            ("Left open", lambda: self.capture("L", "open")), ("Left closed", lambda: self.capture("L", "closed")),
            ("Right open", lambda: self.capture("R", "open")), ("Right closed", lambda: self.capture("R", "closed")),
        ]))
        self.captures_label = QLabel("")
        hall.addWidget(self.captures_label)
        hall.addLayout(self.buttons_row([("Compute and save thresholds", self.save_hall),
                                         ("Automatic: left wing", "cal hall auto left"),
                                         ("Automatic: right wing", "cal hall auto right")]))
        hall.addWidget(QLabel("Move each wing by hand (or with Tests), capture both positions, then save; or let "
                              "the wing run to both ends by itself (automatic, test mode)."))
        layout.addWidget(self.group("Hall sensors", hall))
        imu = QVBoxLayout()
        self.axis_label = QLabel("dominant axis – · setting –")
        imu.addWidget(self.axis_label)
        imu.addLayout(self.buttons_row([("The turret stands upright: capture", "cal imu"),
                                        ("Disable the check", lambda: self.set_values({"ImuUpAxis": "0"}))]))
        layout.addWidget(self.group("IMU", imu))
        trims = QFormLayout()
        self.trim_sliders = {}
        for side in ("left", "right"):
            slider = QSlider(Qt.Horizontal)
            slider.setRange(-200, 200)
            slider.setSingleStep(5)
            value = QLabel("0 µs")
            slider.valueChanged.connect(lambda v, l=value: l.setText(f"{v} µs"))
            slider.sliderReleased.connect(lambda s=side, sl=slider: self.run(f"trim {s} {sl.value()}"))
            row = QHBoxLayout()
            row.addWidget(slider)
            row.addWidget(value)
            trims.addRow(side.capitalize(), row)
            self.trim_sliders[side] = slider
        save = QPushButton("Save trims")
        save.clicked.connect(lambda: self.set_values({"WingTrimL": str(self.trim_sliders["left"].value()),
                                                      "WingTrimR": str(self.trim_sliders["right"].value())}))
        trims.addRow("", save)
        layout.addWidget(self.group("Wing trims (the wing runs at its stop point for 2 s on release)", trims))
        aim = self.buttons_row([("aim (report)", "aim"), ("aim test (turns 20°, sets AimZInvert)", "aim test")])
        layout.addWidget(self.group("Aiming", aim))
        layout.addStretch()
        return page

    def build_tests_tab(self):
        page = QWidget()
        layout = QVBoxLayout(page)
        layout.addWidget(QLabel("Tests stop the state machine (Manual). “Resume” homes and returns to Idle. "
                                "Answers are in the Log tab."))
        mech = QVBoxLayout()
        mech.addLayout(self.buttons_row([("Wings open", "wings open"), ("Wings close", "wings close"),
                                         ("Guns out", "guns extend"), ("Guns in", "guns retract"),
                                         ("Servos off", "servos off")]))
        servo = QHBoxLayout()
        self.servo_combo = QComboBox()
        self.servo_value = QSpinBox()
        self.servo_value.setRange(0, 2400)
        self.servo_value.setValue(90)
        send = QPushButton("Send")
        send.clicked.connect(lambda: self.run(f"servo {self.servo_combo.currentData()} {self.servo_value.value()}"))
        off = QPushButton("Off")
        off.clicked.connect(lambda: self.run(f"servo {self.servo_combo.currentData()} off"))
        for widget in (QLabel("Servo"), self.servo_combo, self.servo_value, send, off):
            servo.addWidget(widget)
        servo.addStretch()
        mech.addLayout(servo)
        mech.addLayout(self.buttons_row([("Demo cycle", "demo"), ("Resume", "resume"), ("Power full (3 A)", "power full"),
                                         ("Power limited", "power limited")]))
        layout.addWidget(self.group("Mechanics", mech))

        audio = QVBoxLayout()
        audio.addLayout(self.buttons_row([("Tone 1 kHz", "tone 1000 500"), ("Gunshot", "shot"), ("Mute / unmute", "mute"),
                                          ("9 dB", "gain 9"), ("12 dB", "gain 12"), ("15 dB", "gain 15")]))
        voice = QHBoxLayout()
        self.voice_combo = QComboBox()
        play = QPushButton("Play voice")
        play.clicked.connect(lambda: self.run("voice " + self.voice_combo.currentText()))
        for widget in (QLabel("Voice"), self.voice_combo, play):
            voice.addWidget(widget)
        voice.addStretch()
        audio.addLayout(voice)
        layout.addWidget(self.group("Audio", audio))

        leds = self.buttons_row([("Red", "led all FF0000"), ("Green", "led all 00FF00"), ("Blue", "led all 0000FF"),
                                 ("White", "led all FFFFFF"), ("Rainbow", "led rainbow"), ("Normal", "led off")])
        layout.addWidget(self.group("LEDs", leds))

        radar = QHBoxLayout()
        self.sim_x = QSpinBox()
        self.sim_x.setRange(-8000, 8000)
        self.sim_x.setSingleStep(100)
        self.sim_y = QSpinBox()
        self.sim_y.setRange(0, 8000)
        self.sim_y.setSingleStep(100)
        self.sim_y.setValue(2000)
        simulate = QPushButton("Simulate target")
        simulate.clicked.connect(lambda: self.run(f"radar sim {self.sim_x.value()} {self.sim_y.value()}"))
        for widget in (QLabel("x"), self.sim_x, QLabel("mm   y"), self.sim_y, QLabel("mm"), simulate):
            radar.addWidget(widget)
        radar.addLayout(self.buttons_row([("Stop simulation", "radar sim off"), ("Raw bytes (5 s)", "radar raw on"),
                                          ("Radar report", "radar")]))
        layout.addWidget(self.group("Radar simulation (the firing cycle without a radar)", radar))

        scripts = QHBoxLayout()
        self.scripts_combo = QComboBox()
        run_script = QPushButton("Run")
        run_script.clicked.connect(lambda: self.run("script run " + self.scripts_combo.currentText())
                                   if self.scripts_combo.currentText() else None)
        for widget in (QLabel("Scenario"), self.scripts_combo, run_script):
            scripts.addWidget(widget)
        scripts.addLayout(self.buttons_row([("Stop", "script stop"), ("Refresh list", lambda: self.call.emit("scripts", None)),
                                            ("Edit", self.edit_script), ("Delete", self.delete_script)]))
        editor = QVBoxLayout()
        editor.addLayout(scripts)
        self.script_editor = QTextEdit()
        self.script_editor.setPlaceholderText("# one console command per line\nled all 00FF00\nwait 500\nled off\ndemo")
        self.script_editor.setMaximumHeight(140)
        self.script_editor.setFont(QFont("Consolas, Menlo, monospace", 10))
        editor.addWidget(self.script_editor)
        save_row = QHBoxLayout()
        self.script_name = QLineEdit()
        self.script_name.setPlaceholderText("name (letters, digits, - _)")
        save_script = QPushButton("Save to the turret")
        save_script.clicked.connect(self.save_script)
        for widget in (QLabel("Save as"), self.script_name, save_script):
            save_row.addWidget(widget)
        save_row.addStretch()
        editor.addLayout(save_row)
        layout.addWidget(self.group("Scenarios (/scripts/<name>.txt on LittleFS): run, edit, save", editor))

        misc = QVBoxLayout()
        misc.addLayout(self.buttons_row([("I2C scan", "scan"), ("IMU", "imu"), ("Hall", "hall"), ("Inputs", "inputs"),
                                         ("Self-test quick", "selftest quick"), ("Self-test full", self.selftest_full),
                                         ("Self-test report", "selftest report")]))
        command = QHBoxLayout()
        self.command_edit = QLineEdit()
        self.command_edit.setPlaceholderText("console command (help)")
        self.command_edit.returnPressed.connect(self.send_typed)
        run_button = QPushButton("Run")
        run_button.clicked.connect(self.send_typed)
        self.help_combo = QComboBox()
        self.help_combo.addItem("help: all", "")
        help_button = QPushButton("Help")
        help_button.clicked.connect(lambda: (self.run(("help " + (self.help_combo.currentData() or "")).strip()),
                                             self.tabs.setCurrentIndex(6)))
        for widget in (self.command_edit, run_button, self.help_combo, help_button):
            command.addWidget(widget)
        misc.addLayout(command)
        layout.addWidget(self.group("Console", misc))
        layout.addStretch()
        return page

    def build_voices_tab(self):
        page = QWidget()
        layout = QVBoxLayout(page)
        layout.addWidget(QLabel("Voice lines on the turret (LittleFS), one folder per situation. Select a file to "
                                "listen to it (opens your player) or delete it; upload an MP3 into a folder."))
        self.voices_tree = QTreeWidget()
        self.voices_tree.setHeaderLabels(["Folder / file", "Size"])
        self.voices_tree.setColumnWidth(0, 360)
        layout.addWidget(self.voices_tree)
        row = QHBoxLayout()
        self.voice_folder_combo = QComboBox()
        for label, action in (("Refresh", lambda: self.call.emit("voices", None)), ("Listen", self.play_voice_file),
                              ("Delete", self.delete_voice_file)):
            button = QPushButton(label)
            button.clicked.connect(action)
            row.addWidget(button)
        upload = QPushButton("Upload MP3 into…")
        upload.clicked.connect(self.upload_voice_file)
        row.addWidget(upload)
        row.addWidget(self.voice_folder_combo)
        rescan = QPushButton("voice rescan")
        rescan.clicked.connect(lambda: self.run("voice rescan"))
        row.addWidget(rescan)
        row.addStretch()
        layout.addLayout(row)
        self.voices_space = QLabel("")
        layout.addWidget(self.voices_space)
        return page

    def save_screenshot(self):
        path, _ = QFileDialog.getSaveFileName(self, "Save the screen", "turret-screen.png", "PNG (*.png)")
        if path:
            self.screen_view.grab().save(path, "PNG")
            self.statusBar().showMessage("screen saved to " + path)

    def selected_voice_path(self):
        item = self.voices_tree.currentItem()
        return item.data(0, Qt.UserRole) if item else None

    def play_voice_file(self):
        path = self.selected_voice_path()
        if path:
            self.call.emit("voiceplay", path)

    def delete_voice_file(self):
        path = self.selected_voice_path()
        if path and self.confirm(f"Delete {path} from the turret?"):
            self.call.emit("voicedelete", path)

    def upload_voice_file(self):
        folder = self.voice_folder_combo.currentData()
        if not folder:
            return
        path, _ = QFileDialog.getOpenFileName(self, "MP3 to upload into " + folder, "", "MP3 (*.mp3)")
        if path:
            self.statusBar().showMessage("uploading " + os.path.basename(path))
            self.call.emit("voiceupload", (folder, path))

    def render_voices(self, voices):
        self.voices_tree.clear()
        self.voice_folder_combo.clear()
        for folder in voices.get("folders", []):
            top = QTreeWidgetItem([f"{folder['voice']}  ({folder['folder']})", f"{len(folder['files'])} file(s)"])
            top.setData(0, Qt.UserRole, None)
            for file in folder["files"]:
                item = QTreeWidgetItem([file["name"], f"{file['size'] // 1024} kB"])
                item.setData(0, Qt.UserRole, folder["folder"] + "/" + file["name"])
                top.addChild(item)
            self.voices_tree.addTopLevelItem(top)
            top.setExpanded(True)
            self.voice_folder_combo.addItem(folder["voice"], folder["folder"])
        used, total = voices.get("used", 0), voices.get("total", 0)
        self.voices_space.setText(f"LittleFS: {used // 1024} kB used of {total // 1024} kB" if total else "")

    def edit_script(self):
        name = self.scripts_combo.currentText()
        if name:
            self.script_name.setText(name)
            self.call.emit("scripttext", name)

    def save_script(self):
        name = self.script_name.text().strip()
        if not name or not all(c.isalnum() or c in "-_" for c in name) or len(name) > 24:
            self.statusBar().showMessage("scenario name: letters, digits, - and _ (24 at most)")
            return
        self.call.emit("scriptsave", (name, self.script_editor.toPlainText()))
        self.statusBar().showMessage("saving scenario " + name)

    def delete_script(self):
        name = self.scripts_combo.currentText()
        if name and self.confirm(f"Delete the scenario {name} from the turret?"):
            self.call.emit("scriptdelete", name)

    def build_screen_tab(self):
        page = QWidget()
        layout = QHBoxLayout(page)
        self.screen_view = ScreenView()
        layout.addWidget(self.screen_view)
        keys = QVBoxLayout()
        shot = QPushButton("Save screenshot (PNG)…")
        shot.clicked.connect(self.save_screenshot)
        keys.addWidget(shot)
        for label, key in (("↺ Turn", "ccw"), ("Turn ↻", "cw"), ("Push", "push"), ("Push held", "hold"),
                           ("A", "a"), ("A long", "al"), ("B", "b"), ("B long", "bl")):
            button = QPushButton(label)
            button.clicked.connect(lambda _=False, k=key: self.run("key " + k))
            keys.addWidget(button)
        self.screen_info = QLabel("")
        keys.addWidget(self.screen_info)
        keys.addStretch()
        layout.addLayout(keys)
        layout.addStretch()
        return page

    def build_log_tab(self):
        page = QWidget()
        layout = QVBoxLayout(page)
        row = QHBoxLayout()
        self.log_auto = QCheckBox("auto refresh")
        self.log_auto.setChecked(True)
        refresh = QPushButton("Refresh")
        refresh.clicked.connect(lambda: self.call.emit("log", None))
        clear = QPushButton("Clear view")
        clear.clicked.connect(lambda: self.log_view.clear())
        row.addWidget(self.log_auto)
        row.addWidget(refresh)
        row.addWidget(clear)
        row.addStretch()
        layout.addLayout(row)
        self.log_view = QPlainTextEdit()
        self.log_view.setReadOnly(True)
        self.log_view.setFont(QFont("Consolas, Menlo, monospace", 10))
        layout.addWidget(self.log_view)
        return page

    def build_maintenance_tab(self):
        page = QWidget()
        layout = QVBoxLayout(page)
        fw = QHBoxLayout()
        self.firmware_label = QLabel("no file")
        choose = QPushButton("Choose firmware.bin…")
        choose.clicked.connect(self.choose_firmware)
        upload = QPushButton("Upload (the turret stops and reboots)")
        upload.clicked.connect(self.upload_firmware)
        for widget in (choose, self.firmware_label, upload):
            fw.addWidget(widget)
        fw.addStretch()
        layout.addWidget(self.group("Firmware update (file)", fw))
        update = QVBoxLayout()
        update.addWidget(QLabel("Disabled until release signatures can be verified."))
        layout.addWidget(self.group("Update from GitHub", update))
        history = QVBoxLayout()
        self.history_label = QLabel("")
        history.addWidget(self.history_label)
        history.addLayout(self.buttons_row([("Show history", lambda: self.call.emit("history", None)),
                                            ("Save CSV…", self.save_history), ("Last cycles (console)", "history")]))
        self.history_view = QPlainTextEdit()
        self.history_view.setReadOnly(True)
        self.history_view.setMaximumHeight(160)
        history.addWidget(self.history_view)
        layout.addWidget(self.group("Cycle history", history))
        faults = QVBoxLayout()
        faults.addLayout(self.buttons_row([("Show fault log", lambda: self.call.emit("faults", None)),
                                           ("Active faults (console)", "faults")]))
        self.faults_view = QPlainTextEdit()
        self.faults_view.setReadOnly(True)
        self.faults_view.setMaximumHeight(120)
        faults.addWidget(self.faults_view)
        layout.addWidget(self.group("Fault log (every fault that appeared, with the time)", faults))
        crash = QVBoxLayout()
        self.crash_label = QLabel("–")
        crash.addWidget(self.crash_label)
        crash.addLayout(self.buttons_row([("Log of the previous run", lambda: self.call.emit("crashlog", None)),
                                          ("Download core dump…", self.save_coredump),
                                          ("Erase core dump", self.erase_coredump)]))
        self.crash_view = QPlainTextEdit()
        self.crash_view.setReadOnly(True)
        self.crash_view.setMaximumHeight(140)
        crash.addWidget(self.crash_view)
        layout.addWidget(self.group("Crash report", crash))
        system = self.buttons_row([("Reboot", self.reboot), ("Reset all settings", self.factory_reset),
                                   ("Export settings…", self.export_settings), ("Import settings…", self.import_settings)])
        layout.addWidget(self.group("System", system))
        layout.addStretch()
        return page

    # ---------------------------------------------------------- actions
    def reconnect(self):
        self.session_id += 1
        self.settings_rows = []
        self.clear_settings()
        host = self.host_edit.text()
        if is_serial_port(host) != isinstance(self.api, SerialTurretApi):
            # WiFi <-> COM port: another transport, handed to the worker thread.
            old = self.api
            self.api = make_api(host, self.user_edit.text(), self.password_edit.text())
            self.poller.api = self.api
            old.close()
        else:
            self.api.set_login(host, self.user_edit.text(), self.password_edit.text())
        self.poller.online = False
        self.statusBar().showMessage("connecting to " + self.api.host)
        QTimer.singleShot(0, self.poller.tick)

    def on_tab(self, index):
        name = self.tabs.tabText(index)
        self.poller.want_log = name == "Log" and self.log_auto.isChecked()
        self.poller.want_screen = name == "Screen"
        if name == "Settings":
            self.call.emit("profiles", None)
        if name in ("Settings", "Fire") and not self.settings_rows:
            self.call.emit("settings", None)  # Fire: the detection zone of the radar view
        if name == "Tests":
            self.call.emit("scripts", None)
        if name == "Voices":
            self.call.emit("voices", None)
        if name == "Log":
            self.call.emit("log", None)

    def send_typed(self):
        line = self.command_edit.text().strip()
        if line:
            self.run(line)
            self.command_edit.clear()

    def confirm(self, text):
        return QMessageBox.question(self, "Portal Turret", text) == QMessageBox.Yes

    def selftest_full(self):
        if self.confirm("Full self-test: the servos and the wings will move. Go?"):
            self.run("selftest")

    def reboot(self):
        if self.confirm("Reboot the turret?"):
            self.call.emit("reboot", None)

    def factory_reset(self):
        if self.confirm("Reset ALL settings, including the WiFi password?"):
            self.call.emit("reset", "")

    def erase_coredump(self):
        if self.confirm("Erase the core dump? Download it first if you want to analyse it."):
            self.call.emit("erase", None)

    def save_coredump(self):
        path, _ = QFileDialog.getSaveFileName(self, "Save the core dump", "coredump.elf", "ELF (*.elf)")
        if path:
            self.call.emit("coredump", path)

    def save_history(self):
        path, _ = QFileDialog.getSaveFileName(self, "Save the cycle history", "history.csv", "CSV (*.csv)")
        if path:
            self._history_path = path
            self.call.emit("history", None)

    def choose_firmware(self):
        path, _ = QFileDialog.getOpenFileName(self, "Firmware", "", "Firmware (*.bin)")
        if path:
            self._firmware_path = path
            self.firmware_label.setText(os.path.basename(path))

    def upload_firmware(self):
        path = getattr(self, "_firmware_path", None)
        if path and self.confirm("Upload the firmware? The turret stops, flashes and reboots."):
            self.statusBar().showMessage("uploading…")
            self.call.emit("upload", path)

    def export_settings(self):
        path, _ = QFileDialog.getSaveFileName(self, "Export settings", "turret-settings.json", "JSON (*.json)")
        if not path:
            return
        self.call.emit("export", (self.session_id, path))

    def import_settings(self):
        path, _ = QFileDialog.getOpenFileName(self, "Import settings", "", "JSON (*.json)")
        if not path:
            return
        try:
            values = backup.read_backup(path)
        except (OSError, ValueError) as error:
            self.statusBar().showMessage(f"Import failed: {error}")
            return
        self.call.emit("import", (self.session_id, values))

    @Slot(int, str, object, object)
    def on_snapshot(self, session, operation, payload, rows):
        if self._closing or session != self.session_id:
            self.statusBar().showMessage("Backup operation cancelled: session changed")
            return
        try:
            if operation == "export":
                count = backup.write_backup(payload, rows)
                self.statusBar().showMessage(f"{count} settings exported (passwords excluded)")
            elif operation == "import":
                self.set_values(backup.import_values(payload, rows))
        except (OSError, ValueError) as error:
            self.statusBar().showMessage(f"{operation} failed: {error}")

    def set_values(self, values):
        if values:
            self.call.emit("set", values)
            self.statusBar().showMessage("Sending changes, awaiting confirmation: " + ", ".join(values))

    def capture(self, side, position):
        if not self.status_data:
            return
        hall = self.status_data["hall"]
        self.captures[side + position] = hall["left"] if side == "L" else hall["right"]
        self.captures_label.setText(", ".join(f"{k} {v}" for k, v in self.captures.items()))

    def save_hall(self):
        data = {}
        for side in ("L", "R"):
            open_value, closed = self.captures.get(side + "open"), self.captures.get(side + "closed")
            if open_value is None or closed is None:
                continue
            if abs(open_value - closed) < 200:
                self.statusBar().showMessage(f"{side}: open and closed values too close")
                return
            data["HallOpen" + side] = str(round(closed + 0.75 * (open_value - closed)))
            data["HallClose" + side] = str(round(closed + 0.25 * (open_value - closed)))
        if not data:
            self.statusBar().showMessage("capture open and closed first")
            return
        self.set_values(data)

    def scan_wifi(self):
        self.run("wifi scan")
        QTimer.singleShot(4000, lambda: self.call.emit("wifiscan", None))

    def join_wifi(self):
        ssid, password = self.ssid_edit.text().strip(), self.sta_password.text()
        if not ssid:
            return
        self.set_values({"StaSsid": ssid, "StaPassword": password})
        QTimer.singleShot(1500, lambda: self.run("wifi join"))

    # ---------------------------------------------------------- slots
    @Slot(bool)
    def on_connected(self, online):
        if online:
            self.statusBar().showMessage("connected to " + self.api.host)
        else:
            self.state_label.setText("offline")
            self.turret_picture.set_state(False)
            self.turret_picture.set_caption("offline", self.api.host)
            self.front_picture.set_state(False)
            self.front_picture.set_caption("offline", self.api.host)

    @Slot(str)
    def on_error(self, text):
        self.statusBar().showMessage(text)

    @Slot(dict)
    def on_meta(self, meta):
        self.meta = meta
        self.voice_combo.clear()
        self.voice_combo.addItems(meta.get("voices", []))
        self.servo_combo.clear()
        for servo in meta.get("servos", []):
            self.servo_combo.addItem(servo["name"], servo["alias"])
        self.help_combo.clear()
        self.help_combo.addItem("help: all", "")
        for category in meta.get("categories", []):
            self.help_combo.addItem(category, category)
        self.setWindowTitle(f"Portal Turret – {meta.get('board', '')} {meta.get('version', '')}")

    @Slot(str, str)
    def on_answer(self, what, text):
        if what == "command":
            self.log_view.appendPlainText(text)
            self.statusBar().showMessage(text.splitlines()[0] if text else "")
            self.on_fire_answer(text)
        elif what in ("settings", "set"):
            result = json.loads(text)
            self.settings_rows = result["rows"] if what == "set" else result
            self.render_settings()
            if what == "set":
                pending = result["unconfirmed"]
                self.statusBar().showMessage("Sent, unconfirmed: " + ", ".join(pending) if pending
                                             else "Values confirmed by readback")

        elif what == "scripts":
            names = json.loads(text) if text else []
            self.scripts_combo.clear()
            self.scripts_combo.addItems(names)
        elif what == "history":
            path = getattr(self, "_history_path", None)
            if path:
                self._history_path = None
                with open(path, "w", encoding="utf-8", newline="") as file:
                    file.write(text)
                self.statusBar().showMessage("history saved to " + path)
            self.history_view.setPlainText(text or "no cycle yet")
            self.update_presence(text or "")
        elif what == "crashlog":
            self.crash_view.setPlainText(text or "(no log from a previous run)")
        elif what == "faults":
            self.faults_view.setPlainText(text or "no fault recorded")
        elif what == "profiles":
            names = json.loads(text) if text else []
            self.profiles_combo.clear()
            self.profiles_combo.addItems(names)
        elif what == "scripttext":
            self.script_editor.setPlainText(text)
        elif what == "voices":
            self.render_voices(json.loads(text) if text else {})
        elif what == "voiceplay":
            if text:
                QDesktopServices.openUrl(QUrl.fromLocalFile(text))
                self.statusBar().showMessage("opened " + text)
            else:
                self.statusBar().showMessage("no such voice file")
        elif what in ("coredump", "erase", "reboot", "upload"):
            self.statusBar().showMessage(text or "no core dump")
            if what == "upload":
                self.log_view.appendPlainText("upload: " + text)
        elif what == "wifiscan":
            result = json.loads(text) if text else {"networks": []}
            self.networks.clear()
            for network in sorted(result.get("networks", []), key=lambda n: -n["rssi"]):
                self.networks.addItem(f"{network['ssid']} ({network['rssi']} dBm{'' if network['secure'] else ', open'})")

    @Slot(str)
    def on_log(self, text):
        bar = self.log_view.verticalScrollBar()
        at_bottom = bar.value() >= bar.maximum() - 4
        self.log_view.setPlainText(text)
        if at_bottom:
            bar.setValue(bar.maximum())

    @Slot(dict)
    def on_screen(self, screen):
        self.screen_view.set_lines(screen.get("lines", []), screen.get("highlight", -1))
        self.screen_info.setText(("OLED connected" if screen.get("present") else "no OLED") +
                                 ("" if screen.get("menu") else " · normal mode") +
                                 (" · asleep" if screen.get("on") is False else "") +
                                 (" · drawing on the OLED" if screen.get("graphic") else ""))

    @Slot(dict)
    def on_status(self, st):
        self.status_data = st
        now = time.time()
        self.state_label.setText(st["state"])
        faults = st.get("faults", [])
        self.faults_label.setText("  ".join(f"{n} {self.meta.get('faults', {}).get(str(n), '')}" for n in faults))
        g = self.status_grid
        radar = st["radar"]
        g.set("uptime", self.uptime(st["uptimeMs"]))
        g.set("reset", st["resetReason"])
        g.set("pwrflt", "LOW" if st["pwrFlt"] else "ok", st["pwrFlt"])
        g.set("mode", "debug" if st["benchMode"] else "reduced" if st["reducedMode"] else "normal")
        g.set("loops", f"{st['brownouts']} / {st['bootLoopCount']}")
        g.set("efuse", st["powerFaults"])
        radar_text = (f"{radar['targets']} target(s)" if radar["alive"]
                      else "silent (no byte)" if radar["bytes"] == 0
                      else f"silent ({radar['bytes']} bytes, no frame)" if radar["frames"] == 0 else "silent")
        if radar.get("badFrames"):
            radar_text += f", {radar['badFrames']} bad"
        g.set("radar", radar_text, not radar["alive"])
        imu = st["imu"]
        g.set("imu", "missing" if not imu["available"] else "upright" if imu["upright"]
              else "axis " + self.meta["axes"][imu["dominantAxis"]], not imu["available"])
        hall = st["hall"]
        g.set("hall", "off" if hall.get("powered") is False else f"{hall['left']} / {hall['right']}", hall["fault"])
        wings = st["wings"]
        g.set("wings", "BLOCKED" if wings.get("blocked") else "moving" if wings["moving"]
              else "open" if wings["leftOpen"] or wings["rightOpen"] else "closed", bool(wings.get("blocked")))
        amp = st["amp"]
        g.set("amp", f"{amp['gainDb']} dB" + (", muted" if amp["muted"] else "" if amp["running"] else ", off"))
        wifi = st["wifi"]
        g.set("wifi", f"{wifi['ssid']}, {wifi['clients']} client(s)")
        sta = wifi["sta"]
        g.set("home", "not configured" if not sta["enabled"] else f"{sta['ip']} ({sta['rssi']} dBm)" if sta["connected"]
              else "connecting…", sta["enabled"] and not sta["connected"])
        g.set("time", st["time"] or "not set")
        g.set("heap", f"{st['freeHeap'] // 1024} kB")
        stats = st.get("stats", {})
        g.set("cycles", f"{stats.get('cycles', '–')} (+{stats.get('sessionCycles', 0)}), {stats.get('boots', '–')} boots, "
                        f"{stats.get('cycles10Min', 0)} in 10 min")
        g.set("firmware", st["version"])
        g.set("servos", ", ".join(f"{k} {'–' if v is None else v}" for k, v in st["servos"].items()))
        sleep = st.get("sleep", {})
        g.set("sleep", f"{sleep.get('level', '–')}" + (f", next in {sleep['nextS']} s" if sleep.get("nextS", -1) >= 0 else ""))
        script = st.get("script", {})
        g.set("script", f"running, line {script['line']}" if script.get("running") else "none")
        moves, seconds = stats.get("servoMoves", []), stats.get("servoSeconds", [])
        warn = stats.get("servoWarnHours", 0)
        aliases = [s["alias"] for s in self.meta.get("servos", [])] or [str(i) for i in range(6)]
        worn = any(sec / 3600 >= warn for sec in seconds) if warn else False
        g.set("wear", ", ".join(f"{aliases[i] if i < len(aliases) else i} {m} / {seconds[i] // 3600 if i < len(seconds) else 0} h"
                                for i, m in enumerate(moves)) + (f"  (to check: over {warn} h)" if worn else ""), worn)
        self.wifi_label.setText("Not connected to a home network yet." if not sta["enabled"]
                                else f"Connected to {sta['ssid']}: http://{sta['ip']}/ or http://portal-turret.local/"
                                if sta["connected"] else f"Connecting to {sta['ssid']}…")
        crash = st.get("crash", {})
        self.crash_label.setText(f"Core dump: {crash['coredump']} bytes, {crash['summary']}" if crash.get("coredump")
                                 else "No core dump." + (" A log of the previous run is available." if crash.get("previousLog") else ""))
        self.history_label.setText(f"cycles in the last 10 min: {stats.get('cycles10Min', 0)}")
        self.hall_live.setText(f"left {hall['left']} / right {hall['right']}")
        self.axis_label.setText(f"dominant axis {self.meta['axes'][imu['dominantAxis']]} · upright {imu['upright']}")

        # Graphs (left alone for a minute after a replay)
        frames = radar.get("frames", 0)
        rate = 0 if self.last_frames is None else max(0, frames - self.last_frames)
        self.last_frames = frames
        gx, gy, gz = imu.get("gravity", [0, 0, 0])
        if time.time() > getattr(self, "replaying_until", 0):
            self.hall_plot.push(now, {"left": hall["left"], "right": hall["right"]})
            self.heap_plot.push(now, {"heap": st["freeHeap"] / 1024})
            self.imu_plot.push(now, {"x": gx, "y": gy, "z": gz})
            self.targets_plot.push(now, {"targets": radar["targets"], "frames/s": rate})
        self.record_status(st, now, rate)
        if wifi.get("defaultWebPassword") and sta["enabled"]:
            self.faults_label.setText(self.faults_label.text() + "  web password still 1234!")
        g.set("friend", f"{wifi['friendLeftS']} s left" if wifi.get("friendLeftS") else "off")
        aim = st.get("aim", {})
        self.radar_view.set_targets(self.targets_from(st), aim.get("deg") if aim.get("on") else None)

        # Picture: wings follow the status (kept as they are while moving), the eye turns red on a target
        in_zone = sum(1 for t in self.targets_from(st) if t[2])
        wings_open = None if wings["moving"] else bool(wings["leftOpen"] or wings["rightOpen"])
        self.turret_picture.set_state(True, wings_open, alert=in_zone > 0 or bool(aim.get("on")))
        wings_text = "wings BLOCKED" if wings.get("blocked") else "wings moving" if wings["moving"] \
            else "wings open" if wings["leftOpen"] or wings["rightOpen"] else "wings closed"
        self.turret_picture.set_caption(st["state"], f"{wings_text} · {in_zone} target(s) in zone")
        self.update_fire_tab(st, in_zone, alert=in_zone > 0 or bool(aim.get("on")))

    @staticmethod
    def targets_from(st):
        return [(t["x"], t["y"], t.get("inZone", False)) for t in st.get("radar", {}).get("list", [])]

    @staticmethod
    def uptime(ms):
        s = ms // 1000
        h, m = s // 3600, (s // 60) % 60
        return f"{h} h {m} min" if h else f"{m} min {s % 60} s" if m else f"{s} s"

    # ---------------------------------------------------------- settings tab
    def clear_settings(self):
        while self.settings_layout.count():
            item = self.settings_layout.takeAt(0)
            if item.widget():
                item.widget().deleteLater()
        self.setting_inputs = {}

    def render_settings(self):
        self.clear_settings()
        groups = {}
        for row in self.settings_rows:
            groups.setdefault(row["group"], []).append(row)
        for group, rows in groups.items():
            form = QFormLayout()
            for row in rows:
                form.addRow(row["label"], self.setting_widget(row))
            buttons = self.buttons_row([("Save", lambda _=False, g=group: self.save_group(g)),
                                        (f"Defaults for {group}", lambda _=False, g=group: self.reset_group(g))])
            form.addRow("", buttons)
            self.settings_layout.addWidget(self.group(group, form))
        self.settings_layout.addStretch()
        up = next((r for r in self.settings_rows if r["key"] == "ImuUpAxis"), None)
        if up:
            self.axis_label.setText(self.axis_label.text() + f" · setting {self.meta['axes'][up['value']]}")
        for side, key in (("left", "WingTrimL"), ("right", "WingTrimR")):
            row = next((r for r in self.settings_rows if r["key"] == key), None)
            if row:
                self.trim_sliders[side].setValue(int(row["value"]))
        zone_mm = next((r["value"] for r in self.settings_rows if r["key"] == "DetectMaxMm"), 3000)
        zone_deg = next((r["value"] for r in self.settings_rows if r["key"] == "DetectAngle"), 45)
        self.radar_view.set_zone(zone_mm, zone_deg)
        self.fire_radar.set_zone(zone_mm, zone_deg, fit=True)

    def setting_widget(self, row):
        container = QWidget()
        layout = QHBoxLayout(container)
        layout.setContentsMargins(0, 0, 0, 0)
        if row.get("options"):
            widget = QComboBox()
            widget.addItems(row["options"])
            widget.setCurrentIndex(int(row["value"]))
            value_of = lambda w=widget: str(w.currentIndex())
        elif row["type"] == "bool":
            widget = QCheckBox()
            widget.setChecked(bool(row["value"]))
            value_of = lambda w=widget: "true" if w.isChecked() else "false"
        elif row["type"] == "int":
            widget = QSpinBox()
            widget.setRange(int(row.get("min", -1000000)), int(row.get("max", 1000000)))
            widget.setValue(int(row["value"]))
            value_of = lambda w=widget: str(w.value())
        else:
            widget = QLineEdit(str(row["value"]))
            if row.get("secret"):
                widget.setEchoMode(QLineEdit.Password)
                widget.setPlaceholderText("unchanged")
            value_of = lambda w=widget: w.text()
        hint = f"{row['key']}" + ("" if row.get("secret") else f" · default {row['options'][row['default']] if row.get('options') else row['default']}")
        if row.get("min") is not None and not row.get("options"):
            hint += f" · {row['min']}…{row['max']}"
        if row.get("reboot"):
            hint += " · applied at the next boot"
        caption = QLabel(hint)
        caption.setStyleSheet("color: gray; font-size: 11px")
        layout.addWidget(widget)
        layout.addWidget(caption)
        layout.addStretch()
        self.setting_inputs[row["key"]] = (row, value_of)
        return container

    def save_group(self, group):
        data = {}
        for key, (row, value_of) in self.setting_inputs.items():
            if row["group"] != group:
                continue
            value = value_of()
            if row.get("secret"):
                if value == "":
                    continue
                shortest = 4 if key == "WebPassword" else 8
                if not shortest <= len(value) <= 63:
                    self.statusBar().showMessage(f"{key}: {shortest} to 63 characters")
                    return
            current = "true" if row["value"] is True else "false" if row["value"] is False else str(row["value"])
            if value != current:
                data[key] = value
        if not data:
            self.statusBar().showMessage("nothing changed")
            return
        self.set_values(data)

    def reset_group(self, group):
        if self.confirm(f"Reset {group} to defaults?"):
            self.call.emit("reset", group)


def apply_theme(app):
    """Orange accent on the system palette; dark background if the system is dark."""
    app.setStyle("Fusion")
    palette = app.palette()
    dark = palette.color(QPalette.Window).lightness() < 128
    pg.setConfigOptions(antialias=True, background="#1f1f23" if dark else "w", foreground="#ececef" if dark else "k")
    palette.setColor(QPalette.Highlight, QColor(ACCENT))
    app.setPalette(palette)


def main():
    parser = argparse.ArgumentParser(description="Portal Turret desktop client")
    parser.add_argument("--host", default=os.environ.get("TURRET_HOST", "192.168.4.1"),
                        help="address, a COM port (COM3, /dev/ttyACM0) for the USB cable, or auto (the turret on USB, else 192.168.4.1)")
    parser.add_argument("--user", default=os.environ.get("TURRET_USER", "Admin"))
    parser.add_argument("--password", default=os.environ.get("TURRET_PASSWORD", "1234"))
    parser.add_argument("--smoke", action="store_true", help="opens the window, polls once and quits (tests)")
    options = parser.parse_args()
    if options.host == "auto":
        # The turret on USB (Espressif VID first in the list) if one is plugged in, otherwise its WiFi.
        options.host = find_turret_port() or "192.168.4.1"
    app = QApplication(sys.argv)
    apply_theme(app)
    icon = os.path.join(ASSETS, "turret_icon.png")
    if os.path.exists(icon):
        app.setWindowIcon(QIcon(icon))
        if sys.platform == "win32":  # own taskbar entry and icon instead of python.exe's
            import ctypes
            ctypes.windll.shell32.SetCurrentProcessExplicitAppUserModelID("portal.turret.desktop")
    window = MainWindow(options.host, options.user, options.password)
    window.user_edit.setText(options.user)
    window.password_edit.setText(options.password)
    window.show()
    exit_code = 0
    if options.smoke:
        def finish():
            nonlocal exit_code
            ok = window.status_data is not None
            for i in range(window.tabs.count()):
                window.tabs.setCurrentIndex(i)
            print("smoke:", "status received" if ok else "NO STATUS", "| meta voices:", len(window.meta.get("voices", [])))
            exit_code = 0 if ok else 1
            window.close()
        QTimer.singleShot(3500, finish)
    result = app.exec()
    sys.exit(result or exit_code)


if __name__ == "__main__":
    main()
