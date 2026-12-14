"""Exercise real Qt file selectors with temporary paths, without system-wide UI input."""

from pathlib import Path

from PySide6.QtCore import QCoreApplication, QEvent, Qt
from PySide6.QtWidgets import QApplication, QFileDialog, QLineEdit


def use_qt_dialogs(case):
    """Use the Qt file editor in these deterministic tests, including on Windows."""
    attribute = Qt.ApplicationAttribute.AA_DontUseNativeDialogs
    previous = QApplication.testAttribute(attribute)
    QApplication.setAttribute(attribute, True)
    case.addCleanup(QApplication.setAttribute, attribute, previous)


def current_dialog(panel):
    dialogs = [d for d in panel.findChildren(QFileDialog) if d.isVisible()]
    if len(dialogs) != 1:
        raise AssertionError(f"Expected one visible file dialog, found {len(dialogs)}")
    return dialogs[0]


def choose(panel, path):
    """Drive the actual name field. Refuse to accept a path other than the intended one."""
    dialog = current_dialog(panel)
    if path:
        path = Path(path).absolute()
        dialog.setDirectory(str(path.parent))
        dialog.findChild(QLineEdit, "fileNameEdit").setText(path.name)
        selected = [Path(value) for value in dialog.selectedFiles()]
        if selected != [path]:
            raise AssertionError(f"Unexpected file selection: {selected}")
        dialog.accept()
    else:
        dialog.reject()
    if dialog.isVisible():
        raise AssertionError("Selection did not finish")
    QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
    QApplication.processEvents()
