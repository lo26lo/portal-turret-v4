"""Mood tab: the turret's character (personality, gauges, gestures) and its pupil eye.

No API or device access: the window sends the console commands (signal `command`)
and the settings to save (signal `save`), and feeds the view with the "mood" object
of /api/status (sync) and the settings table (load_settings).
"""

import math

from PySide6.QtCore import QPointF, QRectF, QSize, Qt, Signal
from PySide6.QtGui import QColor, QPainter, QPen, QRadialGradient
from PySide6.QtWidgets import (
    QCheckBox,
    QComboBox,
    QGridLayout,
    QGroupBox,
    QHBoxLayout,
    QLabel,
    QProgressBar,
    QPushButton,
    QSizePolicy,
    QSlider,
    QSpinBox,
    QVBoxLayout,
    QWidget,
)

# Same order as MoodProfile (logic/MoodLogic.h) and the options of the setting.
PROFILES = [
    ("off", "Off: the plain cycle, no gesture"),
    ("normal", "Normal: hesitates now and then, glances at passers-by"),
    ("grumpy", "Grumpy: gets annoyed quickly, sulks, fires without a second thought"),
    ("curious", "Curious: looks at everything, peeks with a wing, hesitates to understand"),
    ("sleepy", "Sleepy: tired, dozes, hesitates out of laziness"),
    ("diva", "Diva: theatrical, proud after a cycle"),
    ("nervous", "Nervous: false alarms, little trust, jumpy"),
]
GESTURES = [
    ("hesitate", "Hesitate", "opens to fire, closes, half opens again… and decides not to"),
    ("hesitate-fire", "Hesitate, then fire", "the same doubt, then fires (from Idle only; from here it stops)"),
    ("suspicious", "Suspicious", "half open, squinting, the head towards the target"),
    ("sulk", "Sulk", "turns its head and its eye away: I don't hate you"),
    ("glance", "Glance", "turns its head towards a target outside the zone"),
    ("peek", "Peek", "one wing a little open, to see better"),
    ("impatience", "Impatience", "the wings tap"),
    ("fake-alarm", "False alarm", "opens at once, looks around: Hello?"),
    ("pride", "Pride", "after a cycle: half open, a look around, Target lost"),
    ("stretch", "Stretch", "after a long quiet time: wings half open slowly"),
    ("bow", "Bow", "friend mode greeting: half open, the head bows"),
    ("nap", "Nap", "the eye dozes (nothing moves)"),
    ("panic", "Panic", "the eye darts everywhere, as when picked up (nothing moves)"),
]
# Same order as EyeStyle (logic/EyeLogic.h) and the options of the setting.
EYE_STYLES = ["Bright pupil on a dark ring", "Iris in the mood colour + bright pupil", "Lit iris + dark pupil",
              "Lit iris, lids only", "Pupil in the centre, moving left and right",
              "Blinks only: red centre, ring in the mood colour"]
GAUGES = [
    ("energy", "Energy", "#eb9a43"),
    ("annoyance", "Annoyance", "#d32f2f"),
    ("curiosity", "Curiosity", "#1e88e5"),
    ("trust", "Trust", "#2e7d32"),
]
EYE_RED = QColor("#ff2a1a")


