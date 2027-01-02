"""The parts of the Eye studio: the round eye, the line of time, a setting with its slider, a colour,
pictures of animations drawn little by little. No file, no eye, no project here."""

from PySide6.QtCore import QPointF, QRectF, QSize, Qt, QTimer, Signal
from PySide6.QtGui import QColor, QIcon, QPainter, QPainterPath, QPalette, QPen, QPixmap, QPolygonF
from PySide6.QtWidgets import (
    QAbstractSpinBox,
    QColorDialog,
    QDoubleSpinBox,
    QHBoxLayout,
    QLabel,
    QPushButton,
    QScrollArea,
    QSizePolicy,
    QSlider,
    QWidget,
)

try:
    from . import eye_frames as ef
    from . import eye_paint
    from .desktop_style import ACCENT
except ImportError:  # run as a script from tools/turret_app
    import eye_frames as ef  # type: ignore
    import eye_paint  # type: ignore
    from desktop_style import ACCENT  # type: ignore

HALF = 236  # pixels of the eye from its centre to the border of the view


def eye_icon(frame, size, ratio=2.0):
    """The eye as a small picture with a clear background."""
    side = round(size * ratio)
    pixmap = QPixmap(side, side)
    pixmap.fill(Qt.GlobalColor.transparent)
    painter = QPainter(pixmap)
    painter.translate(side / 2, side / 2)
    painter.scale(side / 2 / HALF, side / 2 / HALF)
    eye_paint.paint_eye(painter, frame)
    painter.end()
    pixmap.setDevicePixelRatio(ratio)
    return QIcon(pixmap)


class EyeView(QWidget):
    """The eye, as large as there is room. What the mouse does is told in pixels of the eye, from its centre."""

    pressed = Signal(float, float)
    dragged = Signal(float, float)        # since it was pressed
    released = Signal()
    turned = Signal(float)                # the wheel, in notches
    asked = Signal(str)                   # a key: "play" or "delete"

    def __init__(self):
        super().__init__()
        self.frame = ef.Frame()
        self.mark = None                  # (x, y, half width, half height, angle) around what is chosen
        self.from_ = None
        self.still, self.still_for = (), None  # what never changes, drawn once: see layers
        self.setMinimumSize(260, 260)
        self.setSizePolicy(QSizePolicy.Policy.Expanding, QSizePolicy.Policy.Expanding)
        self.setFocusPolicy(Qt.FocusPolicy.StrongFocus)
        self.setAccessibleName("Preview of the eye")

    def sizeHint(self):
        return QSize(460, 460)

    def show_frame(self, frame, mark=None):
        self.frame, self.mark = frame, mark
        self.update()

    def unit(self):
        """Pixels of the window for one of the eye."""
        return max(1e-3, min(self.width(), self.height()) / 2 / HALF)

    def spot(self, event):
        place = event.position()
        return (place.x() - self.width() / 2) / self.unit(), (place.y() - self.height() / 2) / self.unit()

    def centre(self, painter):
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        painter.translate(self.width() / 2, self.height() / 2)
        painter.scale(self.unit(), self.unit())

    def layers(self):
        """Two pictures of the whole view: what is behind the moving eye, and its ring with the window around it."""
        ratio, ground = self.devicePixelRatio(), self.palette().color(QPalette.ColorRole.Window)
        if self.still_for != (self.size(), ratio, ground):
            self.still_for, self.still = (self.size(), ratio, ground), (QPixmap(self.size() * ratio), QPixmap(self.size() * ratio))
            behind, before = self.still
            behind.fill(ground)
            before.fill(Qt.GlobalColor.transparent)
            around = QPainterPath()
            around.addRect(QRectF(self.rect()).translated(-self.width() / 2, -self.height() / 2))
            around.addEllipse(QPointF(0, 0), 230 * self.unit(), 230 * self.unit())  # its edge is under the ring
            for picture in self.still:
                picture.setDevicePixelRatio(ratio)
                painter = QPainter(picture)
                if picture is before:
                    painter.translate(self.width() / 2, self.height() / 2)
                    painter.fillPath(around, ground)
                    painter.resetTransform()
                self.centre(painter)
                (eye_paint.paint_ring if picture is before else eye_paint.paint_behind)(painter)
                painter.end()
        return self.still

    def paintEvent(self, event):
        behind, before = self.layers()
        painter = QPainter(self)
        painter.drawPixmap(0, 0, behind)
        painter.save()
        self.centre(painter)
        eye_paint.paint_moving(painter, self.frame)
        painter.restore()
        painter.drawPixmap(0, 0, before)
        if self.mark is not None:
            self.centre(painter)
            x, y, wide, high, angle = self.mark
            painter.translate(x, y)
            painter.rotate(angle)
            pen = QPen(QColor(ACCENT), 1.5 / self.unit(), Qt.PenStyle.DashLine)
            painter.setPen(pen)
            painter.setBrush(Qt.BrushStyle.NoBrush)
            painter.drawRoundedRect(QRectF(-wide - 5, -high - 5, 2 * wide + 10, 2 * high + 10), 6, 6)
        painter.end()

    def mousePressEvent(self, event):
        if event.button() == Qt.MouseButton.LeftButton:
            self.from_ = self.spot(event)
            self.pressed.emit(*self.from_)

    def mouseMoveEvent(self, event):
        if self.from_ is not None:
            x, y = self.spot(event)
            self.dragged.emit(x - self.from_[0], y - self.from_[1])

    def mouseReleaseEvent(self, event):
        if self.from_ is not None and event.button() == Qt.MouseButton.LeftButton:
            self.from_ = None
            self.released.emit()

    def wheelEvent(self, event):
        self.turned.emit(event.angleDelta().y() / 120)
        event.accept()

    def keyPressEvent(self, event):
        if not ask(self, event):
            super().keyPressEvent(event)


