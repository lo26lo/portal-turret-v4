"""OLED tab: the debug screen of the turret, all its settings, its mood page, and the round
AMOLED screen that can replace the ring (amoled_eye.py: flash it, its console, EyeLink).

No API or device access: the window sends the console commands (signal `command`),
the settings to save (signal `save`), asks for a screenshot (`screenshot`) or a reboot
(`reboot`), and feeds the view with /api/screen (set_screen), the "mood" object of
/api/status (sync) and the settings table (load_settings).
"""

from PySide6.QtCore import QPoint, QRect, QSize, Qt, Signal
from PySide6.QtGui import QColor, QFont, QImage, QPainter, QPen
from PySide6.QtWidgets import (
    QCheckBox,
    QComboBox,
    QGridLayout,
    QGroupBox,
    QHBoxLayout,
    QLabel,
    QPushButton,
    QSizePolicy,
    QSlider,
    QSpinBox,
    QVBoxLayout,
    QWidget,
)

try:
    from .amoled_eye import AmoledEyeBox
    from .widgets import ScreenView
except ImportError:  # run as a script from tools/turret_app
    from amoled_eye import AmoledEyeBox  # type: ignore
    from widgets import ScreenView

# Options of the settings, in their order (src/settings/Settings.cpp).
LANGUAGES = ["English", "Français"]
OLED_TYPES = ["SSD1306, 0.96 in", "SSD1309, 1.54 in", "SH1106, 1.3 in"]
MOOD_MODES = [("Never", "the logo (or the status page) only"),
              ("Always", "the mood page replaces the logo"),
              ("In turn with the logo", "6 s out of 16 while the turret waits, not while it speaks")]
KEYS = [("↺ Turn", "ccw"), ("Turn ↻", "cw"), ("Push", "push"), ("Push held", "hold"),
        ("A", "a"), ("A long", "al"), ("B", "b"), ("B long", "bl")]
# Same as logic::RenderMood.
GAUGE_LABELS = {False: ("Energy", "Annoyance", "Curiosity", "Trust"),
                True: ("Énergie", "Agacement", "Curiosité", "Confiance")}
GAUGE_KEYS = ("energy", "annoyance", "curiosity", "trust")
FACE_FR = {"calm": "calme", "angry": "fâchée", "sleepy": "endormie", "curious": "curieuse", "nervous": "nerveuse",
           "friendly": "amicale"}
OLED_BLUE = QColor("#9fe8ff")


def mood_text(mood, french):
    """Title and bottom line of the mood page, as logic::RenderMood writes them."""
    title = ("Humeur : " if french else "Mood: ") + str(mood.get("profile", "?")).capitalize()
    gesture = mood.get("gesture") or ""
    face = mood.get("face") or "calm"
    if gesture:
        bottom = ("Geste : " if french else "Gesture: ") + gesture
    else:
        bottom = ("Elle est " + FACE_FR.get(face, face)) if french else "Feeling " + face
    return title, bottom


