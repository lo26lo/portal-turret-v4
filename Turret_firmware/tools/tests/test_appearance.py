"""Real Qt styles on an isolated tab widget. No client window or user settings."""

import os
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

import pyqtgraph as pg
from PySide6.QtCore import QCoreApplication, QEvent, QLocale, QSettings, Qt
from PySide6.QtGui import QColor, QPalette
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication, QLabel, QLineEdit, QTabWidget, QWidget

from tools.turret_app.desktop_style import DARK, LIGHT
from tools.turret_app.form_fields import create_form_field
from tools.turret_app.log_tab import LogPanel
from tools.turret_app.theme import Appearance
from tools.turret_app.widgets import KeyValueGrid, TimeSeries
from tools.tests.test_desktop_views import luminance


class AppearanceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = QApplication.instance() or QApplication([])

    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.settings = QSettings(str(Path(temp.name) / "style.ini"), QSettings.Format.IniFormat)
        self.previous = (self.app.style().objectName(), self.app.palette(), self.app.styleSheet())
        self.pg_config = {k: pg.getConfigOption(k) for k in ("foreground", "background", "antialias")}
        self.addCleanup(QLocale.setDefault, QLocale())
        QLocale.setDefault(QLocale("fr_FR"))
        self.tabs = QTabWidget()
        self.tabs.resize(760, 450)
        self.appearance = None

    def dispose(self):
        self.tabs.close()
        self.tabs.deleteLater()
        QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
        if self.appearance is not None:
            self.assertIsNone(self.appearance.button)
            self.appearance.deleteLater()
            QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)
        self.appearance = None

    def tearDown(self):
        self.dispose()
        style, palette, sheet = self.previous
        self.app.setStyleSheet("")
        self.app.setStyle(style)
        self.app.setPalette(palette)
        self.app.setStyleSheet(sheet)
        pg.setConfigOptions(**self.pg_config)

    def start(self, page):
        self.appearance = Appearance(self.app, self.settings)
        self.tabs.addTab(page, "Documents")
        self.appearance.attach(self.tabs)
        self.button = self.tabs.cornerWidget()
        self.actions = self.button.menu().actions()
        self.tabs.show()
        self.tabs.activateWindow()
        self.app.processEvents()

    def choose(self, mode):
        action = next(a for a in self.actions if a.data() == mode)
        action.trigger()
        self.app.processEvents()
        self.assertTrue(action.isChecked())
        self.assertEqual(sum(a.isChecked() for a in self.actions[:3]), 1)

    def test_system_and_explicit_modes_with_invalid_settings(self):
        self.settings.setValue("theme", "invalid")
        self.settings.setValue("compact", "invalid")
        self.start(QWidget())
        self.assertTrue(self.actions[0].isChecked())
        self.assertFalse(self.actions[-1].isChecked())
        self.assertEqual(self.button.accessibleName(), "Apparence")
        for scheme, colors in ((Qt.ColorScheme.Dark, DARK), (Qt.ColorScheme.Light, LIGHT)):
            self.appearance._system_changed(scheme)
            self.assertEqual(self.app.palette().color(QPalette.Window).name(), colors.window)
        self.choose("light")
        self.appearance._system_changed(Qt.ColorScheme.Dark)
        self.assertEqual(self.app.palette().color(QPalette.Base).name(), LIGHT.surface)
        self.choose("system")
        self.assertEqual(self.app.palette().color(QPalette.Base).name(), DARK.surface)

    def test_spacing_and_mode_persist_without_changing_the_font(self):
        panel = LogPanel()
        self.start(panel)
        font, height = panel.refresh.font(), panel.refresh.sizeHint().height()
        self.choose("dark")
        self.actions[-1].trigger()
        self.app.processEvents()
        self.assertEqual(panel.refresh.font(), font)
        self.assertLess(panel.refresh.sizeHint().height(), height)
        self.settings.sync()
        self.assertEqual(sorted(self.settings.allKeys()), ["compact", "theme"])
        self.dispose()
        self.tabs = QTabWidget()
        QLocale.setDefault(QLocale("en_US"))
        self.settings = QSettings(self.settings.fileName(), QSettings.Format.IniFormat)
        self.start(QWidget())
        self.assertEqual(self.button.text(), "Appearance")
        self.assertTrue(self.actions[2].isChecked())
        self.assertTrue(self.actions[-1].isChecked())
        self.assertEqual(self.app.palette().color(QPalette.Base).name(), DARK.surface)

    def test_menu_and_log_fit_at_both_densities(self):
        panel = LogPanel()
        self.start(panel)
        for i in range(12):
            self.tabs.addTab(QWidget(), f"Information {i}")
        for width in (760, 1100):
            self.tabs.resize(width, 460)
            for lang in (0, 1):
                panel.language.setCurrentIndex(lang)
                self.actions[-1].trigger()
                self.app.processEvents()
                self.assertLessEqual(self.tabs.width(), width)
                self.assertFalse(self.tabs.tabBar().geometry().intersects(self.button.geometry()))
                self.assertTrue(self.tabs.rect().contains(self.button.geometry()), self.button.geometry())
                for control in (panel.search, panel.language, panel.auto, panel.export, panel.recover):
                    self.assertTrue(panel.rect().contains(control.geometry()),
                                    (control, control.geometry(), panel.rect()))
                    self.assertFalse(control.geometry().intersects(panel.view.geometry()))
                self.assertGreaterEqual(panel.view.height(), panel.view.minimumSizeHint().height())
        self.assertEqual(self.button.focusPolicy(), Qt.StrongFocus)
        panel.level.setFocus()
        QTest.keyClick(panel.level, Qt.Key_Tab)
        self.assertTrue(panel.search.hasFocus(), self.app.focusWidget())

    def test_small_font_keeps_the_corner_icon_inside_the_tab_strip(self):
        self.addCleanup(self.app.setFont, self.app.font())
        font = self.app.font()
        font.setPixelSize(9)
        self.app.setFont(font)
        self.start(LogPanel())
        for _ in range(2):
            self.actions[-1].trigger()
            self.app.processEvents()
            self.assertGreaterEqual(self.button.y(), 0, self.button.geometry())
            self.assertTrue(self.tabs.rect().contains(self.button.geometry()), self.button.geometry())

    def test_large_application_font_wraps_controls_and_preserves_log_size(self):
        self.addCleanup(self.app.setFont, self.app.font())
        font = self.app.font()
        font.setPixelSize(24)
        self.app.setFont(font)
        panel = LogPanel()
        panel.language.setCurrentIndex(0)
        self.start(panel)
        self.choose("dark")
        self.assertEqual(panel.view.font().pixelSize(), 24)
        self.assertEqual(panel.refresh.font().pixelSize(), 24)
        self.assertGreater(panel.recover.y(), panel.export.y())
        self.assertLess(panel.recover.geometry().bottom(), panel.result.y())
        self.assertTrue(panel.rect().contains(panel.search.geometry()))
        self.assertTrue(panel.rect().contains(panel.recover.geometry()))

    def test_palette_change_preserves_log_filter_and_updates_visible_colors(self):
        panel = LogPanel()
        self.start(panel)
        panel.replace("Error token=example\nWarning document A\nErreur document B\nOther")
        self.assertNotIn("example", panel.view.toPlainText())
        panel.search.setText("document")
        for key, colors in (("light", LIGHT), ("dark", DARK), ("light", LIGHT)):
            self.choose(key)
            self.assertEqual(panel.search.palette().color(QPalette.PlaceholderText), QColor(colors.muted))
            self.assertEqual(panel.search.text(), "document")
            self.assertEqual(panel.count.text(), "2 / 4")
            self.assertEqual(panel.view.toPlainText(), "Warning document A\nErreur document B")
            selections = panel.view.extraSelections()
            self.assertEqual([s.format.foreground().color().name() for s in selections],
                             [colors.warning, colors.error])
            self.assertEqual(selections[1].cursor.selectedText(), "Erreur document B")

    def test_scrolling_recolors_only_visible_lines(self):
        panel = LogPanel()
        self.start(panel)
        panel.replace("\n".join(f"Error {i}" for i in range(300)))
        bar = panel.view.verticalScrollBar()
        for position, text in ((0, "Error 0"), (bar.maximum(), "Error 299")):
            bar.setValue(position)
            self.app.processEvents()
            highlighted = [s.cursor.selectedText() for s in panel.view.extraSelections()]
            self.assertIn(text, highlighted)
            self.assertLess(len(highlighted), 300)

    def test_grid_and_fields_use_semantic_colors(self):
        grid = KeyValueGrid([("size", "Taille")])
        self.start(grid)
        field, read = create_form_field(
            dict(key="Nom", type="str", value="Été", default="Archives"), private=False
        )
        self.tabs.addTab(field, "Formulaire")
        hint = field.findChild(QLabel, "formHint")
        self.assertEqual(hint.text(), "Nom · par défaut Archives")
        self.assertEqual(field.findChild(QLineEdit).accessibleName(), "Nom")
        value = grid.values["size"]
        for key, colors in (("dark", DARK), ("light", LIGHT)):
            self.choose(key)
            self.assertEqual(read(), "Été")
            self.assertEqual(hint.palette().color(QPalette.WindowText).name(), colors.muted)
            grid.set("size", "Erreur", bad=True)
            self.assertEqual(value.palette().color(QPalette.WindowText).name(), colors.error)
            grid.set("size", 10)
            self.assertEqual(value.palette().color(QPalette.WindowText).name(), colors.text)

    def test_theme_change_keeps_curve_and_zoom_and_repaints_existing_legend(self):
        chart = TimeSeries("Mémoire", "Mio", ["Images"], ["#168473"])
        self.start(chart)
        chart.replay([(0, {"Images": 20}), (10, {"Images": 5})], ["Images"])
        chart.setRange(xRange=(-8, -4), yRange=(2, 21), padding=0)
        for key, colors in (("dark", DARK), ("light", LIGHT)):
            self.choose(key)
            self.assertEqual(chart.viewRange(), [[-8, -4], [2, 21]])
            self.assertEqual(list(chart.curves["Images"].getData()[1]), [20, 5])
            self.assertEqual(chart.backgroundBrush().color().name(), colors.surface)
            legend = chart.getPlotItem().legend.items[0][1]
            self.assertIn(colors.text, legend.item.toHtml().lower())

    def test_text_contrast_for_both_palettes(self):
        for colors in (LIGHT, DARK):
            for bg, fg in (
                (colors.window, colors.muted), (colors.window, colors.text),
                (colors.surface, colors.muted), (colors.surface, colors.text),
                (colors.surface, colors.warning), (colors.surface, colors.error),
                (colors.active, colors.focus), (colors.raised, colors.muted)
            ):
                low, high = sorted(luminance(QColor(c)) for c in (bg, fg))
                self.assertGreaterEqual((high + 0.05) / (low + 0.05), 4.5, (bg, fg))
