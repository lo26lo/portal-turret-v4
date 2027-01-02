"""AMOLED eye (Waveshare ESP32-S3-Touch-AMOLED-1.32 in place of the LED ring): flash its
firmware over its own USB port, talk to its console, watch its live stats, and the EyeLink
setting of the turret.

The eye runs its own firmware (Eye_firmware/): the user picks its .bin. Flashing goes
through esptool (pip package, run in a thread with a logger of ours for the progress).
The console is the eye's USB serial port at 115200 baud, kept open while connected. It is
opened with DTR and RTS released: pyserial's default opening restarts the eye (when the
port closes), which would also reset the counters the live stats read.
Live stats: "etat" every few seconds, read by EyeStats into frames/s, frame time, memory...
Wiring and safety: Turret_firmware/README.md, "AMOLED eye".
"""

import os
import re
import struct
import tempfile
import threading
import time

from PySide6.QtCore import QObject, QTimer, Signal
from PySide6.QtWidgets import (
    QCheckBox,
    QComboBox,
    QFileDialog,
    QGridLayout,
    QGroupBox,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QMessageBox,
    QPlainTextEdit,
    QProgressBar,
    QPushButton,
    QSpinBox,
    QVBoxLayout,
)

try:
    from .client import list_serial_ports
    from .eye_fit import EyeFit
    from .widgets import KeyValueGrid, TimeSeries
except ImportError:  # run as a script from tools/turret_app
    from client import list_serial_ports  # type: ignore
    from eye_fit import EyeFit  # type: ignore
    from widgets import KeyValueGrid, TimeSeries  # type: ignore

EYE_BAUD = 115200     # its console
FLASH_BAUD = 921600   # esptool over its native USB
MERGED_ADDRESS = 0x0  # bootloader + partition table + application in one file
APP_ADDRESS = 0x10000  # the application alone (first app partition of the Arduino layout)
PARTITION_TABLE = 0x8000
SAFETY = ("Before plugging the eye's USB into this PC: unplug J14 (the 5 V of the turret) from the eye. "
          "Its USB and the 5 V of J14 together would feed the whole turret, servos included, from the PC. "
          "Never a battery on the eye.")
# Lines of the benches (banc, film, and compo banc of older eye firmwares): kept in their own box.
BENCH_PREFIXES = ("Banc", "BANC", "COMPO", "FILM")
# The modes "etat" prints (Eye_firmware/TECHNIQUE.txt).
MODES = {0: "waiting", 1: "direct", 2: "single play", 3: "loop", 4: "demo", 5: "black"}


def flash_address(data):
    """Where a .bin goes: a merged image (partition table magic AA 50 at 0x8000) at 0x0, else 0x10000.
    None if it is not an ESP32 image at all (first byte E9)."""
    if len(data) < 1 or data[0] != 0xE9:
        return None
    if len(data) > PARTITION_TABLE + 2 and data[PARTITION_TABLE:PARTITION_TABLE + 2] == b"\xAA\x50":
        return MERGED_ADDRESS
    return APP_ADDRESS


