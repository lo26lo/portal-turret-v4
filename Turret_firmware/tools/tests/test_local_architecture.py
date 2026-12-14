"""Dependency boundaries and behaviour of the local PC components on fictional data."""

import gc
import json
import os
import subprocess
import sys
import textwrap
import unittest
import weakref
from pathlib import Path

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PySide6.QtCore import QCoreApplication, QEvent, QLocale, QObject, Qt, Signal
from PySide6.QtWidgets import (
    QApplication,
    QCheckBox,
    QComboBox,
    QLabel,
    QLineEdit,
    QMainWindow,
    QSpinBox,
)

from tools.turret_app.form_fields import create_form_field
from tools.turret_app.log_tab import LogPanel
from tools.turret_app.reports import MAX_LINES, LogBuffer, summary


class IsolationTests(unittest.TestCase):
    def probe(self, script, *, stdlib_only=False):
        # An existing test process has normally imported the whole client already.
        command = [sys.executable, "-I"]
        if stdlib_only:
            command.append("-S")
        root = Path(__file__).resolve().parents[2]
        program = "import sys\nsys.path.insert(0, sys.argv[1])\n" + textwrap.dedent(script)
        result = subprocess.run([*command, "-c", program, str(root)], capture_output=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stderr.decode(errors="replace"))

    def test_log_model_works_with_only_the_standard_library(self):
        self.probe(
            """
            import json
            from tools.turret_app.reports import LogBuffer, summary

            log = LogBuffer()
            log.replace("Warning example")
            assert json.loads(summary(log))["lines"]["warning"] == 1
            assert not ({"tools.turret", "tools.turret_app.app", "PySide6"} & sys.modules.keys())
            """,
            stdlib_only=True,
        )

    def test_local_views_load_without_window_cli_or_transport(self):
        self.probe(
            """
            from PySide6.QtWidgets import QApplication
            from tools.turret_app.form_fields import create_form_field
            from tools.turret_app.log_tab import LogPanel

            qt = QApplication([])
            panel = LogPanel()
            panel.replace("Example")
            panel.search.setText("ample")
            field, read = create_form_field({"key": "Name"}, private=True)
            assert not read()
            assert panel.count.text() == "1 / 1"
            forbidden = {"tools.turret", "turret", "tools.turret_app.app", "tools.turret_app.worker",
                         "tools.turret_app.client", "pyqtgraph", "serial"}
            loaded = forbidden.intersection(sys.modules)
            assert not loaded, loaded
            field.close()
            panel.close()
            """
        )


class LogBufferTests(unittest.TestCase):
    def setUp(self):
        self.log = LogBuffer()

    def test_only_masked_lines_leave_the_buffer(self):
        lines = self.log.append("Erreur token=secret123\nWarning Café\nDocument")
        self.assertEqual(lines, ["[…]", "Warning Café", "Document"])
        lines.clear()
        self.assertEqual(self.log.visible_lines("warning", "CAFÉ"), ["Warning Café"])
        self.assertEqual(self.log.visible_lines("", "secret123"), [])
        self.assertEqual(self.log.visible_lines("error", ""), ["[…]"])
        self.assertEqual(
            json.loads(summary(self.log)),
            {"format": 1, "lines": {"info": 1, "warning": 1, "error": 1}},
        )

    def test_rotation_replacement_and_independent_instances(self):
        other = LogBuffer()
        other.replace("Unchanged")
        self.log.replace("Error first\n" + "Detail\n" * (MAX_LINES - 1))
        self.assertEqual(self.log.visible_lines("error", ""), ["Error first"])
        self.log.append("Last")
        self.assertEqual(len(self.log), MAX_LINES)
        self.assertEqual(self.log.visible_lines("error", ""), [])
        self.assertEqual(self.log.visible_lines("", "last"), ["Last"])
        self.log.replace("")
        self.assertEqual(len(self.log), 0)
        self.assertEqual(other.visible_lines("", ""), ["Unchanged"])

    def test_large_batch_and_single_lines_give_identical_results(self):
        rows = [f"Line {i}" for i in range(MAX_LINES + 40)]
        self.log.append("\n".join(rows))
        other = LogBuffer()
        for line in rows:
            other.append(line)
        self.assertEqual(list(self.log), list(other))
        self.assertEqual(self.log.visible_lines("", ""), rows[-MAX_LINES:])


