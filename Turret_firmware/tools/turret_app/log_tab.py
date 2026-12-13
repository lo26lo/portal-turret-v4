"""Local log viewer and file comparison. No API or device access."""

from PySide6.QtCore import QLocale, Qt, Signal
from PySide6.QtGui import QFontDatabase, QKeySequence, QShortcut
from PySide6.QtWidgets import (
    QCheckBox,
    QComboBox,
    QFileDialog,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QPlainTextEdit,
    QPushButton,
    QVBoxLayout,
    QWidget,
)

if __package__:
    from .file_dialogs import recover_csv_dialog
    from .reports import MAX_LINES, compare_counts, display_lines, summary
else:
    from file_dialogs import recover_csv_dialog
    from reports import MAX_LINES, compare_counts, display_lines, summary

if __package__ and "." in __package__:
    from .. import turret as backup
else:
    import turret as backup


class LogPanel(QWidget):
    refresh_requested = Signal()

    def __init__(self):
        super().__init__()
        self.entries = []
        self.language = QComboBox()
        self.language.addItems(["Français", "English"])
        if QLocale.system().language() != QLocale.Language.French:
            self.language.setCurrentIndex(1)
        self.auto = QCheckBox()
        self.auto.setChecked(True)
        self.refresh = QPushButton()
        self.clear = QPushButton()
        self.level = QComboBox()
        self.search = QLineEdit()
        self.search.setClearButtonEnabled(True)
        self.count = QLabel()
        self.view = QPlainTextEdit()
        self.view.setReadOnly(True)
        self.view.setMaximumBlockCount(MAX_LINES)
        self.view.setFont(QFontDatabase.systemFont(QFontDatabase.SystemFont.FixedFont))
        self.export = QPushButton()
        self.compare = QPushButton()
        self.recover = QPushButton()
        self.result = QLabel()
        self.result.setWordWrap(True)
        self.result.setTextFormat(Qt.TextFormat.PlainText)
        self.view.setTabChangesFocus(True)

        layout = QVBoxLayout(self)
        filters = QHBoxLayout()
        for widget in (self.level, self.search, self.count):
            filters.addWidget(widget)
        filters.setStretch(1, 1)
        layout.addLayout(filters)
        controls = QHBoxLayout()
        for widget in (self.auto, self.refresh, self.clear):
            controls.addWidget(widget)
        controls.addStretch()
        controls.addWidget(self.language)
        layout.addLayout(controls)
        layout.addWidget(self.view, 1)
        actions = QHBoxLayout()
        actions.addWidget(self.export)
        actions.addWidget(self.compare)
        actions.addWidget(self.recover)
        actions.addStretch()
        layout.addLayout(actions)
        layout.addWidget(self.result)
        self.translate()
        self.language.currentIndexChanged.connect(self.translate)
        self.refresh.clicked.connect(self.refresh_requested.emit)
        self.clear.clicked.connect(lambda: self.replace(""))
        self.search.textChanged.connect(self.render)
        self.level.currentIndexChanged.connect(self.render)
        self.export.clicked.connect(self.save_report)
        self.compare.clicked.connect(self.compare_files)
        self.recover.clicked.connect(self.recover_session)
        self.find = QShortcut(QKeySequence.StandardKey.Find, self)
        self.find.setContext(Qt.ShortcutContext.WidgetWithChildrenShortcut)
        self.find.activated.connect(self.focus_search)

    def focus_search(self):
        self.search.setFocus()
        self.search.selectAll()

    def recover_session(self):
        message = recover_csv_dialog(self, self.tr_local)
        if message is not None:
            self.result.setText(message)

    def tr_local(self, fr, en):
        return fr if self.language.currentIndex() == 0 else en

    def translate(self):
        t = self.tr_local
        self.auto.setText(t("Actualisation auto", "Auto refresh"))
        self.refresh.setText(t("Actualiser", "Refresh"))
        self.clear.setText(t("Effacer la vue", "Clear view"))
        self.export.setText(t("Exporter le bilan anonyme…", "Export anonymous summary…"))
        self.compare.setText(t("Comparer deux sauvegardes…", "Compare two backups…"))
        self.recover.setText(t("Récupérer un CSV…", "Recover CSV…"))
        self.level.setAccessibleName(t("Niveau du journal", "Log level"))
        self.search.setAccessibleName(t("Recherche", "Search"))
        self.language.setAccessibleName(t("Langue des dialogues", "Dialog language"))
        self.view.setAccessibleName(t("Journal filtré", "Filtered log"))
        self.search.setPlaceholderText(t("Rechercher dans le journal", "Search log"))
        self.result.setText(
            t(
                "Le bilan contient uniquement le nombre de lignes par niveau, tous filtres confondus.",
                "The summary contains only line counts by severity, regardless of filters.",
            )
        )
        previous = self.level.currentData()
        self.level.blockSignals(True)
        self.level.clear()
        for key, fr, en in (
            ("", "Tous les niveaux", "All levels"),
            ("error", "Erreurs", "Errors"),
            ("warning", "Avertissements", "Warnings"),
            ("info", "Informations", "Information"),
        ):
            self.level.addItem(t(fr, en), key)
        self.level.setCurrentIndex(max(0, self.level.findData(previous)))
        self.level.blockSignals(False)
        self.render()

    def replace(self, text):
        self.entries = display_lines(text)
        self.render()

    def append(self, text):
        batch = display_lines(text)
        if not batch:
            return
        self.entries = (self.entries + batch)[-MAX_LINES:]
        # A filtered view can lose matches when older rows scroll out of the buffer.
        if self.level.currentData() or self.search.text() or self.view.document().isEmpty():
            self.render()
            return
        self.view.appendPlainText("\n".join(line for _, line in batch))
        total = len(self.entries)
        self.count.setText(f"{total} / {total}")

    def render(self):
        selected = self.level.currentData()
        query = self.search.text().casefold()
        lines = [
            line
            for level, line in self.entries
            if (not selected or level == selected) and query in line.casefold()
        ]
        self.count.setText(f"{len(lines)} / {len(self.entries)}")
        text = "\n".join(lines)
        if self.view.toPlainText() == text:
            return
        bar = self.view.verticalScrollBar()
        position = bar.value()
        at_bottom = position >= bar.maximum() - 4
        self.view.setPlainText(text)
        bar.setValue(bar.maximum() if at_bottom else position)

    def save_report(self):
        t = self.tr_local
        path, _ = QFileDialog.getSaveFileName(self, self.export.text(), "diagnostic.json", "JSON (*.json)")
        if not path:
            return
        try:
            backup.save_file(path, summary(self.entries))
        except (OSError, ValueError):
            self.result.setText(t("Échec de l’écriture du bilan.", "Could not save summary."))
            return
        self.result.setText(t("Bilan enregistré sans texte du journal.", "Summary saved without log text."))

    def compare_files(self):
        t = self.tr_local
        first, _ = QFileDialog.getOpenFileName(
            self, t("Ancienne sauvegarde", "Earlier backup"), "", "JSON (*.json)"
        )
        if not first:
            return
        second, _ = QFileDialog.getOpenFileName(
            self, t("Nouvelle sauvegarde", "Later backup"), "", "JSON (*.json)"
        )
        if not second:
            return
        try:
            added, removed, changed = compare_counts(backup.read_backup(first), backup.read_backup(second))
        except (OSError, ValueError):
            self.result.setText(t("Sauvegarde illisible ou invalide.", "Unreadable or invalid backup."))
            return
        self.result.setText(
            t(
                f"Clés ajoutées {added}   ·   supprimées {removed}   ·   modifiées {changed}",
                f"Keys added {added}   ·   removed {removed}   ·   changed {changed}",
            )
        )
