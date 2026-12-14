"""Local file dialogs. No transport, application state, or background thread."""

from __future__ import annotations

import csv
from collections.abc import Callable
from functools import partial
from pathlib import Path
from types import ModuleType

from PySide6.QtCore import QIODevice, QSaveFile
from PySide6.QtWidgets import QFileDialog, QMainWindow, QWidget

if __package__:
    from .file_picker import FilePicker
    from .recording import recover_recording
    from .reports import backup_name, compare_counts
else:
    from file_picker import FilePicker
    from recording import recover_recording
    from reports import backup_name, compare_counts

Translate = Callable[[str, str], str]


def _backup_files() -> ModuleType:
    """Defer the single-file CLI until a JSON operation actually needs its file helpers."""
    if __package__ and "." in __package__:
        from .. import turret
    else:
        import turret
    return turret


class FileDialogs:
    def __init__(self, parent: QMainWindow, request: Callable[[str, object], None], translate: Translate):
        self.parent = parent
        self.request = request
        self.tr = translate

    def export_settings(self) -> None:
        title = self.tr("Exporter les réglages", "Export settings")
        path, _ = QFileDialog.getSaveFileName(self.parent, title, backup_name(), "JSON (*.json)")
        if path:
            self.request("export", path)

    def import_settings(self) -> None:
        title = self.tr("Importer les réglages", "Import settings")
        path, _ = QFileDialog.getOpenFileName(self.parent, title, "", "JSON (*.json)")
        if not path:
            return
        try:
            values = _backup_files().read_backup(path)
        except (OSError, ValueError):
            self.parent.statusBar().showMessage(
                self.tr("Sauvegarde illisible ou invalide.", "Unreadable or invalid backup.")
            )
            return
        self.request("import", values)

    def save_screenshot(self, view: QWidget) -> None:
        title = self.tr("Enregistrer la capture", "Save the screen")
        path, _ = QFileDialog.getSaveFileName(self.parent, title, "turret-screen.png", "PNG (*.png)")
        if not path:
            return
        status = self.parent.statusBar()
        failed = self.tr("Échec de la capture. ", "Screenshot failed. ")
        output = QSaveFile(path)
        if not output.open(QIODevice.OpenModeFlag.WriteOnly):
            status.showMessage(failed + output.errorString())
            return
        if not view.grab().save(output, "PNG"):
            output.cancelWriting()
            output.commit()  # Qt closes and discards the cancelled file, even on Windows.
            status.showMessage(failed + self.tr("Encodage PNG impossible.", "PNG encoding error."))
            return
        if not output.commit():
            status.showMessage(failed + output.errorString())
            return
        status.showMessage(self.tr("Capture enregistrée dans ", "Screen saved to ") + path)


class LogDialogs:
    """Chain local file selections. Only the frozen report crosses the export dialog."""

    def __init__(self, parent: QWidget, translate: Translate, show: Callable[[str], None]):
        self.picker = FilePicker(parent)
        self.tr = translate
        self.show = show

    def save_report(self, title: str, report: bytes) -> None:
        self.picker.choose(title, "JSON (*.json)", partial(self._save, report), save_as="diagnostic.json")

    def _save(self, report: bytes, path: str) -> None:
        try:
            _backup_files().save_file(path, report)
        except (OSError, ValueError):
            self.show(self.tr("Échec de l’écriture du bilan.", "Could not save summary."))
            return
        self.show(self.tr("Bilan enregistré sans texte du journal.", "Summary saved without log text."))

    def compare(self) -> None:
        title = self.tr("Ancienne sauvegarde", "Earlier backup")
        self.picker.choose(title, "JSON (*.json)", self._choose_second)

    def _choose_second(self, first: str) -> None:
        title = self.tr("Nouvelle sauvegarde", "Later backup")
        self.picker.choose(title, "JSON (*.json)", partial(self._compare, first))

    def _compare(self, first: str, second: str) -> None:
        try:
            files = _backup_files()
            added, removed, changed = compare_counts(files.read_backup(first), files.read_backup(second))
        except (OSError, ValueError):
            self.show(self.tr("Sauvegarde illisible ou invalide.", "Unreadable or invalid backup."))
            return
        self.show(
            self.tr(
                f"Clés ajoutées {added}   ·   supprimées {removed}   ·   modifiées {changed}",
                f"Keys added {added}   ·   removed {removed}   ·   changed {changed}",
            )
        )

    def recover(self) -> None:
        title = self.tr("Ouvrir une session interrompue", "Open an interrupted session")
        self.picker.choose(title, "Session (*.part)", self._choose_destination)

    def _choose_destination(self, source: str) -> None:
        name = Path(source).stem + self.tr("-récupéré.csv", "-recovered.csv")
        self.picker.choose(
            self.tr("Choisir un nouveau fichier CSV", "Choose a new CSV file"),
            "CSV (*.csv)",
            partial(self._recover, source),
            save_as=str(Path(source).with_name(name)),
            exclusive=True,
        )

    def _recover(self, source: str, destination: str) -> None:
        self.show(_recovery_result(source, destination, self.tr))


def _recovery_result(source: str, destination: str, tr: Translate) -> str:
    if not Path(destination).suffix:
        destination += ".csv"
    try:
        rows, truncated = recover_recording(source, destination)
    except FileExistsError:
        return tr(
            "Ce fichier existe déjà. Choisissez un autre nom.", "File already exists. Choose another name."
        )
    except (ValueError, csv.Error):
        return tr(
            "Session incomplète ou invalide. Aucune copie créée.",
            "Incomplete or invalid session. No copy created.",
        )
    except OSError:
        return tr(
            "Récupération impossible. Vérifiez les droits ou choisissez un autre dossier local.",
            "Recovery failed. Check permissions or choose another local folder.",
        )
    if rows == 1:
        message = tr("Une ligne récupérée. Original conservé.", "Recovered one row. Original preserved.")
    else:
        message = tr(
            f"{rows} lignes récupérées. Original conservé.", f"Recovered {rows} rows. Original preserved."
        )
    if truncated:
        message += tr(" Dernière ligne incomplète ignorée.", " Incomplete last row omitted.")
    return message
