"""Read-only snapshots and explicit commands for the optional Turret2 expression mode."""

import json
from pathlib import Path

from PySide6.QtCore import Qt, Signal
from PySide6.QtWidgets import (
    QCheckBox, QComboBox, QFormLayout, QGridLayout, QGroupBox, QHBoxLayout, QLabel,
    QProgressBar, QPushButton, QScrollArea, QVBoxLayout, QWidget,
)

if __package__:
    from .personality_portrait import Portrait
else:
    from personality_portrait import Portrait

CATALOG = Path(__file__).resolve().parent / "assets" / "personality.json"
OPTIONS = ("Scènes spontanées", "Sons courts", "Siestes", "Scènes secrètes")
LEVELS = ("Énergie", "Humeur", "Curiosité", "Patience", "Ennui")


def _bounded(value, maximum):
    return type(value) is int and 0 <= value <= maximum


class PersonalityPanel(QScrollArea):
    command = Signal(str)

    def __init__(self):
        super().__init__()
        self.setWidgetResizable(True)
        self.setFrameShape(QScrollArea.NoFrame)
        try:
            self.book = json.loads(CATALOG.read_text(encoding="utf-8"))
            self.profiles = [p[0] for p in self.book["profiles"]]
            if (self.book["version"] != 1 or len(self.profiles) != 7
                    or len(self.book["emotions"]) != 15 or len(self.book["scenes"]) != 40):
                raise ValueError("Invalid catalogue")
        except (OSError, ValueError, KeyError, TypeError, IndexError):
            self.book = None
            self.setWidget(QLabel("Catalogue des expressions indisponible."))
            return

        page = QWidget()
        self.setWidget(page)
        grid = QGridLayout(page)
        grid.setColumnStretch(0, 3)
        grid.setColumnStretch(1, 2)
        grid.setRowStretch(0, 1)
        grid.setHorizontalSpacing(18)
        grid.setVerticalSpacing(14)
        self.active = False
        self.last_settings = None

        live = QGroupBox("Turret2  /  Expression")
        live_layout = QVBoxLayout(live)
        self.caption = QLabel()
        font = self.caption.font()
        font.setBold(True)
        font.setPointSizeF(max(14, self.font().pointSizeF() * 1.4))
        self.caption.setFont(font)
        self.portrait = Portrait()
        self.thought = QLabel()
        self.thought.setWordWrap(True)
        self.thought.setMinimumHeight(self.fontMetrics().lineSpacing() * 2 + 6)
        self.caption.setAlignment(Qt.AlignCenter)
        self.thought.setAlignment(Qt.AlignCenter)
        live_layout.addWidget(self.caption)
        live_layout.addWidget(self.portrait, 1)
        live_layout.addWidget(self.thought)
        grid.addWidget(live, 0, 0)

        settings = QGroupBox("Personnalité")
        controls = QVBoxLayout(settings)
        self.profile = QComboBox()
        self.profile.addItems(self.profiles)
        self.profile.setCurrentText("Pixel")
        form = QFormLayout()
        form.addRow("&Profil", self.profile)
        controls.addLayout(form)
        options = QGridLayout()
        self.checks = []
        for i, text in enumerate(OPTIONS):
            check = QCheckBox(text)
            check.setChecked(i != 1)
            self.checks.append(check)
            options.addWidget(check, i // 2, i % 2)
        controls.addLayout(options)
        self.apply = QPushButton()
        self.stop = QPushButton("Arrêter")
        self.apply.clicked.connect(self._send_settings)
        self.stop.clicked.connect(lambda: self.command.emit("personality off"))
        buttons = QHBoxLayout()
        buttons.addWidget(self.apply)
        buttons.addWidget(self.stop)
        controls.addLayout(buttons)
        self.state = QLabel()
        self.state.setWordWrap(True)
        controls.addWidget(self.state)
        controls.addStretch()
        hint = QLabel("L’œil et les lumières latérales s’animent. Les ailes sont illustrées à l’écran. "
                      "Après l’arrêt, la Turret2 reste en mode manuel.")
        hint.setObjectName("formHint")
        hint.setWordWrap(True)
        controls.addWidget(hint)
        grid.addWidget(settings, 0, 1)

        levels = QGroupBox("État du personnage")
        bars = QFormLayout(levels)
        self.meters = []
        self.readouts = []
        for name in LEVELS:
            meter = QProgressBar()
            meter.setAccessibleName(name)
            meter.setRange(0, 100)
            meter.setTextVisible(False)
            readout = QLabel("—")
            readout.setMinimumWidth(self.fontMetrics().horizontalAdvance("100 %"))
            readout.setAlignment(Qt.AlignRight | Qt.AlignVCenter)
            row = QHBoxLayout()
            row.addWidget(meter, 1)
            row.addWidget(readout)
            self.readouts.append(readout)
            self.meters.append(meter)
            bars.addRow(name, row)
        grid.addWidget(levels, 1, 0)

        library = QGroupBox("Scènes")
        catalog = QVBoxLayout(library)
        self.scene = QComboBox()
        self.scene.setAccessibleName("Scène à jouer")
        self.play = QPushButton("Jouer la scène")
        self.play.clicked.connect(lambda: self.command.emit(f"personality play {self.scene.currentData()}"))
        self.preview = QLabel()
        self.preview.setWordWrap(True)
        self.preview.setObjectName("formHint")
        catalog.addWidget(self.scene)
        catalog.addWidget(self.preview, 1)
        catalog.addWidget(self.play)
        grid.addWidget(library, 1, 1)
        self.scene.currentIndexChanged.connect(self._preview)
        self._list_scenes(True)
        self.offline()

    def _list_scenes(self, secrets):
        selected = self.scene.currentData()
        self.scene.clear()
        for number, item in enumerate(self.book["scenes"], 1):
            if secrets or not item["secret"]:
                tag = "  ·  Secret" if item["secret"] else ""
                self.scene.addItem(f"{number:02d}   {item['title']}{tag}", number)
        self.scene.setCurrentIndex(max(0, self.scene.findData(selected)))

    def _preview(self):
        number = self.scene.currentData()
        if number:
            scene = self.book["scenes"][number - 1]
            seconds = sum(beat[2] for beat in scene["beats"]) / 1000
            duration = f"{seconds:g}".replace(".", ",")
            self.preview.setText(f"« {scene['thought']} »\n{duration} s")

    def _send_settings(self):
        flags = sum(1 << i for i, check in enumerate(self.checks) if check.isChecked())
        verb = "set" if self.active else "on"
        self.command.emit(f"personality {verb} {self.profile.currentText()} {flags}")

    def offline(self):
        if self.book is not None:
            self._inactive("En attente de la Turret2…", False)

    def _inactive(self, message, ready):
        if self.active:
            self._list_scenes(True)
        self.active = False
        self.last_settings = None
        self.state.setText(message)
        self.caption.setText("Personnalité désactivée" if ready else "Aperçu")
        self.thought.setText("Les expressions apparaîtront ici à l’activation du mode.")
        self.apply.setText("Activer")
        self.apply.setEnabled(ready)
        self.stop.setEnabled(False)
        self.play.setEnabled(False)
        self.portrait.set_frame()
        for meter, readout in zip(self.meters, self.readouts):
            meter.reset()
            readout.setText("—")

    def _valid(self, data):
        return (
            data.get("profile") in self.profiles
            and _bounded(data.get("flags"), 15)
            and _bounded(data.get("scene"), len(self.book["scenes"]))
            and isinstance(data.get("emotion"), str)
            and data["emotion"] in self.book["emotions"]
            and type(data.get("asleep")) is bool
            and _bounded(data.get("brightness"), 100)
            and _bounded(data.get("sides"), 3)
            and isinstance(data.get("levels"), list) and len(data["levels"]) == len(LEVELS)
            and all(_bounded(v, 100) for v in data["levels"])
        )

    def sync(self, status):
        """Only the device confirms a change. Repeated polls preserve unsent edits."""
        if self.book is None:
            return
        data = status.get("personality")
        if not isinstance(data, dict) or data.get("version") != self.book["version"]:
            self._inactive("Ce firmware ne propose pas cette version du mode Personnalité.", False)
            return
        if data.get("active") is False:
            ready = (status.get("state") in ("Idle", "Manual") and not status.get("pwrFlt")
                     and not status.get("reducedMode"))
            self._inactive("Prête à s’animer." if ready else "Activation indisponible dans cet état.", ready)
            return
        if data.get("active") is not True or not self._valid(data):
            self._inactive("Données incomplètes. Vérifiez la connexion.", False)
            self.stop.setEnabled(data.get("active") is True)
            return

        self.active = True
        settings = data["profile"], data["flags"]
        if settings != self.last_settings:
            self.profile.setCurrentText(data["profile"])
            for i, check in enumerate(self.checks):
                check.setChecked(bool(data["flags"] & (1 << i)))
            self._list_scenes(bool(data["flags"] & 8))
            self.last_settings = settings
        self.apply.setText("Appliquer")
        self.apply.setEnabled(True)
        self.stop.setEnabled(True)
        self.play.setEnabled(True)
        emotion, rgb, *_ = self.book["emotions"][data["emotion"]]
        self.caption.setText(f"{data['profile']}   ·   {emotion}")
        self.portrait.set_frame(data, "#" + rgb)
        number = data["scene"]
        if number:
            scene = self.book["scenes"][number - 1]
            self.state.setText("En scène  ·  " + scene["title"])
            self.thought.setText("« " + scene["thought"] + " »")
        elif data["asleep"]:
            self.state.setText("Sieste en cours")
            self.thought.setText("« Encore cinq minutes… »")
        else:
            self.state.setText("Mode actif  ·  Au repos")
            self.thought.setText("« Je me demande ce qu’on va faire ensuite… »")
        for meter, readout, value in zip(self.meters, self.readouts, data["levels"]):
            meter.setValue(value)
            readout.setText(f"{value} %")
