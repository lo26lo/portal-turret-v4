"""Actual Qt dialogs and isolated form widgets with fictional data, no device or main client."""

import gc
import json
import os
import tempfile
import unittest
import weakref
from pathlib import Path

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PySide6.QtCore import QCoreApplication, QEvent, Qt
from PySide6.QtTest import QSignalSpy, QTest
from PySide6.QtWidgets import (
    QApplication,
    QDialog,
    QFileDialog,
    QLineEdit,
    QMainWindow,
    QVBoxLayout,
    QWidget,
)

from tools.tests.qt_files import choose, current_dialog, use_qt_dialogs
from tools.turret_app.form_fields import create_form_field
from tools.turret_app.log_tab import LogPanel


class DialogLifecycleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.qt = QApplication.instance() or QApplication([])

    def setUp(self):
        use_qt_dialogs(self)
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.window = QMainWindow()
        self.addCleanup(self.dispose)
        self.panel = LogPanel()
        self.panel.language.setCurrentIndex(0)
        self.window.setCentralWidget(self.panel)
        self.window.show()
        self.qt.processEvents()

    def dispose(self):
        self.window.close()
        self.window.deleteLater()
        QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
        self.qt.processEvents()

    def test_parent_close_cancels_unfinished_export(self):
        self.panel.export.click()
        dialog = current_dialog(self.panel)
        dialog.setDirectory(str(self.root))
        rejected = QSignalSpy(dialog.rejected)
        self.window.close()
        self.assertFalse(dialog.isVisible())
        self.assertEqual(rejected.count(), 1)
        self.assertFalse(list(self.root.iterdir()))

    def test_minimizing_and_restoring_preserves_the_selection(self):
        self.panel.export.click()
        dialog = current_dialog(self.panel)
        dialog.setDirectory(str(self.root))
        dialog.findChild(QLineEdit, "fileNameEdit").setText("résumé.json")
        self.window.showMinimized()
        self.qt.processEvents()
        self.window.showNormal()
        self.qt.processEvents()
        self.assertIs(current_dialog(self.panel), dialog)
        (selected,) = dialog.selectedFiles()
        self.assertTrue(Path(selected).parent.samefile(self.root))
        self.assertEqual(Path(selected).name, "résumé.json")
        dialog.reject()
        self.assertFalse(list(self.root.iterdir()))

    def test_panel_close_releases_pending_comparison(self):
        self.panel.compare.click()
        first = self.root / "old.json"
        first.write_text('{"Test":true}')
        choose(self.panel, first)
        dialog = current_dialog(self.panel)
        self.assertEqual(dialog.windowTitle(), "Nouvelle sauvegarde")
        ref = weakref.ref(dialog)
        self.panel.close()
        self.assertFalse(dialog.isVisible())
        del dialog
        QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
        gc.collect()
        self.assertIsNone(ref())
        self.panel.show()
        self.panel.export.click()
        choose(self.panel, self.root / "résumé.json")
        self.assertTrue((self.root / "résumé.json").exists())

    def test_reentrant_click_and_stale_completion_do_not_replace_a_selection(self):
        self.panel.replace("Error first")
        self.panel.export.click()
        first = current_dialog(self.panel)
        self.panel.compare.click()
        self.assertIs(current_dialog(self.panel), first)
        first.reject()
        self.panel.language.setCurrentIndex(1)
        self.panel.replace("Warning new")
        self.panel.export.click()
        second = current_dialog(self.panel)
        self.assertEqual(second.windowTitle(), "Export anonymous summary…")
        first.finished.emit(QDialog.DialogCode.Accepted)
        self.assertIs(current_dialog(self.panel), second)
        path = self.root / "summary.json"
        choose(self.panel, path)
        self.assertEqual(json.loads(path.read_bytes())["lines"], {"info": 0, "warning": 1, "error": 0})

    def test_escape_and_empty_selection_do_not_touch_a_file(self):
        self.panel.compare.click()
        QTest.keyClick(current_dialog(self.panel), Qt.Key.Key_Escape)
        self.assertIsNone(self.qt.activeModalWidget())
        self.panel.compare.click()
        dialog = current_dialog(self.panel)
        self.assertEqual(dialog.selectedFiles(), [])
        dialog.done(QDialog.DialogCode.Accepted)
        self.assertIsNone(self.qt.activeModalWidget())

    def test_form_and_log_share_a_window_without_exporting_form_values(self):
        self.window.takeCentralWidget()
        page = QWidget()
        layout = QVBoxLayout(page)
        layout.addWidget(self.panel)
        widget, read = create_form_field({"key": "Personal note"}, private=True)
        layout.addWidget(widget)
        self.window.setCentralWidget(page)
        self.qt.processEvents()
        editor = widget.findChild(QLineEdit)
        QTest.keyClicks(editor, "sample")
        self.panel.replace("Info text\nWarning text")
        self.panel.export.click()
        self.assertEqual(read(), "sample")
        self.assertFalse(current_dialog(self.panel).testOption(QFileDialog.Option.DontConfirmOverwrite))
        path = self.root / "bilan.json"
        choose(self.panel, path)
        self.assertEqual(
            json.loads(path.read_bytes()),
            {"format": 1, "lines": {"info": 1, "warning": 1, "error": 0}},
        )
        self.assertEqual(read(), "sample")
