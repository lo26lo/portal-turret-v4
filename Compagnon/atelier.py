"""Offline Qt companion. Run from the repository root with python -m Compagnon.atelier."""

import json
import sys
from pathlib import Path

from PySide6.QtCore import QElapsedTimer, QSettings, QSize, Qt, QTimer
from PySide6.QtGui import QColor, QIcon, QPainter, QPixmap
from PySide6.QtWidgets import (
    QApplication,
    QCheckBox,
    QComboBox,
    QFrame,
    QGridLayout,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QListWidget,
    QListWidgetItem,
    QProgressBar,
    QPushButton,
    QScrollArea,
    QTabWidget,
    QVBoxLayout,
    QWidget,
)

from .director import Director
from .sounds import Speaker
from .stage import Stage

HERE = Path(__file__).resolve().parent
METERS = (
    ("Énergie", "#eb9a43"),
    ("Humeur", "#de7182"),
    ("Curiosité", "#5484cb"),
    ("Patience", "#9174bf"),
    ("Ennui", "#729795"),
)
OPTIONS = ("Expressions spontanées", "Effets sonores", "Sieste automatique", "Scènes secrètes")
DESCRIPTIONS = (
    "Douce, timide et rêveuse",
    "Curieuse, joueuse et maladroite",
    "Râleuse au cœur tendre",
    "Théâtrale et fière",
    "Toujours à moitié endormie",
    "Imprévisible et pleine d’énergie",
    "Calme et contemplative",
)
REST = (
    "Je compte les étoiles. Elles bougent, c’est de la triche.",
    "Et si je pouvais vraiment voler ?",
    "Je suis de très bonne humeur. Ça ne se voit pas ?",
    "J’attends que tout le monde soit assis.",
    "Je réfléchis les yeux fermés.",
    "J’ai trois idées. Elles ne sont pas d’accord.",
    "J’écoute le silence entre deux notes.",
)


def dot(color):
    pix = QPixmap(24, 24)
    pix.fill(Qt.transparent)
    p = QPainter(pix)
    p.setRenderHint(QPainter.Antialiasing)
    p.setBrush(QColor(color))
    p.setPen(QColor("#24364e"))
    p.drawEllipse(3, 3, 18, 18)
    p.end()
    return QIcon(pix)


def label(text, role=""):
    widget = QLabel(text)
    widget.setObjectName(role)
    widget.setTextFormat(Qt.PlainText)
    return widget


def card():
    widget = QFrame()
    widget.setObjectName("card")
    layout = QVBoxLayout(widget)
    layout.setContentsMargins(20, 18, 20, 18)
    layout.setSpacing(11)
    return widget, layout


def button(title, callback, primary=False):
    widget = QPushButton(title)
    widget.setCursor(Qt.PointingHandCursor)
    if primary:
        widget.setObjectName("primary")
    widget.clicked.connect(callback)
    return widget