def ask(widget, event):
    """Space plays or pauses, Delete removes what is chosen."""
    name = {Qt.Key.Key_Space: "play", Qt.Key.Key_Delete: "delete", Qt.Key.Key_Backspace: "delete"}.get(event.key())
    if name:
        widget.asked.emit(name)
    return bool(name)


class TimeLine(QWidget):
    """The seconds of the animation, its poses (diamonds) and its stickers (bars); all of them can be dragged."""

    sought = Signal(float)                       # a moment
    pose_chosen = Signal(int)
    pose_moved = Signal(int, float)              # which, to what moment
    sticker_chosen = Signal(int)
    sticker_moved = Signal(int, float, float)    # which, from when, till when
    asked = Signal(str)

    TOP, ROW, SIDE = 34, 14, 12                  # of the ruler and the poses, of a sticker, left and right

    def __init__(self):
        super().__init__()
        self.seconds, self.now = 1.0, 0.0
        self.poses, self.pose = [], -1           # their moments; the chosen one
        self.bars, self.sticker = [], -1         # (title, colour, from, till); the chosen one
        self.held = None                         # what the mouse holds
        self.setMouseTracking(True)
        self.setFocusPolicy(Qt.FocusPolicy.StrongFocus)
        self.setSizePolicy(QSizePolicy.Policy.Expanding, QSizePolicy.Policy.Fixed)
        self.setAccessibleName("Line of time")
        self.fit()

    def fit(self):
        self.setFixedHeight(self.TOP + self.ROW * max(1, min(8, len(self.bars))) + 6)

    def show_project(self, seconds, poses, pose, bars, sticker):
        self.seconds, self.poses, self.pose, self.bars, self.sticker = max(1e-3, seconds), poses, pose, bars, sticker
        self.fit()
        self.update()

    def show_time(self, now):
        self.now = now
        self.update()

    def x(self, t):
        return self.SIDE + (self.width() - 2 * self.SIDE) * min(1.0, max(0.0, t / self.seconds))

    def t(self, x):
        return min(1.0, max(0.0, (x - self.SIDE) / max(1, self.width() - 2 * self.SIDE))) * self.seconds

    def row(self, i):
        """The top and the height of the bar of sticker i."""
        high = self.ROW if len(self.bars) <= 8 else 8 * self.ROW / len(self.bars)
        return self.TOP + i * high, high

    def paintEvent(self, event):
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        palette = self.palette()
        quiet, ground = palette.color(QPalette.ColorRole.PlaceholderText), palette.color(QPalette.ColorRole.Base)
        painter.setPen(Qt.PenStyle.NoPen)
        painter.setBrush(ground)
        painter.drawRoundedRect(QRectF(0, 0, self.width(), self.height()), 6, 6)
        font = painter.font()
        font.setPixelSize(10)
        painter.setFont(font)
        step = next(s for s in (.1, .2, .5, 1, 2, 5, 10, 20, 60) if s * (self.width() - 2 * self.SIDE) / self.seconds > 34)
        for i in range(int(self.seconds / step + 1e-6) + 1):
            x = self.x(i * step)
            painter.setPen(QPen(quiet, 1))
            painter.drawLine(QPointF(x, 13), QPointF(x, 17))
            painter.drawText(QRectF(x - 20, 1, 40, 12), Qt.AlignmentFlag.AlignCenter, f"{i * step:g}")
        painter.setPen(QPen(quiet, 1))
        painter.drawLine(QPointF(self.x(0), 24), QPointF(self.x(self.seconds), 24))
        for i, (title, color, start, end) in enumerate(self.bars):
            top, high = self.row(i)
            box = QRectF(self.x(start), top + 1, max(4.0, self.x(end) - self.x(start)), high - 2)
            tone = QColor(color)
            tone.setAlpha(210 if i == self.sticker else 110)
            painter.setBrush(tone)
            painter.setPen(QPen(QColor(ACCENT), 1.5) if i == self.sticker else Qt.PenStyle.NoPen)
            painter.drawRoundedRect(box, 3, 3)
            if high > 11:
                red, green, blue = (a + (b - a) * tone.alphaF() for a, b in zip(ground.getRgb()[:3], tone.getRgb()[:3]))
                painter.setPen(QColor("#101014" if .3 * red + .59 * green + .11 * blue > 140 else "#ffffff"))
                painter.drawText(box.adjusted(5, 0, -3, 0), Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignLeft, title)
        for i, t in enumerate(self.poses):
            x, chosen = self.x(t), i == self.pose
            r = 7 if chosen else 5.5
            painter.setPen(QPen(palette.color(QPalette.ColorRole.Text), 1.2))
            painter.setBrush(QColor(ACCENT) if chosen else palette.color(QPalette.ColorRole.Button))
            painter.drawPolygon(QPolygonF([QPointF(x - r, 24), QPointF(x, 24 - r), QPointF(x + r, 24), QPointF(x, 24 + r)]))
        x = self.x(self.now)
        painter.setPen(QPen(QColor(ACCENT), 1.5))
        painter.drawLine(QPointF(x, 12), QPointF(x, self.height() - 3))
        painter.end()

    def under(self, x, y):
        """What is there: ("pose", i), ("start", i), ("end", i), ("bar", i) or None."""
        if abs(y - 24) < 10:
            near = sorted((abs(self.x(t) - x), i) for i, t in enumerate(self.poses))
            if near and near[0][0] < 9:
                return "pose", near[0][1]
        for i, (_, _, start, end) in enumerate(self.bars):
            top, high = self.row(i)
            left, right = self.x(start), self.x(end)
            if top <= y < top + high and left - 5 <= x <= right + 5:
                if abs(x - right) < 6 and x > (left + right) / 2:
                    return "end", i
                return ("start" if abs(x - left) < 6 else "bar"), i
        return None

    def mousePressEvent(self, event):
        if event.button() != Qt.MouseButton.LeftButton:
            return
        x, y = event.position().x(), event.position().y()
        what = self.under(x, y)
        if what is None:
            self.held = ("time", 0, 0.0, 0.0, 0.0)
            self.sought.emit(self.t(x))
            return
        kind, i = what
        if kind == "pose":
            self.held = (kind, i, self.t(x), self.poses[i], 0.0)
            self.pose_chosen.emit(i)
        else:
            self.held = (kind, i, self.t(x), self.bars[i][2], self.bars[i][3])
            self.sticker_chosen.emit(i)

    def mouseMoveEvent(self, event):
        x, y = event.position().x(), event.position().y()
        if self.held is None:
            what = self.under(x, y)
            self.setCursor(Qt.CursorShape.ArrowCursor if what is None else Qt.CursorShape.SizeHorCursor
                           if what[0] in ("start", "end") else Qt.CursorShape.PointingHandCursor)
            return
        kind, i, origin, start, end = self.held
        move = self.t(x) - origin
        if kind == "time":
            self.sought.emit(self.t(x))
        elif kind == "pose":
            self.pose_moved.emit(i, min(self.seconds, max(0.0, start + move)))
        elif kind == "start":
            self.sticker_moved.emit(i, min(end - .1, max(0.0, start + move)), end)
        elif kind == "end":
            self.sticker_moved.emit(i, start, max(start + .1, min(self.seconds, end + move)))
        else:
            move = min(self.seconds - end, max(-start, move))
            self.sticker_moved.emit(i, start + move, end + move)

    def mouseReleaseEvent(self, event):
        self.held = None

    def keyPressEvent(self, event):
        if not ask(self, event):
            super().keyPressEvent(event)


