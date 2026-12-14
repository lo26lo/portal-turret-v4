"""Local log viewer and file comparison. No API or device access."""

from PySide6.QtCore import QEvent, QLocale, QPoint, QRect, QSize, Qt, Signal, Slot
from PySide6.QtGui import QColor, QFont, QFontDatabase, QKeySequence, QPalette, QShortcut, QTextCursor
from PySide6.QtWidgets import (
    QCheckBox,
    QComboBox,
    QHBoxLayout,
    QLabel,
    QLayout,
    QLineEdit,
    QPlainTextEdit,
    QPushButton,
    QTextEdit,
    QVBoxLayout,
    QWidget,
)

if __package__:
    from .desktop_style import LIGHT, DARK
    from .file_dialogs import LogDialogs
    from .reports import MAX_LINES, LogBuffer, severity, summary
else:
    from desktop_style import LIGHT, DARK
    from file_dialogs import LogDialogs
    from reports import MAX_LINES, LogBuffer, severity, summary


class ActionRow(QLayout):
    """Lay out file actions at their full native width, wrapping as needed."""

    def __init__(self, align_last=False):
        super().__init__()
        self._align_last = align_last
        self._items = []
        self.setContentsMargins(0, 0, 0, 0)
        self.setSpacing(6)

    def addItem(self, item):
        self._items.append(item)

    def count(self):
        return len(self._items)

    def itemAt(self, index):
        return self._items[index] if 0 <= index < self.count() else None

    def takeAt(self, index):
        return self._items.pop(index) if 0 <= index < self.count() else None

    def minimumSize(self):
        size = QSize(0, 0)
        for item in self._items:
            size = size.expandedTo(item.minimumSize())
        return size

    def sizeHint(self):
        width = sum(item.sizeHint().width() for item in self._items)
        return QSize(width + self.spacing() * max(0, self.count() - 1), self.minimumSize().height())

    def hasHeightForWidth(self):
        return True

    def heightForWidth(self, width):
        return self._arrange(width)

    def setGeometry(self, rect):
        super().setGeometry(rect)
        self._arrange(rect.width(), rect.topLeft())

    def _arrange(self, width, origin=None):
        x = y = height = 0
        for item in self._items:
            size = item.sizeHint()
            if x and x + size.width() > width:
                y += height + self.spacing()
                x = height = 0
            if origin is not None:
                if self._align_last and item is self._items[-1]:
                    x = max(x, width - size.width())
                item.setGeometry(QRect(origin + QPoint(x, y), size))
            x += size.width() + self.spacing()
            height = max(height, size.height())
        return y + height


class LogView(QPlainTextEdit):
    """Colour visible, already-masked lines without altering the copied text."""

    def __init__(self):
        super().__init__()
        self.textChanged.connect(self.update_colors)
        self.verticalScrollBar().valueChanged.connect(self.update_colors)

    def changeEvent(self, event):
        super().changeEvent(event)
        if event.type() == QEvent.Type.PaletteChange:
            self.update_colors()

    def resizeEvent(self, event):
        super().resizeEvent(event)
        self.update_colors()

    def update_colors(self):
        colors = DARK if self.palette().color(QPalette.Base).lightness() < 128 else LIGHT
        block = self.firstVisibleBlock()
        last = self.cursorForPosition(self.viewport().rect().bottomRight()).blockNumber()
        selections = []
        while block.isValid() and block.blockNumber() <= last:
            level = severity(block.text())
            if level != "info":
                selection = QTextEdit.ExtraSelection()
                selection.cursor = QTextCursor(block)
                selection.cursor.movePosition(QTextCursor.EndOfBlock, QTextCursor.KeepAnchor)
                selection.format.setForeground(QColor(colors.error if level == "error" else colors.warning))
                selections.append(selection)
            block = block.next()
        self.setExtraSelections(selections)