class OledMoodView(QWidget):
    """The mood page as the OLED draws it (Display::DrawMood): 128 x 64 pixels, scaled up."""

    def __init__(self):
        super().__init__()
        self.mood = None
        self.french = True
        self.setMinimumSize(QSize(128 * 2 + 16, 64 * 2 + 16))
        self.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Preferred)

    def sizeHint(self):
        return QSize(128 * 3 + 16, 64 * 3 + 16)

    def set_mood(self, mood, french):
        self.mood, self.french = mood, french
        self.update()

    def render_oled(self):
        """The 128 x 64 picture (white on black), the way the turret draws it."""
        image = QImage(128, 64, QImage.Format_RGB32)
        image.fill(QColor("black"))
        painter = QPainter(image)
        font = QFont("Consolas, Menlo, monospace")
        font.setPixelSize(10)
        font.setStyleStrategy(QFont.NoAntialias)
        painter.setFont(font)
        lit = QColor("white")
        mood = self.mood
        if not mood:
            painter.setPen(lit)
            painter.drawText(QRect(0, 0, 128, 64), Qt.AlignCenter, "–")
            painter.end()
            return image
        title, bottom = mood_text(mood, self.french)
        painter.fillRect(0, 0, 128, 10, lit)
        painter.setPen(QColor("black"))
        painter.drawText(1, 8, title)
        painter.setPen(lit)
        painter.drawText(1, 5 * 10 + 2 + 8, bottom)
        self.draw_eye(painter, mood)
        for i, key in enumerate(GAUGE_KEYS):
            top = 12 + 1 + i * 10
            value = max(0, min(100, int(mood.get(key, 0))))
            painter.setPen(lit)
            painter.drawText(46, top + 7, GAUGE_LABELS[self.french][i][:3])
            painter.setBrush(Qt.NoBrush)
            painter.drawRect(66, top, 59, 7)
            painter.fillRect(68, top + 2, value * 56 // 100, 4, lit)
        painter.end()
        return image

    @staticmethod
    def draw_eye(painter, mood):
        cx, cy, r = 22, 31, 15
        lit, dark = QColor("white"), QColor("black")
        face = mood.get("face") or "calm"
        gaze = mood.get("gaze") or [0, 0]
        dx = max(-8, min(8, round(float(gaze[0]) * 6)))
        painter.setPen(QPen(lit, 1))
        painter.setBrush(Qt.NoBrush)
        if face == "friendly":
            painter.drawArc(QRect(cx - 13, cy + 6 - 13, 26, 26), 0, 180 * 16)
            painter.drawArc(QRect(cx - 12, cy + 6 - 12, 24, 24), 0, 180 * 16)
            return
        painter.drawEllipse(QPoint(cx, cy), r, r)
        pupil = 7 if face == "curious" else 2 if face == "nervous" else 5
        painter.setBrush(lit)
        painter.drawEllipse(QPoint(cx + dx, cy + (5 if face == "sleepy" else 0)), pupil, pupil)
        painter.setBrush(Qt.NoBrush)
        if face == "sleepy":
            painter.fillRect(cx - r - 1, cy - r - 1, 2 * r + 3, r + 1, dark)
            painter.drawLine(cx - r, cy, cx + r, cy)
            painter.drawText(cx + r - 2, 12 + 8, "z")
        elif face == "angry":
            for x in range(cx - r - 1, cx + r + 2):
                lid = cy - 10 + (x - (cx - r)) * 7 // (2 * r)
                painter.fillRect(x, cy - r - 1, 1, lid - (cy - r - 1), dark)
            painter.drawLine(cx - r, cy - 10, cx + r, cy - 3)
            painter.drawLine(cx - r, cy - 11, cx + r, cy - 4)
        elif face == "curious":
            painter.drawLine(cx - 10, 12 + 2, cx + 10, 12)
        elif face == "nervous":
            painter.setBrush(lit)
            painter.drawEllipse(QPoint(cx + r + 3, cy - r + 3), 2, 2)

    def paintEvent(self, event):
        painter = QPainter(self)
        scale = max(1, min((self.width() - 16) // 128, (self.height() - 16) // 64))
        picture = self.render_oled()
        # The OLED is blue-white on black: tint the lit pixels.
        tinted = QImage(picture.size(), QImage.Format_RGB32)
        tinted.fill(QColor("#000000"))
        tint = QPainter(tinted)
        tint.drawImage(0, 0, picture)
        tint.setCompositionMode(QPainter.CompositionMode_Multiply)
        tint.fillRect(tinted.rect(), OLED_BLUE)
        tint.end()
        width, height = 128 * scale, 64 * scale
        left, top = (self.width() - width) // 2, (self.height() - height) // 2
        painter.fillRect(left - 8, top - 8, width + 16, height + 16, QColor("#000"))
        painter.drawImage(QRect(left, top, width, height), tinted)
        painter.end()


class OledPanel(QWidget):
    command = Signal(str)  # a console command
    save = Signal(dict)    # settings to save, {key: text}
    screenshot = Signal()  # save the mirror as a PNG
    reboot = Signal()      # the controller type applies at the next boot

    def __init__(self):
        super().__init__()
        outer = QHBoxLayout(self)

        # Left: what the screen shows now, and its keys.
        left = QVBoxLayout()
        self.screen_view = ScreenView()
        left.addWidget(self.screen_view)
        self.screen_info = QLabel("")
        self.screen_info.setWordWrap(True)
        left.addWidget(self.screen_info)
        keys = QGridLayout()
        for i, (label, key) in enumerate(KEYS):
            button = QPushButton(label)
            button.setToolTip(f"key {key}: the debug menu, as the knob or the buttons")
            button.clicked.connect(lambda _=False, k=key: self.command.emit("key " + k))
            keys.addWidget(button, i // 2, i % 2)
        left.addLayout(keys)
        shot = QPushButton("Save screenshot (PNG)…")
        shot.clicked.connect(self.screenshot.emit)
        left.addWidget(shot)
        left.addStretch()
        outer.addWidget(self.box("On the screen now", left), 3)

        # Middle: every setting of the screen (group Display).
        middle = QGridLayout()
        row = 0
        self.language = QComboBox()
        self.language.addItems(LANGUAGES)
        self.language.activated.connect(lambda index: self.save.emit({"Language": str(index)}))
        middle.addWidget(QLabel("Language"), row, 0)
        middle.addWidget(self.language, row, 1)
        row += 1
        self.oled_type = QComboBox()
        self.oled_type.addItems(OLED_TYPES)
        self.oled_type.setToolTip("OledType: the controller cannot be detected; applied at the next boot")
        self.oled_type.activated.connect(lambda index: self.save.emit({"OledType": str(index)}))
        middle.addWidget(QLabel("Controller"), row, 0)
        middle.addWidget(self.oled_type, row, 1)
        row += 1
        restart = QPushButton("Reboot to apply the controller")
        restart.clicked.connect(self.reboot.emit)
        middle.addWidget(restart, row, 1)
        row += 1
        self.contrast = QSlider(Qt.Horizontal)
        self.contrast.setRange(0, 255)
        self.contrast.setToolTip("OledContrast, saved when the slider is released")
        self.contrast_value = QLabel("255")
        self.contrast.valueChanged.connect(lambda v: self.contrast_value.setText(str(v)))
        self.contrast.sliderReleased.connect(lambda: self.save.emit({"OledContrast": str(self.contrast.value())}))
        contrast = QHBoxLayout()
        contrast.addWidget(self.contrast, 1)
        contrast.addWidget(self.contrast_value)
        middle.addWidget(QLabel("Contrast"), row, 0)
        middle.addLayout(contrast, row, 1)
        row += 1
        self.sleep = QSpinBox()
        self.sleep.setRange(0, 3600)
        self.sleep.setSuffix(" s")
        self.sleep.setSpecialValueText("never")
        self.sleep.setToolTip("OledSleepS: off after this time without a key or activity (OLEDs burn in)")
        self.sleep.editingFinished.connect(lambda: self.save.emit({"OledSleepS": str(self.sleep.value())}))
        middle.addWidget(QLabel("Off after"), row, 0)
        middle.addWidget(self.sleep, row, 1)
        row += 1
        self.flip = QCheckBox("Rotated by 180°")
        self.anim = QCheckBox("Wing animation while a wing moves")
        self.face = QCheckBox("Aperture logo and subtitles (else the status page)")
        for box, key in ((self.flip, "OledFlip"), (self.anim, "OledAnim"), (self.face, "OledFace")):
            box.clicked.connect(lambda checked, k=key: self.save.emit({k: "true" if checked else "false"}))
            middle.addWidget(box, row, 0, 1, 2)
            row += 1
        self.mood_mode = QComboBox()
        for title, _ in MOOD_MODES:
            self.mood_mode.addItem(title)
        self.mood_mode.activated.connect(self.mood_mode_chosen)
        middle.addWidget(QLabel("Mood page"), row, 0)
        middle.addWidget(self.mood_mode, row, 1)
        row += 1
        self.mood_mode_text = QLabel(MOOD_MODES[2][1])
        self.mood_mode_text.setWordWrap(True)
        self.mood_mode_text.setStyleSheet("color: gray")
        middle.addWidget(self.mood_mode_text, row, 0, 1, 2)
        row += 1
        hint = QLabel("Each change is saved on the turret at once. In debug mode (SW1 closed at power-up) the "
                      "screen shows the menu instead: Information > Mood has the same page.")
        hint.setWordWrap(True)
        hint.setStyleSheet("color: gray; font-size: 11px")
        middle.addWidget(hint, row, 0, 1, 2)
        middle.setRowStretch(row + 1, 1)
        outer.addWidget(self.box("Screen settings", middle), 3)

        # Right: the mood page.
        right = QVBoxLayout()
        self.mood_view = OledMoodView()
        right.addWidget(self.mood_view)
        self.mood_caption = QLabel("–")
        self.mood_caption.setWordWrap(True)
        self.mood_caption.setAlignment(Qt.AlignCenter)
        right.addWidget(self.mood_caption)
        show = QHBoxLayout()
        always = QPushButton("Show it on the OLED")
        always.setToolTip("OledMood = Always")
        always.clicked.connect(lambda: self.set_mood_mode(1))
        in_turn = QPushButton("In turn with the logo")
        in_turn.setToolTip("OledMood = In turn")
        in_turn.clicked.connect(lambda: self.set_mood_mode(2))
        show.addWidget(always)
        show.addWidget(in_turn)
        right.addLayout(show)
        faces = QLabel("The face: calm (round eye), angry (slanted lid), sleepy (half closed, z), curious (wide "
                       "pupil, raised brow), nervous (pinpoint pupil, sweat), friendly (smiling arch); it blinks "
                       "with the ring and looks where the ring looks.")
        faces.setWordWrap(True)
        faces.setStyleSheet("color: gray; font-size: 11px")
        right.addWidget(faces)
        column = QVBoxLayout()
        column.addWidget(self.box("Mood page", right))
        # The round AMOLED screen that can replace the ring: flash it, talk to it, EyeLink.
        self.amoled = AmoledEyeBox()
        self.amoled.save.connect(self.save)
        column.addWidget(self.amoled)
        column.addStretch()
        outer.addLayout(column, 4)
        self.sync(None, "offline")

    @staticmethod
    def box(title, layout):
        group = QGroupBox(title)
        group.setLayout(layout)
        return group

    def french(self):
        return self.language.currentIndex() == 1

    def mood_mode_chosen(self, index):
        self.mood_mode_text.setText(MOOD_MODES[index][1])
        self.save.emit({"OledMood": str(index)})

    def set_mood_mode(self, index):
        self.mood_mode.setCurrentIndex(index)
        self.mood_mode_chosen(index)

    def load_settings(self, rows):
        """The settings table ([{key, value, ...}]): fills the fields."""
        values = {row["key"]: row["value"] for row in rows}
        self.amoled.load_settings(values)
        for key, combo in (("Language", self.language), ("OledType", self.oled_type), ("OledMood", self.mood_mode)):
            if key in values:
                combo.setCurrentIndex(int(values[key]))
        if "OledMood" in values:
            index = int(values["OledMood"])
            self.mood_mode_text.setText(MOOD_MODES[index][1] if 0 <= index < len(MOOD_MODES) else "")
        if "OledContrast" in values:
            self.contrast.setValue(int(values["OledContrast"]))
        if "OledSleepS" in values:
            self.sleep.setValue(int(values["OledSleepS"]))
        for key, box in (("OledFlip", self.flip), ("OledAnim", self.anim), ("OledFace", self.face)):
            if key in values:
                box.setChecked(bool(values[key]))
        self.mood_view.set_mood(self.mood_view.mood, self.french())

    def set_screen(self, screen):
        """/api/screen: the six lines and whether a screen is plugged in."""
        self.screen_view.set_lines(screen.get("lines", []), screen.get("highlight", -1))
        parts = ["OLED connected" if screen.get("present") else "no OLED (the lines still exist)",
                 "debug menu" if screen.get("menu") else "normal mode"]
        if screen.get("on") is False:
            parts.append("asleep (OledSleepS): a key wakes it")
        if screen.get("graphic"):
            parts.append("a drawing on the OLED, its text version here")
        self.screen_info.setText(" · ".join(parts))

    def sync(self, mood, state):
        """The "mood" object of /api/status (None: offline, or a firmware without moods)."""
        self.mood_view.set_mood(mood or None, self.french())
        if not mood:
            self.mood_caption.setText("offline" if state == "offline" else "This firmware has no mood (update it).")
            return
        self.mood_caption.setText(f"{str(mood.get('profile', '?')).capitalize()} · {mood.get('face', '?')} · "
                                  f"{state}")
