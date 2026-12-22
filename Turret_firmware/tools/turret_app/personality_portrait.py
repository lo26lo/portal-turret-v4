"""Local illustration of the last expression reported by the Turret2 display."""

from math import cos, exp, pi, sin
from random import Random

from PySide6.QtCore import QPointF, QRectF, Qt, QTimer
from PySide6.QtGui import (
    QColor,
    QLinearGradient,
    QPainter,
    QPainterPath,
    QPen,
    QRadialGradient,
)
from PySide6.QtWidgets import QSizePolicy, QWidget


def ink(value, alpha=255):
    color = QColor(value)
    color.setAlpha(max(0, min(255, round(alpha))))
    return color


def line(p, color, width):
    p.setPen(QPen(color, width, Qt.SolidLine, Qt.RoundCap, Qt.RoundJoin))


def ellipse(p, x, y, rx, ry, color):
    p.setPen(Qt.NoPen)
    p.setBrush(color)
    p.drawEllipse(QPointF(x, y), rx, ry)


def glow(p, x, y, radius, color, alpha):
    gradient = QRadialGradient(x, y, radius)
    gradient.setColorAt(0, ink(color, alpha))
    gradient.setColorAt(1, ink(color, 0))
    ellipse(p, x, y, radius, radius, gradient)


def sparkle(p, x, y, size, color):
    p.setPen(Qt.NoPen)
    p.setBrush(color)
    path = QPainterPath(QPointF(x, y - size))
    for dx, dy in ((0.68, 0), (0, 1), (-0.68, 0), (0, -1)):
        path.quadTo(x, y, x + dx * size, y + dy * size)
    p.drawPath(path)


def feather(p, reach, depth, tint):
    path = QPainterPath(QPointF(-6, -18))
    path.cubicTo(29, -42, reach * 0.72, -8, reach, -31)
    path.cubicTo(reach - 3, 12, reach * 0.61, depth, 0, 16)
    path.closeSubpath()
    gradient = QLinearGradient(0, -24, 3, depth)
    gradient.setColorAt(0, QColor("#fffcf0"))
    gradient.setColorAt(0.58, QColor(tint))
    gradient.setColorAt(1, QColor("#6e87c4"))
    p.setBrush(gradient)
    line(p, ink("#142642"), 4)
    p.drawPath(path)
    shine = QPainterPath(QPointF(12, -20))
    shine.cubicTo(42, -37, reach * 0.73, -8, reach - 10, -23)
    line(p, ink("#ffffff", 211), 3)
    p.setBrush(Qt.NoBrush)
    p.drawPath(shine)


def wing(p, side, spread, wave):
    p.save()
    p.scale(side, 1)
    p.translate(74, 12)
    p.rotate(64 - 84 * spread + wave)
    for angle, reach, tint in ((29, 91, "#99b3e1"), (15, 124, "#bfd5f3"), (0, 153, "#e4edff")):
        p.save()
        p.rotate(angle * (0.45 + 0.55 * spread))
        feather(p, reach, 36, tint)
        p.restore()
    p.restore()


def face(p, actor, seconds, accent):
    e = actor.emotion
    white = ink("#fff8ec")
    # A brass rim, enamel body and recessed glass lens.
    shell = QRadialGradient(-36, -57, 167)
    for stop, color in ((0, "#fffef3"), (0.48, "#f3e6d2"), (0.73, "#e5af74"), (1, "#8d4c5d")):
        shell.setColorAt(stop, QColor(color))
    ellipse(p, 0, 0, 103, 103, ink("#102038"))
    ellipse(p, 0, 0, 98, 98, shell)
    line(p, ink("#fff9df"), 3)
    p.setBrush(Qt.NoBrush)
    p.drawArc(QRectF(-93, -93, 186, 186), 46 * 16, 93 * 16)
    ellipse(p, 0, -2, 83, 83, ink("#b97a58"))
    ellipse(p, 0, 0, 81, 81, ink("#27263d"))
    luminance = actor.brightness / 100
    for i in range(9):
        a = 2 * pi * i / 9 - pi / 2
        x, y = cos(a) * 72, sin(a) * 72
        ellipse(p, x, y, 2.9, 2.9, ink(accent, 18 + 204 * luminance))
    glass = QRadialGradient(-17, -29, 98)
    glass.setColorAt(0, ink("#384969"))
    glass.setColorAt(1, ink("#080f22"))
    ellipse(p, 0, 0, 63, 63, glass)
    glow(p, 0, 1, 70, accent, 49 * luminance)
    gaze = {"Q": 13, "P": -13, "A": -10, "H": 8, "E": -8}.get(e, 0)
    height = {"P": -11, "A": -10, "T": 13, "H": 11, "R": -7}.get(e, 0)
    p.save()
    p.translate(gaze + 3 * sin(seconds * 1.37), height)
    radius = {"S": 42, "E": 25, "H": 27, "R": 38}.get(e, 34)
    openness = 0 if actor.napping else min(1.0, luminance * 3.4)
    if e in "DL":
        openness *= 0.42
    elif e in "AFM":
        openness *= 0.69
    if openness < 0.15 or e in "JV":
        path = QPainterPath(QPointF(-25, 3))
        path.quadTo(0, -23 if e in "JV" else 17, 25, 3)
        line(p, ink(accent, 125 + 125 * luminance), 7)
        p.setBrush(Qt.NoBrush)
        p.drawPath(path)
    else:
        glow(p, 0, 0, 57, accent, 123 * luminance)
        p.scale(1, openness)
        ellipse(p, 0, 0, radius, radius, ink(accent, 140 + 115 * luminance))
        ellipse(p, 0, 0, radius - 6, radius - 6, ink("#08172c"))
        ellipse(p, -9, -10, 6, 7, white)
        ellipse(p, 10, 8, 2.8, 2.8, ink(accent))
    p.restore()
    if e in "FATE":
        for side in (-1, 1):
            line(p, ink(accent), 6)
            p.drawLine(
                QPointF(side * 6, -19 if e in "FA" else -41), QPointF(side * 38, -39 if e in "FA" else -28)
            )
    if e in "HJV":
        for side in (-1, 1):
            ellipse(p, side * 40, 22, 10, 4, ink("#ff8798", 193))
    if e == "T":
        y = 22 + (seconds * 24) % 24
        ellipse(p, 34, y, 4, 7, ink("#8ae2ff"))


