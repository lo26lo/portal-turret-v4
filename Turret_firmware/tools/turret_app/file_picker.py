"""One window-modal file selection at a time, without a nested event loop."""

from __future__ import annotations

from collections.abc import Callable
from typing import cast

from PySide6.QtCore import QObject, Slot
from PySide6.QtWidgets import QDialog, QFileDialog, QWidget


class FilePicker(QObject):
    """The parent owns the picker and its dialog. Cancellation never calls the consumer."""

    def __init__(self, parent: QWidget) -> None:
        super().__init__(parent)
        self._pending: tuple[QFileDialog, Callable[[str], None]] | None = None

    def choose(
        self,
        title: str,
        pattern: str,
        selected: Callable[[str], None],
        *,
        save_as: str = "",
        exclusive: bool = False,
    ) -> None:
        if self._pending is not None:
            return
        dialog = QFileDialog(cast(QWidget, self.parent()), title, save_as, pattern)
        if save_as:
            dialog.setAcceptMode(QFileDialog.AcceptMode.AcceptSave)
            # Recovery rejects an existing name itself, including a concurrent creation.
            dialog.setOption(QFileDialog.Option.DontConfirmOverwrite, exclusive)
        else:
            dialog.setFileMode(QFileDialog.FileMode.ExistingFile)
        self._pending = dialog, selected
        dialog.finished.connect(self._finished)
        dialog.open()

    def cancel(self) -> None:
        if self._pending is not None:
            self._pending[0].reject()

    @Slot(int)
    def _finished(self, result: int) -> None:
        if self._pending is None or self.sender() is not self._pending[0]:
            return
        dialog, selected = self._pending
        # A successful selection may immediately request the next dialog.
        self._pending = None
        dialog.deleteLater()
        if result == QDialog.DialogCode.Accepted:
            paths = dialog.selectedFiles()
            if paths and paths[0]:
                selected(paths[0])
