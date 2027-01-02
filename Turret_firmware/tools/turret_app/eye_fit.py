"""The picture of the AMOLED eye fitted to the hole its screen sits in, a little smaller than it, and turned by
quarters if the mount cannot be (WARNING). Seen on the eye while it changes. The eye keeps it all (its
commands "cadre" and "tourner", Eye_firmware/TECHNIQUE.txt); nothing is kept here.
"""

import re

from PySide6.QtCore import QPointF, Qt, QTimer, Signal
from PySide6.QtGui import QColor, QPainter, QPainterPath, QPen
from PySide6.QtWidgets import QButtonGroup, QDialog, QHBoxLayout, QLabel, QPushButton, QVBoxLayout, QWidget

try:
    from . import eye_draw as ed
    from . import eye_paint
    from .eye_widgets import NumberRow
except ImportError:  # run as a script from tools/turret_app
    import eye_draw as ed  # type: ignore
    import eye_paint  # type: ignore
    from eye_widgets import NumberRow  # type: ignore

ANSWER = re.compile(r"CADRE (\d+\.\d) (-?\d+\.\d) (-?\d+\.\d)$")
TURNED = re.compile(r"TOURNE (\d+)$")
TURNS = (0, 90, 180, 270)      # clockwise: the screen turns what it receives, by quarters only
SMALLEST, WHOLE = 60.0, 100.0  # sizes, in % of the screen
SCREEN = 233                   # pixels of the round screen, from its centre to its border
LINE = "#30ffb0"               # what the eye draws around its picture meanwhile (anneau.h)
HINT = ("Look at the eye: a green line goes round the picture while you change its size. Make it smaller until the whole "
        "line shows, put it in the middle, then enlarge it until the line just touches the rim of the hole.")
WARNING = ("Warning: turn the mount rather than the picture. At 0°, the picture stands upright with the USB socket at the "
           "bottom. At 90° and 270°, fast blinks and busy animations can show a small step on moving edges. At 0° and 180°, "
           "they almost never do.")
KEPT = "The eye keeps it, after a restart too."
KEYS = "Arrow keys move it, + and − change its size: you can keep looking at the eye. The mouse and its wheel do the same."


def room(size):
    """How far the picture can be moved at this size, in pixels: its disc stays on the screen (ecran.cpp: cadrer)."""
    return max(0, int((212.9 - 213.5 * size / 100) * 10)) / 10


class FitView(QWidget):
    """The round screen, and the picture where it is put."""

    moved = Signal(float, float, float)  # the size and the place wanted
    STEPS = {Qt.Key.Key_Left: (0, -.5, 0), Qt.Key.Key_Right: (0, .5, 0), Qt.Key.Key_Up: (0, 0, -.5), Qt.Key.Key_Down: (0, 0, .5),
             Qt.Key.Key_Plus: (.5, 0, 0), Qt.Key.Key_Equal: (.5, 0, 0), Qt.Key.Key_PageUp: (.5, 0, 0),
             Qt.Key.Key_Minus: (-.5, 0, 0), Qt.Key.Key_PageDown: (-.5, 0, 0)}

    def __init__(self):
        super().__init__()
        self.value, self.held = (WHOLE, 0.0, 0.0), None
        self.frame = ed.eye(ed.Pose())
        self.setFixedSize(250, 250)
        self.setFocusPolicy(Qt.FocusPolicy.StrongFocus)
        self.setAccessibleName("The picture on the screen of the eye")

    def unit(self):
        """Pixels of the window for one of the eye."""
        return (self.width() / 2 - 3) / SCREEN

    def show_value(self, value):
        self.value = value
        self.update()

    def paintEvent(self, event):
        size, x, y = self.value
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        painter.translate(self.width() / 2, self.height() / 2)
        painter.scale(self.unit(), self.unit())
        screen = QPainterPath()
        screen.addEllipse(QPointF(0, 0), SCREEN, SCREEN)
        painter.fillPath(screen, QColor("#000000"))
        painter.save()
        painter.setClipPath(screen)
        painter.translate(x, y)
        painter.scale(size / 100, size / 100)
        painter.setOpacity(1.0 if self.isEnabled() else .4)
        eye_paint.paint_eye(painter, self.frame)
        painter.setPen(QPen(QColor(LINE), 4))
        painter.setBrush(Qt.BrushStyle.NoBrush)
        painter.drawEllipse(QPointF(0, 0), SCREEN - 2, SCREEN - 2)
        painter.restore()
        if self.hasFocus():
            painter.setPen(QPen(self.palette().highlight().color(), 2))
            painter.drawEllipse(QPointF(0, 0), SCREEN + 3, SCREEN + 3)
        painter.end()

    def mousePressEvent(self, event):
        if event.button() == Qt.MouseButton.LeftButton:
            self.held = event.position(), self.value

    def mouseMoveEvent(self, event):
        if self.held is not None:
            (start, (size, x, y)), now = self.held, event.position()
            self.moved.emit(size, x + (now.x() - start.x()) / self.unit(), y + (now.y() - start.y()) / self.unit())

    def mouseReleaseEvent(self, event):
        self.held = None

    def wheelEvent(self, event):
        size, x, y = self.value
        self.moved.emit(size + event.angleDelta().y() / 240, x, y)
        event.accept()

    def keyPressEvent(self, event):
        step = self.STEPS.get(event.key())
        if step is None:
            super().keyPressEvent(event)
        else:
            self.moved.emit(*(a + b for a, b in zip(self.value, step)))