class Portrait(QWidget):
    def __init__(self):
        super().__init__()
        self.emotion = "C"
        self.accent = "#58c7bc"
        self.brightness = 55
        self.napping = self.active = False
        self.elapsed = self.sides = 0
        self.timer = QTimer(self)
        self.timer.setInterval(40)
        self.timer.timeout.connect(self.advance)
        self.seconds = 0.0
        self.spread = [0.0, 0.0]
        self.tilt = 0.0
        self.y_offset = 0.0
        rng = Random(196)
        self.stars = [
            (rng.uniform(-480, 480), rng.uniform(-280, 280), rng.uniform(0.6, 2.1)) for _ in range(105)
        ]
        self.setMinimumSize(240, 185)
        self.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Expanding)
        self.setAccessibleName("Illustration de l’expression de la Turret2")

    def set_frame(self, status=None, accent="#58c7bc"):
        self.active = status is not None
        data = status or {}
        emotion = data.get("emotion", "C")
        if emotion != self.emotion:
            self.elapsed = 0
        self.emotion = emotion
        self.napping = data.get("asleep", False)
        self.brightness = data.get("brightness", 55)
        self.sides = data.get("sides", 0)
        self.accent = accent
        if not self.active:
            self.tilt = self.y_offset = 0
            self.spread = [0.0, 0.0]
        self._animate()
        self.update()

    def _animate(self):
        if self.active and self.isVisible():
            if not self.timer.isActive():
                self.timer.start()
        else:
            self.timer.stop()

    def showEvent(self, event):
        super().showEvent(event)
        self._animate()

    def hideEvent(self, event):
        self.timer.stop()
        super().hideEvent(event)

    def advance(self):
        ms = self.timer.interval()
        self.elapsed += ms
        self.seconds += ms / 1000
        e = self.emotion
        want = {"P": -13, "Q": 14, "R": -5, "A": -9, "T": 6, "H": 9}.get(e, 0)
        self.tilt += (want - self.tilt) * (1 - exp(-ms / 126))
        self.y_offset += ((17 if e in "TDH" else -7) - self.y_offset) * (1 - exp(-ms / 158))
        for i in range(2):
            target = bool(self.sides & (1 << i))
            self.spread[i] += (float(target) - self.spread[i]) * (1 - exp(-ms / 132))
        self.update()

    def paintEvent(self, event):
        p = QPainter(self)
        p.setRenderHint(QPainter.Antialiasing)
        clip = QPainterPath()
        clip.addRoundedRect(QRectF(self.rect()), 19, 19)
        p.setClipPath(clip)
        gradient = QLinearGradient(0, 0, self.width(), self.height())
        gradient.setColorAt(0, ink("#111c37"))
        gradient.setColorAt(0.64, ink("#202744"))
        gradient.setColorAt(1, ink("#184049"))
        p.fillRect(self.rect(), gradient)
        p.translate(self.width() / 2, self.height() / 2)
        scale = min(self.width() / 590, self.height() / 370)
        p.scale(scale, scale)
        self._draw(p)
        p.end()

    def _draw(self, p):
        t = self.seconds
        e = self.emotion
        accent = self.accent
        glow(p, -110, -25, 305, accent, 34)
        glow(p, 189, 88, 241, "#457987", 55)
        for i, (x, y, r) in enumerate(self.stars):
            ellipse(p, x, y, r, r, ink("#d3e4ff", 70 + 49 * sin(t + i)))
        for i, (x, y) in enumerate(((-217, -103), (184, -117), (242, 68), (-192, 74))):
            sparkle(p, x, y, 9 + 4 * sin(t * 2 + i * 3), ink(accent, 195))
        p.setBrush(Qt.NoBrush)
        line(p, ink("#aaccee", 45), 1.4)
        p.drawEllipse(QRectF(-139, 129, 278, 28))
        ellipse(p, 0, 142, 98, 8, ink("#040f21", 88))
        p.save()
        lift = self.elapsed / 1000
        jump = (18 * exp(-lift * 6)) if e in "SVE" else 0.0
        float_y = 6 * sin(t * 2.15) + self.y_offset
        shake = sin(t * 28) * (3 if e in "FE" else 0)
        p.translate(shake, float_y - jump - 4)
        p.rotate(self.tilt + sin(t * (7 if e in "VJ" else 1.6)) * (6 if e in "VJ" else 2.5))
        for i, side in enumerate((-1, 1)):
            wave = sin(t * (12 if e in "VJF" else 3.3) + i * 0.25)
            wing(p, side, self.spread[i], wave * (9 if e in "VJF" else 3))
        face(p, self, t, accent)
        p.restore()
        if self.napping or e == "D":
            p.setPen(ink("#b5c8ff"))
            for i in range(3):
                font = p.font()
                font.setPixelSize(16 + i * 6)
                font.setBold(True)
                p.setFont(font)
                p.drawText(QPointF(94 + i * 22, -60 - i * 21 + sin(t * 2) * 6), "z")
