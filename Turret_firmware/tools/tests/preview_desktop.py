"""Render local Qt components using synthetic data and disposable display settings."""

import argparse
import math
import os
from pathlib import Path
from tempfile import TemporaryDirectory

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

from PySide6.QtCore import QLocale, QSettings
from PySide6.QtWidgets import (
    QApplication, QFormLayout, QGroupBox, QMainWindow, QTabWidget, QVBoxLayout, QWidget,
)

from tools.turret_app.form_fields import create_form_field
from tools.turret_app.log_tab import LogPanel
from tools.turret_app.theme import Appearance
from tools.turret_app.widgets import KeyValueGrid, TimeSeries

EXAMPLE = """09:42:10   Ouverture du dossier Documents
09:42:11   Préférences locales chargées
09:42:12   Vérification des archives
09:42:14   128 documents indexés
09:42:15   Avertissement — une copie est incomplète
09:42:16   Erreur de lecture du CSV à la ligne 3
09:42:17   Copie précédente conservée"""


def overview():
    page = QWidget()
    body = QVBoxLayout(page)
    values = {"Documents": "128", "Images": "324", "Archives": "17", "Espace libre": "18,6 Go"}
    grid = KeyValueGrid([(key, key) for key in values])
    for key, value in values.items():
        grid.set(key, value)
    body.addWidget(grid)
    names = ["Documents", "Images"]
    chart = TimeSeries("Mémoire utilisée", "Mio", names, ["#168473", "#d16a16"])
    chart.setLabel("bottom", "Temps relatif (s)")
    chart.replay([
        (x, {
            "Documents": 45 + 7 * math.sin(x / 11) + 3 * math.cos(x / 4) + 50 * (x / 120) ** 2,
            "Images": 30 + 4 * math.cos(x / 8) + 9 * math.sin(x / 13),
        })
        for x in range(121)
    ], names)
    body.addWidget(chart, 1)
    form = QGroupBox("Préférences locales")
    layout = QFormLayout(form)
    for title, kind, value, options, default in (
        ("Dossier", "str", "Documents", [], "Archives"),
        ("Présentation", "int", 1, ["Liste", "Colonnes"], 0),
        ("Copies", "int", 2, [], 1),
    ):
        field, _ = create_form_field(
            dict(key=title, type=kind, value=value, default=default, options=options), private=False
        )
        layout.addRow(title, field)
    body.addWidget(form)
    return page


def capture(directory, widget, name):
    QApplication.processEvents()
    path = directory / f"{name}.png"
    if not widget.grab().save(str(path)):
        raise OSError(f"Cannot save {path}")


def render(directory, appearance):
    window = QMainWindow()
    tabs = QTabWidget()
    window.setCentralWidget(tabs)
    tabs.addTab(overview(), "Vue d’ensemble")
    panel = LogPanel()
    panel.language.setCurrentIndex(0)
    panel.replace(EXAMPLE)
    tabs.addTab(panel, "Journal")
    appearance.attach(tabs)
    window.statusBar().showMessage("Aperçu local    ·    Données fictives")
    window.resize(920, 510)
    window.show()
    try:
        for mode, suffix in (("light", "claire"), ("dark", "sombre")):
            menu = tabs.cornerWidget().menu()
            next(action for action in menu.actions() if action.data() == mode).trigger()
            tabs.setCurrentIndex(0)
            capture(directory, window, f"interface-{suffix}")
            tabs.setCurrentWidget(panel)
            window.resize(920, 390)
            if mode == "dark":
                capture(directory, window, "journal-sombre")
            if mode == "light":
                capture(directory, panel, "journal-pc-fr")
                panel.language.setCurrentIndex(1)
                panel.level.setCurrentIndex(panel.level.findData("error"))
                panel.search.setText("csv")
                capture(directory, panel, "journal-pc-en")
                panel.search.clear()
                panel.level.setCurrentIndex(0)
                panel.language.setCurrentIndex(0)
            window.resize(920, 510)

        font = QApplication.font()
        font.setPixelSize(24)
        QApplication.setFont(font)
        narrow = LogPanel()
        narrow.language.setCurrentIndex(0)
        narrow.replace(EXAMPLE)
        narrow.resize(760, 480)
        narrow.show()
        capture(directory, narrow, "journal-pc-etroit")
        narrow.close()
    finally:
        window.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="destination for the six PNG files")
    directory = parser.parse_args().directory
    directory.mkdir(parents=True, exist_ok=True)
    QLocale.setDefault(QLocale("fr_FR"))
    app = QApplication([])
    with TemporaryDirectory() as tmp:
        settings = QSettings(str(Path(tmp) / "preview.ini"), QSettings.Format.IniFormat)
        render(directory, Appearance(app, settings))


if __name__ == "__main__":
    main()