class PersonalityPanel(QWidget):
    """No device connection. The scene clock and sound pause when hidden."""

    def __init__(self, settings=None, speaker=None):
        super().__init__()
        self.setObjectName("workshop")
        self.setStyleSheet((HERE / "atelier.qss").read_text(encoding="utf-8"))
        self.settings = settings
        self.book = json.loads((HERE / "personality.json").read_text(encoding="utf-8"))
        self.actor = Director(self.book)
        self.speaker = speaker if speaker is not None else Speaker(self.book)
        self.paused = False
        self.compact = None
        self.clock = QElapsedTimer()
        self.timer = QTimer(self)
        self.timer.setInterval(33)
        self.timer.timeout.connect(self.tick)
        self.setWindowTitle("Compagnon · Atelier des expressions")
        self.setWindowIcon(dot("#ffb467"))
        outer = QVBoxLayout(self)
        outer.setContentsMargins(0, 0, 0, 0)
        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(QFrame.NoFrame)
        body = QWidget()
        body.setObjectName("canvas")
        scroll.setWidget(body)
        outer.addWidget(scroll)
        layout = self.main_layout = QVBoxLayout(body)
        layout.setContentsMargins(24, 18, 24, 20)
        layout.setSpacing(15)
        header = QHBoxLayout()
        header.addWidget(label("Compagnon", "brand"))
        header.addWidget(label("HORS LIGNE", "tag"), 0, Qt.AlignVCenter)
        header.addStretch()
        self.pause = button("Pause", self.toggle_pause)
        header.addWidget(self.pause)
        layout.addLayout(header)

        self.tabs = QTabWidget()
        self.tabs.addTab(self._live(), "Personnalité")
        self.tabs.addTab(self._library(), "Répertoire  ·  40 scènes")
        layout.addWidget(self.tabs, 1)
        self.tabs.currentChanged.connect(self._sync_clock)
        self.message = label("", "notice")
        self.message.setWordWrap(True)
        self.message.hide()
        layout.addWidget(self.message)
        self._restore()
        self._present()

    def _live(self):
        live = QWidget()
        columns = self.columns = QHBoxLayout(live)
        columns.setContentsMargins(0, 13, 0, 0)
        columns.setSpacing(16)
        left = QVBoxLayout()
        left.setSpacing(12)
        self.stage = Stage(self.actor)
        left.addWidget(self.stage, 1)
        caption, rows = card()
        self.bottom_layout = rows
        row = QHBoxLayout()
        self.title = label("", "scene")
        self.title.setWordWrap(True)
        self.mood = label("", "emotion")
        row.addWidget(self.title, 1)
        row.addWidget(self.mood)
        rows.addLayout(row)
        self.thought = label("", "thought")
        self.thought.setWordWrap(True)
        self.thought.setMinimumHeight(self.thought.fontMetrics().lineSpacing() * 2 + 4)
        rows.addWidget(self.thought)
        controls = QHBoxLayout()
        self.pick = QComboBox()
        self.pick.setAccessibleName("Scène à jouer")
        self.pick.setSizeAdjustPolicy(QComboBox.AdjustToMinimumContentsLengthWithIcon)
        self.pick.setMinimumContentsLength(11)
        controls.addWidget(self.pick, 1)
        self.play = button("Jouer", self._play_pick, True)
        controls.addWidget(self.play)
        controls.addWidget(button("Surprends-moi", self.random_scene))
        rows.addLayout(controls)
        left.addWidget(caption)
        columns.addLayout(left, 7)
        side, right = card()
        self.side_layout = right
        side.setMinimumWidth(282)
        right.addWidget(label("Profil", "section"))
        self.profiles = QComboBox()
        self.profiles.setAccessibleName("Profil de personnalité")
        self.profiles.addItems([p[0] for p in self.book["profiles"]])
        self.profiles.currentIndexChanged.connect(self._profile)
        right.addWidget(self.profiles)
        self.description = label("", "soft")
        self.description.setWordWrap(True)
        right.addWidget(self.description)
        right.addSpacing(6)
        right.addWidget(label("État du moment", "section"))
        grid = self.grid = QGridLayout()
        grid.setHorizontalSpacing(10)
        grid.setVerticalSpacing(11)
        self.meters = []
        for i, (name, color) in enumerate(METERS):
            bar = QProgressBar()
            bar.setTextVisible(False)
            bar.setAccessibleName(name)
            bar.setFixedHeight(9)
            bar.setStyleSheet("QProgressBar::chunk { background: " + color + "; border-radius: 4px; }")
            value = label("100", "number")
            value.setAlignment(Qt.AlignRight | Qt.AlignVCenter)
            value.setMinimumWidth(value.sizeHint().width() + 4)
            grid.addWidget(label(name), i, 0)
            grid.addWidget(bar, i, 1)
            grid.addWidget(value, i, 2)
            self.meters.append((bar, value))
        grid.setColumnStretch(1, 1)
        right.addLayout(grid)
        right.addStretch()
        right.addWidget(label("Comportement", "section"))
        self.checks = []
        for option in OPTIONS:
            box = QCheckBox(option)
            box.setCursor(Qt.PointingHandCursor)
            box.toggled.connect(self._options)
            right.addWidget(box)
            self.checks.append(box)
        columns.addWidget(side, 3)
        return live

    def _library(self):
        widget = QWidget()
        layout = QVBoxLayout(widget)
        layout.setContentsMargins(0, 13, 0, 0)
        row = QHBoxLayout()
        self.search = QLineEdit()
        self.search.setPlaceholderText("Rechercher une scène ou une pensée…")
        self.search.setAccessibleName("Rechercher dans le répertoire")
        self.search.setClearButtonEnabled(True)
        self.search.textChanged.connect(self._filter)
        row.addWidget(self.search, 1)
        self.category = QComboBox()
        self.category.setAccessibleName("Type de scène")
        self.category.addItems(["Toutes les scènes", "Classiques", "Secrètes"])
        self.category.currentIndexChanged.connect(self._filter)
        row.addWidget(self.category)
        layout.addLayout(row)
        self.library = QListWidget()
        self.library.setAccessibleName("Répertoire des expressions")
        self.library.setIconSize(QSize(18, 18))
        self.library.setAlternatingRowColors(True)
        self.library.itemActivated.connect(self._launch_item)
        self.library.currentItemChanged.connect(self._selection)
        layout.addWidget(self.library, 1)
        footer = QHBoxLayout()
        self.summary = label("", "soft")
        self.summary.setWordWrap(True)
        footer.addWidget(self.summary, 1)
        self.start = button("Jouer la scène", self._launch_item, True)
        footer.addWidget(self.start)
        layout.addLayout(footer)
        return widget

    def _filter(self):
        self.library.clear()
        query = self.search.text().casefold().strip()
        category = self.category.currentIndex()
        for i, scene in enumerate(self.book["scenes"]):
            if category and category != 1 + int(scene["secret"]):
                continue
            if query not in (scene["title"] + " " + scene["thought"]).casefold():
                continue
            color = self.book["emotions"][scene["beats"][0][0]][1]
            duration = sum(beat[2] for beat in scene["beats"]) / 1000
            badge = "    ·    Secrète" if scene["secret"] else ""
            row = QListWidgetItem(dot("#" + color), f"{scene['title']}    ·    {duration:.1f} s{badge}")
            row.setData(Qt.UserRole, i)
            row.setToolTip(scene["thought"])
            self.library.addItem(row)
        self.library.setCurrentRow(0)
        self._selection()

    def _selection(self):
        row = self.library.currentItem()
        scene = self.book["scenes"][row.data(Qt.UserRole)] if row else None
        locked = scene and scene["secret"] and not self.actor.secrets
        self.start.setEnabled(bool(scene and not locked))
        if locked:
            self.summary.setText("Active les scènes secrètes dans Personnalité pour la jouer.")
        elif scene:
            self.summary.setText(f"« {scene['thought']} »")
        else:
            self.summary.setText("Aucune scène trouvée.")

    def _launch_item(self):
        if self.start.isEnabled():
            self.perform(self.library.currentItem().data(Qt.UserRole))

    def _restore(self):
        index = 1
        if self.settings is not None:
            saved = self.settings.value("profile", "Pixel")
            index = self.profiles.findText(str(saved))
        self.profiles.blockSignals(True)
        self.profiles.setCurrentIndex(index if index >= 0 else 1)
        self.profiles.blockSignals(False)
        for i, (key, default) in enumerate(
            zip(("auto", "audio", "nap", "secrets"), (True, False, True, True))
        ):
            box = self.checks[i]
            box.setProperty("setting", key)
            v = self.settings.value(key, default) if self.settings is not None else default
            box.blockSignals(True)
            box.setChecked(str(v).lower() == "true")
            box.blockSignals(False)
        self._profile()
        self._options()
        self._filter()
        self.pick.setCurrentIndex(4)

    def _profile(self):
        index = self.profiles.currentIndex()
        self.speaker.stop()
        self.actor.set_profile(index)
        self.description.setText(DESCRIPTIONS[index])
        if self.settings is not None:
            self.settings.setValue("profile", self.profiles.currentText())
        self._present()

    def _options(self):
        self.actor.configure(*(box.isChecked() for box in self.checks))
        selected = self.pick.currentData()
        self.pick.clear()
        for i, scene in enumerate(self.book["scenes"]):
            if not scene["secret"] or self.actor.secrets:
                self.pick.addItem(scene["title"], i)
        self.pick.setCurrentIndex(max(0, self.pick.findData(selected)))
        self._selection()
        self._sync_clock()
        if self.settings is not None:
            for box in self.checks:
                self.settings.setValue(box.property("setting"), box.isChecked())
        self._present()

    def _play_pick(self):
        self.perform(self.pick.currentData())

    def random_scene(self):
        self.perform(self.actor.choose())

    def perform(self, index):
        if not self.actor.play(index):
            return
        self.pick.setCurrentIndex(self.pick.findData(index))
        self.paused = False
        self.tabs.setCurrentIndex(0)
        self._sync_clock()
        self._present()
        self._play_cue()
        self.stage.advance(0)

    def toggle_pause(self):
        self.paused = not self.paused
        self._sync_clock()
        self._present()

    def _sync_clock(self):
        showing = self.tabs.currentIndex() == 0
        self.pause.setVisible(showing)
        self.pause.setText("Reprendre" if self.paused else "Pause")
        if not showing or self.paused or not self.isVisible():
            self.timer.stop()
            self.speaker.close()
            return
        self.clock.start()
        self.timer.start()
        if self.actor.sound:
            if not self.speaker.open():
                self.message.setText(
                    "Son indisponible. Vérifie la sortie audio et l’installation de miniaudio."
                )
                self.message.show()
                self.checks[1].setChecked(False)
            else:
                self.message.hide()
        else:
            self.speaker.close()

    def resizeEvent(self, event):
        super().resizeEvent(event)
        compact = self.height() < 700 or self.width() < 900
        if compact == self.compact:
            return
        self.compact = compact
        self.main_layout.setContentsMargins(*((12, 6, 12, 8) if compact else (24, 18, 24, 20)))
        self.main_layout.setSpacing(5 if compact else 15)
        self.columns.setSpacing(10 if compact else 16)
        self.columns.setContentsMargins(0, 7 if compact else 13, 0, 0)
        for layout in (self.bottom_layout, self.side_layout):
            layout.setSpacing(6 if compact else 11)
            layout.setContentsMargins(*((12, 10, 12, 10) if compact else (20, 18, 20, 18)))
        self.grid.setVerticalSpacing(6 if compact else 11)

    def showEvent(self, event):
        super().showEvent(event)
        self._sync_clock()

    def hideEvent(self, event):
        self.timer.stop()
        self.speaker.close()
        super().hideEvent(event)

    def _play_cue(self):
        cue = self.actor.take_sound()
        if cue and self.timer.isActive():
            self.speaker.play(cue)

    def tick(self):
        self.step(min(150, self.clock.restart()))

    def step(self, ms):
        self.actor.advance(ms)
        self.stage.advance(ms)
        self._play_cue()
        self._present()

    def _present(self):
        actor = self.actor
        title = self.profiles.currentText()
        thought = REST[actor.profile]
        if actor.napping:
            title += " fait la sieste"
            thought = "Zzz… juste le temps de recharger mes ailes."
        elif actor.scene:
            title = actor.scene["title"]
            thought = actor.scene["thought"]
        if self.title.text() != title:
            self.title.setText(title)
            self.thought.setText("« " + thought + " »")
        emotion = "En pause" if self.paused else self.book["emotions"][actor.emotion][0]
        if self.mood.text() != emotion:
            self.mood.setText(emotion)
        description = emotion + ". " + thought
        if self.stage.accessibleDescription() != description:
            self.stage.setAccessibleDescription(description)
        for level, (bar, value) in zip(actor.levels, self.meters):
            if bar.value() != level:
                bar.setValue(level)
                value.setText(str(level))


def main():
    app = QApplication(sys.argv)
    app.setStyle("Fusion")
    app.setPalette(app.style().standardPalette())
    window = PersonalityPanel(QSettings("Compagnon", "Atelier"))
    window.resize(1060, 724)
    window.show()
    sys.exit(app.exec())


if __name__ == "__main__":
    main()