class EyeFit(QDialog):
    """Beside the window, which stays alive: another animation can be shown meanwhile."""

    NAMES = 104  # pixels, as in the NumberRows below

    def __init__(self, eye, parent=None):
        """`eye`: the AmoledEyeBox, whose console is used."""
        super().__init__(parent)
        self.eye, self.console = eye, eye.console
        self.value = (WHOLE, 0.0, 0.0)
        self.known = None    # the eye has said what it has; False: it does not know this setting
        self.late = False    # the last change is still to be sent
        self.turned = None   # its rotation, once it has said it
        self.setWindowTitle("Size and rotation of the picture")
        layout = QVBoxLayout(self)
        layout.addWidget(self._said(HINT))
        row = QHBoxLayout()
        self.view = FitView()
        self.view.moved.connect(self.put)
        row.addWidget(self.view)
        column = QVBoxLayout()
        self.size = NumberRow("Size", SMALLEST, WHOLE, 1, " %", WHOLE)
        self.x = NumberRow("Left / right", -room(SMALLEST), room(SMALLEST), 1, "", 0)
        self.y = NumberRow("Up / down", -room(SMALLEST), room(SMALLEST), 1, "", 0)
        for one in (self.size, self.x, self.y):
            one.box.setSingleStep(.5)
            one.changed.connect(lambda _: self.put(self.size.value(), self.x.value(), self.y.value()))
            column.addWidget(one)
        for one in (self.x, self.y):
            one.setToolTip("In pixels of the eye. The smaller the picture, the further it can go")
        column.addWidget(self._said(KEYS))
        column.addSpacing(10)
        column.addLayout(self._turns())
        self.warning = self._said(WARNING, "formWarning")
        column.addWidget(self.warning)
        column.addStretch()
        row.addLayout(column, 1)
        layout.addLayout(row)
        row = QHBoxLayout()
        self.state = QLabel()
        self.state.setWordWrap(True)
        row.addWidget(self.state, 1)
        self.whole = QPushButton("Whole screen")
        self.whole.setToolTip("100 %, in the middle")
        self.whole.clicked.connect(lambda _=False: self.put(WHOLE, 0, 0))
        close = QPushButton("Close")
        close.clicked.connect(lambda _=False: self.close())
        for one in (self.whole, close):
            one.setAutoDefault(False)  # Enter in a number is not a click
            row.addWidget(one)
        layout.addLayout(row)
        self.setMinimumWidth(560)
        self.pace = QTimer(self)     # between two changes sent: the eye draws its ring again for each
        self.pace.setSingleShot(True)
        self.pace.setInterval(120)
        self.pace.timeout.connect(lambda: self.late and self.send())
        self.answer = QTimer(self)   # an eye that does not know "cadre" says nothing of it
        self.answer.setSingleShot(True)
        self.answer.setInterval(2500)
        self.answer.timeout.connect(self.unknown)
        self.console.line.connect(self.on_line)
        self.console.state.connect(self.on_state)
        self.show_value()
        self.show_state()

    def _turns(self):
        """One button for each quarter; the one that is down is what the eye has."""
        row = QHBoxLayout()
        label = QLabel("Rotation")
        label.setFixedWidth(self.NAMES)
        row.addWidget(label)
        self.turns = QButtonGroup(self)
        for angle in TURNS:
            button = QPushButton(f"{angle}°")
            button.setCheckable(True)
            button.setAutoDefault(False)
            button.setAccessibleName(f"Rotation {angle}°")
            button.setToolTip("Clockwise. The screen turns it by itself: the picture stays as sharp")
            self.turns.addButton(button, angle)
            row.addWidget(button, 1)
        self.turns.idClicked.connect(self.turn)
        return row

    @staticmethod
    def _said(text, style="formHint"):
        label = QLabel(text)
        label.setObjectName(style)
        label.setWordWrap(True)
        return label

    def resizeEvent(self, event):
        super().resizeEvent(event)
        self.setMinimumHeight(self.layout().totalHeightForWidth(self.width()))  # narrower, its texts take more lines

    # ---- the eye
    def showEvent(self, event):
        super().showEvent(event)
        if not self.console.wanted:
            self.eye.set_connected(True)
        self.ask()

    def ask(self):
        """What has it now?"""
        if self.console.is_open() and self.isVisible():
            self.answer.start()
            self.eye.whisper("tourner")
            self.eye.whisper("cadre")
        self.show_state()

    def unknown(self):
        self.known = False
        self.show_state()

    def on_state(self, is_open, message):
        self.known = self.turned = None
        if is_open:
            QTimer.singleShot(300, self.ask)
        self.show_state()

    def on_line(self, text):
        found = ANSWER.match(text)
        if found:
            self.answer.stop()
            first, self.known = not self.known, True
            if not self.late and self.view.held is None:  # else a newer one is on its way
                self.value = tuple(map(float, found.groups()))
                self.show_value()
            if first:
                self.show_state()
                self.view.setFocus()  # for the arrow keys; it could not have it before
        elif TURNED.match(text):
            first, self.turned = self.turned is None, int(TURNED.match(text)[1])
            self.show_state("" if first else KEPT)
        elif text == "CADRE MEMORISE":
            self.show_state(KEPT)
        elif text.startswith("Echec sauvegarde"):
            self.show_state("The eye shows it but could not keep it: it will have its old setting after a restart.")

    def show_state(self, text=""):
        if not self.console.is_open():
            text = "The eye is not connected: plug in its own USB, then choose its port in the OLED tab."
        elif self.known is False:
            text = "This eye does not know this setting yet: flash its new firmware (OLED tab)."
        elif self.known is None:
            text = "Asking the eye…"
        self.state.setText(text)
        for angle in TURNS:
            self.turns.button(angle).setEnabled(self.console.is_open() and self.turned is not None)
            self.turns.button(angle).setChecked(angle == (self.turned or 0))
        for one in (self.view, self.size, self.whole):
            one.setEnabled(self.console.is_open() and bool(self.known))
        for one in (self.x, self.y):
            one.setEnabled(self.size.isEnabled() and room(self.value[0]) > 0)

    # ---- the setting
    def turn(self, angle):
        """Turned at once, and kept. The eye answers with the place of the picture too: seen upright, it has changed."""
        if self.late:
            self.send()  # first what was still to be sent, which was for the old direction
        self.eye.whisper(f"tourner {angle}")

    def put(self, size, x, y):
        """The user wants it so."""
        size = round(min(WHOLE, max(SMALLEST, size)), 1)
        far = room(size)
        self.value = (size, *(round(min(far, max(-far, v)), 1) for v in (x, y)))
        self.show_value()
        self.show_state("The eye will keep it in three seconds.")
        self.late = True
        if not self.pace.isActive():
            self.send()

    def send(self):
        self.late = False
        self.eye.whisper("cadre {:.1f} {:.1f} {:.1f}".format(*self.value))
        self.pace.start()

    def show_value(self):
        size, x, y = self.value
        self.size.set(size)
        for one, value in ((self.x, x), (self.y, y)):
            one.limit(-room(size), room(size))
            one.set(value)
        self.view.show_value(self.value)
