"""The optional desktop panel uses simulated presentation data only."""

import json
import os
import unittest
from unittest.mock import Mock, patch

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
import pyqtgraph as pg
from PySide6.QtWidgets import QApplication

from scripts import personality_data
from tools.turret_app import app
from tools.turret_app.personality import CATALOG, PersonalityPanel
from tools.turret_app.theme import apply_theme


def snapshot(**fields):
    status = dict(version=1, active=True, profile="Pixel", flags=13, emotion="P",
                  scene=3, asleep=False, brightness=85, sides=1, levels=[57, 80, 75, 49, 32])
    status.update(fields)
    return {"personality": status, "state": "Manual"}


class PersonalityTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.qt = QApplication.instance() or QApplication([])

    def setUp(self):
        self.panel = PersonalityPanel()
        self.commands = []
        self.panel.command.connect(self.commands.append)

    def tearDown(self):
        self.panel.close()
        self.panel.deleteLater()
        self.qt.processEvents()

    def test_shared_catalogue_matches_the_embedded_score(self):
        data = json.loads(CATALOG.read_text(encoding="utf-8"))
        self.assertEqual(personality_data.generate(data), personality_data.OUTPUT.read_text(encoding="utf-8"))
        self.assertEqual([i + 1 for i, scene in enumerate(data["scenes"]) if scene["secret"]], list(range(31, 41)))

    def test_main_window_keeps_previous_tabs_and_routes_commands(self):
        with (patch.object(app, "make_api", return_value=Mock(host="example.invalid")),
              patch.object(app, "list_serial_ports", return_value=[]),
              patch.object(app.MainWindow, "start_worker")):
            window = app.MainWindow("example.invalid", "", "")
        self.addCleanup(window.deleteLater)
        window.poller = Mock()
        self.assertEqual(
            [window.tabs.tabText(i) for i in range(window.tabs.count())],
            ["Status", "Fire", "Graphs", "Settings", "Calibration", "Tests", "Voices", "Screen",
             "Log", "Maintenance", "Personnalité"],
        )
        window.send_command.connect(self.commands.append)
        window.tabs.setCurrentWidget(window.personality_panel)
        self.assertEqual(self.commands, [])
        window.personality_panel.sync(snapshot(active=False))
        window.personality_panel.apply.click()
        self.assertEqual(self.commands, ["personality on Pixel 13"])
        window.on_connected(False)
        self.assertFalse(window.personality_panel.apply.isEnabled())

    def test_old_firmware_invalid_status_and_disconnect(self):
        panel = self.panel
        for status in ({}, {"personality": None}, snapshot(version=2), snapshot(active=False, version=2)):
            panel.sync(status)
            self.assertFalse(any(w.isEnabled() for w in (panel.apply, panel.stop, panel.play)))
        panel.sync(snapshot())
        panel.offline()
        self.assertFalse(any(w.isEnabled() for w in (panel.apply, panel.stop, panel.play)))
        self.assertEqual(self.commands, [])

    def test_missing_catalogue_does_not_break_other_tabs(self):
        with patch.object(type(CATALOG), "read_text", side_effect=FileNotFoundError):
            panel = PersonalityPanel()
            panel.sync(snapshot())
            panel.offline()
            self.assertIn("indisponible", panel.widget().text())
            panel.deleteLater()

    def test_only_explicit_requests_and_confirmed_state(self):
        panel = self.panel
        self.assertEqual(panel.profile.count(), 7)
        for blocked in ({"state": "Fault"}, {"reducedMode": True}, {"pwrFlt": True}, {"state": "Booting"}):
            panel.sync({**snapshot(active=False), **blocked})
            panel.apply.click()
        self.assertEqual(self.commands, [])
        panel.sync({"state": "Idle", "personality": {"version": 1, "active": False}})
        panel.apply.click()
        self.assertEqual(self.commands, ["personality on Pixel 13"])
        self.assertFalse(panel.active)
        panel.sync(snapshot())
        self.assertTrue(panel.active)
        self.assertIn("réflexion", panel.state.text())
        self.assertIn("oublié", panel.thought.text())
        self.assertIn("Pensive", panel.caption.text())
        self.assertEqual([v.value() for v in panel.meters], [57, 80, 75, 49, 32])
        panel.profile.setCurrentText("Zen")
        panel.checks[1].setChecked(True)
        panel.checks[3].setChecked(False)
        panel.sync(snapshot(scene=4))
        panel.apply.click()
        self.assertEqual(self.commands[-1], "personality set Zen 7")
        panel.sync(snapshot(profile="Zen", flags=7))
        self.assertEqual(panel.scene.count(), 30)
        panel.scene.setCurrentIndex(29)
        panel.play.click()
        panel.stop.click()
        self.assertEqual(self.commands[-2:], ["personality play 30", "personality off"])
        self.assertTrue(panel.active)
        panel.sync(snapshot(active=False))
        self.assertFalse(panel.active)
        self.assertEqual(len(self.commands), 4)

    def test_secret_selection_keeps_catalogue_number(self):
        panel = self.panel
        panel.sync(snapshot(scene=40))
        self.assertEqual(panel.scene.count(), 40)
        panel.scene.setCurrentIndex(39)
        panel.play.click()
        self.assertEqual(self.commands, ["personality play 40"])
        panel.sync(snapshot(scene=0, flags=5, asleep=True))
        self.assertNotEqual(panel.scene.currentData(), 40)
        self.assertIn("Sieste", panel.state.text())

    def test_invalid_frames_never_issue_commands(self):
        for change in (dict(levels=[1]), dict(levels=[1, 4, 5, -2, 0]), dict(levels=True),
                       dict(emotion="x"), dict(emotion=[]), dict(scene=-1), dict(scene=41),
                       dict(sides=4), dict(profile="Fake"), dict(flags=16), dict(brightness=300)):
            self.panel.sync(snapshot(**change))
            self.assertFalse(self.panel.play.isEnabled())
            self.assertFalse(self.panel.apply.isEnabled())
            self.assertTrue(self.panel.stop.isEnabled())
        self.assertEqual(self.commands, [])

    def test_all_portraits_and_hidden_tab(self):
        config = {k: pg.getConfigOption(k) for k in ("foreground", "background", "antialias")}
        self.addCleanup(pg.setConfigOptions, **config)
        self.addCleanup(self.qt.setStyleSheet, self.qt.styleSheet())
        self.addCleanup(self.qt.setPalette, self.qt.palette())
        self.addCleanup(self.qt.setStyleSheet, "")
        panel = self.panel
        panel.resize(940, 600)
        panel.show()
        self.qt.processEvents()
        self.assertFalse(panel.portrait.timer.isActive())
        for dark in (True, False):
            apply_theme(self.qt, dark=dark)
            for i, code in enumerate(panel.book["emotions"]):
                panel.sync(snapshot(emotion=code, sides=i % 4))
                panel.portrait.advance()
                self.qt.processEvents()
                self.assertFalse(panel.grab().isNull())
                self.assertTrue(panel.portrait.timer.isActive())
            self.assertEqual(panel.horizontalScrollBar().maximum(), 0)
            self.assertEqual(panel.verticalScrollBar().maximum(), 0)
        panel.hide()
        self.assertFalse(panel.portrait.timer.isActive())
        self.assertEqual(self.commands, [])


if __name__ == "__main__":
    unittest.main()