class TextSource(QObject):
    changed = Signal(str)


class LocalViewTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.qt = QApplication.instance() or QApplication([])

    def test_queued_refresh_reaches_panel_without_main_window(self):
        source = TextSource()
        panel = LogPanel()
        self.addCleanup(panel.close)
        source.changed.connect(panel.replace, Qt.ConnectionType.QueuedConnection)
        panel.replace("Earlier")
        source.changed.emit("Warning new\ntoken=redacted")
        self.assertEqual(panel.view.toPlainText(), "Earlier")
        self.qt.processEvents()
        self.assertEqual(panel.view.toPlainText(), "Warning new\n[…]")
        self.assertEqual(panel.count.text(), "2 / 2")

    def test_refresh_fires_once_and_panel_is_released_with_its_window(self):
        calls = []

        def cycle():
            window = QMainWindow()
            panel = LogPanel()
            window.setCentralWidget(panel)
            panel.refresh_requested.connect(lambda: calls.append(1))
            panel.refresh.click()
            window.close()
            window.deleteLater()
            return weakref.ref(window), weakref.ref(panel), weakref.ref(panel.entries)

        refs = []
        for _ in range(5):
            refs.extend(cycle())
            QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
            self.qt.processEvents()
        gc.collect()
        self.assertEqual(calls, [1] * 5)
        self.assertTrue(all(ref() is None for ref in refs))

    def test_private_editor_requires_no_saved_values_and_uses_plain_caption(self):
        widget, read = create_form_field({"key": "<b>Local</b>"}, private=True)
        self.addCleanup(widget.close)
        caption = widget.findChild(QLabel)
        self.assertEqual(caption.textFormat(), Qt.TextFormat.PlainText)
        self.assertEqual(caption.text(), "<b>Local</b>")
        editor = widget.findChild(QLineEdit)
        self.assertEqual(editor.echoMode(), QLineEdit.EchoMode.Password)
        self.assertEqual(read(), "")
        editor.setText("sample")
        self.assertEqual(read(), "sample")
        self.assertNotIn("sample", caption.text())

    def test_editors_read_current_values_without_mutating_input(self):
        for kind, initial, extra, widget_type, setter, edited, expected in (
            ("str", "Title", {}, QLineEdit, "setText", "Été", "Été"),
            ("bool", False, {}, QCheckBox, "setChecked", True, "true"),
            ("int", 1, {"min": 0, "max": 8}, QSpinBox, "setValue", 4, "4"),
            ("int", 0, {"options": ["A", "B"]}, QComboBox, "setCurrentIndex", 1, "1"),
        ):
            with self.subTest(kind=kind, extra=extra):
                row = dict(key="Example", type=kind, value=initial, default=initial, **extra)
                widget, read = create_form_field(row, private=False)
                self.addCleanup(widget.close)
                getattr(widget.findChild(widget_type), setter)(edited)
                self.assertEqual(read(), expected)
                self.assertEqual(row["value"], initial)

    def test_private_caption_skips_public_hints(self):
        self.addCleanup(QLocale.setDefault, QLocale())
        QLocale.setDefault(QLocale("en_US"))
        widget, _ = create_form_field(
            {"key": "Example", "default": "hidden", "min": 1, "max": 8, "reboot": True},
            private=True,
        )
        self.addCleanup(widget.close)
        self.assertEqual(widget.findChild(QLabel).text(), "Example · applied at the next boot")