class Slider(QSlider):
    """The wheel scrolls the page; it does not change what it flies over."""

    def wheelEvent(self, event):
        event.ignore()


class NumberBox(QDoubleSpinBox):
    """Without its two arrows: a slider is beside it, and the keys Up and Down do the same."""

    def __init__(self):
        super().__init__()
        self.setButtonSymbols(QAbstractSpinBox.ButtonSymbols.NoButtons)
        self.setKeyboardTracking(False)

    def fit(self):
        """The style of Windows 11 keeps the room of the arrows even without them: nothing would be left to write in."""
        self.lineEdit().setGeometry(self.rect().adjusted(8, 3, -4, -3))

    def resizeEvent(self, event):
        super().resizeEvent(event)
        self.fit()

    def changeEvent(self, event):
        super().changeEvent(event)
        self.fit()

    def wheelEvent(self, event):
        event.ignore()


class Page(QScrollArea):
    """A page that scrolls up and down, never sideways: always as wide as what it holds."""

    def __init__(self, widget):
        super().__init__()
        self.setWidgetResizable(True)
        self.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        self.setFrameShape(QScrollArea.Shape.NoFrame)
        self.setWidget(widget)

    def minimumSizeHint(self):
        return QSize(self.widget().minimumSizeHint().width() + self.verticalScrollBar().sizeHint().width(), 120)


