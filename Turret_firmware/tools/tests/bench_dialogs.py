"""Open and cancel local selectors, sampling current RSS in a fresh Qt process."""

from __future__ import annotations

import argparse
import gc
import json
import os
import sys
import weakref
from pathlib import Path
from tempfile import TemporaryDirectory

import psutil

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PySide6.QtCore import QCoreApplication, QEvent, Qt, qVersion
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication, QLineEdit, QMainWindow, QVBoxLayout, QWidget

from tools.tests.qt_files import current_dialog
from tools.turret_app.form_fields import create_form_field
from tools.turret_app.log_tab import LogPanel


def cycle(qt, index):
    window = QMainWindow()
    page = QWidget()
    layout = QVBoxLayout(page)
    panel = LogPanel()
    panel.language.setCurrentIndex(index % 2)
    panel.replace("Info sample\nWarning sample")
    field, read = create_form_field({"key": "Private example"}, private=True)
    layout.addWidget(field)
    layout.addWidget(panel)
    window.setCentralWidget(page)
    window.show()
    qt.processEvents()
    initial = panel.result.text()
    button = (panel.export, panel.compare, panel.recover)[index % 3]
    button.click()
    # Never send desktop-wide keystrokes. Only touch the selector owned by this panel.
    QTest.qWait(100 if qt.platformName() == "windows" else 10)
    dialog = current_dialog(panel)
    widget_editor = dialog.findChild(QLineEdit, "fileNameEdit") is not None
    refs = [weakref.ref(obj) for obj in (window, panel, panel.entries, field, dialog)]
    if index % 2:
        dialog.reject()
    window.close()
    if dialog.isVisible() or panel.result.text() != initial or read():
        raise AssertionError(f"Cancellation failed at cycle {index + 1}")
    window.deleteLater()
    return refs, widget_editor


def run(qt, cycles):
    process = psutil.Process()
    samples = []
    editors = 0
    checked = 0
    for index in range(cycles):
        refs, widget_editor = cycle(qt, index)
        editors += widget_editor
        QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
        qt.processEvents()
        gc.collect()
        if any(ref() is not None for ref in refs):
            raise AssertionError(f"Objects retained at cycle {index + 1}")
        checked += len(refs)
        if (index + 1) % 10 == 0:
            samples.append(process.memory_info().rss // 1024)
    return {
        "platform": qt.platformName(),
        "qt": qVersion(),
        "cycles": cycles,
        "released": checked,
        "qt_filename_editors": editors,
        "rss_kib_every_10": samples,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cycles", type=int, default=50)
    parser.add_argument("--qt-dialogs", action="store_true", help="Force Qt's own file editor")
    args = parser.parse_args()
    if args.cycles < 10 or args.cycles % 10:
        parser.error("--cycles must be a positive multiple of 10")
    QApplication.setAttribute(Qt.ApplicationAttribute.AA_DontUseNativeDialogs, args.qt_dialogs)
    qt = QApplication([sys.argv[0]])
    qt.setQuitOnLastWindowClosed(False)
    start = Path.cwd()
    with TemporaryDirectory() as folder:
        try:
            os.chdir(folder)
            result = run(qt, args.cycles)
            if list(Path(folder).iterdir()):
                raise AssertionError("Unexpected files after cancellation")
        finally:
            os.chdir(start)
    print(json.dumps(result))
    if os.environ.get("GITHUB_ACTIONS") == "true":
        print("::notice title=Qt dialog lifetime::" + json.dumps(result))


if __name__ == "__main__":
    main()
