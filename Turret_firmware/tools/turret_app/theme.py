"""Application-wide appearance, including Qt and existing pyqtgraph views."""

from __future__ import annotations

import pyqtgraph as pg
from PySide6.QtCore import QLocale, QObject, QSettings, Qt, Slot
from PySide6.QtGui import QActionGroup, QColor, QIcon, QPainter, QPalette, QPixmap
from PySide6.QtWidgets import QMenu, QToolButton

if __package__:
    from .desktop_style import ACCENT, DARK, LIGHT, ON_ACCENT, stylesheet
else:
    from desktop_style import ACCENT, DARK, LIGHT, ON_ACCENT, stylesheet

BAD = "#d32f2f"
OK = "#2e7d32"


def apply_theme(app, *, dark=None, compact=False):
    """Apply the same palette to active and inactive windows, retaining system font sizes."""
    palette = app.palette()
    if dark is None:
        dark = palette.color(QPalette.Window).lightness() < 128
    c = DARK if dark else LIGHT
    colors = {
        QPalette.Window: c.window,
        QPalette.WindowText: c.text,
        QPalette.Base: c.surface,
        QPalette.AlternateBase: c.raised,
        QPalette.Text: c.text,
        QPalette.Button: c.surface,
        QPalette.ButtonText: c.text,
        QPalette.PlaceholderText: c.muted,
        QPalette.ToolTipBase: c.surface,
        QPalette.ToolTipText: c.text,
        QPalette.Link: c.focus,
        QPalette.LinkVisited: c.focus,
        QPalette.Highlight: ACCENT,
        QPalette.HighlightedText: ON_ACCENT,
    }
    for role, color in colors.items():
        palette.setColor(role, QColor(color))
    for role in (QPalette.Text, QPalette.ButtonText, QPalette.WindowText):
        palette.setColor(QPalette.Disabled, role, QColor(c.muted))
    app.setPalette(palette)
    app.setStyleSheet(stylesheet(c, compact))
    pg.setConfigOptions(antialias=True, background=c.surface if dark else "w", foreground=c.muted)


def _refresh_plot(plot, colors):
    """Update paint properties without replacing data or resetting a user's zoom."""
    plot.setBackground(colors.surface)
    item = plot.getPlotItem()
    for name in item.axes:
        axis = item.getAxis(name)
        axis.setPen(colors.edge)
        axis.setTextPen(colors.muted)
    if item.titleLabel.text:
        item.titleLabel.setText(item.titleLabel.text, color=colors.text)
    if item.legend is not None:
        item.legend.setLabelTextColor(colors.text)
        # pyqtgraph's setLabelTextColor updates defaults but not the existing HTML.
        for _, label in item.legend.items:
            label.setText(label.text, color=colors.text)


def _mode_icon(colors):
    pixmap = QPixmap(40, 40)
    pixmap.fill(Qt.GlobalColor.transparent)
    painter = QPainter(pixmap)
    painter.setRenderHint(QPainter.RenderHint.Antialiasing)
    painter.setPen(Qt.PenStyle.NoPen)
    painter.setBrush(QColor(colors.text))
    painter.drawEllipse(2, 2, 36, 36)
    painter.setBrush(QColor(colors.surface))
    painter.drawEllipse(5, 5, 30, 30)
    painter.setBrush(QColor(ACCENT))
    painter.drawPie(6, 6, 28, 28, 90 * 16, 180 * 16)
    painter.end()
    return QIcon(pixmap)


class Appearance(QObject):
    """Only display preferences are stored. The default follows the OS."""

    def __init__(self, app, settings=None):
        super().__init__(app)
        self.app = app
        self.settings = settings if settings is not None else QSettings(
            QSettings.Format.IniFormat, QSettings.Scope.UserScope, "PortalTurret", "Appearance"
        )
        self.mode = self.settings.value("theme", "system")
        if self.mode not in ("system", "light", "dark"):
            self.mode = "system"
        self.compact = str(self.settings.value("compact", False)).lower() == "true"
        self.system_dark = app.palette().color(QPalette.Window).lightness() < 128
        self.button = None
        app.setStyle("Fusion")
        self._system_changed(app.styleHints().colorScheme())
        # Qt emits this signal just before replacing its native palette.
        app.styleHints().colorSchemeChanged.connect(self._system_changed, Qt.QueuedConnection)
        if self.mode != "system":
            self._apply()

    def _system_changed(self, scheme):
        if scheme != Qt.ColorScheme.Unknown:
            self.system_dark = scheme == Qt.ColorScheme.Dark
        if self.mode == "system":
            self._apply()

    @property
    def dark(self):
        return self.system_dark if self.mode == "system" else self.mode == "dark"

    def _apply(self):
        apply_theme(self.app, dark=self.dark, compact=self.compact)
        if self.button is not None:
            self._refresh_window()

    def _refresh_window(self):
        colors = DARK if self.dark else LIGHT
        self.button.setIcon(_mode_icon(colors))
        for widget in self.button.window().findChildren(pg.PlotWidget):
            if widget.getPlotItem() is not None:
                _refresh_plot(widget, colors)

    def attach(self, tabs):
        """Keep display options available independently of the current page."""
        french = QLocale().language() == QLocale.Language.French
        button = QToolButton(tabs)
        button.setObjectName("appearance")
        button.setText("Apparence" if french else "Appearance")
        button.setAccessibleName(button.text())
        button.setToolButtonStyle(Qt.ToolButtonStyle.ToolButtonTextBesideIcon)
        button.setPopupMode(QToolButton.ToolButtonPopupMode.InstantPopup)
        button.setFocusPolicy(Qt.FocusPolicy.StrongFocus)
        menu = QMenu(button)
        choices = QActionGroup(menu)
        for key, fr, en in (
            ("system", "Suivre le système", "Follow system"),
            ("light", "Thème clair", "Light theme"),
            ("dark", "Thème sombre", "Dark theme"),
        ):
            action = menu.addAction(fr if french else en)
            action.setData(key)
            action.setCheckable(True)
            choices.addAction(action)
            action.setChecked(key == self.mode)
        choices.triggered.connect(self._choose_mode)
        menu.addSeparator()
        compact = menu.addAction("Espacement compact" if french else "Compact spacing")
        compact.setCheckable(True)
        compact.setChecked(self.compact)
        compact.triggered.connect(self._choose_spacing)
        button.setMenu(menu)
        tabs.setCornerWidget(button)
        self.button = button
        button.destroyed.connect(self._detach)
        self._refresh_window()

    @Slot()
    def _detach(self):
        self.button = None

    def _choose_mode(self, action):
        self.mode = action.data()
        self.settings.setValue("theme", self.mode)
        self._apply()

    @Slot(bool)
    def _choose_spacing(self, compact):
        self.compact = compact
        self.settings.setValue("compact", compact)
        self._apply()
