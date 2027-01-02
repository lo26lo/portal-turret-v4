"""Eye studio tab: animations for the AMOLED eye, made from poses, texts, pictures and stickers, or
from the eye's own clips and scenes, changed at will. They are seen here as the eye draws them,
shown on it over USB, and kept in its memory (docs/client-pc.md).

StudioPanel holds the project being worked on (eye_project.Project), plays it and undoes; the
panels on the sides only show it and change it through StudioPanel.edit. eye_shelf.py talks to
the eye.
"""

import math
import os
import re
import time
from contextlib import contextmanager

from PySide6.QtCore import QElapsedTimer, QFile, QSettings, QSize, QStandardPaths, Qt, QTimer, Signal
from PySide6.QtGui import QColor, QFont, QIcon, QKeySequence, QPainter, QPixmap, QShortcut
from PySide6.QtWidgets import (
    QCheckBox,
    QComboBox,
    QDialog,
    QDialogButtonBox,
    QFileDialog,
    QFontComboBox,
    QFormLayout,
    QGridLayout,
    QGroupBox,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QListView,
    QListWidget,
    QListWidgetItem,
    QPushButton,
    QSpinBox,
    QSplitter,
    QTabBar,
    QTabWidget,
    QToolButton,
    QVBoxLayout,
    QWidget,
)

try:
    from . import eye_draw as ed
    from . import eye_frames as ef
    from . import eye_import, eye_paint
    from . import eye_project as ep
    from .eye_shelf import EyeShelf
    from .eye_widgets import (
        ColorButton,
        EyeView,
        LittleByLittle,
        NumberBox,
        NumberRow,
        OneLine,
        Page,
        TimeLine,
        eye_icon,
    )
except ImportError:  # run as a script from tools/turret_app
    import eye_draw as ed  # type: ignore
    import eye_frames as ef  # type: ignore
    import eye_import  # type: ignore
    import eye_paint  # type: ignore
    import eye_project as ep  # type: ignore
    from eye_shelf import EyeShelf  # type: ignore
    from eye_widgets import (  # type: ignore
        ColorButton,
        EyeView,
        LittleByLittle,
        NumberBox,
        NumberRow,
        OneLine,
        Page,
        TimeLine,
        eye_icon,
    )

POSE_GROUPS = (("Gaze and head", ("x", "y", "tilt")),
               ("Lids", ("opening", "blink", "squint", "droop", "anger", "sad", "laugh", "joy")),
               ("Pupil and light", ("pupil", "light", "charge", "beam", "beam_at", "turn", "awake")))
BASES = {"poses": "Poses of my own", "library": "One of the eye's animations", "blank": "Nothing: texts and pictures alone"}


def new_eye():
    """What the studio starts with: an eye that looks around and blinks."""
    return ep.Project(length=4.0, blinks=3.0, life=.5)


def file_name(name):
    return (re.sub(r'[\\/:*?"<>|\x00-\x1f]', "_", name).strip(" .") or "Animation") + ep.SUFFIX


def hint(text):
    label = QLabel(text)
    label.setObjectName("formHint")
    label.setWordWrap(True)
    return label


def button(text, action, tip=""):
    out = QPushButton(text)
    out.clicked.connect(lambda _=False: action())
    if tip:
        out.setToolTip(tip)
    return out


def combo(choices, action):
    """{value: title} as a list to choose from."""
    out = QComboBox()
    for value, title in choices.items():
        out.addItem(title, value)
    out.activated.connect(lambda index: action(out.itemData(index)))
    return out


def sticker_icon(kind, side=40, ratio=2.0):
    """A sticker on a dark tile."""
    pixmap = QPixmap(round(side * ratio), round(side * ratio))
    pixmap.fill(Qt.GlobalColor.transparent)
    painter = QPainter(pixmap)
    painter.setRenderHint(QPainter.RenderHint.Antialiasing)
    painter.scale(ratio, ratio)
    painter.setPen(Qt.PenStyle.NoPen)
    painter.setBrush(QColor("#15191e"))
    painter.drawRoundedRect(0, 0, side, side, 6, 6)
    painter.setClipRect(0, 0, side, side)
    frame, sticker = ef.Frame(), ep.Sticker(kind, color=ed.KINDS[kind].color)
    sticker.draw(frame, .3, 2)
    painter.translate(side / 2, side / 2)
    painter.scale(*(side / 2 / (max(sticker.reach()) + 8),) * 2)
    for shape in frame.shapes[ef.ON_TOP]:
        eye_paint.paint_shape(painter, shape)
    painter.end()
    pixmap.setDevicePixelRatio(ratio)
    return QIcon(pixmap)