class LogPanel(QWidget):
    refresh_requested = Signal()

    def __init__(self):
        super().__init__()
        self.entries = LogBuffer()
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
        self.count.setObjectName("logCount")
        self.title = QLabel()
        title_font = self.title.font()
        title_font.setWeight(QFont.Weight.DemiBold)
        if title_font.pointSizeF() > 0:
            title_font.setPointSizeF(title_font.pointSizeF() * 1.35)
        else:
            title_font.setPixelSize(round(title_font.pixelSize() * 1.35))
        self.title.setFont(title_font)
        self.view = LogView()
        self.view.setReadOnly(True)
        self.view.setMaximumBlockCount(MAX_LINES)
        fixed = self.view.font()
        fixed.setFamily(QFontDatabase.systemFont(QFontDatabase.SystemFont.FixedFont).family())
        self.view.setFont(fixed)
        self.export = QPushButton()
        self.export.setObjectName("logPrimary")
        self.compare = QPushButton()
        self.recover = QPushButton()
        self.result = QLabel()
        self.result.setObjectName("logHint")
        self.result.setWordWrap(True)
        self.result.setTextFormat(Qt.TextFormat.PlainText)
        self.view.setTabChangesFocus(True)

        layout = QVBoxLayout(self)
        filters = QHBoxLayout()
        for widget in (self.title, self.level, self.search, self.count):
            filters.addWidget(widget)
        filters.setStretch(2, 1)
        layout.addLayout(filters)
        self.controls = ActionRow(align_last=True)
        layout.addLayout(self.controls)
        for widget in (self.auto, self.refresh, self.clear, self.language):
            self.controls.addWidget(widget)
        layout.addWidget(self.view, 1)
        self.actions = ActionRow()
        layout.addLayout(self.actions)
        for button in (self.export, self.compare, self.recover):
            self.actions.addWidget(button)
        layout.addWidget(self.result)
        self.find_key = QKeySequence(QKeySequence.StandardKey.Find)
        self.translate()
        self.language.currentIndexChanged.connect(self.translate)
        self.refresh.clicked.connect(self.refresh_requested)
        self.clear.clicked.connect(lambda: self.replace(""))
        self.search.textChanged.connect(self.render)
        self.level.currentIndexChanged.connect(self.render)
        self.dialogs = LogDialogs(self, self.tr_local, self.result.setText)
        self.export.clicked.connect(self.save_report)
        self.compare.clicked.connect(self.dialogs.compare)
        self.recover.clicked.connect(self.dialogs.recover)
        self.find = QShortcut(self.find_key, self)
        self.find.setContext(Qt.ShortcutContext.WidgetWithChildrenShortcut)
        self.find.activated.connect(self.focus_search)

    def event(self, event):
        handled = super().event(event)
        if event.type() in (QEvent.Type.Resize, QEvent.Type.LayoutRequest):
            # Only the scrollable document may shrink when buttons or translated
            # status text wrap. Recompute on resizing and content changes.
            height = self.layout().totalHeightForWidth(self.width())
            self.setMinimumHeight(
                height - self.view.sizeHint().height() + self.view.minimumSizeHint().height()
            )
        return handled

    def focus_search(self):
        self.search.setFocus()
        self.search.selectAll()

    def hideEvent(self, event):
        # Closing a containing window hides its children without sending them closeEvent.
        # Spontaneous hides (for example minimising) are not a cancellation.
        if not event.spontaneous():
            self.dialogs.picker.cancel()
        super().hideEvent(event)

    def closeEvent(self, event):
        self.dialogs.picker.cancel()
        super().closeEvent(event)

    def save_report(self):
        self.dialogs.save_report(self.export.text(), summary(self.entries))

    def tr_local(self, fr, en):
        return fr if self.language.currentIndex() == 0 else en

    def translate(self):
        t = self.tr_local
        self.title.setText(t("Journal", "Log"))
        self.count.setAccessibleName(t("Lignes visibles et total", "Visible lines and total"))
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
        shortcut = self.find_key.toString(QKeySequence.NativeText)
        self.search.setPlaceholderText(t("Recherche", "Search") + f"   ·   {shortcut}")
        self.search.setToolTip(t("Rechercher dans le journal", "Search log") + f" ({shortcut})")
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

    @Slot(str)
    def replace(self, text):
        self.entries.replace(text)
        self.render()

    def append(self, text):
        batch = self.entries.append(text)
        if not batch:
            return
        # A filtered view can lose matches when older rows scroll out of the buffer.
        if self.level.currentData() or self.search.text() or self.view.document().isEmpty():
            self.render()
            return
        self.view.appendPlainText("\n".join(batch))
        total = len(self.entries)
        self.count.setText(f"{total} / {total}")

    def render(self):
        lines = self.entries.visible_lines(self.level.currentData(), self.search.text())
        self.count.setText(f"{len(lines)} / {len(self.entries)}")
        text = "\n".join(lines)
        if self.view.toPlainText() == text:
            return
        bar = self.view.verticalScrollBar()
        position = bar.value()
        at_bottom = position >= bar.maximum() - 4
        self.view.setPlainText(text)
        bar.setValue(bar.maximum() if at_bottom else position)