def led_hue(hex_colour):
    """The hue of a LED colour "rrggbb" at full brightness (the level is drawn separately); red if unknown."""
    try:
        r, g, b = (int(hex_colour[i:i + 2], 16) for i in (0, 2, 4))
    except (TypeError, ValueError):
        return QColor(EYE_RED)
    top = max(r, g, b)
    if top == 0:
        return QColor(EYE_RED)
    return QColor(r * 255 // top, g * 255 // top, b * 255 // top)


def ring_angle(k, top, reverse):
    """Angle (radians, clockwise from the top, seen from the front) of strip LED k of the ring."""
    slot = ((top - k) if reverse else (k - top)) % 8
    return slot * math.pi / 4


class EyeRingView(QWidget):
    """The ring as the turret shows it: eight LEDs around, one in the centre, each at its level.
    A click asks the turret to look there (look_at: x, y in -100..100, seen from the front)."""

    look_at = Signal(int, int)

    def __init__(self):
        super().__init__()
        self.levels = [0] * 9
        self.hues = [QColor(EYE_RED)] * 9
        self.top = 0
        self.reverse = False
        self.online = False
        self.setMinimumSize(220, 220)
        self.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Expanding)

    def sizeHint(self):
        return QSize(320, 320)

    def mousePressEvent(self, event):
        reach = (min(self.width(), self.height()) - 8) / 2 * 0.62  # the ring of LEDs
        if reach <= 0:
            return
        point = event.position()
        x = (point.x() - self.width() / 2) / reach
        y = (self.height() / 2 - point.y()) / reach
        self.look_at.emit(max(-100, min(100, round(x * 100))), max(-100, min(100, round(y * 100))))

    def set_eye(self, levels, top, reverse, online=True, colours=None):
        """levels: brightest channel of each LED (0..255); colours: "rrggbb" of each LED, if known."""
        levels = list(levels or [])[:9]
        self.levels = [max(0, min(255, int(v))) for v in levels] + [0] * (9 - len(levels))
        colours = list(colours or [])[:9]
        self.hues = [led_hue(c) for c in colours] + [QColor(EYE_RED)] * (9 - len(colours))
        self.top, self.reverse, self.online = int(top), bool(reverse), online
        self.update()

    def paintEvent(self, event):
        painter = QPainter(self)
        painter.setRenderHint(QPainter.Antialiasing)
        side = min(self.width(), self.height()) - 8
        centre = QPointF(self.width() / 2, self.height() / 2)
        radius = side / 2
        # The eye: a dark lens in a grey rim.
        painter.setPen(QPen(QColor("#6b6b70"), max(2.0, radius * 0.06)))
        painter.setBrush(QColor("#101014"))
        painter.drawEllipse(centre, radius * 0.96, radius * 0.96)
        positions = []
        for k in range(8):
            a = ring_angle(k, self.top, self.reverse)
            positions.append((k, QPointF(centre.x() + math.sin(a) * radius * 0.62,
                                         centre.y() - math.cos(a) * radius * 0.62)))
        positions.append((8, centre))
        dot = radius * 0.13
        for k, point in positions:
            level = self.levels[k] / 255 if self.online else 0.0
            hue = self.hues[k]
            if level > 0.02:
                glow = QColor(hue)
                glow.setAlphaF(min(1.0, 0.25 + 0.6 * level))
                fade = QColor(hue)
                fade.setAlphaF(0.0)
                gradient = QRadialGradient(point, dot * (1.6 + 1.6 * level))
                gradient.setColorAt(0.0, glow)
                gradient.setColorAt(1.0, fade)
                painter.setPen(Qt.NoPen)
                painter.setBrush(gradient)
                painter.drawEllipse(point, dot * (1.6 + 1.6 * level), dot * (1.6 + 1.6 * level))
            # Shown brighter than linear: a LED at 40 / 255 already looks lit.
            shown = level ** 0.45 if level > 0 else 0.0
            core = QColor(int(20 + hue.red() * shown * 0.92), int(20 + hue.green() * shown * 0.92),
                          int(24 + hue.blue() * shown * 0.9))
            painter.setPen(QPen(QColor("#2c2c30"), 1.2))
            painter.setBrush(core)
            painter.drawEllipse(point, dot, dot)
            # Strip index, for the ring calibration (eye led <n>).
            painter.setPen(QColor("#9a9aa0"))
            painter.drawText(QRectF(point.x() - dot, point.y() + dot, 2 * dot, 2.8 * dot),
                             Qt.AlignHCenter | Qt.AlignTop, str(k))
        painter.end()


