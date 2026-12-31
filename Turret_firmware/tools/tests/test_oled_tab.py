"""OLED tab of the PC client on fictional data: the mirror, the screen settings, the mood page it draws."""

import os
import unittest

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PySide6.QtWidgets import QApplication, QPushButton

from tools.turret_app.oled_tab import OledPanel, mood_text

MOOD = {"profile": "grumpy", "energy": 58, "annoyance": 61, "curiosity": 25, "trust": 35, "gesture": "",
        "face": "angry", "gaze": [0.5, 0.0]}
SETTINGS = [{"key": "Language", "value": 1}, {"key": "OledType", "value": 2}, {"key": "OledAnim", "value": False},
            {"key": "OledFlip", "value": True}, {"key": "OledContrast", "value": 120},
            {"key": "OledSleepS", "value": 0}, {"key": "OledFace", "value": True}, {"key": "OledMood", "value": 2},
            {"key": "EyeLink", "value": True}]


class OledPanelTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.qt = QApplication.instance() or QApplication([])

    def setUp(self):
        self.panel = OledPanel()
        self.commands, self.saved, self.reboots = [], [], []
        self.panel.command.connect(self.commands.append)
        self.panel.save.connect(self.saved.append)
        self.panel.reboot.connect(lambda: self.reboots.append(True))
        self.addCleanup(self.panel.close)

    def test_mood_text_like_the_firmware(self):
        self.assertEqual(mood_text(MOOD, True), ("Humeur : Grumpy", "Elle est fâchée"))
        self.assertEqual(mood_text(dict(MOOD, gesture="sulk"), False), ("Mood: Grumpy", "Gesture: sulk"))

    def test_settings_load_and_save(self):
        self.panel.load_settings(SETTINGS)
        self.assertEqual(self.panel.language.currentText(), "Français")
        self.assertEqual(self.panel.oled_type.currentIndex(), 2)
        self.assertTrue(self.panel.flip.isChecked())
        self.assertFalse(self.panel.anim.isChecked())
        self.assertEqual(self.panel.contrast.value(), 120)
        self.assertEqual(self.panel.sleep.text(), "never")
        self.assertEqual(self.panel.mood_mode.currentIndex(), 2)
        self.assertTrue(self.panel.amoled.link.isChecked())  # the AMOLED eye section is here too
        self.panel.amoled.link.click()
        self.assertEqual(self.saved[-1], {"EyeLink": "false"})
        self.panel.anim.click()
        self.assertEqual(self.saved[-1], {"OledAnim": "true"})
        self.panel.contrast.setValue(200)
        self.panel.contrast.sliderReleased.emit()
        self.assertEqual(self.saved[-1], {"OledContrast": "200"})
        self.panel.language.activated.emit(0)
        self.assertEqual(self.saved[-1], {"Language": "0"})
        buttons = {b.text(): b for b in self.panel.findChildren(QPushButton)}
        buttons["Show it on the OLED"].click()
        self.assertEqual(self.saved[-1], {"OledMood": "1"})
        self.assertEqual(self.panel.mood_mode.currentIndex(), 1)
        buttons["Reboot to apply the controller"].click()
        self.assertEqual(self.reboots, [True])
        buttons["Push"].click()
        buttons["B long"].click()
        self.assertEqual(self.commands, ["key push", "key bl"])

    def test_mirror_and_mood_page(self):
        self.panel.resize(1200, 700)
        self.panel.show()
        self.panel.set_screen({"present": True, "menu": False, "on": True, "graphic": 6, "highlight": -1,
                               "lines": ["Humeur : Grumpy", "Énergie    58 ####   "]})
        self.assertIn("normal mode", self.panel.screen_info.text())
        self.assertIn("Énergie", self.panel.screen_view.text())
        for face in ("calm", "angry", "sleepy", "curious", "nervous", "friendly"):
            self.panel.sync(dict(MOOD, face=face), "Idle")
            picture = self.panel.mood_view.render_oled()
            self.assertEqual((picture.width(), picture.height()), (128, 64))
            # The title bar is lit, the energy bar filled to 58 %.
            self.assertEqual(picture.pixelColor(127, 0).name(), "#ffffff")
            self.assertEqual(picture.pixelColor(68 + 56 * 58 // 100 - 1, 16).name(), "#ffffff")
            self.assertEqual(picture.pixelColor(68 + 56 * 58 // 100 + 1, 16).name(), "#000000")
        self.qt.processEvents()
        self.assertFalse(self.panel.grab().isNull())
        self.assertEqual(self.panel.mood_caption.text(), "Grumpy · friendly · Idle")
        self.panel.sync(None, "offline")
        self.assertEqual(self.panel.mood_caption.text(), "offline")


if __name__ == "__main__":
    unittest.main()