# ------------------------------------------------------------------ what there is to start from
class LibraryPanel(QWidget):
    """The clips and scenes of the eye, and the animations saved on this PC."""

    chosen = Signal(int)   # a number of the eye's own
    opened = Signal(str)   # a file

    def __init__(self, studio):
        super().__init__()
        self.studio, self.icons = studio, {}
        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        self.sorts = QTabBar()
        for title, tip in (("Clips", "The 37 clips of the eye"), ("Scenes", "Its 15 scenes"),
                           ("Mine", "Saved on this PC")):
            self.sorts.setTabToolTip(self.sorts.addTab(title), tip)
        self.sorts.setExpanding(True)
        self.sorts.currentChanged.connect(self.fill)
        layout.addWidget(self.sorts)
        self.list = QListWidget()
        self.list.setViewMode(QListView.ViewMode.IconMode)
        self.list.setIconSize(QSize(72, 72))
        self.list.setGridSize(QSize(92, 112))
        self.list.setWordWrap(True)
        self.list.setMovement(QListView.Movement.Static)
        self.list.setResizeMode(QListView.ResizeMode.Adjust)
        self.list.setMinimumWidth(236)  # two columns and the scroll bar
        self.list.itemClicked.connect(self.choose)
        self.list.setAccessibleName("Animations to start from")
        layout.addWidget(self.list, 1)
        self.empty = hint("")
        layout.addWidget(self.empty)
        row = QHBoxLayout()
        row.addWidget(button("New", studio.new, "A new eye, from a pose"))
        row.addWidget(button("Open…", studio.ask_open, "An animation saved elsewhere"))
        self.remove = button("Delete", self.delete, "Puts the chosen file in the recycle bin")
        row.addWidget(self.remove)
        layout.addLayout(row)

    def files(self):
        try:
            names = sorted(os.listdir(self.studio.folder), key=str.lower)
        except OSError:
            return []
        return [os.path.join(self.studio.folder, name) for name in names if name.endswith(ep.SUFFIX)]

    def fill(self, *_):
        """The items of the chosen sort; their pictures come little by little."""
        self.studio.later.clear()
        self.list.clear()
        sort = self.sorts.currentIndex()
        self.remove.setVisible(sort == 2)
        if sort == 2:
            files = self.files()
            self.empty.setText("" if files else "What you save goes here.")
            for path in files:
                self.add(path, os.path.basename(path)[:-len(ep.SUFFIX)], path)
        else:
            self.empty.setText("")
            for item in self.studio.library:
                if (item.number >= ef.SCENE0) == (sort == 1):
                    self.add(item.number, f"{item.number:02d} {item.name}", item.name)
        self.empty.setVisible(bool(self.empty.text()))

    def add(self, key, title, tip):
        item = QListWidgetItem(title)
        item.setData(Qt.ItemDataRole.UserRole, key)
        item.setToolTip(tip)
        item.setTextAlignment(Qt.AlignmentFlag.AlignHCenter)
        item.setSizeHint(QSize(88, 108))  # the same with and without its picture: they stay in columns
        self.list.addItem(item)
        stamp = (key, os.path.getmtime(key)) if isinstance(key, str) else key
        if stamp in self.icons:
            item.setIcon(self.icons[stamp])
        else:
            self.studio.later.add(self.draw, item, key, stamp)

    def draw(self, item, key, stamp):
        library = self.studio.library
        try:
            project = self.studio.read(key) if isinstance(key, str) else ep.Project(base="library", number=key)
            frame = project.frame(library, .42 * project.seconds(library))
        except (OSError, ValueError):
            return
        self.icons[stamp] = eye_icon(frame, 72)
        item.setIcon(self.icons[stamp])

    def choose(self, item):
        key = item.data(Qt.ItemDataRole.UserRole)
        if isinstance(key, str):
            self.opened.emit(key)
        else:
            self.chosen.emit(key)

    def delete(self):
        item = self.list.currentItem()
        if item is None or self.sorts.currentIndex() != 2:
            return
        path = item.data(Qt.ItemDataRole.UserRole)
        moved = QFile.moveToTrash(path)
        self.studio.say(f"{os.path.basename(path)} is in the recycle bin." if (moved[0] if isinstance(moved, tuple) else moved)
                        else f"{os.path.basename(path)} could not be deleted.")
        self.fill()


