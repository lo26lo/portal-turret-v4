"""AMOLED eye (Waveshare ESP32-S3-Touch-AMOLED-1.32 in place of the LED ring): flash its
firmware over its own USB port, talk to its console, and the EyeLink setting of the turret.

The eye runs its own firmware ("Œil de tourelle", not in this repository): the user
picks its .bin. Flashing goes through esptool (pip package, run in a thread with a
logger of ours for the progress); the console is a plain serial port at 115200 baud.
Wiring and safety: Turret_firmware/README.md, "AMOLED eye".
"""

import os
import threading
import time

from PySide6.QtCore import QObject, Signal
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
except ImportError:  # run as a script from tools/turret_app
    from client import list_serial_ports  # type: ignore

EYE_BAUD = 115200     # its console
FLASH_BAUD = 921600   # esptool over its native USB
MERGED_ADDRESS = 0x0  # bootloader + partition table + application in one file
APP_ADDRESS = 0x10000  # the application alone (first app partition of the Arduino layout)
PARTITION_TABLE = 0x8000
SAFETY = ("Before plugging the eye's USB into this PC: unplug J14 (the 5 V of the turret) from the eye. "
          "Its USB and the 5 V of J14 together would feed the whole turret, servos included, from the PC. "
          "Never a battery on the eye.")


def flash_address(data):
    """Where a .bin goes: a merged image (partition table magic AA 50 at 0x8000) at 0x0, else 0x10000.
    None if it is not an ESP32 image at all (first byte E9)."""
    if len(data) < 1 or data[0] != 0xE9:
        return None
    if len(data) > PARTITION_TABLE + 2 and data[PARTITION_TABLE:PARTITION_TABLE + 2] == b"\xAA\x50":
        return MERGED_ADDRESS
    return APP_ADDRESS


def esptool_args(port, path, address):
    """The esptool 5 command line that writes `path` at `address` on the eye (ESP32-S3)."""
    return ["--chip", "esp32s3", "--port", port, "--baud", str(FLASH_BAUD), "write-flash", hex(address), path]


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

    def start(self, port, path, address):
        if self.busy():
            return False
        self.thread = threading.Thread(target=self._run, args=(port, path, address), daemon=True)
        self.thread.start()
        return True

    def _run(self, port, path, address):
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
            esptool.main(esptool_args(port, path, address))
            ok, message = True, "flashed: the eye restarts"
        except SystemExit as stop:
            ok = stop.code in (0, None)
            message = "flashed: the eye restarts" if ok else f"esptool stopped (code {stop.code})"
        except Exception as error:  # esptool.FatalError, serial errors...
            ok, message = False, str(error) or type(error).__name__
        finally:
            EspLog.instance = previous
        if ok:
            self.progress.emit(100)
        self.finished.emit(ok, message)


class EyeConsole(QObject):
    """One line to the eye's console and what it answers within a second and a half."""

    answer = Signal(str)

    def send(self, port, text, wait=1.5):
        threading.Thread(target=self._run, args=(port, text, wait), daemon=True).start()

    def _run(self, port, text, wait):
        try:
            import serial
            with serial.Serial(port, EYE_BAUD, timeout=0.1) as link:
                link.reset_input_buffer()
                link.write((text + "\n").encode("utf-8"))
                received = b""
                until = time.time() + wait
                while time.time() < until:
                    received += link.read(512)
            self.answer.emit(f"> {text}\n" + (received.decode("utf-8", "replace").strip() or "(no answer)"))
        except Exception as error:  # no pyserial, port busy or gone
            self.answer.emit(f"> {text}\n{port}: {error}")


class AmoledEyeBox(QGroupBox):
    """The AMOLED eye section of the OLED tab."""

    save = Signal(dict)  # turret settings to save, {key: text}

    def __init__(self, confirm=None):
        super().__init__("AMOLED eye (instead of the ring)")
        # confirm(text) -> bool; a dialog by default (the tests pass their own).
        self.confirm = confirm or (lambda text: QMessageBox.question(self, "Flash the eye", text)
                                   == QMessageBox.Yes)
        self.turret_port = lambda: ""  # the port the client talks to the turret on (set by the window)
        self.path = ""
        self.address = None
        self.flasher = EyeFlasher()
        self.flasher.line.connect(self.show_line)
        self.flasher.progress.connect(lambda value: self.progress.setValue(value))
        self.flasher.finished.connect(self.flash_done)
        self.console = EyeConsole()
        self.console.answer.connect(self.show_line)
        layout = QVBoxLayout(self)

        self.link = QCheckBox("Send the target to the eye (EyeLink)")
        self.link.setStatusTip("EyeLink: target frames on J5 pin 2, whose wire must go to the eye, not to the radar")
        self.link.clicked.connect(lambda on: self.save.emit({"EyeLink": "true" if on else "false"}))
        layout.addWidget(self.link)

        grid = QGridLayout()
        self.port = QComboBox()
        self.port.setToolTip("The COM port of the eye's own USB (not the turret's)")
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
        layout.addLayout(grid)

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
        bench.setToolTip("banc: times each step of the rendering (eye firmware with the faster rendering)")
        bench.clicked.connect(lambda: self.send("banc", wait=4.0))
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
        warning = QLabel(SAFETY)
        warning.setWordWrap(True)
        warning.setStyleSheet("color: #d32f2f; font-size: 11px")
        layout.addWidget(warning)
        self.refresh_ports()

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
            self.file_label.setText(f"cannot read it: {error}")
            return
        self.path, self.address = path, flash_address(data)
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
        if self.flasher.busy() or not self.confirm(
                f"Flash {os.path.basename(self.path)} on the eye at {port}?\n\n{SAFETY}"):
            return
        self.progress.setValue(0)
        self.flash_button.setEnabled(False)
        self.show_line(f"Flashing {os.path.basename(self.path)} at {hex(self.address)} on {port}…")
        self.flasher.start(port, self.path, self.address)

    def flash_done(self, ok, message):
        self.flash_button.setEnabled(True)
        self.show_line(("OK: " if ok else "Failed: ") + message +
                       ("" if ok else " (the eye's port, its USB cable, or hold BOOT while plugging it in)"))

    def send(self, text, wait=1.5):
        port = self.port.currentData()
        if not text:
            return
        if not port:
            self.show_line("No eye port: plug the eye's USB, then ↻.")
            return
        if port == self.turret_port():
            self.show_line(f"{port} is the turret's port: pick the eye's port.")
            return
        self.console.send(port, text, wait)

    def show_line(self, text):
        self.output.appendPlainText(text)
        bar = self.output.verticalScrollBar()
        bar.setValue(bar.maximum())

    def load_settings(self, values):
        """{key: value} of the turret settings."""
        if "EyeLink" in values:
            self.link.setChecked(bool(values["EyeLink"]))
        self.link.setEnabled("EyeLink" in values)  # an older firmware has no AMOLED eye
        self.link.setToolTip(self.link.statusTip() if "EyeLink" in values
                             else "This turret firmware has no EyeLink (update it)")
