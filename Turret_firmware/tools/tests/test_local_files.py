"""File safety and privacy tests with synthetic data and no network or hardware."""

import json
import os
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock, patch

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from tools import turret
from tools.tests.qt_files import choose, use_qt_dialogs
from tools.turret_app import app, client
from tools.turret_app.reports import backup_name


class FileTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.path = Path(folder.name) / "copy.json"
        self.path.write_bytes(b"original")

    def test_confidential_keys_ignore_case(self):
        rows = [{"key": "webpassword", "value": "example"}, {"key": "Label", "value": "ok"}]
        self.assertEqual(turret.public_settings(rows), {"Label": "ok"})

    def test_duplicate_keys_rejected(self):
        for payload in ('{"Name":1,"Name":2}', '{"Name":1,"name":2}'):
            self.path.write_text(payload)
            with self.assertRaises(ValueError):
                turret.read_backup(self.path)

    def test_empty_download_preserves_existing_file(self):
        for name, data in (("history", ""), ("coredump", b"")):
            api = Mock()
            getattr(api, name).return_value = data
            worker = app.Poller(api)
            worker.call(name, str(self.path))
            self.assertEqual(self.path.read_bytes(), b"original", name)

    def test_failed_screenshot_has_no_success_message(self):
        window = Mock()
        window.screen_view.grab.return_value.save.return_value = False
        with patch.object(app.QFileDialog, "getSaveFileName", return_value=(str(self.path), "PNG")):
            app.FileDialogs(window, Mock(), lambda fr, en: en).save_screenshot(window.screen_view)
        self.assertEqual(self.path.read_bytes(), b"original")
        self.assertNotIn("saved", window.statusBar().showMessage.call_args.args[0].lower())
        output = window.screen_view.grab.return_value.save.call_args.args[0]
        self.assertFalse(output.isOpen())
        self.assertEqual(list(self.path.parent.iterdir()), [self.path])

    def test_invalid_backup_schema(self):
        for text in ('{"a":null}', '{"a":NaN}', '{"a":[]}', '{"a":{}}', '{" ":1}', "x" * 1048577):
            self.path.write_text(text)
            with self.assertRaises(ValueError):
                turret.read_backup(self.path)

    def test_large_save_preserves_previous_snapshot(self):
        with self.assertRaises(ValueError):
            turret.write_backup(self.path, [{"key": "large", "value": "x" * 1048576}])
        self.assertEqual(self.path.read_bytes(), b"original")

    def test_failed_download_no_stale_destination(self):
        api = Mock()
        api.history.side_effect = [client.ApiError("offline"), "one,two\n1,2\n", "three\n"]
        worker = app.Poller(api)
        errors = []
        worker.error.connect(errors.append)
        worker.call("history", str(self.path))
        worker.call("history", None)
        self.assertEqual(self.path.read_bytes(), b"original")
        self.assertEqual(errors, ["offline"])
        worker.call("history", str(self.path))
        self.assertEqual(self.path.read_bytes(), b"three\n")

    def test_voice_preview_names_are_unique(self):
        api = Mock()
        api.voice_file.return_value = b"example"
        worker = app.Poller(api, self.path.parent / "cache")
        names = []
        worker.answer.connect(lambda _, name: names.append(Path(name)))
        worker.call("voiceplay", "/folder/private.mp3")
        worker.call("voiceplay", "/folder/private.mp3")
        try:
            self.assertEqual(len(set(names)), 2)
            self.assertTrue(all("private" not in path.name and path.suffix == ".mp3" for path in names))
        finally:
            worker.previews.cleanup()
        self.assertFalse(any(path.exists() for path in names))

    def test_csv_commit_and_empty_session(self):
        recording = app.CsvRecording(self.path, ["x"])
        recording.close()
        self.assertEqual(self.path.read_bytes(), b"original")
        recording = app.CsvRecording(self.path, ["x"])
        for i in range(10):
            recording.writerow([i])
        self.assertEqual(self.path.read_bytes(), b"original")
        recording.close()
        recording.close()
        self.assertEqual(self.path.read_text().splitlines(), ["x", *map(str, range(10))])
        self.assertEqual(list(self.path.parent.iterdir()), [self.path])

    def test_csv_failed_rename(self):
        recording = app.CsvRecording(self.path, ["x"])
        recording.writerow([0])
        with patch.object(os, "replace", side_effect=OSError("denied")), self.assertRaises(OSError):
            recording.close()
        self.assertEqual(self.path.read_bytes(), b"original")
        self.assertEqual(list(self.path.parent.iterdir()), [self.path])

    def test_csv_failed_writes(self):
        class BrokenValue:
            def __str__(self):
                raise OSError("failed")

        with self.assertRaises(OSError):
            app.CsvRecording(self.path, [BrokenValue()])
        recording = app.CsvRecording(self.path, ["x"])
        with self.assertRaises(OSError):
            recording.writerow([BrokenValue()])
        self.assertEqual(self.path.read_bytes(), b"original")
        self.assertEqual(list(self.path.parent.iterdir()), [self.path])

    def test_csv_malformed(self):
        header = "time,hallLeft,hallRight,heapKb,imuX,imuY,imuZ,targets,framesPerS\n"
        for text in ("", "a,a\n1,2\n", "a,b\n1,2,3\n", header + "2,1,1,1,1,1,1,1,1\n1,1,1,1,1,1,1,1,1\n"):
            self.path.write_text(text)
            with self.assertRaises(ValueError):
                app.read_recording(self.path)


class LogTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.qt = app.QApplication.instance() or app.QApplication([])

    def setUp(self):
        use_qt_dialogs(self)
        self.panel = app.LogPanel()
        self.addCleanup(self.panel.close)
        self.panel.language.setCurrentIndex(0)
        self.panel.replace("ok\nWARNING Café\nErreur de lecture\nWebPassword = PRIVÉ")

    def test_filter_language_and_refresh(self):
        self.assertNotIn("PRIVÉ", self.panel.view.toPlainText())
        self.panel.level.setCurrentIndex(2)
        self.panel.search.setText("CAFÉ")
        self.panel.language.setCurrentIndex(1)
        self.assertEqual(self.panel.refresh.text(), "Refresh")
        self.assertEqual(self.panel.count.text(), "1 / 4")
        self.assertEqual(self.panel.view.toPlainText(), "WARNING Café")
        refreshes = []
        self.panel.refresh_requested.connect(lambda: refreshes.append(1))
        self.panel.refresh.click()
        self.assertEqual(refreshes, [1])
        self.panel.clear.click()
        self.assertEqual(self.panel.count.text(), "0 / 0")

    def test_anonymous_json_uses_all_levels_and_no_input_text(self):
        self.panel.append("name@example.org 10.2.3.4\ntoken=PRIVÉ")
        self.panel.search.setText("does not exist")
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "report.json"
            self.panel.export.click()
            choose(self.panel, path)
            self.assertEqual(
                json.loads(path.read_bytes()), {"format": 1, "lines": {"info": 4, "warning": 1, "error": 1}}
            )

    def test_compare_counts_does_not_print_keys_or_values(self):
        with tempfile.TemporaryDirectory() as folder:
            paths = [Path(folder) / name for name in ("a", "b")]
            paths[0].write_text('{"private":"example","option":1}')
            paths[1].write_text('{"other":"new","option":true}')
            self.panel.compare.click()
            for path in paths:
                choose(self.panel, path)
            self.assertEqual(self.panel.result.text(), "Clés ajoutées 1   ·   supprimées 1   ·   modifiées 1")
            self.assertEqual(paths[0].read_text(), '{"private":"example","option":1}')

    def test_invalid_comparison_and_failed_export(self):
        with tempfile.TemporaryDirectory() as folder:
            first = Path(folder) / "first.json"
            second = Path(folder) / "second.json"
            for path in (first, second):
                path.write_text('{"label":"example"}')
            self.panel.compare.click()
            choose(self.panel, first)
            first.unlink()
            choose(self.panel, second)
            self.assertIn("invalide", self.panel.result.text())
            with patch.object(turret, "save_file", side_effect=OSError("disk error")):
                self.panel.export.click()
                choose(self.panel, first)
            self.assertIn("Échec", self.panel.result.text())
            self.assertFalse(first.exists())

    def test_long_session_is_bounded(self):
        self.panel.replace("")
        for i in range(200):
            self.panel.append(("entry %d\n" % i) * 50)
        self.assertEqual(self.panel.count.text(), "4096 / 4096")
        self.assertEqual(self.panel.view.document().blockCount(), 4096)

    def test_backup_name(self):
        self.assertRegex(backup_name(), r"^turret-settings-\d{8}-\d{6}-\d{6}\.json$")

    def test_refresh_with_oversized_log_keeps_recent_lines(self):
        self.panel.replace("discard\n" + "item\n" * 4095 + "last")
        self.assertEqual(self.panel.count.text(), "4096 / 4096")
        self.assertNotIn("discard", self.panel.view.toPlainText())
        self.assertTrue(self.panel.view.toPlainText().endswith("last"))

    def test_cancel_file_dialogs(self):
        message = self.panel.result.text()
        with patch.object(turret, "save_file") as save:
            self.panel.export.click()
            choose(self.panel, None)
            save.assert_not_called()
        with tempfile.TemporaryDirectory() as folder, patch.object(turret, "read_backup") as read:
            first = Path(folder) / "a.json"
            first.write_text('{"label":"example"}')
            self.panel.compare.click()
            choose(self.panel, None)
            self.panel.compare.click()
            choose(self.panel, first)
            choose(self.panel, None)
            read.assert_not_called()
        self.assertEqual(self.panel.result.text(), message)

    def test_redacted_diagnostics(self):
        window = Mock()
        window.log_panel = self.panel
        app.MainWindow.on_answer(window, "crashlog", "Hello\nAuthorization: Bearer example\nEND")
        window.crash_view.setPlainText.assert_called_once_with("Hello\n[…]\nEND")
        app.MainWindow.on_answer(window, "command", "token=example")
        window.statusBar().showMessage.assert_called_once_with("[…]")
        self.assertNotIn("example", self.panel.view.toPlainText())

    def test_png_round_trip(self):
        window = Mock()
        window.screen_view = app.ScreenView()
        self.addCleanup(window.screen_view.close)
        window.screen_view.set_lines(["Marché <1 & 2"], 0)
        self.assertIn("Marché &lt;1 &amp; 2", window.screen_view.text())
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "test-é.png"
            with patch.object(app.QFileDialog, "getSaveFileName", return_value=(str(path), "PNG")):
                app.FileDialogs(window, Mock(), lambda fr, en: en).save_screenshot(window.screen_view)
            self.assertFalse(app.QImage(str(path)).isNull())
            window.statusBar().showMessage.assert_called_once_with("Screen saved to " + str(path))

    def test_palette_and_plain_text(self):
        grid = app.KeyValueGrid([("label", "Label")])
        self.addCleanup(grid.close)
        grid.set("label", "<b>Text</b>")
        self.assertEqual(grid.values["label"].textFormat(), app.Qt.TextFormat.PlainText)
        for color, expected in (("#fafafa", "w"), ("#202020", "#1f1f23")):
            palette = app.QPalette()
            palette.setColor(app.QPalette.Window, app.QColor(color))
            desktop = Mock()
            desktop.palette.return_value = palette
            with patch.object(app.pg, "setConfigOptions") as update:
                app.apply_theme(desktop)
            self.assertEqual(update.call_args.kwargs["background"], expected)
            self.assertEqual(palette.color(app.QPalette.Highlight).name(), app.ACCENT)

    def test_incremental_render_matches_refresh(self):
        self.panel.replace("\n")
        for batch in ("", "first\n\n", "middle", "\n", "token=example\nlast"):
            self.panel.append(batch)
            contents = [line for _, line in self.panel.entries]
            self.assertEqual(self.panel.view.toPlainText(), "\n".join(contents))
        self.panel.replace("error\n" + "ok\n" * 4095)
        self.panel.level.setCurrentIndex(1)
        self.assertEqual(self.panel.count.text(), "1 / 4096")
        self.panel.append("new")
        self.assertEqual(self.panel.count.text(), "0 / 4096")
        self.panel.level.setCurrentIndex(0)
        self.assertTrue(self.panel.view.toPlainText().endswith("new"))

    def test_legacy_and_flagged_passwords_stay_out_of_widgets(self):
        for key, secret in (("webpassword", False), ("NewField", True)):
            window = Mock(setting_inputs={})
            row = dict(key=key, type="str", value="private", default="example", secret=secret)
            widget = app.MainWindow.setting_widget(window, row)
            self.addCleanup(widget.close)
            field = widget.findChild(app.QLineEdit)
            self.assertEqual(field.echoMode(), app.QLineEdit.Password)
            self.assertEqual(field.text(), "")
            self.assertEqual(widget.findChild(app.QLabel).text(), key)
            self.assertEqual(window.setting_inputs[key][1](), "")

    def test_public_fields_keep_their_values(self):
        for kind, value, options, expected in (
            ("int", 1, ["A", "B"], "1"),
            ("bool", False, [], "false"),
            ("int", 42, [], "42"),
            ("str", "Été", [], "Été"),
        ):
            window = Mock(setting_inputs={})
            row = dict(key="Label", type=kind, value=value, default=value, options=options)
            widget = app.MainWindow.setting_widget(window, row)
            self.addCleanup(widget.close)
            self.assertEqual(window.setting_inputs["Label"][1](), expected)
