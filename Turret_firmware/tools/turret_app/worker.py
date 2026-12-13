"""Qt worker for the desktop application."""
import json
import os
import time
from pathlib import Path

from PySide6.QtCore import QObject, QStandardPaths, Signal, Slot

if __package__:
    from .client import ApiError
    from .previews import PreviewFiles
else:
    from client import ApiError
    from previews import PreviewFiles

if __package__ and "." in __package__:
    from .. import turret as backup
else:
    import turret as backup


class Poller(QObject):
    """Polls the status every second (and the log / screen on demand) from a thread."""
    status = Signal(dict)
    meta = Signal(dict)
    log = Signal(str)
    screen = Signal(dict)
    error = Signal(str)
    connected = Signal(bool)
    snapshot = Signal(int, str, object, object)  # session, operation, path or imported values, fresh rows
    answer = Signal(str, str)  # (what, text) for one-off requests

    def __init__(self, api, preview_dir=None):
        super().__init__()
        self.api = api
        if preview_dir is None:
            cache = QStandardPaths.writableLocation(QStandardPaths.StandardLocation.GenericCacheLocation)
            preview_dir = Path(cache) / "portal-turret-previews" if cache else None
        self.previews = PreviewFiles(preview_dir) if preview_dir else None
        self.want_log = False
        self.want_screen = False
        self.online = False

    @classmethod
    def for_desktop(cls, api, preview_dir=None):
        worker = cls(api, preview_dir)
        if worker.previews is not None:
            worker.previews.retry()
        return worker

    @Slot()
    def tick(self):
        try:
            status = self.api.status()
            if not self.online:
                metadata = self.api.meta()
                self.online = True
                self.connected.emit(True)
                self.meta.emit(metadata)
            self.status.emit(status)
            if self.want_log:
                self.log.emit(self.api.log())
            if self.want_screen:
                screen = self.api.screen()
                if screen:
                    self.screen.emit(screen)
        except ApiError as error:
            if self.online or not hasattr(self, "_reported"):
                self._reported = True
                self.error.emit(str(error))
            self.online = False
            self.connected.emit(False)

    @Slot(str)
    def command(self, line):
        try:
            self.answer.emit("command", self.api.command_answer(line))
        except ApiError as error:
            self.error.emit(str(error))

    @Slot(str, object)
    def call(self, what, argument):
        """One-off requests named by `what`; the result comes back through `answer`."""
        try:
            if what in ("export", "import"):
                session, payload = argument
                self.snapshot.emit(session, what, payload, self.api.settings())
            elif what == "settings":
                self.answer.emit(what, json.dumps(self.api.settings()))
            elif what == "set":
                self.api.set_settings(argument)
                time.sleep(0.6)
                rows = self.api.settings()
                visible = {r["key"]: backup.setting_text(r["value"]) for r in rows
                           if not backup.confidential(r)}
                unconfirmed = [key for key, value in argument.items()
                               if visible.get(key) != backup.setting_text(value)]
                self.answer.emit(what, json.dumps({"rows": rows, "unconfirmed": unconfirmed}))
            elif what == "reset":
                self.api.reset_settings(argument)
                time.sleep(0.6)
                self.answer.emit("settings", json.dumps(self.api.settings()))
            elif what == "scripts":
                self.answer.emit(what, json.dumps(self.api.scripts()))
            elif what == "selftest":
                self.answer.emit(what, self.api.selftest())
            elif what == "history":
                text = self.api.history() or ""
                if argument:
                    backup.save_file(argument, text.encode("utf-8"))
                    self.answer.emit("file_saved", str(argument))
                self.answer.emit(what, text)
            elif what == "crashlog":
                self.answer.emit(what, self.api.crashlog())
            elif what == "coredump":
                data = self.api.coredump()
                if data is None:
                    self.answer.emit(what, "")
                else:
                    backup.save_file(argument, data)
                    self.answer.emit(what, f"{len(data)} bytes saved to {argument}")
            elif what == "erase":
                self.api.erase_coredump()
                self.answer.emit(what, "core dump erase queued")
            elif what == "reboot":
                self.api.reboot()
                self.answer.emit(what, "rebooting")
            elif what == "wifiscan":
                self.answer.emit(what, json.dumps(self.api.wifi_scan()))
            elif what == "upload":
                with open(argument, "rb") as file:
                    data = file.read()
                self.answer.emit(what, self.api.upload_firmware(data))
            elif what == "meta":
                self.meta.emit(self.api.meta() or {})
            elif what == "log":
                self.log.emit(self.api.log())
            elif what == "faults":
                self.answer.emit(what, self.api.faults() or "")
            elif what == "profiles":
                self.answer.emit(what, json.dumps(self.api.profiles()))
            elif what == "scripttext":
                self.answer.emit(what, self.api.script_text(argument) or "")
            elif what == "scriptsave":
                name, text = argument
                self.api.upload_script(name, text)
                time.sleep(0.3)
                self.answer.emit("scripts", json.dumps(self.api.scripts()))
            elif what == "scriptdelete":
                self.api.delete_script(argument)
                time.sleep(0.3)
                self.answer.emit("scripts", json.dumps(self.api.scripts()))
            elif what == "voices":
                self.answer.emit(what, json.dumps(self.api.voices()))
            elif what == "voiceplay":
                data = self.api.voice_file(argument)
                if data is None:
                    self.answer.emit(what, "")
                else:
                    if self.previews is None:
                        raise OSError("no private audio cache available")
                    self.answer.emit(what, str(self.previews.create(data)))
            elif what == "voicedelete":
                self.api.delete_voice(argument)
                self.answer.emit("voices", json.dumps(self.api.voices()))
            elif what == "voiceupload":
                folder, path = argument
                with open(path, "rb") as file:
                    data = file.read()
                self.api.upload_voice(folder, os.path.basename(path), data)
                time.sleep(0.5)
                self.answer.emit("voices", json.dumps(self.api.voices()))
        except ApiError as error:
            self.error.emit(str(error))
        except (OSError, ValueError) as error:
            self.error.emit(str(error))
