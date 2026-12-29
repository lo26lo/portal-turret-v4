"""Mood tab of the PC client on fictional status data: the eye, the gauges, the commands it sends."""

import os
import unittest

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PySide6.QtWidgets import QApplication

from tools.turret_app.mood_tab import GESTURES, MoodPanel, led_hue, ring_angle

MOOD = {"profile": "grumpy", "energy": 58, "annoyance": 61, "curiosity": 25, "trust": 35, "gesture": "hesitate",
        "moves": True, "movesHour": 2, "pupil": True, "gaze": [0.73, 0.0],
        "eye": [30, 37, 255, 37, 30, 30, 30, 30, 49], "ringTop": 0, "ringReverse": False, "style": 1,
        "eyeRgb": ["260000", "260000", "ff963c", "260000", "260000", "260000", "260000", "260000", "130000"]}


class MoodPanelTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.qt = QApplication.instance() or QApplication([])

    def setUp(self):
        self.panel = MoodPanel()
        self.commands, self.saved = [], []
        self.panel.command.connect(self.commands.append)
        self.panel.save.connect(self.saved.append)
        self.addCleanup(self.panel.close)

    def test_ring_positions_follow_the_mounting(self):
        self.assertAlmostEqual(ring_angle(0, 0, False), 0.0)
        self.assertAlmostEqual(ring_angle(2, 0, False), 3.14159265 / 2, places=5)
        self.assertAlmostEqual(ring_angle(6, 0, True), 3.14159265 / 2, places=5)  # anticlockwise numbering
        self.assertAlmostEqual(ring_angle(5, 3, False), 3.14159265 / 2, places=5)  # LED 3 at the top

    def test_sync_shows_the_mood_and_the_eye(self):
        self.panel.resize(1200, 760)
        self.panel.show()
        self.panel.sync(MOOD, "Gesture")
        self.qt.processEvents()
        self.assertEqual(self.panel.bars["annoyance"].value(), 61)
        self.assertIn("hesitate", self.panel.gesture_label.text())
        self.assertIn("2 moving", self.panel.moves_label.text())
        self.assertEqual(self.panel.eye.levels[2], 255)
        # The hue of each LED at full brightness: the orange pupil, the red iris.
        self.assertEqual(self.panel.eye.hues[2].getRgb()[:3], (255, 150, 60))
        self.assertEqual(self.panel.eye.hues[0].getRgb()[:3], (255, 0, 0))
        self.assertEqual(led_hue("nonsense").getRgb()[:3], led_hue("000000").getRgb()[:3])
        self.assertFalse(self.panel.pupil_warning.isVisibleTo(self.panel))
        self.assertFalse(self.panel.grab().isNull())
        # Another LED effect: a warning and a button to choose the pupil eye.
        self.panel.sync(dict(MOOD, pupil=False), "Idle")
        self.assertTrue(self.panel.pupil_warning.isVisibleTo(self.panel))
        self.panel.pupil_button.click()
        self.assertEqual(self.saved[-1], {"LedEffect": "3"})

    def test_offline_and_old_firmware(self):
        self.panel.sync(MOOD, "Idle")
        self.panel.sync(None, "offline")
        self.assertEqual(self.panel.eye.levels, [0] * 9)
        self.assertEqual(self.panel.eye_caption.text(), "offline")
        self.panel.sync(None, "Idle")
        self.assertIn("no mood", self.panel.eye_caption.text())
        self.panel.sync(dict(MOOD, eye=[255, 7]), "Idle")  # a short list is padded
        self.assertEqual(len(self.panel.eye.levels), 9)

    def test_buttons_send_commands_and_settings(self):
        self.panel.load_settings([{"key": "MoodProfile", "value": 5}, {"key": "MoodMoves", "value": False},
                                  {"key": "MoodMaxHour", "value": 12}, {"key": "MoodHeadDeg", "value": 20},
                                  {"key": "EyeTopLed", "value": 3}, {"key": "EyeReverse", "value": True},
                                  {"key": "EyeCentre", "value": 40},
                                  {"key": "EyeFlipX", "value": False}])
        self.assertEqual(self.panel.profile.currentText(), "Diva")
        self.assertFalse(self.panel.moves.isChecked())
        self.panel.save_personality()
        self.assertEqual(self.saved[-1], {"MoodProfile": "5", "MoodMoves": "false", "MoodMaxHour": "12",
                                          "MoodHeadDeg": "20"})
        self.panel.save_mounting()
        self.assertEqual(self.saved[-1], {"EyeTopLed": "3", "EyeCentre": "40", "EyeReverse": "true",
                                          "EyeFlipX": "false"})
        self.panel.profile_chosen(2)
        self.assertEqual(self.saved[-1], {"MoodProfile": "2"})
        self.panel.style.activated.emit(3)
        self.assertEqual(self.saved[-1], {"EyeStyle": "3"})
        from PySide6.QtWidgets import QPushButton
        buttons = {b.text(): b for b in self.panel.findChildren(QPushButton)}
        buttons["Hesitate"].click()
        buttons["Reset the gauges"].click()
        buttons["4"].click()
        buttons["Free"].click()
        self.assertEqual(self.commands, ["gesture hesitate", "mood reset", "eye led 4", "eye off"])
        # A click on the right of the virtual eye, the lid slider let go at 60 %.
        self.panel.eye.resize(300, 300)
        self.panel.eye.look_at.emit(100, 0)
        self.panel.lid.setValue(60)
        self.panel.lid.sliderReleased.emit()
        self.assertEqual(self.commands[-2:], ["eye look 100 0", "eye lid 60"])
        self.assertEqual(len([n for n, _, _ in GESTURES]), 13)


if __name__ == "__main__":
    unittest.main()
