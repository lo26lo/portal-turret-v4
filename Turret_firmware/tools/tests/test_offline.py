"""Run from Turret_firmware with python -m unittest discover -s tools/tests."""
import contextlib
import io
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from tools import turret
from tools.turret_app import app, client
from PySide6.QtCore import QThread, QSemaphore
from PySide6.QtGui import QCloseEvent

with patch.object(sys, "path", [str(Path(__file__).resolve().parents[1]), *sys.path]):
    import mock_server


ROWS = [{"key": "Label", "value": "Café"}, {"key": "Enabled", "value": True},
        {"key": "FutureSecret", "value": "", "secret": True}]


class PrivacyTests(unittest.TestCase):
    def test_secret_redacted_even_on_rejection(self):
        for marker in ("not-a-real-password", "zzz"):
            with patch.object(mock_server, "log_lines", []), patch.object(mock_server, "settings",
                    mock_server.parse_settings()), contextlib.redirect_stdout(io.StringIO()) as output:
                mock_server.Handler.queue(None, "  SET WebPassword " + marker)
                self.assertNotIn(marker, output.getvalue())
                self.assertNotIn(marker, "\n".join(mock_server.log_lines))
                self.assertIn("WebPassword", output.getvalue())

    def test_voice_files(self):
        def read_part(data):
            body = (b'--boundary\r\nContent-Disposition: form-data; name="file"; filename="sample.mp3"\r\n'
                    b'Content-Type: audio/mpeg\r\n\r\n' + data + b'\r\n--boundary--\r\n')
            return mock_server.voice_part("multipart/form-data; boundary=boundary", body)

        recordings = list((Path(mock_server.ROOT) / "data").glob("*/*.mp3"))
        self.assertTrue(recordings)
        for path in recordings:
            audio = path.read_bytes()
            self.assertEqual(read_part(audio), ("sample.mp3", audio))
        for invalid in (b"", b"ID3" + bytes(32), b"\xff\xfb\x94" + bytes(32)):
            with self.assertRaises(ValueError):
                read_part(invalid)

    def test_update_needs_a_check_and_the_home_network(self):
        with patch.dict(mock_server.state, updateAvailable=False, updateResult=""):
            self.assertIn("run \"update check\" first", mock_server.execute("update now"))
            with patch.object(mock_server, "sta_connected", return_value=False):
                self.assertIn("home network not connected", mock_server.execute("update check"))
                self.assertFalse(mock_server.state["updateAvailable"])
            with patch.object(mock_server, "sta_connected", return_value=True):
                self.assertIn("update available", mock_server.execute("update check"))
                self.assertTrue(mock_server.state["updateAvailable"])
            self.assertIn("installing", mock_server.execute("update now"))

    def test_origin_matches_both_clients(self):
        with patch("urllib.request.urlopen", side_effect=lambda *a, **kw: io.BytesIO(b"{}")) as send:
            for api in (turret.Turret("example.invalid", "", ""), client.TurretApi("example.invalid", "", "")):
                api.request("/example", {})
                self.assertEqual(send.call_args.args[0].get_header("Origin"), "http://example.invalid")

    def test_log_rotation(self):
        self.assertEqual(turret.log_delta("A\nB\n", "B\nC\n"), "C\n")
        self.assertEqual(turret.log_delta("A\n", "A\nA\n"), "A\n")
        self.assertIn("continuity lost", turret.log_delta("A\n", "X\n"))


class BackupTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.path = Path(folder.name) / "copy.json"
        self.path.write_text("old")
        self.window = Mock(session_id=2, _closing=False)
        self.dialogs = app.MainWindow.file_dialogs(self.window)

    def test_export_requires_recent_snapshot(self):
        with patch.object(app.QFileDialog, "getSaveFileName", return_value=(str(self.path), "")):
            self.dialogs.export_settings()
        self.window.call.emit.assert_called_once_with("export", (2, str(self.path)))
        for session, rows in [(1, ROWS), (2, []), (2, [{"key": "MissingValue"}])]:
            app.MainWindow.on_snapshot(self.window, session, "export", self.path, rows)
            self.assertEqual(self.path.read_text(), "old")
        app.MainWindow.on_snapshot(self.window, 2, "export", self.path, ROWS)
        self.assertEqual(turret.read_backup(self.path), {"Label": "Café", "Enabled": True})

    def test_failed_replacement_preserves_copy(self):
        with patch.object(os, "replace", side_effect=OSError("disk error")), self.assertRaises(OSError):
            turret.write_backup(self.path, ROWS)
        self.assertEqual(self.path.read_text(), "old")
        self.assertEqual(list(self.path.parent.iterdir()), [self.path])

    def test_import_skips_unknown_and_secret(self):
        values = {"FutureSecret": "test", "Unknown": 123, "Enabled": False}
        app.MainWindow.on_snapshot(self.window, 2, "import", values, ROWS)
        self.window.set_values.assert_called_once_with({"Enabled": "false"})
        with self.assertRaises(ValueError):
            turret.import_values({"Enabled": 0}, ROWS)

    def test_bad_json_no_request(self):
        with patch.object(app.QFileDialog, "getOpenFileName", return_value=(str(self.path), "")):
            for text in ("[]", "{}", "{", "null"):
                self.path.write_text(text)
                self.dialogs.import_settings()
        self.window.call.emit.assert_not_called()

    def test_cli_export_import(self):
        with patch.object(turret.Turret, "request", return_value=json.dumps(ROWS)) as request, \
                contextlib.redirect_stdout(io.StringIO()):
            with patch.object(sys, "argv", ["turret.py", "export", str(self.path)]):
                turret.main()
            values = turret.read_backup(self.path)
            self.assertNotIn("FutureSecret", values)
            self.path.write_text(json.dumps({**values, "FutureSecret": "test"}))
            with patch.object(sys, "argv", ["turret.py", "import", str(self.path)]):
                turret.main()
            request.assert_called_with("/api/settings", {"Label": "Café", "Enabled": "true"})


class DesktopTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.qt = app.QApplication.instance() or app.QApplication([])

    def test_response_error_then_recovery(self):
        api = client.TurretApi("example.invalid")
        poller = app.Poller(api)
        errors, updates = [], []
        poller.error.connect(errors.append)
        poller.status.connect(updates.append)
        with patch.object(api, "request", side_effect=['{', '{"state":"ok"}', '{}']):
            poller.tick()
            poller.tick()
        self.assertEqual(len(errors), 1)
        self.assertEqual(updates, [{"state": "ok"}])

    def test_csv_validated_before_plotting(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "session.csv"
            header = "time,hallLeft,hallRight,heapKb,imuX,imuY,imuZ,targets,framesPerS\n"
            valid = "1,0,0,32,1,2,3,0,0\n"
            path.write_text(header + valid)
            self.assertEqual(app.read_recording(path)[0][1]["heapKb"], 32)
            path.write_text(header + valid + valid.replace("32", "nan"))
            window = Mock()
            with patch.object(app.QFileDialog, "getOpenFileName", return_value=(str(path), "")):
                app.MainWindow.replay_recording(window)
            window.hall_plot.replay.assert_not_called()
            self.assertIn("line 3", window.statusBar().showMessage.call_args.args[0])

    def test_replay_keeps_live_history(self):
        plot = app.TimeSeries("Memory", "KiB", ["heap"], ["white"])
        plot.replay([(1, {"heap": 1}), (2, {"heap": 2})], ["heap"])
        for i in range(20):
            plot.push(i + 1000, {"heap": i})
        self.assertEqual(len(plot.curves["heap"].getData()[0]), 20)
        self.assertLessEqual(plot.viewRange()[0][0], -app.HISTORY_SECONDS)
        plot.close()

    def test_close_defers_until_worker_stops(self):
        started, release = QSemaphore(), QSemaphore()

        class BusyThread(QThread):
            def run(self):
                started.release()
                release.tryAcquire(1, 5000)

        worker = BusyThread()
        window = Mock(thread=worker, _closing=False, recording=io.StringIO())
        file = window.recording
        worker.start()
        try:
            self.assertTrue(started.tryAcquire(1, 2000))
            for _ in range(2):
                event = QCloseEvent()
                app.MainWindow.closeEvent(window, event)
                self.assertFalse(event.isAccepted())
                window.api.close.assert_not_called()
        finally:
            release.release()
            worker.wait()
        app.MainWindow.closeEvent(window, event)
        self.assertTrue(event.isAccepted())
        self.assertTrue(file.closed)
        window.api.close.assert_called_once()

    def test_readback_reports_unconfirmed_fields(self):
        api = Mock()
        api.settings.return_value = ROWS
        poller = app.Poller(api)
        replies = []
        poller.answer.connect(lambda kind, body: replies.append(json.loads(body)))
        with patch.object(app.time, "sleep"):
            poller.call("set", {"Enabled": "false", "FutureSecret": "test"})
            poller.call("set", {"Enabled": "true"})
        self.assertEqual(replies[0]["unconfirmed"], ["Enabled", "FutureSecret"])
        self.assertEqual(replies[1]["unconfirmed"], [])
