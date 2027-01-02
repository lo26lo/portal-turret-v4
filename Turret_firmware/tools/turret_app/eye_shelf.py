"""The AMOLED eye seen from the Eye studio: sends it the animation being made, shows it there while it
changes, leaves it in its memory, and lists what it keeps.

The console of the eye is the one of the OLED tab (amoled_eye.AmoledEyeBox). What is said on it:
Eye_firmware/OeilTourelle/src/atelier.h.
"""

import re
import time

from PySide6.QtCore import Qt, QTimer
from PySide6.QtWidgets import (
    QCheckBox,
    QComboBox,
    QGroupBox,
    QHBoxLayout,
    QLabel,
    QListWidget,
    QListWidgetItem,
    QMessageBox,
    QProgressBar,
    QPushButton,
    QVBoxLayout,
    QWidget,
)

try:
    from . import eye_frames as ef
    from . import eye_project as ep
except ImportError:  # run as a script from tools/turret_app
    import eye_frames as ef  # type: ignore
    import eye_project as ep  # type: ignore

MOST = 3 << 20           # bytes the eye receives (atelier.cpp: TAILLE_MAX)
TRIAL, FIRST, LAST = 100, 60, 99  # the number of what was just sent; those of new animations
ENTRY = re.compile(r"ATELIER (\d+) (\d+) (\d+)(?: (.*))?$")
REASONS = {  # what the eye says when it refuses
    "pas de place reservee": "this eye has no room for animations: flash its whole firmware image (OLED tab)",
    "plus assez de place": "not enough room left on the eye: delete an animation first",
    "trop d'animations": "the eye keeps too many animations: delete one first",
    "pas assez de memoire": "the eye has not enough memory for it",
    "la flash ne repond pas": "the memory of the eye does not answer",
    "interrompue": "the exchange was interrupted: try again",
    "octets abimes": "it was damaged on its way: try again",
    "rien a garder": "the eye has nothing to keep: show it an animation first",
    "aucune de ce numero": "the eye has none with this number",
    "taille": "too large for the eye",
}


def reason(text):
    return next((said for start, said in REASONS.items() if text.startswith(start)), text)


def bytes_text(count):
    return f"{count / 1048576:.1f} MB" if count >= 1 << 20 else f"{max(1, round(count / 1024))} KB"