def program_parts(image):
    """A merged image less what belongs to the user: its bootloader, its partition table, the choice of the
    application and the applications, as [(address, bytes)]. The rest of the eye's memory (its settings, the
    animations it keeps) is not written over. ValueError if there is no application in it."""
    def used(start, size):
        part = image[start:start + size]
        length = len(part.rstrip(b"\xff"))
        # Whole sectors, which esptool erases: what was there before does not show after the end.
        return start, part[:-(-(length + 64) // 4096) * 4096] if length else b""

    parts, applications = [used(0, PARTITION_TABLE), used(PARTITION_TABLE, 0x1000)], 0
    for at in range(PARTITION_TABLE, PARTITION_TABLE + 0xC00, 32):
        if image[at:at + 2] != b"\xAA\x50":
            break
        kind, sort, start, size = struct.unpack_from("<BBII", image, at + 2)
        if kind == 0 or (kind == 1 and sort == 0):  # an application, or which one starts
            parts.append(used(start, size))
            applications += kind == 0 and bool(parts[-1][1])
    if not applications:
        raise ValueError("no application in this image")
    return [(start, part) for start, part in parts if part]


def esptool_args(port, files):
    """The esptool 5 command line that writes these files, [(address, path)], on the eye (ESP32-S3)."""
    return ["--chip", "esp32s3", "--port", port, "--baud", str(FLASH_BAUD), "write-flash",
            *(word for address, path in files for word in (hex(address), path))]


class EyeStats:
    """The lines of the eye's "etat" read into the texts of the live stats (no Qt, no port).

    feed(line, now) says whether the line belongs to "etat"; `shown` holds the text of each
    tile and `fps` the frames per second: the eye counts its images since the previous
    "etat", so two answers and the time between them give the real rate."""

    PATTERNS = (
        ("render", re.compile(r"Rendu (\d+) images : preparation (\d+) us, dessin et envoi (\d+) us par image")),
        ("tracking", re.compile(r"Suivi images/s=(\d+)\.(\d) intervalleMax=(\d+) ms")),
        ("screen", re.compile(r"Ecran QSPI (\d+) MHz, envoi ([^,]+), (?:disque seul \d+ images|dalle ([\d.]+) Hz, "
                              r"synchro (\d) : (\d+) images en (\d+) balayages \((\d+) identiques, (\d+) libres, "
                              r"(\d+) coutures\), ([\d.]+) bandes sur (\d+), ecriture (\d+) us)")),
        ("memory", re.compile(r"Memoire interne libre (\d+) o \(plus grand bloc (\d+)\), "
                              r"(?:clips .+, verre (\S+)|moteur (\S+) \(\d+ o\) et brouillons (\S+) )")),
        ("mode", re.compile(r"Mode=(-?\d+) clip=(-?\d+) lum=(\d+)")),
        ("target", re.compile(r"Suivi=\d+ test=\d+ X=(-?\d+) Y=(-?\d+) age=(\d+) ms humeur=(-?\d+)")),
        ("other", re.compile(r"(Audio |SD |Entree=|GPIO\d+ RX=|RGB |Aucune trame de couleurs)")),
    )

    def __init__(self):
        self.shown = {}
        self.fps = None
        self.frame_ms = None
        self.last_render = None

    def feed(self, line, now):
        for name, pattern in self.PATTERNS:
            found = pattern.match(line)
            if found:
                getattr(self, "_" + name)(found, now)
                return True
        return False

    def _render(self, found, now):
        images, preparation, draw = int(found[1]), int(found[2]), int(found[3])
        if self.last_render is not None and now > self.last_render:
            self.fps = images / (now - self.last_render)
            self.shown["fps"] = f"{self.fps:.1f}"
        self.last_render = now
        if images:
            self.frame_ms = (preparation + draw) / 1000
            self.shown["frame"] = f"{self.frame_ms:.1f} ms (draw + send {draw / 1000:.1f}, prep {preparation / 1000:.1f})"

    def _tracking(self, found, now):
        self.shown["tracking"] = f"{found[1]}.{found[2]} (worst gap {found[3]} ms)"

    def _screen(self, found, now):
        self.shown["screen"] = f"QSPI {found[1]} MHz, {found[2]}"
        if found[3] is None:  # an eye firmware that does not follow the panel (its TE pin)
            return
        # Images per scan of the panel, then how many it caught half written and how much of each was sent.
        free, torn = int(found[8]), int(found[9])
        follow = "not followed" if found[4] == "0" else f"{torn} torn" + (f", {free} too slow" if free else "")
        self.shown["sync"] = (f"{found[5]} in {found[6]} scans ({found[3]} Hz), {follow}, "
                              f"{found[10]}/{found[11]} bands, {int(found[12]) / 1000:.1f} ms")

    def _memory(self, found, now):
        # Older eye firmwares draw from a picture of the glass; the newer ones have one engine for everything.
        what = f"glass {found[3]}" if found[3] else f"engine {'PSRAM' if 'PSRAM' in found.group(4, 5) else 'interne'}"
        self.shown["memory"] = f"{int(found[1]) / 1024:.0f} KB free (block {int(found[2]) / 1024:.0f} KB), {what}"

    def _mode(self, found, now):
        mode, clip = int(found[1]), int(found[2])
        self.shown["mode"] = f"{MODES.get(mode, mode)}, clip {clip}, brightness {found[3]}"

    def _target(self, found, now):
        self.shown["target"] = f"X {found[1]}  Y {found[2]}, mood {found[4]}"

    def _other(self, found, now):
        pass


class Upload:
    """An animation on its way to the eye (no Qt, no port): what to write next, from what the eye
    says. Eye_firmware/OeilTourelle/src/atelier.h describes the exchange.

    The eye keeps drawing while it receives; it takes two blocks at most before it reads them,
    and gives a "+" back for each. `live`: shown at once, without a fade (settings being moved)."""

    BLOCK, AHEAD, PATIENCE = 2048, 2, 8.0

    def __init__(self, data, live=False):
        self.data, self.live = data, live
        self.sent = self.taken = 0   # bytes written, blocks the eye has read
        self.state = "asked"         # asked, sending, done, failed
        self.answer = ""
        self.told = -1               # the last percent() given to the user
        self.touched = time.monotonic()

    def command(self):
        return f"atelier {'direct' if self.live else 'recevoir'} {len(self.data)}"

    def feed(self, raw):
        """Bytes read from the eye; given back without its "+"."""
        blocks = -(-len(self.data) // self.BLOCK)
        if self.state == "sending" and self.taken < blocks:
            found = min(raw.count(b"+"), blocks - self.taken)
            if found:
                self.taken += found
                self.touched = time.monotonic()
                raw = raw.replace(b"+", b"", found)
        return raw

    def line(self, text):
        """A line of the eye."""
        if not text.startswith("ATELIER "):
            return
        if text == "ATELIER PRET" and self.state == "asked":
            self.state, self.touched = "sending", time.monotonic()
        elif text.startswith("ATELIER OK"):
            self.state, self.answer = "done", text[11:]
        elif text.startswith("ATELIER NON"):
            self.state, self.answer = "failed", text[12:]

    def next(self):
        """The bytes to write now, b"" if the eye has enough to do."""
        if self.state == "sending" and self.sent < len(self.data) and self.sent < (self.taken + self.AHEAD) * self.BLOCK:
            block = self.data[self.sent:self.sent + self.BLOCK]
            self.sent += len(block)
            return block
        if self.state in ("asked", "sending") and time.monotonic() - self.touched > self.PATIENCE:
            self.state = "failed"
            self.answer = ("the eye stopped answering" if self.taken else
                           "the eye does not know animations of the studio: flash its firmware again")
        return b""

    def percent(self):
        return min(100, self.taken * self.BLOCK * 100 // max(1, len(self.data)))

    def over(self):
        return self.state in ("done", "failed")


class EyeFlasher(QObject):
    """esptool in a thread: line (text), progress (0..100), finished (ok, message)."""

    line = Signal(str)
    progress = Signal(int)
    finished = Signal(bool, str)

    def __init__(self):
        super().__init__()
        self.thread = None

    def busy(self):
        return self.thread is not None and self.thread.is_alive()

    def start(self, port, path, address, keep=False):
        """`keep`: of a merged image, the program alone (program_parts)."""
        if self.busy():
            return False
        self.thread = threading.Thread(target=self._run, args=(port, path, address, keep), daemon=True)
        self.thread.start()
        return True

    @staticmethod
    def _files(path, address, keep, folder):
        """What esptool writes: [(address, path)]; the parts of an image go to `folder`."""
        if not keep:
            return [(address, path)]
        with open(path, "rb") as source:
            parts = program_parts(source.read())
        files = [(start, os.path.join(folder, f"{start:06x}.bin")) for start, _ in parts]
        for (_, name), (_, part) in zip(files, parts):
            with open(name, "wb") as target:
                target.write(part)
        return files

    def _run(self, port, path, address, keep=False):
        try:
            import esptool
            from esptool.logger import EspLog, TemplateLogger, log
        except ImportError:
            self.finished.emit(False, "esptool is missing: pip install -r tools/turret_app/requirements.txt")
            return
        flasher = self

        class Logger(TemplateLogger):
            def print(self, *args, **kwargs):
                text = kwargs.get("sep", " ").join(str(a) for a in args).strip()
                if text:
                    flasher.line.emit(text)

            def note(self, message):
                flasher.line.emit("Note: " + message)

            def warning(self, message):
                flasher.line.emit("Warning: " + message)

            def error(self, message):
                flasher.line.emit("Error: " + message)

            def stage(self, finish=False):
                pass

            def progress_bar(self, cur_iter, total_iters, prefix="", suffix="", bar_length=30):
                if total_iters:
                    flasher.progress.emit(min(100, cur_iter * 100 // total_iters))

            def set_verbosity(self, verbosity):
                pass

        previous = EspLog.instance
        log.set_logger(Logger())
        try:
            with tempfile.TemporaryDirectory(prefix="eye-") as folder:
                esptool.main(esptool_args(port, self._files(path, address, keep, folder)))
            ok, message = True, "flashed: the eye restarts"
        except SystemExit as stop:
            ok = stop.code in (0, None)
            message = "flashed: the eye restarts" if ok else f"esptool stopped (code {stop.code})"
        except Exception as error:  # esptool.FatalError, serial errors, not a whole image...
            ok, message = False, str(error) or type(error).__name__
        finally:
            EspLog.instance = previous
        if ok:
            self.progress.emit(100)
        self.finished.emit(ok, message)


class EyeConsole(QObject):
    """The eye's console, kept open: line (each line the eye writes), state (open, message).

    A thread opens the port (DTR and RTS released, so the eye does not restart) and reads
    it; while the console should stay open, a lost port (the eye restarting, its cable) is
    opened again every second and a half. upload() sends an animation: its bytes go out from the
    same thread, and what is typed meanwhile waits for the end."""

    line = Signal(str)
    state = Signal(bool, str)
    progress = Signal(int)        # of an upload, 0..100
    uploaded = Signal(bool, str, bool)  # ok, what the eye said, whether it was a live one

    def __init__(self):
        super().__init__()
        self.port = ""
        self.link = None
        self.wanted = False
        self.thread = None
        self.lock = threading.Lock()
        self.job = None    # the Upload under way
        self.queue = None  # the one after it: only the last one asked for
        self.held = []     # lines typed during an upload

    def is_open(self):
        return self.link is not None

    def open(self, port):
        if self.wanted and port == self.port and self.thread is not None and self.thread.is_alive():
            return
        self.close()
        self.port, self.wanted = port, True
        self.thread = threading.Thread(target=self._run, args=(port,), daemon=True)
        self.thread.start()

    def close(self):
        self.wanted = False
        link, self.link = self.link, None
        if link is not None:
            try:
                link.close()
            except Exception:
                pass
        thread, self.thread = self.thread, None
        if thread is not None and thread is not threading.current_thread():
            thread.join(timeout=1.0)

    def send(self, text):
        with self.lock:
            if self.job is not None:
                self.held.append(text)
                return self.link is not None
            return self._write((text + "\n").encode("utf-8"))

    def _write(self, data):
        link = self.link
        if link is None:
            return False
        try:
            link.write(data)
            return True
        except Exception as error:  # the port went away: the thread reopens it
            self.state.emit(False, f"{self.port}: {error}")
            return False

    def upload(self, data, live=False):
        """Show the animation of these bytes on the eye (eye_frames.pack). False if the console is closed."""
        if self.link is None:
            return False
        with self.lock:
            self.queue = Upload(data, live)
        return True

    def busy(self):
        """An animation is on its way, or waits for its turn."""
        return self.job is not None or self.queue is not None

    def _advance(self):
        """Move the upload on: start it, give the eye its next blocks, say how it ended."""
        over = None
        with self.lock:
            if self.job is None and self.queue is not None:
                self.job, self.queue = self.queue, None
                self._write((self.job.command() + "\n").encode("ascii"))
            job = self.job
            if job is None:
                return
            while block := job.next():
                self._write(block)
            if job.over():
                over, self.job = job, None
                for text in self.held:
                    self._write((text + "\n").encode("utf-8"))
                self.held.clear()
        if over is None:
            if not job.live and job.told != job.percent():
                job.told = job.percent()
                self.progress.emit(job.told)
        else:
            self.progress.emit(100 if over.state == "done" else 0)
            self.uploaded.emit(over.state == "done", over.answer, over.live)

    @staticmethod
    def _open_link(port):
        import serial
        link = serial.Serial()
        link.port, link.baudrate, link.timeout = port, EYE_BAUD, 0.03  # how soon an upload starts
        link.dtr = False  # released before opening: the eye keeps running
        link.rts = False
        link.open()
        return link

    def _run(self, port):
        buffer, said = b"", None
        while self.wanted:
            if self.link is None:
                try:
                    link = self._open_link(port)
                except Exception as error:  # no pyserial, port busy, or gone while the eye restarts
                    if said != str(error):
                        said = str(error)
                        self.state.emit(False, f"{port}: {error}")
                    time.sleep(1.5)
                    continue
                if not self.wanted:
                    link.close()
                    break
                self.link, said, buffer = link, None, b""
                self.state.emit(True, f"connected to {port}")
            try:
                self._advance()
                data = self.link.read(max(1, self.link.in_waiting))
            except Exception as error:
                if not self.wanted:
                    break
                link, self.link = self.link, None
                try:
                    link.close()
                except Exception:
                    pass
                with self.lock:
                    job, self.job, self.queue = self.job, None, None
                    self.held.clear()
                if job is not None:
                    self.uploaded.emit(False, "the eye went away", job.live)
                self.state.emit(False, f"{port} lost ({error}), retrying")
                continue
            job = self.job
            buffer += job.feed(data) if job is not None else data
            *lines, buffer = buffer.split(b"\n")
            for raw in lines:
                text = raw.decode("utf-8", "replace").strip()
                if text:
                    if job is not None:
                        job.line(text)
                    self.line.emit(text)


class AmoledEyeBox(QGroupBox):
    """The AMOLED eye section of the OLED tab."""

    save = Signal(dict)  # turret settings to save, {key: text}
    asked = Signal(str)  # automation: a command for the window, without its "!"

    def __init__(self, confirm=None):
        super().__init__("AMOLED eye (instead of the ring)")
        # confirm(text) -> bool; a dialog by default (the tests pass their own).
        self.confirm = confirm or (lambda text: QMessageBox.question(self, "Flash the eye", text)
                                   == QMessageBox.Yes)
        self.turret_port = lambda: ""  # the port the client talks to the turret on (set by the window)
        self.path = ""
        self.address = None
        self.pending = []      # lines typed before the console was open
        self.log = None        # automation (--eye-log): every console line, with its time
        self.commands = None   # automation (--eye-commands): [path, bytes already read]
        self.stats = EyeStats()
        self.flasher = EyeFlasher()
        self.flasher.line.connect(self.show_line)
        self.flasher.progress.connect(lambda value: self.progress.setValue(value))
        self.flasher.finished.connect(self.flash_done)
        self.console = EyeConsole()
        self.console.line.connect(self.on_line)
        self.console.state.connect(self.on_state)
        self.console.uploaded.connect(
            lambda ok, message, live: self.write_log("#", f"{'live ' if live else ''}upload {'ok' if ok else 'failed'}: {message}"))
        self.reconnect_after_flash = False
        self.fit = None        # the dialog of open_fit
        layout = QVBoxLayout(self)

        self.link = QCheckBox("Send the target to the eye (EyeLink)")
        self.link.setStatusTip("EyeLink: target frames on J5 pin 2, whose wire must go to the eye, not to the radar")
        self.link.clicked.connect(lambda on: self.save.emit({"EyeLink": "true" if on else "false"}))
        layout.addWidget(self.link)

        grid = QGridLayout()
        self.port = QComboBox()
        self.port.setToolTip("The COM port of the eye's own USB (not the turret's)")
        self.port.setSizeAdjustPolicy(QComboBox.SizeAdjustPolicy.AdjustToMinimumContentsLengthWithIcon)
        self.port.setMinimumContentsLength(12)
        refresh = QPushButton("↻")
        refresh.setFixedWidth(30)
        refresh.setToolTip("List the serial ports again")
        refresh.clicked.connect(self.refresh_ports)
        grid.addWidget(QLabel("Eye port"), 0, 0)
        grid.addWidget(self.port, 0, 1)
        grid.addWidget(refresh, 0, 2)
        self.file_label = QLabel("no firmware chosen")
        self.file_label.setWordWrap(True)
        choose = QPushButton("Eye firmware .bin…")
        choose.clicked.connect(self.choose_file)
        grid.addWidget(choose, 1, 0)
        grid.addWidget(self.file_label, 1, 1, 1, 2)
        self.flash_button = QPushButton("Flash the eye")
        self.flash_button.clicked.connect(self.flash)
        self.progress = QProgressBar()
        self.progress.setRange(0, 100)
        grid.addWidget(self.flash_button, 2, 0)
        grid.addWidget(self.progress, 2, 1, 1, 2)
        self.keep = QCheckBox("Keep its settings and its animations")
        self.keep.setChecked(True)
        self.keep.setToolTip("A whole image also holds an empty memory: without this, the eye forgets its input, its mirror, "
                             "the size and the rotation of its picture, and the animations it keeps")
        self.keep.setVisible(False)  # shown for a whole image; an application alone does not touch them
        grid.addWidget(self.keep, 3, 0, 1, 3)
        layout.addLayout(grid)

        fit = QPushButton("Size and rotation…")
        fit.setToolTip("Its picture fitted to the hole of its screen and turned upright, seen on the eye while it changes")
        fit.clicked.connect(lambda _=False: self.open_fit())
        layout.addWidget(fit)
        console = QHBoxLayout()
        for title, line in (("Radar input", "entree radar"), ("Mirror", "miroir 1"), ("No mirror", "miroir 0"),
                            ("State", "etat")):
            button = QPushButton(title)
            button.setToolTip(f"{line} (on the eye's console)")
            button.clicked.connect(lambda _=False, c=line: self.send(c))
            console.addWidget(button)
        layout.addLayout(console)
        more = QHBoxLayout()
        bench = QPushButton("Speed test")
        bench.setToolTip("banc: times each step of the rendering; the results go to the bench box")
        bench.clicked.connect(lambda: self.send("banc"))
        more.addWidget(bench)
        sound = QPushButton("Sound")
        sound.setToolTip("son: audio state, tracks loaded from the microSD (eye firmware 1.6)")
        sound.clicked.connect(lambda: self.send("son"))
        more.addWidget(sound)
        self.volume = QSpinBox()
        self.volume.setRange(0, 100)
        self.volume.setValue(32)
        self.volume.setSuffix(" %")
        self.volume.setToolTip("volume 0..100 on the eye (32 at start-up; begin low, 15 %)")
        self.volume.editingFinished.connect(lambda: self.send(f"volume {self.volume.value()}"))
        more.addWidget(self.volume)
        self.free = QLineEdit()
        self.free.setPlaceholderText("other command…")
        self.free.returnPressed.connect(lambda: self.send(self.free.text().strip()))
        more.addWidget(self.free, 1)
        layout.addLayout(more)

        self.output = QPlainTextEdit()
        self.output.setReadOnly(True)
        self.output.setMaximumHeight(80)
        layout.addWidget(self.output)
        layout.addWidget(self.build_live())
        warning = QLabel(SAFETY)
        warning.setWordWrap(True)
        warning.setStyleSheet("color: #d32f2f; font-size: 11px")
        layout.addWidget(warning)
        self.poll_timer = QTimer(self)
        self.poll_timer.timeout.connect(self.poll)
        self.command_timer = QTimer(self)
        self.command_timer.setInterval(500)
        self.command_timer.timeout.connect(self.read_commands)
        self.refresh_ports()

    def build_live(self):
        """The live stats: connection, the tiles read from "etat", frames/s over time, the benches."""
        box = QGroupBox("Live stats")
        layout = QVBoxLayout(box)
        row = QHBoxLayout()
        self.connect_button = QPushButton("Connect")
        self.connect_button.setCheckable(True)
        self.connect_button.setToolTip("Keep the eye's console open (it does not restart the eye)")
        self.connect_button.clicked.connect(self.set_connected)
        row.addWidget(self.connect_button)
        self.live = QCheckBox('Ask "etat" every')
        self.live.setChecked(True)
        self.live.toggled.connect(self.update_polling)
        row.addWidget(self.live)
        self.interval = QSpinBox()
        self.interval.setRange(1, 30)
        self.interval.setValue(2)
        self.interval.setSuffix(" s")
        self.interval.valueChanged.connect(self.update_polling)
        row.addWidget(self.interval)
        row.addStretch(1)
        layout.addLayout(row)
        self.link_state = QLabel("not connected")
        self.link_state.setWordWrap(True)  # the reason of a port that does not open is a long sentence
        layout.addWidget(self.link_state)
        self.tiles = KeyValueGrid([("fps", "Frames/s"), ("frame", "Frame"), ("tracking", "Tracking frames/s"),
                                   ("screen", "Screen bus"), ("sync", "Panel sync"), ("memory", "Internal RAM"),
                                   ("mode", "Mode"), ("target", "Target")], columns=2, wrap=True)
        layout.addWidget(self.tiles)
        self.graph = TimeSeries("Eye", "frames/s", ["frames/s"], ["#4caf50"], y_range=(0, 60))
        self.graph.setMinimumHeight(150)
        layout.addWidget(self.graph)
        self.benches = QPlainTextEdit()
        self.benches.setReadOnly(True)
        self.benches.setMaximumHeight(110)
        self.benches.setPlaceholderText("Bench results (Speed test, film…) appear here.")
        layout.addWidget(self.benches)
        return box

    def refresh_ports(self):
        current = self.port.currentData()
        self.port.clear()
        for device, description in list_serial_ports():
            self.port.addItem(f"{device}  {description}".strip(), device)
        index = self.port.findData(current)
        if index >= 0:
            self.port.setCurrentIndex(index)

    def choose_file(self):
        path, _ = QFileDialog.getOpenFileName(self, "Firmware of the AMOLED eye", "", "Firmware (*.bin)")
        if path:
            self.set_file(path)

    def set_file(self, path):
        """The .bin to flash: reads where it goes (merged image or application alone)."""
        try:
            with open(path, "rb") as source:
                data = source.read(PARTITION_TABLE + 16)
        except OSError as error:
            self.path, self.address = "", None
            self.keep.setVisible(False)
            self.file_label.setText(f"cannot read it: {error}")
            return
        self.path, self.address = path, flash_address(data)
        self.keep.setVisible(self.address == MERGED_ADDRESS)
        name = os.path.basename(path)
        if self.address is None:
            self.file_label.setText(f"{name}: not an ESP32 firmware")
        else:
            kind = "whole image" if self.address == MERGED_ADDRESS else "application only"
            self.file_label.setText(f"{name}: {kind}, at {hex(self.address)}")

    def flash(self):
        port = self.port.currentData()
        if not port:
            self.show_line("No eye port: plug the eye's USB, then ↻.")
            return
        if not self.path or self.address is None:
            self.show_line("Choose the eye firmware (.bin) first.")
            return
        if port == self.turret_port():
            self.show_line(f"{port} is the turret's port (the client is connected to it): pick the eye's port.")
            return
        whole = self.address == MERGED_ADDRESS
        lost = "Its settings and the animations it keeps will be erased.\n\n" if whole and not self.keep.isChecked() else ""
        if self.flasher.busy() or not self.confirm(
                f"Flash {os.path.basename(self.path)} on the eye at {port}?\n\n{lost}{SAFETY}"):
            return
        # esptool needs the port: the console gives it back, and comes back after the restart.
        self.reconnect_after_flash = self.console.wanted
        self.set_connected(False)
        self.progress.setValue(0)
        self.flash_button.setEnabled(False)
        self.show_line(f"Flashing {os.path.basename(self.path)} at {hex(self.address)} on {port}…")
        self.flasher.start(port, self.path, self.address, whole and self.keep.isChecked())

    def flash_done(self, ok, message):
        self.flash_button.setEnabled(True)
        self.show_line(("OK: " if ok else "Failed: ") + message +
                       ("" if ok else " (the eye's port, its USB cable, or hold BOOT while plugging it in)"))
        if self.reconnect_after_flash:
            self.reconnect_after_flash = False
            QTimer.singleShot(3000, lambda: self.set_connected(True))

    def set_connected(self, on):
        """Open (on) or close the eye's console on the chosen port."""
        port = self.port.currentData()
        if on and not port:
            self.show_line("No eye port: plug the eye's USB, then ↻.")
            on = False
        elif on and port == self.turret_port():
            self.show_line(f"{port} is the turret's port: pick the eye's port.")
            on = False
        self.connect_button.setChecked(on)
        self.connect_button.setText("Disconnect" if on else "Connect")
        if on:
            self.console.open(port)
            self.link_state.setText(f"opening {port}…")
        else:
            self.console.close()
            self.link_state.setText("not connected")
        self.update_polling()

    def update_polling(self, *_):
        if self.console.wanted and self.live.isChecked():
            self.poll_timer.start(self.interval.value() * 1000)
        else:
            self.poll_timer.stop()

    def poll(self):
        self.whisper("etat")

    def whisper(self, text):
        """A command sent again and again: it goes out only if the console is open, and is not shown."""
        if self.console.is_open() and self.console.send(text):
            self.write_log(">", text)

    def open_fit(self):
        """The size, the place and the rotation of the picture in the hole of its screen."""
        if self.fit is None:
            self.fit = EyeFit(self, self.window())
        self.fit.show()
        self.fit.raise_()
        self.fit.activateWindow()

    def on_state(self, ok, message):
        self.link_state.setText(message)
        self.write_log("#", message)
        if ok:
            self.stats.last_render = None  # the first answer after (re)opening has no time base
            while self.pending:
                self.send(self.pending.pop(0))

    def on_line(self, text):
        self.write_log("<", text)
        now = time.monotonic()
        if self.stats.feed(text, now):
            for key, value in self.stats.shown.items():
                self.tiles.set(key, value)
            if text.startswith("Rendu") and self.stats.fps is not None:
                self.graph.push(now, {"frames/s": self.stats.fps})
            if not self.live.isChecked():  # "etat" asked by hand: show it as well
                self.show_line(text)
            return
        if text.startswith(BENCH_PREFIXES):
            self.benches.appendPlainText(time.strftime("%H:%M:%S  ") + text)
            bar = self.benches.verticalScrollBar()
            bar.setValue(bar.maximum())
        if not (text.startswith(("CADRE ", "TOURNE ")) and self.fit is not None and self.fit.isVisible()):
            self.show_line(text)

    def send(self, text):
        port = self.port.currentData()
        if not text:
            return
        if not port:
            self.show_line("No eye port: plug the eye's USB, then ↻.")
            return
        if port == self.turret_port():
            self.show_line(f"{port} is the turret's port: pick the eye's port.")
            return
        if not self.console.is_open() or self.console.port != port:
            self.pending.append(text)  # sent once the console is open
            if not self.console.wanted or self.console.port != port:
                self.set_connected(True)
            return
        if self.console.send(text):
            self.write_log(">", text)
            self.show_line(f"> {text}")

    def show_line(self, text):
        self.output.appendPlainText(text)
        bar = self.output.verticalScrollBar()
        bar.setValue(bar.maximum())

    # Automation: the client started with --eye PORT [--eye-log FILE] [--eye-commands FILE].
    def drive(self, port, log_path=None, commands_path=None):
        """Connect to `port` with the live stats on; append every console line to log_path;
        send each line appended to commands_path ("!connect", "!release" open and close the
        port for a flash from outside, "!live 0|1" stops or restarts the polling, "!show FILE"
        sends an animation of eye_frames.pack, "!direct FILE" the same without a fade, "!tab
        TITLE" shows a tab, "!click TEXT" a button, "!grab FILE" saves a picture of the window)."""
        if self.port.findData(port) < 0:
            self.port.addItem(port, port)
        self.port.setCurrentIndex(self.port.findData(port))
        if log_path:
            self.log = open(log_path, "a", encoding="utf-8", buffering=1)
        if commands_path:
            start = os.path.getsize(commands_path) if os.path.exists(commands_path) else 0
            self.commands = [commands_path, start]
            self.command_timer.start()
        self.live.setChecked(True)
        self.set_connected(True)

    def read_commands(self):
        path, position = self.commands
        try:
            with open(path, "rb") as source:
                source.seek(position)
                data = source.read()
        except OSError:
            return
        end = data.rfind(b"\n") + 1  # only whole lines
        if not end:
            return
        self.commands[1] = position + end
        for line in data[:end].decode("utf-8", "replace").splitlines():
            self.run_command(line.strip())

    def run_command(self, line):
        if not line:
            return
        self.write_log("!", line)
        if line == "!connect":
            self.set_connected(True)
        elif line == "!release":
            self.set_connected(False)
        elif line.startswith("!live "):
            self.live.setChecked(line.endswith("1"))
        elif line.startswith(("!show ", "!direct ")):
            try:
                with open(line.split(" ", 1)[1], "rb") as source:
                    self.console.upload(source.read(), line.startswith("!direct"))
            except OSError as error:
                self.write_log("#", str(error))
        elif line.startswith("!"):
            self.asked.emit(line[1:])
        else:
            self.send(line)

    def write_log(self, kind, text):
        if self.log is not None:
            self.log.write(f"{time.strftime('%H:%M:%S')} {kind} {text}\n")

    def load_settings(self, values):
        """{key: value} of the turret settings."""
        if "EyeLink" in values:
            self.link.setChecked(bool(values["EyeLink"]))
        self.link.setEnabled("EyeLink" in values)  # an older firmware has no AMOLED eye
        self.link.setToolTip(self.link.statusTip() if "EyeLink" in values
                             else "This turret firmware has no EyeLink (update it)")