class OneLine(QLabel):
    """A line of text cut with … when there is not room enough for it; the whole of it is its tip."""

    def minimumSizeHint(self):
        return QSize(0, super().minimumSizeHint().height())

    def setText(self, text):
        super().setText(text)
        self.setToolTip(text)

    def paintEvent(self, event):
        painter = QPainter(self)
        painter.setPen(self.palette().color(QPalette.ColorRole.WindowText))
        painter.drawText(self.rect(), self.alignment(), self.fontMetrics().elidedText(self.text(), Qt.TextElideMode.ElideMiddle, self.width()))
        painter.end()


class Title(QLabel):
    double = Signal()

    def mouseDoubleClickEvent(self, event):
        self.double.emit()


class NumberRow(QWidget):
    """A setting: its name, a slider and its value. changed: only when the user moves it."""

    changed = Signal(float)

    def __init__(self, title, low, high, decimals=2, suffix="", usual=None, width=104):
        super().__init__()
        self.scale = 10 ** decimals
        row = QHBoxLayout(self)
        row.setContentsMargins(0, 0, 0, 0)
        self.label = Title(title)
        self.label.setFixedWidth(width)
        self.label.setWordWrap(True)
        self.slider = Slider(Qt.Orientation.Horizontal)
        self.slider.setRange(round(low * self.scale), round(high * self.scale))
        self.slider.setAccessibleName(title)
        self.box = NumberBox()
        self.box.setDecimals(decimals)
        self.box.setRange(low, high)
        self.box.setSingleStep((high - low) / 50 if decimals else 1)
        self.box.setSuffix(suffix)
        self.box.setFixedWidth(68)
        self.box.setAccessibleName(title)
        row.addWidget(self.label)
        row.addWidget(self.slider, 1)
        row.addWidget(self.box)
        self.slider.valueChanged.connect(lambda value: self._tell(value / self.scale, self.box))
        self.box.valueChanged.connect(lambda value: self._tell(value, self.slider))
        if usual is not None:
            self.label.setToolTip(f"Double click: back to {usual:g}{suffix}")
            self.label.double.connect(lambda: self.box.setValue(usual))
        for widget in (self.slider, self.box):
            widget.setFocusPolicy(Qt.FocusPolicy.StrongFocus)

    def _tell(self, value, other):
        self._put(other, value)
        self.changed.emit(value)

    def _put(self, widget, value):
        widget.blockSignals(True)
        widget.setValue(round(value * self.scale) if widget is self.slider else value)
        widget.blockSignals(False)

    def value(self):
        return self.box.value()

    def limit(self, low, high):
        """Another range, without telling."""
        for widget, scale in ((self.slider, self.scale), (self.box, None)):
            widget.blockSignals(True)
            widget.setRange(*((round(low * scale), round(high * scale)) if scale else (low, high)))
            widget.blockSignals(False)

    def set(self, value):
        """Show a value, without telling."""
        self._put(self.slider, value)
        self._put(self.box, value)