class MoodPanel(QWidget):
    command = Signal(str)  # a console command
    save = Signal(dict)    # settings to save, {key: text}

    def __init__(self):
        super().__init__()
        outer = QHBoxLayout(self)

        # Left: the eye.
        left = QVBoxLayout()
        self.eye = EyeRingView()
        self.eye.setToolTip("click: the turret looks there for 20 s")
        self.eye.look_at.connect(lambda x, y: self.command.emit(f"eye look {x} {y}"))
        left.addWidget(self.eye, 1)
        self.eye_caption = QLabel("–")
        self.eye_caption.setAlignment(Qt.AlignCenter)
        self.eye_caption.setWordWrap(True)
        left.addWidget(self.eye_caption)
        self.pupil_warning = QLabel("The ring is not in the pupil eye effect (LedEffect).")
        self.pupil_warning.setStyleSheet("color: #d32f2f")
        self.pupil_warning.setWordWrap(True)
        self.pupil_button = QPushButton("Use the pupil eye (LedEffect = 3)")
        self.pupil_button.clicked.connect(lambda: self.save.emit({"LedEffect": "3"}))
        left.addWidget(self.pupil_warning)
        left.addWidget(self.pupil_button)
        outer.addLayout(left, 3)

        # Middle: personality and gauges.
        middle = QVBoxLayout()
        personality = QVBoxLayout()
        self.profile = QComboBox()
        for name, _ in PROFILES:
            self.profile.addItem(name.capitalize(), name)
        self.profile.activated.connect(self.profile_chosen)
        self.profile_text = QLabel(PROFILES[1][1])
        self.profile_text.setWordWrap(True)
        self.profile_text.setStyleSheet("color: gray")
        personality.addWidget(self.profile)
        personality.addWidget(self.profile_text)
        self.moves = QCheckBox("Gestures may move the wings and the head")
        personality.addWidget(self.moves)
        limits = QGridLayout()
        self.max_hour = QSpinBox()
        self.max_hour.setRange(0, 60)
        self.head_deg = QSpinBox()
        self.head_deg.setRange(0, 40)
        self.head_deg.setSuffix("°")
        limits.addWidget(QLabel("Moving gestures per hour"), 0, 0)
        limits.addWidget(self.max_hour, 0, 1)
        limits.addWidget(QLabel("Head turn"), 1, 0)
        limits.addWidget(self.head_deg, 1, 1)
        personality.addLayout(limits)
        buttons = QHBoxLayout()
        save = QPushButton("Save")
        save.clicked.connect(self.save_personality)
        reset = QPushButton("Reset the gauges")
        reset.clicked.connect(lambda: self.command.emit("mood reset"))
        buttons.addWidget(save)
        buttons.addWidget(reset)
        personality.addLayout(buttons)
        middle.addWidget(self.box("Personality", personality))

        gauges = QGridLayout()
        self.bars = {}
        for row, (key, title, color) in enumerate(GAUGES):
            bar = QProgressBar()
            bar.setRange(0, 100)
            bar.setFormat("%v")
            bar.setStyleSheet(f"QProgressBar::chunk {{ background: {color}; }}")
            gauges.addWidget(QLabel(title), row, 0)
            gauges.addWidget(bar, row, 1)
            self.bars[key] = bar
        self.gesture_label = QLabel("–")
        self.gesture_label.setStyleSheet("font-weight: bold")
        gauges.addWidget(self.gesture_label, len(GAUGES), 0, 1, 2)
        self.moves_label = QLabel("–")
        self.moves_label.setStyleSheet("color: gray")
        gauges.addWidget(self.moves_label, len(GAUGES) + 1, 0, 1, 2)
        middle.addWidget(self.box("Mood", gauges))
        middle.addStretch()
        outer.addLayout(middle, 3)

        # Right: gestures and the eye calibration.
        right = QVBoxLayout()
        grid = QGridLayout()
        for i, (name, title, text) in enumerate(GESTURES):
            button = QPushButton(title)
            button.setToolTip(f"gesture {name}: {text}")
            button.clicked.connect(lambda _=False, n=name: self.command.emit(f"gesture {n}"))
            grid.addWidget(button, i // 2, i % 2)
        row = (len(GESTURES) + 1) // 2
        for column, (title, line) in enumerate((("Power full", "power full"), ("Back to Idle", "resume"))):
            button = QPushButton(title)
            button.clicked.connect(lambda _=False, c=line: self.command.emit(c))
            grid.addWidget(button, row, column)
        hint = QLabel("A gesture runs in test mode and ends in Manual. Moving ones need Power full on a weak "
                      "supply, and calibrated Hall sensors for the partial wing positions.")
        hint.setWordWrap(True)
        hint.setStyleSheet("color: gray; font-size: 11px")
        gestures = QVBoxLayout()
        gestures.addLayout(grid)
        gestures.addWidget(hint)
        right.addWidget(self.box("Gestures", gestures))

        calibration = QVBoxLayout()
        leds = QHBoxLayout()
        leds.addWidget(QLabel("Light LED"))
        for k in range(9):
            button = QPushButton(str(k))
            button.setFixedWidth(30)
            button.setToolTip("eye led %d: this LED alone for 20 s" % k)
            button.clicked.connect(lambda _=False, n=k: self.command.emit(f"eye led {n}"))
            leds.addWidget(button)
        leds.addStretch()
        calibration.addLayout(leds)
        looks = QHBoxLayout()
        looks.addWidget(QLabel("Look"))
        for title, x, y in (("◀", -100, 0), ("▲", 0, 100), ("●", 0, 0), ("▼", 0, -100), ("▶", 100, 0)):
            button = QPushButton(title)
            button.setFixedWidth(34)
            button.setToolTip(f"eye look {x} {y} (seen from the front)")
            button.clicked.connect(lambda _=False, a=x, b=y: self.command.emit(f"eye look {a} {b}"))
            looks.addWidget(button)
        free = QPushButton("Free")
        free.setToolTip("eye off: the eye goes back to its own life")
        free.clicked.connect(lambda: self.command.emit("eye off"))
        looks.addWidget(free)
        looks.addStretch()
        calibration.addLayout(looks)
        lid = QHBoxLayout()
        lid.addWidget(QLabel("Lid"))
        self.lid = QSlider(Qt.Horizontal)
        self.lid.setRange(0, 100)
        self.lid.setToolTip("eye lid: the upper lid held down this far for 20 s (blinks go on)")
        self.lid_value = QLabel("0 %")
        self.lid.valueChanged.connect(lambda v: self.lid_value.setText(f"{v} %"))
        self.lid.sliderReleased.connect(lambda: self.command.emit(f"eye lid {self.lid.value()}"))
        lid.addWidget(self.lid, 1)
        lid.addWidget(self.lid_value)
        calibration.addLayout(lid)
        mounting = QGridLayout()
        self.style = QComboBox()
        self.style.addItems(EYE_STYLES)
        self.style.setToolTip("EyeStyle, saved at once: try them on the turret")
        self.style.activated.connect(lambda index: self.save.emit({"EyeStyle": str(index)}))
        mounting.addWidget(QLabel("Style"), 0, 0)
        mounting.addWidget(self.style, 0, 1)
        self.top_led = QSpinBox()
        self.top_led.setRange(0, 7)
        self.reverse = QCheckBox("Numbered anticlockwise")
        self.flip = QCheckBox("Looks away from the target: flip")
        mounting.addWidget(QLabel("LED at the top"), 1, 0)
        mounting.addWidget(self.top_led, 1, 1)
        self.centre = QSpinBox()
        self.centre.setRange(0, 100)
        self.centre.setSuffix(" %")
        self.centre.setToolTip("EyeCentre: the centre LED looking straight ahead (it outshines the ring)")
        mounting.addWidget(QLabel("Centre LED"), 2, 0)
        mounting.addWidget(self.centre, 2, 1)
        mounting.addWidget(self.reverse, 3, 0, 1, 2)
        mounting.addWidget(self.flip, 4, 0, 1, 2)
        save_eye = QPushButton("Save the ring settings")
        save_eye.clicked.connect(self.save_mounting)
        mounting.addWidget(save_eye, 5, 0, 1, 2)
        calibration.addLayout(mounting)
        how = QLabel("Light LED 0, note where it is; the LED at the top gets its number. ▶ must light the right "
                     "side seen from the front, else tick anticlockwise.")
        how.setWordWrap(True)
        how.setStyleSheet("color: gray; font-size: 11px")
        calibration.addWidget(how)
        right.addWidget(self.box("Eye ring", calibration))
        right.addStretch()
        outer.addLayout(right, 4)
        self.sync(None, "offline")

    @staticmethod
    def box(title, layout):
        group = QGroupBox(title)
        group.setLayout(layout)
        return group

    def profile_chosen(self, index):
        self.profile_text.setText(PROFILES[index][1])
        self.save.emit({"MoodProfile": str(index)})

    def save_personality(self):
        self.save.emit({"MoodProfile": str(self.profile.currentIndex()),
                        "MoodMoves": "true" if self.moves.isChecked() else "false",
                        "MoodMaxHour": str(self.max_hour.value()), "MoodHeadDeg": str(self.head_deg.value())})

    def save_mounting(self):
        self.save.emit({"EyeTopLed": str(self.top_led.value()), "EyeCentre": str(self.centre.value()),
                        "EyeReverse": "true" if self.reverse.isChecked() else "false",
                        "EyeFlipX": "true" if self.flip.isChecked() else "false"})

    def load_settings(self, rows):
        """The settings table ([{key, value, ...}]): fills the editable fields."""
        values = {row["key"]: row["value"] for row in rows}
        if "EyeStyle" in values:
            self.style.setCurrentIndex(int(values["EyeStyle"]))
        if "MoodProfile" in values:
            index = int(values["MoodProfile"])
            self.profile.setCurrentIndex(index)
            self.profile_text.setText(PROFILES[index][1] if 0 <= index < len(PROFILES) else "")
        for key, box in (("MoodMoves", self.moves), ("EyeReverse", self.reverse), ("EyeFlipX", self.flip)):
            if key in values:
                box.setChecked(bool(values[key]))
        for key, spin in (("MoodMaxHour", self.max_hour), ("MoodHeadDeg", self.head_deg), ("EyeTopLed", self.top_led),
                          ("EyeCentre", self.centre)):
            if key in values:
                spin.setValue(int(values[key]))

    def sync(self, mood, state):
        """The "mood" object of /api/status (None: offline, or a firmware without moods)."""
        if not mood:
            self.eye.set_eye([0] * 9, 0, False, online=False)
            self.eye_caption.setText("offline" if state == "offline" else "This firmware has no mood (update it).")
            self.gesture_label.setText("–")
            self.moves_label.setText("")
            self.pupil_warning.hide()
            self.pupil_button.hide()
            return
        self.eye.set_eye(mood.get("eye", [0] * 9), mood.get("ringTop", 0), mood.get("ringReverse", False),
                         colours=mood.get("eyeRgb"))
        gaze = mood.get("gaze", [0, 0])
        self.eye_caption.setText(f"{mood.get('profile', '?').capitalize()} · {state} · gaze {gaze[0]:+.2f} {gaze[1]:+.2f}")
        pupil = bool(mood.get("pupil", True))
        self.pupil_warning.setVisible(not pupil)
        self.pupil_button.setVisible(not pupil)
        for key, bar in self.bars.items():
            bar.setValue(int(mood.get(key, 0)))
        gesture = mood.get("gesture") or ""
        self.gesture_label.setText(f"Gesture: {gesture}" if gesture else "No gesture under way")
        self.moves_label.setText(f"{mood.get('movesHour', 0)} moving gesture(s) this hour"
                                 + ("" if mood.get("moves", True) else " · moves off (eye and voice only)"))
