"""Qt dialogs on local files only, with no full window, transport or hardware."""

import json
import os
import runpy
import sys
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock, patch

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PySide6.QtCore import QLocale, Qt
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication, QFileDialog
from tools.tests.bench_csv import HEADER, ROW
from tools.tests.qt_files import choose, current_dialog, use_qt_dialogs
from tools.turret_app import app, file_dialogs


class DialogTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.qt = QApplication.instance() or QApplication([])

    def setUp(self):
        use_qt_dialogs(self)
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.part = Path(folder.name) / "préférences.part"
        self.complete = (HEADER + ROW * 2).encode()
        self.part.write_bytes(self.complete)
        self.out = Path(folder.name) / "copie.csv"
        self.panel = app.LogPanel()
        self.addCleanup(self.panel.close)
        self.panel.language.setCurrentIndex(0)
        self.window = Mock(log_panel=self.panel, session_id=7, _closing=False)
        self.dialogs = app.MainWindow.file_dialogs(self.window)

    def recover(self, source, destination):
        self.panel.recover.click()
        choose(self.panel, source)
        if not source:
            self.assertFalse(self.panel.findChildren(QFileDialog))
            return None
        dialog = current_dialog(self.panel)
        self.assertTrue(dialog.testOption(QFileDialog.Option.DontConfirmOverwrite))
        suggestion = Path(dialog.selectedFiles()[0])
        choose(self.panel, destination)
        return suggestion

    def test_recovery_cancel_at_each_prompt(self):
        original = self.panel.result.text()
        self.assertIsNone(self.recover("", self.out))
        self.assertIsNotNone(self.recover(self.part, ""))
        self.assertEqual(self.panel.result.text(), original)
        self.assertFalse(self.out.exists())

    def test_recovery_success_and_conflict(self):
        suggestion = self.recover(self.part, self.out.with_suffix(""))
        self.assertTrue(suggestion.parent.samefile(self.part.parent))
        self.assertEqual(suggestion.name, "préférences-récupéré.csv")
        self.assertIn("2 lignes", self.panel.result.text())
        self.assertEqual(self.out.read_bytes(), self.complete)
        self.out.write_bytes(b"other file")
        self.recover(self.part, self.out)
        self.assertIn("existe", self.panel.result.text())
        self.assertEqual(self.out.read_bytes(), b"other file")
        self.assertEqual(self.part.read_bytes(), self.complete)

    def test_partial_recovery_english_and_invalid_source(self):
        self.panel.language.setCurrentIndex(1)
        self.part.write_bytes((HEADER + ROW + "2,0").encode())
        self.recover(self.part, self.out)
        self.assertIn("Incomplete last row omitted", self.panel.result.text())
        self.assertEqual(self.out.read_bytes(), (HEADER + ROW).encode())
        self.part.write_bytes(b"Invalid\n")
        self.recover(self.part, self.out.with_name("other.csv"))
        self.assertIn("invalid session", self.panel.result.text())
        with patch.object(file_dialogs, "recover_recording", side_effect=OSError("disk full")):
            self.recover(self.part, self.out)
        self.assertIn("Recovery failed", self.panel.result.text())

    def test_standalone_log_module_and_french_locale(self):
        # Direct script imports must work independently of package imports.
        folder = Path(file_dialogs.__file__).resolve().parent
        with patch.object(sys, "path", [str(folder), str(folder.parent), *sys.path]), patch.dict(sys.modules):
            module = runpy.run_path(str(folder / "log_tab.py"), run_name="offline_probe")
            with patch.object(QLocale, "system", return_value=QLocale("fr_FR")):
                panel = module["LogPanel"]()
                self.addCleanup(panel.close)
                self.assertEqual(panel.refresh.text(), "Actualiser")
                self.assertEqual(panel.language.currentText(), "Français")
                panel.replace("Information")
                path = self.part.with_suffix(".json")
                panel.export.click()
                choose(panel, path)
                self.assertEqual(json.loads(path.read_bytes())["lines"]["info"], 1)

    def test_preview_file_open_in_another_process(self):
        api = Mock()
        api.voice_file.return_value = b"private-test-preview"
        cache = self.part.parent / "cache"
        worker = app.Poller(api, cache)
        names = []
        worker.answer.connect(lambda _, name: names.append(Path(name)))
        worker.call("voiceplay", "preview.mp3")
        (path,) = names
        self.addCleanup(worker.previews.cleanup)
        witness = cache / "other.mp3"
        witness.write_bytes(b"unchanged")
        code = """
import sys
with open(sys.argv[1], "rb") as stream:
    print("opened", flush=True)
    sys.stdin.readline()
    sys.stdout.buffer.write(stream.read())
"""
        with subprocess.Popen(
            [sys.executable, "-c", code, str(path)], stdin=subprocess.PIPE, stdout=subprocess.PIPE
        ) as reader:
            try:
                self.assertEqual(reader.stdout.readline().strip(), b"opened")
                worker.previews.cleanup()
                self.assertEqual(path.exists(), os.name == "nt")
            finally:
                data, _ = reader.communicate(b"close\n", timeout=10)
        self.assertEqual(data, api.voice_file.return_value)
        # Starting a new instance should finish deferred cleanup without another
        # explicit call on the old worker.
        app.Poller.for_desktop(api, cache)
        self.assertFalse(path.exists())
        self.assertEqual(witness.read_bytes(), b"unchanged")
        self.assertEqual(list(cache.iterdir()), [witness])

    def test_keyboard_navigation_and_language(self):
        self.panel.setFixedSize(820, 350)
        self.panel.show()
        self.panel.activateWindow()
        self.panel.view.setFocus()
        self.qt.processEvents()
        self.panel.search.setText("old")
        QTest.keyClick(self.panel.view, Qt.Key_F, Qt.ControlModifier)
        self.qt.processEvents()
        self.assertTrue(self.panel.search.hasFocus())
        self.assertEqual(self.panel.search.selectedText(), "old")
        QTest.keyClicks(self.panel.search, "csv")
        self.panel.replace("Erreur CSV\nAutre")
        self.assertEqual(self.panel.count.text(), "1 / 2")
        self.panel.language.setFocus()
        QTest.keyClick(self.panel.language, Qt.Key_End)
        self.qt.processEvents()
        self.assertEqual(self.panel.recover.text(), "Recover CSV…")
        self.assertEqual(self.panel.view.toPlainText(), "Erreur CSV")
        self.panel.view.setFocus()
        QTest.keyClick(self.panel.view, Qt.Key_Tab)
        self.assertTrue(self.panel.export.hasFocus())
        self.assertTrue(self.panel.search.accessibleName())

    def test_report_describes_log_at_click_even_if_dialog_processes_a_refresh(self):
        self.panel.replace("Info A\nErreur B")
        self.panel.level.setCurrentIndex(1)
        output = self.out.with_suffix(".json")

        self.panel.export.click()
        self.assertEqual(current_dialog(self.panel).windowTitle(), self.panel.export.text())
        self.panel.replace("Warning C")
        self.assertFalse(output.exists())
        choose(self.panel, output)
        self.assertEqual(
            json.loads(output.read_bytes()),
            {
                "format": 1,
                "lines": {"info": 1, "warning": 0, "error": 1},
            },
        )
        self.assertEqual(self.panel.count.text(), "0 / 1")
        self.panel.level.setCurrentIndex(0)
        self.assertEqual(self.panel.view.toPlainText(), "Warning C")

    def test_no_side_effects_when_dialog_cancelled(self):
        view = Mock()
        with (
            patch.object(QFileDialog, "getSaveFileName", return_value=("", "")),
            patch.object(QFileDialog, "getOpenFileName", return_value=("", "")),
        ):
            self.dialogs.export_settings()
            self.dialogs.import_settings()
            self.dialogs.save_screenshot(view)
        view.grab.assert_not_called()
        self.window.call.emit.assert_not_called()

    def test_snapshot_errors_and_session_switch(self):
        path = self.part.with_suffix(".json")
        path.write_text('{"Name":"Café"}', encoding="utf-8")
        with patch.object(QFileDialog, "getOpenFileName", return_value=(str(path), "")) as pick:
            self.dialogs.import_settings()
        self.assertEqual(pick.call_args.args[1], "Importer les réglages")
        self.window.call.emit.assert_called_once_with("import", (7, {"Name": "Café"}))
        self.window.session_id = 8
        rows = [{"key": "Name", "value": "X"}]
        app.MainWindow.on_snapshot(self.window, 7, "export", path, rows)
        self.assertIn("cancelled", self.window.statusBar().showMessage.call_args.args[0])
        with patch.object(os, "replace", side_effect=PermissionError("locked")):
            app.MainWindow.on_snapshot(self.window, 8, "export", path, rows)
        self.assertIn("failed", self.window.statusBar().showMessage.call_args.args[0])
        self.assertEqual(path.read_text(encoding="utf-8"), '{"Name":"Café"}')

    def test_png_access_and_commit_errors(self):
        for failure in ("open", "commit"):
            with (
                patch.object(QFileDialog, "getSaveFileName", return_value=(str(self.out), "")),
                patch.object(file_dialogs, "QSaveFile") as cls,
            ):
                output = cls.return_value
                getattr(output, failure).return_value = False
                output.errorString.return_value = "accès refusé"
                self.dialogs.save_screenshot(Mock())
                message = self.window.statusBar().showMessage.call_args.args[0]
                self.assertIn("Échec", message)
                self.assertIn("refusé", message)
        self.assertFalse(self.out.exists())