class EyeShelf(QGroupBox):
    def __init__(self, studio, eye, confirm=None):
        super().__init__("On the eye")
        self.studio, self.eye, self.console = studio, eye, eye.console
        self.confirm = confirm or (lambda text: QMessageBox.question(self, "On the eye", text) == QMessageBox.StandardButton.Yes)
        self.version = 0                         # of the project; the file below is that of data_version
        self.data, self.data_version = None, -1
        self.on_eye = -1                         # the version the eye shows
        self.wanted = ""                         # what to do with the file once it is made: "show", "keep" or "live"
        self.number, self.piece = 0, -1          # under which number to keep it, and which one it is (StudioPanel.piece)
        self.numbers = {}                        # of those kept from here: {which one: (its number, its name on the eye)}
        self.picked = (-1, 0)                    # which one, and the number chosen for it by hand (0: a new one)
        self.work, self.packer = None, None
        self.known, self.coming, self.kept, self.free, self.total = None, None, [], 0, 0

        layout = QVBoxLayout(self)
        row = QHBoxLayout()
        self.status = QLabel()
        self.status.setWordWrap(True)
        row.addWidget(self.status, 1)
        self.connect_button = QPushButton("Connect")
        self.connect_button.setToolTip("To the port chosen in the OLED tab; the eye does not restart")
        self.connect_button.clicked.connect(lambda _=False: self.connect_eye())
        row.addWidget(self.connect_button)
        self.fit = QPushButton("Size and rotation…")
        self.fit.setToolTip("Of its picture on the screen")
        self.fit.clicked.connect(lambda _=False: self.eye.open_fit())
        row.addWidget(self.fit)
        layout.addLayout(row)
        row = QHBoxLayout()
        self.show_button = QPushButton("Show on the eye")
        self.show_button.setObjectName("logPrimary")
        self.show_button.clicked.connect(lambda _=False: self.want("show"))
        row.addWidget(self.show_button)
        self.back = QPushButton("Back to normal")
        self.back.setToolTip("The eye follows what it sees again")
        self.back.clicked.connect(lambda _=False: self.to_normal())
        row.addWidget(self.back)
        self.live = QCheckBox("Live")
        self.live.setToolTip("The eye follows what you change here")
        self.live.clicked.connect(lambda _: self.moment_changed())
        row.addWidget(self.live)
        row.addStretch()
        layout.addLayout(row)
        row = QHBoxLayout()
        self.progress = QProgressBar()
        self.progress.setRange(0, 100)
        self.progress.setMaximumHeight(8)
        self.progress.setTextVisible(False)
        row.addWidget(self.progress, 1)
        self.size = QLabel()
        self.size.setObjectName("formHint")
        row.addWidget(self.size)
        layout.addLayout(row)
        row = QHBoxLayout()
        self.place = QComboBox()
        self.place.setToolTip("Its number on the eye: a new one, or that of an animation it replaces")
        self.place.setAccessibleName("Number on the eye")
        self.place.setSizeAdjustPolicy(QComboBox.SizeAdjustPolicy.AdjustToMinimumContentsLengthWithIcon)
        self.place.activated.connect(self.pick)
        row.addWidget(self.place, 1)
        self.keep_button = QPushButton("Keep on the eye")
        self.keep_button.setToolTip("It stays there without the PC, after a restart too")
        self.keep_button.clicked.connect(lambda _=False: self.keep())
        row.addWidget(self.keep_button)
        layout.addLayout(row)
        self.keeps = QWidget()  # what the eye keeps, shown when there is something
        layout.addWidget(self.keeps)
        layout = QVBoxLayout(self.keeps)
        layout.setContentsMargins(0, 0, 0, 0)
        self.list = QListWidget()
        self.list.setFixedHeight(76)
        self.list.setAccessibleName("Animations kept on the eye")
        self.list.itemDoubleClicked.connect(lambda _: self.play())
        layout.addWidget(self.list)
        row = QHBoxLayout()
        self.room = QLabel()
        self.room.setObjectName("formHint")
        row.addWidget(self.room, 1)
        self.buttons = []
        for title, tip, action in (("Play", "The chosen animation, in a loop", self.play),
                                   ("Delete", "The chosen animation, from the memory of the eye", self.delete)):
            one = QPushButton(title)
            one.setToolTip(tip)
            one.clicked.connect(lambda _=False, a=action: a())
            row.addWidget(one)
            self.buttons.append(one)
        layout.addLayout(row)

        self.packing = QTimer(self)              # makes the file, little by little
        self.packing.timeout.connect(self.step)
        self.settled = QTimer(self)              # the project has not moved for a moment
        self.settled.setSingleShot(True)
        self.settled.setInterval(400)
        self.settled.timeout.connect(self.pack)
        self.following = QTimer(self)            # of the live view
        self.following.setSingleShot(True)
        self.following.setInterval(40)
        self.following.timeout.connect(self.follow)
        self.answer = QTimer(self)               # an eye that does not know "atelier" says nothing of it
        self.answer.setSingleShot(True)
        self.answer.setInterval(2500)
        self.answer.timeout.connect(self.unknown)
        self.console.line.connect(self.on_line)
        self.console.state.connect(self.on_state)
        self.console.progress.connect(self.progress.setValue)
        self.console.uploaded.connect(self.on_uploaded)
        self.show_list()
        self.show_status()

    # ---- the link
    def connect_eye(self):
        self.eye.set_connected(True)
        if not self.console.wanted:
            self.tell("Plug in the eye's own USB, then choose its port in the OLED tab.")

    def look(self):
        """The tab is shown: what the eye keeps, unless it is known."""
        if self.console.is_open() and self.known is None:
            self.ask()

    def ask(self):
        self.answer.start()
        self.console.send("atelier")

    def unknown(self):
        if self.coming is None:
            self.known = False
            self.show_status()

    def on_state(self, is_open, message):
        self.known, self.on_eye = None, -1
        if is_open and self.isVisible():
            QTimer.singleShot(300, self.look)
        self.show_status()

    def show_status(self):
        linked = self.console.is_open()
        rate = self.eye.stats.shown.get("fps") if linked else None
        text = f"On {self.console.port}" + (f" · {rate} frames/s" if rate else "") if linked else "The eye is not connected."
        if linked and self.known is False:
            text = "This eye does not know the studio yet: flash its new firmware (OLED tab)."
        self.status.setText(text)
        self.connect_button.setVisible(not linked)
        self.fit.setVisible(linked)
        for one in (self.show_button, self.live, self.back, *self.buttons):
            one.setEnabled(linked and self.known is not False)
        self.keep_button.setEnabled(linked and bool(self.known))

    def tell(self, text):
        self.studio.say(text)

    def on_line(self, text):
        if text.startswith("Rendu "):
            self.show_status()
            return
        if not text.startswith("ATELIER "):
            return
        words = text.split(" ")
        entry = ENTRY.match(text)
        if words[1] == "LISTE" and len(words) == 5:
            self.answer.stop()
            self.coming, self.free, self.total = [], int(words[3]), int(words[4])
        elif entry and self.coming is not None:
            self.coming.append((int(entry[1]), int(entry[2]), int(entry[3]), entry[4] or ""))
        elif words[1] == "FIN" and self.coming is not None:
            self.kept, self.coming, self.known = [one for one in self.coming if one[0] != TRIAL], None, True
            self.show_list()
            self.show_status()
        elif words[1] in ("GARDEE", "EFFACEE"):
            number = int(words[2])
            self.numbers = {piece: one for piece, one in self.numbers.items() if one[0] != number}
            if words[1] == "GARDEE":
                if number == self.number:
                    self.numbers[self.piece], self.picked = (number, self.title), (-1, 0)
                self.tell(f"The eye keeps it, number {number}.")
            else:
                self.tell(f"Number {number} is gone from the eye.")
            self.ask()
        elif words[1] == "NON" and not self.console.busy():
            self.tell("The eye: " + reason(text[12:]) + ".")

    # ---- what it keeps
    def show_list(self):
        row = self.list.currentRow()
        self.list.clear()
        for number, images, size, name in self.kept:
            item = QListWidgetItem(f"{number:02d}  {name or '(no name)'} · {images / ef.IPS:.1f} s · {bytes_text(size)}")
            item.setData(Qt.ItemDataRole.UserRole, number)
            self.list.addItem(item)
        self.list.setCurrentRow(min(max(0, row), self.list.count() - 1))
        self.room.setText(f"{bytes_text(self.free)} free")
        self.keeps.setVisible(bool(self.kept))
        self.show_places()

    def names(self):
        return {number: name for number, _, _, name in self.kept}

    def own(self):
        """The number of the animation being made, if the eye keeps it already; else 0. After a restart of the
        client only its name tells, if somebody chose it."""
        names = self.names()
        number, name = self.numbers.get(self.studio.piece, (0, ""))
        if number and names.get(number) == name:
            return number
        title = ef.eye_name(self.studio.project.name)
        if title == ep.NAMELESS or any(title == ef.eye_name(item.name) for item in self.studio.library):
            return 0
        return next((number for number, name in names.items() if name == title), 0)

    def pick(self, index):
        number = self.place.itemData(index)
        self.picked = (self.studio.piece, 0 if number >= FIRST and number not in self.names() else number)

    def show_places(self):
        """The numbers it can have on the eye. Proposed: the one it has there, or a new one; never that of another one."""
        names = self.names()
        self.place.clear()
        new = next((n for n in range(FIRST, LAST + 1) if n not in names), None)
        if new is not None:
            self.place.addItem(f"New, number {new}", new)
        for number, name in names.items():
            if number >= FIRST:
                self.place.addItem(f"Instead of {number} {name}", number)
        for item in self.studio.library:
            self.place.addItem(f"Instead of {item.number:02d} {names.get(item.number, item.name)}", item.number)
        wanted = self.picked[1] if self.picked[0] == self.studio.piece else self.own()
        self.place.setCurrentIndex(max(0, self.place.findData(wanted)))

    def chosen(self):
        item = self.list.currentItem()
        return item.data(Qt.ItemDataRole.UserRole) if item is not None else None

    def to_normal(self):
        self.live.setChecked(False)
        self.on_eye = -1
        self.eye.send("auto")

    def play(self):
        if self.chosen() is not None:
            self.live.setChecked(False)
            self.on_eye = -1
            self.eye.send(f"boucle {self.chosen()}")

    def delete(self):
        number = self.chosen()
        if number is not None and self.confirm(f"Delete {self.list.currentItem().text()} from the eye?"):
            self.eye.send(f"atelier effacer {number}")

    def keep(self):
        number = self.place.currentData() or FIRST
        there = self.names().get(number)
        if there is not None and (number != self.own() or there != ef.eye_name(self.studio.project.name)) and not self.confirm(
                f"The eye keeps “{there or '(no name)'}” under number {number}. Replace it?"):
            return
        self.number, self.piece = number, self.studio.piece
        if self.on_eye == self.version and not self.console.busy():
            self.eye.send(f"atelier garder {self.number}")
            self.tell("The eye writes it in its memory…")
        else:
            self.want("keep")

    # ---- making its file
    def project_changed(self):
        self.version += 1
        self.work = None
        self.packing.stop()
        self.settled.start()
        self.moment_changed()

    def pack(self):
        """Starts to make the file of the project as it is."""
        self.settled.stop()
        if self.data_version == self.version:
            self.done()
        elif self.work is None:
            self.packer = ef.Packer()
            self.work = self.studio.project.copy().frames(self.studio.library)
            self.packing.start(0)

    def step(self, slice_=.006):
        """A few milliseconds of it."""
        till = time.perf_counter() + slice_
        while self.work is not None and time.perf_counter() < till:
            frame = next(self.work, None)
            if frame is not None:
                self.packer.add(frame)
            if frame is None or self.packer.size() > MOST:
                self.work = None
                self.packing.stop()
                self.data_version, self.title = self.version, ef.eye_name(self.studio.project.name)
                self.data = self.packer.file(self.title) if self.packer.size() <= MOST else None
                self.size.setText(bytes_text(len(self.data)) if self.data else f"more than {bytes_text(MOST)}: too much for the eye")
                self.size.setToolTip("" if self.data else "Shorter, a picture with less detail or fewer colours, or one that does not move")
                self.done()

    def finish(self):
        """Before another animation is taken up: what was asked of this one is done at once."""
        if self.wanted in ("show", "keep"):
            self.pack()
            while self.work is not None:
                self.step()

    def done(self):
        """The file is ready: what was it for?"""
        wanted, self.wanted = self.wanted, ""
        if self.data is None:
            if wanted in ("show", "keep"):
                self.tell("Too much for the eye: make it shorter, or its pictures simpler.")
        elif wanted in ("show", "keep") or (wanted == "live" and self.live.isChecked() and self.studio.playing):
            if self.console.upload(self.data, live=wanted == "live"):
                self.on_eye = self.version
                self.keeping = wanted == "keep"
            elif wanted != "live":
                self.tell("The eye is not connected.")

    keeping = False  # once it is there, it has to be kept
    title = ""       # the name in the file

    def want(self, what):
        self.wanted = what
        if what == "show":
            self.tell("On its way to the eye…")
        self.pack()

    def on_uploaded(self, ok, message, live):
        if not ok:
            self.on_eye, self.keeping = -1, False
            self.tell("The eye: " + reason(message) + ".")
        elif self.keeping:
            self.keeping = False
            self.eye.send(f"atelier garder {self.number}")
            self.tell("The eye writes it in its memory…")
        elif not live:
            self.tell("The eye shows it.")

    # ---- live
    def moment_changed(self):
        """Another moment is shown, it is played, or paused."""
        if self.live.isChecked() and not self.following.isActive():
            self.following.start()

    def follow(self):
        """What the studio shows now, on the eye: the whole animation when it plays, else one picture."""
        if not self.live.isChecked() or not self.console.is_open():
            return
        if self.console.busy():
            self.following.start()
        elif not self.studio.playing:
            self.on_eye = -1
            self.console.upload(ef.pack([self.studio.frame_now()], self.studio.project.name), live=True)
        elif self.on_eye != self.version:
            self.wanted = self.wanted or "live"
            if self.data_version == self.version:
                self.done()
