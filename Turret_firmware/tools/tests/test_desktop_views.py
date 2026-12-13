"""Local Qt views on synthetic data, runnable at multiple display scales."""

import os
import unittest
from unittest.mock import Mock, patch

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PySide6.QtGui import QColor, QPalette
from PySide6.QtWidgets import QApplication

from tools.turret_app import theme
from tools.turret_app.log_tab import LogPanel
from tools.turret_app.widgets import TimeSeries


def luminance(color):
    def linear(value):
        return value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4

    return sum(
        weight * linear(channel) for weight, channel in zip((0.2126, 0.7152, 0.0722), color.getRgbF()[:3])
    )


class DesktopViewTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.qt = QApplication.instance() or QApplication([])

    def test_selection_contrast_on_both_palettes(self):
        for background, text in (("#eeeeee", "#ffffff"), ("#202020", "#000000")):
            palette = QPalette()
            palette.setColor(QPalette.Window, QColor(background))
            palette.setColor(QPalette.HighlightedText, QColor(text))
            desktop = Mock()
            desktop.palette.return_value = palette
            with patch.object(theme.pg, "setConfigOptions"):
                theme.apply_theme(desktop)
            for group in (QPalette.Active, QPalette.Inactive):
                dark, light = sorted(
                    luminance(palette.color(group, role))
                    for role in (QPalette.HighlightedText, QPalette.Highlight)
                )
                self.assertGreaterEqual((light + 0.05) / (dark + 0.05), 4.5)

    def test_log_buttons_at_two_widths_and_in_both_languages(self):
        panel = LogPanel()
        self.addCleanup(panel.close)
        panel.show()
        for lang in (0, 1):
            panel.language.setCurrentIndex(lang)
            for width in (760, 1100):
                panel.resize(width, 360)
                self.qt.processEvents()
                self.assertLessEqual(panel.width(), width)
                controls = [panel.export, panel.compare, panel.recover, panel.refresh, panel.clear]
                for i, button in enumerate(controls):
                    self.assertTrue(panel.rect().contains(button.geometry()))
                    self.assertGreaterEqual(button.width(), button.sizeHint().width())
                    for previous in controls[:i]:
                        self.assertFalse(previous.geometry().intersects(button.geometry()))
                self.assertFalse(panel.grab().isNull())

    def test_log_actions_wrap_with_large_fonts(self):
        panel = LogPanel()
        self.addCleanup(panel.close)
        panel.language.setCurrentIndex(0)
        font = panel.font()
        font.setPixelSize(24)
        panel.setFont(font)
        panel.resize(760, 420)
        panel.show()
        self.qt.processEvents()
        self.assertEqual(
            panel.width(),
            760,
            [panel.layout().itemAt(i).minimumSize().width() for i in range(panel.layout().count())],
        )
        for button in (panel.auto, panel.refresh, panel.clear, panel.language):
            self.assertLess(button.geometry().bottom(), panel.view.y())
        self.assertGreater(panel.recover.y(), panel.export.y())
        self.assertLess(panel.recover.geometry().bottom(), panel.result.y())
        self.assertTrue(panel.rect().contains(panel.recover.geometry()))
        panel.resize(panel.actions.sizeHint().width() + 80, 420)
        self.qt.processEvents()
        self.assertEqual(panel.export.y(), panel.recover.y())
        self.assertIsNone(panel.actions.takeAt(99))
        item = panel.actions.takeAt(2)
        self.assertEqual(item.widget(), panel.recover)
        panel.actions.addItem(item)

    def test_top_and_bottom_actions_share_a_narrow_panel(self):
        panel = LogPanel()
        self.addCleanup(panel.close)
        panel.language.setCurrentIndex(0)
        # Exercise wrapping independently of the font metrics of each system.
        panel.auto.setMinimumWidth(430)
        panel.clear.setMinimumWidth(300)
        panel.export.setMinimumWidth(460)
        panel.recover.setMinimumWidth(480)
        panel.resize(760, 330)
        panel.show()
        self.qt.processEvents()
        self.assertGreater(panel.clear.y(), panel.auto.y())
        self.assertLess(panel.clear.geometry().bottom(), panel.view.y())
        self.assertGreater(panel.recover.y(), panel.export.y())
        self.assertLess(panel.recover.geometry().bottom(), panel.result.y())

    def test_sparse_and_dense_series_keep_times_and_values(self):
        names = ("Documents", "Cache", "Images")
        plot = TimeSeries("Mémoire", "Mio", names, ["#287A62", "#A14534", "#4C59AC"])
        self.addCleanup(plot.close)
        rows = [
            (1.25, {"Cache": 8, "Documents": 4}),
            (2.5, {"Documents": 9, "Images": 2}),
            (4.25, {"Documents": 7, "Cache": 5, "Images": 6}),
        ]
        plot.replay(rows, names)
        expected = [([-3, -1.75, 0], [4, 9, 7]), ([-3, 0], [8, 5]), ([-1.75, 0], [2, 6])]
        for name, (times, values) in zip(names, expected):
            x, y = plot.curves[name].getData()
            self.assertEqual(list(x), times)
            self.assertEqual(list(y), values)
        plot.replay([], names)
        self.assertEqual(len(plot.curves["Cache"].getData()[1]), 2)