class ColorButton(QPushButton):
    """A colour, and the dialog to change it."""

    changed = Signal(str)

    def __init__(self, title):
        super().__init__(title)
        self.title, self.color = title, "#ffffff"
        self.pick = lambda color: QColorDialog.getColor(QColor(color), self, title)  # the tests give their own
        self.clicked.connect(self.choose)

    def set(self, color):
        self.color = color
        pixmap = QPixmap(32, 32)
        pixmap.fill(Qt.GlobalColor.transparent)
        painter = QPainter(pixmap)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        painter.setPen(QPen(self.palette().color(QPalette.ColorRole.PlaceholderText), 2))
        painter.setBrush(QColor(color))
        painter.drawEllipse(3, 3, 26, 26)
        painter.end()
        self.setIcon(QIcon(pixmap))
        self.setToolTip(f"{self.title}: {color}")

    def choose(self):
        color = self.pick(self.color)
        if color.isValid():
            self.set(color.name())
            self.changed.emit(self.color)


class LittleByLittle:
    """Small jobs done one after the other while the window stays alive: (function, arguments...)."""

    def __init__(self, parent):
        self.jobs = []
        self.timer = QTimer(parent)
        self.timer.setInterval(0)
        self.timer.timeout.connect(self.one)

    def add(self, job, *arguments):
        self.jobs.append((job, arguments))
        self.timer.start()

    def one(self):
        if self.jobs:
            job, arguments = self.jobs.pop(0)
            job(*arguments)
        if not self.jobs:
            self.timer.stop()

    def all(self):
        """Now (the tests)."""
        while self.jobs:
            self.one()

    def clear(self):
        self.jobs.clear()
        self.timer.stop()