# ------------------------------------------------------------------ the eye behind the stickers
class EyePanel(QWidget):
    """The poses, or the animation of the eye the project starts from."""

    def __init__(self, studio):
        super().__init__()
        self.studio = studio
        outer = QVBoxLayout(self)
        self.base = combo(BASES, self.set_base)
        self.base.setAccessibleName("What is behind the stickers")
        outer.addWidget(self.base)
        self.number = QComboBox()
        for item in studio.library:
            self.number.addItem(f"{item.number:02d} {item.name}", item.number)
        self.number.activated.connect(lambda index: self.set_number(self.number.itemData(index)))
        self.number.setAccessibleName("Animation of the eye")
        outer.addWidget(self.number)
        self.whole = NumberRow("Length", .1, ep.LONGEST, 2, " s", 4)
        self.whole.changed.connect(self.set_length)
        outer.addWidget(self.whole)

        self.poses = QWidget()
        layout = QVBoxLayout(self.poses)
        layout.setContentsMargins(0, 0, 0, 0)
        self.blinks = NumberRow("Blinks every", 0, 10, 1, " s", 3)
        self.blinks.setToolTip("0: no blink but yours")
        self.blinks.changed.connect(lambda value: self.set_whole("blinks", value))
        self.life = NumberRow("Small moves", 0, 1, 2, "", .5)
        self.life.setToolTip("The eye never keeps quite still")
        self.life.changed.connect(lambda value: self.set_whole("life", value))
        self.loop = QCheckBox("Comes back to its first pose at the end")
        self.loop.clicked.connect(lambda on: self.set_whole("loop", on))
        for widget in (self.blinks, self.life, self.loop):
            layout.addWidget(widget)
        row = QHBoxLayout()
        row.addWidget(button("Add a pose here", studio.add_pose, "At the moment shown, from what the eye does then"))
        self.drop = button("Remove it", studio.remove_pose)
        row.addWidget(self.drop)
        layout.addLayout(row)
        row = QHBoxLayout()
        self.which = QLabel()
        row.addWidget(self.which, 1)
        self.at = NumberBox()
        self.at.setSuffix(" s")
        self.at.setRange(0, ep.LONGEST)
        self.at.setSingleStep(.05)
        self.at.setFixedWidth(68)
        self.at.valueChanged.connect(lambda value: studio.move_pose(studio.key, value))
        row.addWidget(self.at)
        self.ease = combo(ep.TURN, self.set_ease)
        self.ease.setToolTip("How the eye gets to this pose")
        row.addWidget(self.ease)
        layout.addLayout(row)
        self.faces = {}
        grid = QGridLayout()
        grid.setSpacing(3)
        for i, name in enumerate(ep.FACES):
            face = QToolButton()
            face.setIconSize(QSize(54, 54))
            face.setToolTip(name)
            face.setAccessibleName(name)
            face.setAutoRaise(True)
            face.clicked.connect(lambda _=False, n=name: self.set_face(n))
            grid.addWidget(face, i // 5, i % 5)
            self.faces[name] = face
        layout.addLayout(grid)
        self.rows = {}
        usual = ed.Pose()
        for title, names in POSE_GROUPS:
            group = QGroupBox(title)
            column = QVBoxLayout(group)
            for name in names:
                low, high, decimals, text = ep.POSE_RANGES[name]
                line = NumberRow(text, low, high, decimals, "", getattr(usual, name))
                line.changed.connect(lambda value, n=name: self.set_pose(n, value))
                column.addWidget(line)
                self.rows[name] = line
            layout.addWidget(group)
        colors = QHBoxLayout()
        self.colors = {"color": ColorButton("Pupil"), "slits": ColorButton("Iris")}
        for name, one in self.colors.items():
            one.changed.connect(lambda value, n=name: self.set_pose(n, value))
            colors.addWidget(one)
        layout.addLayout(colors)
        layout.addWidget(hint("Drag on the eye to move its gaze, turn the wheel for its pupil."))
        outer.addWidget(self.poses)
        outer.addStretch()

    def draw_faces(self):
        for name, face in self.faces.items():
            self.studio.later.add(lambda n=name, f=face: f.setIcon(eye_icon(ed.eye(ed.Pose(**ep.FACES[n])), 54)))

    def set_base(self, base):
        with self.studio.edit() as project:
            project.base = base
            if base == "library" and not ep.in_library(project.number):
                project.number = 1
        self.studio.seek(0)

    def set_number(self, number):
        with self.studio.edit() as project:
            project.number = number
        self.studio.seek(0)

    def set_length(self, value):
        with self.studio.edit("length") as project:
            project.length = value
            for key in project.keys:
                key.t = min(key.t, value)

    def set_whole(self, name, value):
        with self.studio.edit(name) as project:
            setattr(project, name, value)

    def set_ease(self, value):
        with self.studio.edit() as project:
            project.keys[self.studio.key].ease = value

    def set_pose(self, name, value):
        self.studio.to_pose()
        with self.studio.edit(f"pose {self.studio.key} {name}") as project:
            setattr(project.keys[self.studio.key].pose, name, value)

    def set_face(self, name):
        """A whole face; the colours stay, unless it has its own."""
        self.studio.to_pose()
        with self.studio.edit() as project:
            key = project.keys[self.studio.key]
            key.pose = ed.Pose(**{"color": key.pose.color, "slits": key.pose.slits, **ep.FACES[name]})

    def sync(self):
        project = self.studio.project
        self.base.setCurrentIndex(self.base.findData(project.base))
        self.number.setVisible(project.base == "library")
        self.number.setCurrentIndex(self.number.findData(project.number))
        self.whole.setVisible(project.base != "library")
        self.whole.set(project.length)
        self.poses.setVisible(project.base == "poses")
        self.blinks.set(project.blinks)
        self.life.set(project.life)
        self.loop.setChecked(project.loop)
        key = project.keys[self.studio.key]
        self.which.setText(f"Pose {self.studio.key + 1} of {len(project.keys)}, reached at")
        self.at.blockSignals(True)
        self.at.setRange(0, project.length)
        self.at.setValue(key.t)
        self.at.blockSignals(False)
        self.ease.setCurrentIndex(self.ease.findData(key.ease))
        self.drop.setEnabled(len(project.keys) > 1)
        for name, row in self.rows.items():
            row.set(getattr(key.pose, name))
        for name, one in self.colors.items():
            one.set(getattr(key.pose, name))


# ------------------------------------------------------------------ the stickers
class StickersPanel(QWidget):
    """Hearts, stars, texts, pictures... laid on the eye."""

    def __init__(self, studio):
        super().__init__()
        self.studio = studio
        layout = QVBoxLayout(self)
        grid = QGridLayout()
        grid.setSpacing(3)
        kinds = [kind for kind, what in ed.KINDS.items() if what.draw is not None]
        for i, kind in enumerate(kinds):
            one = QToolButton()
            one.setIcon(sticker_icon(kind))
            one.setIconSize(QSize(40, 40))
            one.setAutoRaise(True)
            one.setToolTip(ed.KINDS[kind].title)
            one.setAccessibleName(ed.KINDS[kind].title)
            one.clicked.connect(lambda _=False, k=kind: studio.add_sticker(k))
            grid.addWidget(one, i // 6, i % 6)
        layout.addLayout(grid)
        row = QHBoxLayout()
        row.addWidget(button("Text", lambda: studio.add_sticker("text"), "Letters, on a line or around the eye"))
        row.addWidget(button("Picture…", studio.ask_picture, "PNG, JPG, GIF, SVG: redrawn with outlines, sharp at any size"))
        layout.addLayout(row)
        row = QHBoxLayout()
        self.list = QListWidget()
        self.list.setMaximumHeight(104)
        self.list.setAccessibleName("Stickers, the last one on top")
        self.list.currentRowChanged.connect(self.choose)
        row.addWidget(self.list, 1)
        column = QVBoxLayout()
        self.tools = []
        for text, tip, action in (("▲", "Below the others", lambda: studio.shift_sticker(-1)),
                                  ("▼", "Above the others", lambda: studio.shift_sticker(1)),
                                  ("⧉", "Make another one like it", studio.double_sticker), ("✕", "Remove it", studio.remove_sticker)):
            one = button(text, action, tip)
            one.setAccessibleName(tip)
            one.setFixedWidth(40)
            column.addWidget(one)
            self.tools.append(one)
        column.addStretch()
        row.addLayout(column)
        layout.addLayout(row)

        self.one = QWidget()
        form = QVBoxLayout(self.one)
        form.setContentsMargins(0, 0, 0, 0)
        self.letters = QWidget()
        words = QFormLayout(self.letters)
        words.setContentsMargins(0, 0, 0, 0)
        self.text = QLineEdit()
        self.text.setPlaceholderText("what it says")
        self.text.textEdited.connect(lambda text: self.set_text("text", text))
        words.addRow("Text", self.text)
        self.font_box = QFontComboBox()
        self.font_box.currentFontChanged.connect(lambda font: self.set_text("font", font.family()))
        words.addRow("Font", self.font_box)
        row = QHBoxLayout()
        self.bold, self.edge = QCheckBox("Bold"), QCheckBox("Dark edge")
        self.bold.clicked.connect(lambda on: self.set_text("bold", on))
        self.edge.clicked.connect(lambda on: self.set_text("edge", on))
        row.addWidget(self.bold)
        row.addWidget(self.edge)
        row.addStretch()
        words.addRow("", row)
        form.addWidget(self.letters)
        self.around = NumberRow("Around the eye", 0, 200, 0, "", 0)
        self.around.setToolTip("0: on a line; else written in a circle of this radius")
        self.around.changed.connect(lambda value: self.set_text("around", value))
        form.addWidget(self.around)
        row = QHBoxLayout()
        self.color = ColorButton("Colour")
        self.color.changed.connect(lambda value: self.set("color", value))
        row.addWidget(self.color)
        self.on = combo(ep.LAYERS, lambda value: self.set("on", value))
        row.addWidget(self.on, 1)
        form.addLayout(row)
        row = QHBoxLayout()
        row.addWidget(QLabel("Movement"))
        self.effect = combo(ep.EFFECTS, lambda value: self.set("effect", value))
        row.addWidget(self.effect, 1)
        form.addLayout(row)
        self.rows = {}
        for name, title, low, high, decimals, suffix, usual in (
                ("speed", "Its speed", .1, 4, 2, " x", 1), ("copies", "How many", 1, 24, 0, "", 1), ("size", "Size", .1, 5, 2, " x", 1),
                ("angle", "Turned", -180, 180, 0, "°", 0), ("opacity", "Opacity", 0, 1, 2, "", 1),
                ("x", "Left / right", -260, 260, 0, "", 0), ("y", "Up / down", -260, 260, 0, "", 0)):
            line = NumberRow(title, low, high, decimals, suffix, usual)
            line.changed.connect(lambda value, n=name: self.set(n, int(value) if n == "copies" else value))
            form.addWidget(line)
            self.rows[name] = line
        form.addWidget(hint("Drag it on the eye, turn the wheel for its size; its bar below the eye says from when till when."))
        layout.addWidget(self.one)
        self.none = hint("Choose a sticker, a text or a picture.")
        layout.addWidget(self.none)
        layout.addStretch()

    def choose(self, row):
        self.studio.choose_sticker(row)

    def set(self, name, value):
        with self.studio.edit(f"sticker {self.studio.sticker} {name}") as project:
            sticker = project.stickers[self.studio.sticker]
            setattr(sticker, name, value)
            if sticker.kind == "text" and name == "size":
                write(sticker)

    def set_text(self, name, value):
        if not 0 <= self.studio.sticker < len(self.studio.project.stickers):
            return
        with self.studio.edit(f"sticker {self.studio.sticker} {name}") as project:
            sticker = project.stickers[self.studio.sticker]
            setattr(sticker, name, value)
            write(sticker)

    def sync(self):
        project, i = self.studio.project, self.studio.sticker
        self.list.blockSignals(True)
        if self.list.count() != len(project.stickers):
            self.list.clear()
            self.list.addItems([""] * len(project.stickers))
        for row, sticker in enumerate(project.stickers):
            self.list.item(row).setText(sticker.title())
        self.list.setCurrentRow(i)
        self.list.blockSignals(False)
        chosen = 0 <= i < len(project.stickers)
        self.one.setVisible(chosen)
        self.none.setVisible(not chosen)
        for tool in self.tools:
            tool.setEnabled(chosen)
        if not chosen:
            return
        sticker = project.stickers[i]
        is_text = sticker.kind == "text"
        self.letters.setVisible(is_text)
        self.around.setVisible(is_text)
        if is_text:
            if self.text.text() != sticker.text:
                self.text.setText(sticker.text)
            self.font_box.blockSignals(True)
            self.font_box.setCurrentFont(QFont(sticker.font) if sticker.font else self.font())
            self.font_box.blockSignals(False)
            self.bold.setChecked(sticker.bold)
            self.edge.setChecked(sticker.edge)
            self.around.set(sticker.around)
        self.color.setVisible(sticker.kind != "picture")
        self.color.set(sticker.color)
        self.on.setCurrentIndex(self.on.findData(sticker.on))
        self.effect.setCurrentIndex(self.effect.findData(sticker.effect))
        for name, row in self.rows.items():
            row.set(getattr(sticker, name))


def write(sticker):
    """The letters of a text sticker, again."""
    sticker.art = eye_import.text_art(sticker.text, sticker.font, sticker.bold, sticker.edge, sticker.around, sticker.size
                                      ) if sticker.text.strip() else []


# ------------------------------------------------------------------ the changes
class ChangePanel(QWidget):
    """Speed, part kept, direction, mirror, turn and colours of what is behind the stickers."""

    def __init__(self, studio):
        super().__init__()
        self.studio = studio
        layout = QVBoxLayout(self)
        layout.addWidget(hint("What is behind the stickers, changed as a whole."))
        when, look, tones = (QGroupBox(title) for title in ("Time", "Direction", "Colours and pupil"))
        usual, self.rows = ep.Change(), {}
        columns = {}
        for group in (when, look, tones):
            columns[group] = QVBoxLayout(group)
            layout.addWidget(group)
        for group, name, title, low, high, decimals, suffix in (
                (when, "speed", "Speed", .1, 4, 2, " x"), (when, "start", "From", 0, 60, 2, " s"), (when, "end", "Till", 0, 60, 2, " s"),
                (when, "repeat", "Played", 1, 20, 0, " x"), (look, "rotate", "Turned", -45, 45, 0, "°"),
                (tones, "hue", "Hue", -180, 180, 0, "°"), (tones, "saturation", "Saturation", 0, 2, 2, " x"),
                (tones, "light", "Light", 0, 2, 2, " x"), (tones, "pupil", "Pupil size", .3, 2, 2, " x")):
            row = NumberRow(title, low, high, decimals, suffix, None if name == "end" else getattr(usual, name))
            row.changed.connect(lambda value, n=name: self.set(n, value))
            columns[group].addWidget(row)
            self.rows[name] = row
        self.checks = {}
        for group, name, title in ((when, "reverse", "Backwards"), (when, "back", "There and back"), (look, "mirror", "Left and right swapped"),
                                   (look, "down", "Upside down")):
            box = QCheckBox(title)
            box.clicked.connect(lambda on, n=name: self.set(n, on))
            columns[group].addWidget(box)
            self.checks[name] = box
        layout.addWidget(button("As it was", self.reset, "Forgets all the changes of this page"))
        layout.addStretch()

    def set(self, name, value):
        with self.studio.edit(f"change {name}") as project:
            change = project.change
            if name in ("rotate", "down"):  # the slider, and the box for a half turn more
                down = self.checks["down"].isChecked()
                change.rotate = self.rows["rotate"].value() + (180 if down else 0)
            elif name == "end":
                whole = project.original(self.studio.library)
                change.end = 0.0 if value >= whole - .005 else value
            else:
                setattr(change, name, int(value) if name == "repeat" else value)

    def reset(self):
        with self.studio.edit() as project:
            project.change = ep.Change()

    def sync(self):
        project, change = self.studio.project, self.studio.project.change
        whole = project.original(self.studio.library)
        for name in ("start", "end"):
            self.rows[name].limit(0, whole)
        turn = math.remainder(change.rotate, 360)
        down = abs(turn) > 90
        for name, row in self.rows.items():
            row.set({"rotate": math.remainder(turn - 180, 360) if down else turn,
                     "end": change.end or whole}.get(name, getattr(change, name)))
        for name, box in self.checks.items():
            box.setChecked(down if name == "down" else getattr(change, name))


# ------------------------------------------------------------------ bringing a picture in
class PictureDialog(QDialog):
    """How a picture is redrawn with outlines, shown as the eye will draw it."""

    def __init__(self, parent, path):
        super().__init__(parent)
        self.source = eye_import.read_pictures(path)
        self.art, self.work = [], None
        self.setWindowTitle(os.path.basename(path))
        layout = QHBoxLayout(self)
        self.view = EyeView()
        self.view.setMinimumSize(360, 360)
        layout.addWidget(self.view, 1)
        side = QVBoxLayout()
        form = QFormLayout()
        self.colors = QSpinBox()
        self.colors.setRange(1, 16)
        self.colors.setValue(6)
        form.addRow("Colours", self.colors)
        self.detail = combo({name: name for name in eye_import.DETAILS}, lambda _: self.start())
        self.detail.setCurrentIndex(1)
        form.addRow("Detail", self.detail)
        side.addLayout(form)
        self.background = QCheckBox("Without its background")
        self.background.setToolTip("Takes away the colour around the picture, from its border inwards")
        side.addWidget(self.background)
        self.about = hint("")
        side.addWidget(self.about)
        side.addWidget(hint("Drawings, logos and emojis come out sharp; a photo turns into a poster."))
        side.addStretch()
        self.buttons = QDialogButtonBox(QDialogButtonBox.StandardButton.Ok | QDialogButtonBox.StandardButton.Cancel)
        self.buttons.accepted.connect(self.accept)
        self.buttons.rejected.connect(self.reject)
        side.addWidget(self.buttons)
        layout.addLayout(side)
        self.timer = QTimer(self)
        self.timer.timeout.connect(self.step)
        self.colors.valueChanged.connect(lambda _: self.start())
        self.background.clicked.connect(lambda _: self.start())
        self.start()

    def start(self):
        self.art = []
        self.work = eye_import.picture_art(self.source, self.colors.value(), self.detail.currentData(), self.background.isChecked())
        self.buttons.button(QDialogButtonBox.StandardButton.Ok).setEnabled(False)
        self.about.setText("Drawing…")
        self.timer.start(0)

    def step(self):
        """One picture of the file."""
        try:
            self.art.append(next(self.work))
        except StopIteration:
            self.timer.stop()
            shapes, points = eye_import.weight(self.art)
            self.about.setText(f"{shapes} shapes, {points} points" + (f", {len(self.art)} pictures" if len(self.art) > 1 else ""))
            self.buttons.button(QDialogButtonBox.StandardButton.Ok).setEnabled(shapes > 0)
        except ValueError as error:
            self.timer.stop()
            self.about.setText(str(error))
        if len(self.art) == 1:
            frame = ef.Frame()
            ep.Sticker("picture", size=1.5, art=self.art).draw(frame, 0, 1)
            self.view.show_frame(frame)
        elif self.art:
            self.about.setText(f"Drawing… {len(self.art)} of {len(self.source.pictures)}")


# ------------------------------------------------------------------ the tab
class StudioPanel(QWidget):
    message = Signal(str)  # for the status bar

    def __init__(self, eye, folder=None, draft=None):
        """`eye`: the AmoledEyeBox of the OLED tab, whose console is ours too. `folder`: where
        animations are saved; `draft`: the file that keeps the one being worked on."""
        super().__init__()
        self.folder = folder or os.path.join(
            QStandardPaths.writableLocation(QStandardPaths.StandardLocation.DocumentsLocation), "Portal eye")
        settings = QSettings(QSettings.Format.IniFormat, QSettings.Scope.UserScope, "PortalTurret", "Appearance")
        self.draft = draft or os.path.join(os.path.dirname(settings.fileName()), "eye-draft" + ep.SUFFIX)
        self.library = ef.Library()
        self.project, self.path = new_eye(), ""
        self.key, self.sticker = 0, -1     # the pose and the sticker being changed
        self.time, self.playing, self.seconds, self.paint = 0.0, False, 1.0, None
        self.past, self.future, self.last_edit = [], [], ("", 0.0)
        self.piece = self.pieces = 0       # which animation this is, of those made since the client started
        self.drag = None
        self.seen = False                  # shown once: the pictures of the library are drawn then
        self.touched = False               # something was changed since the client started
        self.later = LittleByLittle(self)
        self.clock = QElapsedTimer()
        self.timer = QTimer(self)
        self.timer.setTimerType(Qt.TimerType.PreciseTimer)
        self.timer.setInterval(16)
        self.timer.timeout.connect(self.tick)
        self.draft_timer = QTimer(self)
        self.draft_timer.setSingleShot(True)
        self.draft_timer.setInterval(3000)
        self.draft_timer.timeout.connect(self.save_draft)
        self.build()
        self.shelf = EyeShelf(self, eye)
        self.side.addWidget(self.shelf)
        self.open_draft()
        self.refresh()

    # ---- what it is made of
    def build(self):
        layout = QHBoxLayout(self)
        split = QSplitter(Qt.Orientation.Horizontal)
        layout.addWidget(split)
        self.shelves = LibraryPanel(self)
        self.shelves.chosen.connect(self.open_own)
        self.shelves.opened.connect(self.open)
        split.addWidget(self.shelves)

        centre = QWidget()
        column = QVBoxLayout(centre)
        column.setContentsMargins(6, 0, 6, 0)
        row = QHBoxLayout()
        self.name = QLineEdit()
        self.name.setMaxLength(40)
        self.name.setAccessibleName("Name of the animation")
        self.name.textEdited.connect(self.rename)
        row.addWidget(self.name, 1)
        self.undo_button = button("Undo", self.undo, "Ctrl+Z")
        self.redo_button = button("Redo", self.redo, "Ctrl+Y")
        for one in (self.undo_button, self.redo_button, button("Save", self.save, "In Mine, on this PC (Ctrl+S)")):
            row.addWidget(one)
        column.addLayout(row)
        self.view = EyeView()
        self.view.pressed.connect(self.press)
        self.view.dragged.connect(self.move_to)
        self.view.turned.connect(self.wheel)
        self.view.asked.connect(self.asked)
        column.addWidget(self.view, 1)
        row = QHBoxLayout()
        self.play_button = button("Pause", self.toggle, "Space")
        self.play_button.setFixedWidth(84)
        row.addWidget(self.play_button)
        self.clock_label = QLabel()
        row.addWidget(self.clock_label)
        self.said = OneLine()
        self.said.setAlignment(Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter)
        self.said.setObjectName("formHint")
        row.addWidget(self.said, 1)
        column.addLayout(row)
        self.line = TimeLine()
        self.line.sought.connect(self.seek)
        self.line.pose_chosen.connect(self.choose_pose)
        self.line.pose_moved.connect(lambda i, t: self.move_pose(i, self.project.change.source(t, self.project.original(self.library))))
        self.line.sticker_chosen.connect(self.choose_sticker)
        self.line.sticker_moved.connect(self.time_sticker)
        self.line.asked.connect(self.asked)
        column.addWidget(self.line)
        split.addWidget(centre)

        right = QWidget()
        self.side = QVBoxLayout(right)
        self.side.setContentsMargins(0, 0, 0, 0)
        self.pages = QTabWidget()
        self.eye_page, self.stickers_page, self.change_page = EyePanel(self), StickersPanel(self), ChangePanel(self)
        for title, page in (("Eye", self.eye_page), ("Stickers", self.stickers_page), ("Change", self.change_page)):
            self.pages.addTab(Page(page), title)
        self.pages.currentChanged.connect(lambda _: self.render_now())
        self.side.addWidget(self.pages, 1)
        split.addWidget(right)
        split.setStretchFactor(0, 2)
        split.setStretchFactor(1, 4)
        split.setStretchFactor(2, 3)
        split.setSizes([240, 470, 390])
        split.setChildrenCollapsible(False)
        for keys, action in ((QKeySequence.StandardKey.Undo, self.undo), (QKeySequence.StandardKey.Redo, self.redo),
                             (QKeySequence.StandardKey.Save, self.save)):
            shortcut = QShortcut(QKeySequence(keys), self)
            shortcut.setContext(Qt.ShortcutContext.WidgetWithChildrenShortcut)
            shortcut.activated.connect(action)

    def showEvent(self, event):
        super().showEvent(event)
        if not self.seen:
            self.seen = True
            self.shelves.fill()
            self.eye_page.draw_faces()
            self.play()
        elif self.playing:
            self.resume()
        self.shelf.look()

    def hideEvent(self, event):
        super().hideEvent(event)
        self.timer.stop()

    def say(self, text):
        self.said.setText(text)
        self.message.emit(text)

    # ---- changing the project
    @contextmanager
    def edit(self, what=""):
        """A change of the project: what it was is kept for Undo. The same thing (`what`) moved again is one change."""
        now = time.monotonic()
        if not what or what != self.last_edit[0] or now - self.last_edit[1] > 1.5:
            self.remember()
        self.last_edit = (what, now)
        yield self.project
        self.refresh()

    def remember(self):
        self.touched = True
        self.past.append((self.project.copy(), self.path, self.key, self.sticker, self.piece))
        del self.past[:-200]
        self.future.clear()

    def _swap(self, source, target):
        if source:
            if source[-1][-1] != self.piece:
                self.shelf.finish()
            target.append((self.project.copy(), self.path, self.key, self.sticker, self.piece))
            self.project, self.path, self.key, self.sticker, self.piece = source.pop()
            self.last_edit = ("", 0.0)
            self.refresh()
            if self.piece != target[-1][-1]:
                self.shelf.show_places()

    def undo(self):
        self._swap(self.past, self.future)

    def redo(self):
        self._swap(self.future, self.past)

    def refresh(self):
        """Everything shows the project as it is now."""
        project = self.project
        self.key = min(max(0, self.key), len(project.keys) - 1)
        self.sticker = min(self.sticker, len(project.stickers) - 1)
        self.seconds, self.paint = project.seconds(self.library), project.change.painter()
        self.time = min(self.time, self.seconds)
        if self.name.text() != project.name:
            self.name.setText(project.name)
        self.undo_button.setEnabled(bool(self.past))
        self.redo_button.setEnabled(bool(self.future))
        for page in (self.eye_page, self.stickers_page, self.change_page):
            page.sync()
        self.draw_line()
        self.render_now()
        self.shelf.project_changed()
        self.draft_timer.start()

    def draw_line(self):
        project = self.project
        length = project.original(self.library)
        poses = [project.change.shown(key.t, length) for key in project.keys] if project.base == "poses" else []
        bars = [(s.title(), s.color if s.kind != "picture" else "#9aa4b2", s.start,
                 s.end if 0 < s.end < self.seconds else self.seconds) for s in project.stickers]
        self.line.show_project(self.seconds, poses, self.key, bars, self.sticker)

    def rename(self, text):
        with self.edit("name") as project:
            project.name = text

    # ---- playing
    def play(self):
        self.playing = True
        self.play_button.setText("Pause")
        if self.time >= self.seconds - .02:
            self.time = 0.0
        self.resume()
        self.shelf.moment_changed()

    def resume(self):
        self.origin = self.time
        self.clock.start()
        self.timer.start()

    def pause(self):
        self.playing = False
        self.timer.stop()
        self.play_button.setText("Play")
        self.shelf.moment_changed()

    def toggle(self):
        if self.playing:
            self.pause()
        else:
            self.play()

    def tick(self):
        self.time = (self.origin + self.clock.elapsed() / 1000) % max(self.seconds, 1 / ef.IPS)
        self.render_now()

    def seek(self, t):
        """Stops, and shows this moment."""
        self.time = min(self.seconds, max(0.0, t))
        if self.playing:
            self.pause()
        else:
            self.shelf.moment_changed()
        self.render_now()

    def frame_now(self):
        return self.project.frame(self.library, min(self.time, self.seconds - .5 / ef.IPS), self.paint)

    def render_now(self):
        frame = self.frame_now()
        mark = None
        if self.pages.currentIndex() == 1 and 0 <= self.sticker < len(self.project.stickers):
            sticker = self.project.stickers[self.sticker]
            places = sticker.places(frame, self.time, self.seconds)
            if places:
                x, y, size, angle, _ = places[0]
                wide, high = sticker.reach()
                mark = (x, y, wide * size, high * size, angle)
        self.view.show_frame(frame, mark)
        self.line.show_time(self.time)
        self.clock_label.setText(f"{self.time:.2f} / {self.seconds:.2f} s")

    # ---- the poses
    def to_pose(self):
        """Shows the pose that is being changed."""
        length = self.project.original(self.library)
        moment = self.project.change.shown(self.project.keys[self.key].t, length)
        if self.playing or abs(self.time - moment) > .004:
            self.seek(moment)

    def choose_pose(self, i):
        self.key = i
        self.last_edit = ("", 0.0)
        self.pages.setCurrentIndex(0)
        self.to_pose()
        self.eye_page.sync()
        self.draw_line()

    def move_pose(self, i, t):
        """To another moment; the others keep theirs, and it stays between its neighbours."""
        with self.edit(f"pose {i} moved") as project:
            low = project.keys[i - 1].t + .02 if i else 0.0
            high = project.keys[i + 1].t - .02 if i + 1 < len(project.keys) else project.length
            project.keys[i].t = min(max(low, high), max(low, t))
            self.key = i
        self.to_pose()

    def add_pose(self):
        project = self.project
        t = project.change.source(self.time, project.original(self.library))
        near = [i for i, key in enumerate(project.keys) if abs(key.t - t) < .05]
        if near:
            self.choose_pose(near[0])
            self.say("There is already a pose here: move the line to another moment.")
            return
        with self.edit():
            pose = ep.pose_at(project.keys, t, project.length, project.loop)
            project.keys.append(ep.Key(t, ep.replace(pose)))
            project.keys.sort(key=lambda key: key.t)
            self.key = [key.t for key in project.keys].index(t)
        self.to_pose()

    def remove_pose(self):
        if len(self.project.keys) > 1:
            with self.edit() as project:
                del project.keys[self.key]
                self.key = max(0, self.key - 1)

    # ---- the stickers
    def add_sticker(self, kind, **values):
        what = ed.KINDS[kind]
        sticker = ep.Sticker(kind, what.x, what.y, what.size, color=what.color, **values)
        if kind == "text":
            sticker.text = sticker.text or "Hello"
            write(sticker)
        with self.edit() as project:
            project.stickers.append(sticker)
            self.sticker = len(project.stickers) - 1
        if kind == "text":
            self.stickers_page.text.setFocus()
            self.stickers_page.text.selectAll()

    def ask_picture(self):
        kinds = " ".join(f"*.{suffix}" for suffix in eye_import.SUFFIXES)
        path, _ = QFileDialog.getOpenFileName(self, "A picture for the eye", "", f"Pictures ({kinds})")
        if path:
            self.import_picture(path)

    def import_picture(self, path):
        try:
            dialog = PictureDialog(self, path)
        except ValueError as error:
            self.say(f"{os.path.basename(path)}: {error}")
            return
        if dialog.exec() == QDialog.DialogCode.Accepted and dialog.art:
            self.add_sticker("picture", text=os.path.basename(path), art=dialog.art)

    def choose_sticker(self, i):
        if i != self.sticker:
            self.last_edit = ("", 0.0)
        self.sticker = i
        self.pages.setCurrentIndex(1)
        self.stickers_page.sync()
        self.draw_line()
        self.render_now()

    def remove_sticker(self):
        if 0 <= self.sticker < len(self.project.stickers):
            with self.edit() as project:
                del project.stickers[self.sticker]
                self.sticker = min(self.sticker, len(project.stickers) - 1)

    def double_sticker(self):
        if 0 <= self.sticker < len(self.project.stickers):
            with self.edit() as project:
                one = project.stickers[self.sticker]
                project.stickers.insert(self.sticker + 1, ep.replace(one, x=one.x + 24, y=one.y + 24))
                self.sticker += 1

    def shift_sticker(self, step):
        i = self.sticker
        if 0 <= i < len(self.project.stickers) and 0 <= i + step < len(self.project.stickers):
            with self.edit() as project:
                project.stickers[i], project.stickers[i + step] = project.stickers[i + step], project.stickers[i]
                self.sticker = i + step

    def time_sticker(self, i, start, end):
        with self.edit(f"sticker {i} time") as project:
            project.stickers[i].start = start
            project.stickers[i].end = 0.0 if end >= self.seconds - .005 else end

    # ---- the mouse on the eye
    def press(self, x, y):
        self.view.setFocus()
        self.drag = None
        if self.pages.currentIndex() == 1:
            frame = self.frame_now()
            for i in reversed(range(len(self.project.stickers))):
                sticker = self.project.stickers[i]
                wide, high = sticker.reach()
                for px, py, size, angle, _ in sticker.places(frame, self.time, self.seconds):
                    u, v = ep.turned(x - px, y - py, -angle)
                    if abs(u) <= wide * size + 6 and abs(v) <= high * size + 6:
                        self.choose_sticker(i)
                        self.last_edit = ("", 0.0)
                        self.drag = (sticker.x, sticker.y)
                        return
        elif self.pages.currentIndex() == 0 and self.project.base == "poses":
            self.drag = (x, y)
            self.look(x, y)

    def move_to(self, dx, dy):
        if self.drag is None:
            return
        if self.pages.currentIndex() == 1:
            with self.edit(f"sticker {self.sticker} place") as project:
                sticker = project.stickers[self.sticker]
                sticker.x = min(260.0, max(-260.0, round(self.drag[0] + dx, 1)))
                sticker.y = min(260.0, max(-260.0, round(self.drag[1] + dy, 1)))
        else:
            self.look(self.drag[0] + dx, self.drag[1] + dy)

    def look(self, x, y):
        """The pose being changed looks at this point of the eye."""
        change = self.project.change
        x, y = ep.turned(x, y, -change.rotate)
        if change.mirror:
            x = -x
        self.to_pose()
        with self.edit(f"pose {self.key} gaze") as project:
            pose = project.keys[self.key].pose
            x, y = ep.turned(x, y, -pose.tilt)
            (left, right, *_), (top, bottom, *_) = ep.POSE_RANGES["x"], ep.POSE_RANGES["y"]
            pose.x, pose.y = min(right, max(left, round(x / 1.2))), min(bottom, max(top, round(y / 1.18)))

    def wheel(self, notches):
        if self.pages.currentIndex() == 1 and 0 <= self.sticker < len(self.project.stickers):
            size = self.project.stickers[self.sticker].size * 1.08 ** notches
            self.stickers_page.set("size", round(min(5.0, max(.1, size)), 3))
        elif self.pages.currentIndex() == 0 and self.project.base == "poses":
            low, high, *_ = ep.POSE_RANGES["pupil"]
            self.eye_page.set_pose("pupil", round(min(high, max(low, self.project.keys[self.key].pose.pupil + .05 * notches)), 2))

    def asked(self, what):
        if what == "play":
            self.toggle()
        elif self.pages.currentIndex() == 1:
            self.remove_sticker()
        elif self.pages.currentIndex() == 0 and self.project.base == "poses":
            self.remove_pose()

    # ---- files
    def start_with(self, project, path, text):
        """Another animation; the one before is a step back."""
        self.shelf.finish()
        self.remember()
        self.project, self.path, self.key, self.sticker, self.time = project, path, 0, -1, 0.0
        self.pieces += 1
        self.piece = self.pieces
        self.last_edit = ("", 0.0)
        self.refresh()
        self.shelf.show_places()
        self.play()
        self.say(text)

    def new(self):
        self.start_with(new_eye(), "", "A new eye. Undo brings the last one back.")
        self.pages.setCurrentIndex(0)

    def open_own(self, number):
        item = self.library[number]
        self.start_with(ep.Project(item.name, "library", number), "", f"{number} {item.name}: lay stickers on it, or change it.")
        if self.pages.currentIndex() == 0:
            self.pages.setCurrentIndex(2)

    def read(self, path):
        with open(path, encoding="utf-8") as source:
            return ep.Project.read(source.read())

    def open(self, path):
        try:
            project = self.read(path)
        except (OSError, ValueError) as error:
            self.say(f"{os.path.basename(path)}: {error}")
            return
        self.start_with(project, path, f"{os.path.basename(path)} opened.")

    def ask_open(self):
        path, _ = QFileDialog.getOpenFileName(self, "Open an animation", self.folder, f"Eye animations (*{ep.SUFFIX})")
        if path:
            self.open(path)

    def save(self):
        """Under its name in the folder of the animations: never over another one."""
        wanted = os.path.join(self.folder, file_name(self.project.name))
        if os.path.normcase(wanted) != os.path.normcase(self.path or ""):
            stem, k = wanted[:-len(ep.SUFFIX)], 2
            while os.path.exists(wanted):
                wanted, k = f"{stem} {k}{ep.SUFFIX}", k + 1
        try:
            os.makedirs(self.folder, exist_ok=True)
            write_file(wanted, self.project.text())
        except OSError as error:
            self.say(f"Not saved: {error}")
            return
        self.path = wanted
        self.say(f"Saved: {wanted}")
        self.shelves.sorts.setCurrentIndex(2)
        self.shelves.fill()

    def save_draft(self):
        """What is being made, kept for the next time the client starts."""
        self.draft_timer.stop()
        if not self.touched:
            return
        try:
            os.makedirs(os.path.dirname(self.draft), exist_ok=True)
            write_file(self.draft, self.project.text())
        except OSError:
            pass  # nothing is lost yet: it is still on the screen

    def open_draft(self):
        try:
            self.project = self.read(self.draft)
        except (OSError, ValueError):
            pass

    def close_work(self):
        """The window closes."""
        self.timer.stop()
        self.later.clear()
        self.save_draft()


def write_file(path, text):
    """Whole or not at all."""
    with open(path + ".tmp", "w", encoding="utf-8") as target:
        target.write(text)
    os.replace(path + ".tmp", path)
