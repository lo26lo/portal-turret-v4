import os
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

from PySide6.QtCore import QSettings, Qt
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication, QScrollArea

from Compagnon.atelier import PersonalityPanel
from Compagnon.sounds import RATE, Speaker, synthesize


class ScreenTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = QApplication.instance() or QApplication([])
        cls.app.setStyle("Fusion")

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.settings = QSettings(str(Path(tmp.name) / "prefs.ini"), QSettings.IniFormat)
        self.output = Mock()
        self.w = PersonalityPanel(self.settings, self.output)
        self.addCleanup(self.w.close)
        self.w.resize(1060, 724)
        self.w.show()
        self.app.processEvents()

    def test_library_search_keyboard_launch_and_secret_visibility(self):
        w = self.w
        self.assertEqual(w.library.count(), 40)
        w.tabs.setCurrentIndex(1)
        self.assertFalse(w.timer.isActive())
        w.category.setCurrentIndex(2)
        self.assertEqual(w.library.count(), 10)
        w.search.setText("décollé")
        self.assertEqual(w.library.count(), 1)
        w.library.setFocus()
        QTest.keyClick(w.library, Qt.Key_Return)
        self.assertEqual(w.tabs.currentIndex(), 0)
        self.assertEqual(w.actor.scene["title"], "La tentative numéro 42")
        w.checks[3].setChecked(False)
        self.assertIsNone(w.actor.scene)
        self.assertEqual(w.pick.count(), 30)
        self.assertFalse(w.start.isEnabled())
        w.search.setText("introuvable")
        self.assertIsNone(w.library.currentItem())
        self.assertFalse(w.start.isEnabled())

    def test_pause_resume_and_hide_close_the_audio_device(self):
        w = self.w
        w.checks[1].setChecked(True)
        w.perform(0)
        self.output.play.assert_called_with("question")
        w.pause.click()
        self.assertFalse(w.timer.isActive())
        self.output.close.assert_called()
        w.pause.click()
        self.assertTrue(w.timer.isActive())
        w.hide()
        self.assertFalse(w.timer.isActive())

    def test_settings_restore_only_local_preferences(self):
        w = self.w
        w.profiles.setCurrentIndex(5)
        w.checks[0].setChecked(False)
        w.checks[2].setChecked(False)
        w.perform(3)
        other = PersonalityPanel(self.settings, Mock())
        self.addCleanup(other.close)
        self.assertEqual(other.profiles.currentText(), "Chaos")
        self.assertFalse(other.actor.allow_nap or other.actor.automatic)
        self.assertIsNone(other.actor.scene)
        self.assertEqual(sorted(self.settings.allKeys()), ["audio", "auto", "nap", "profile", "secrets"])

    def test_all_emotions_render_and_meters_follow(self):
        w = self.w
        seen = set()
        for index, scene in enumerate(w.book["scenes"]):
            w.perform(index)
            w.timer.stop()
            for emotion, _, ms, _ in scene["beats"]:
                w.step(ms // 2)
                if emotion not in seen:
                    self.assertFalse(w.stage.grab().isNull())
                    seen.add(emotion)
                self.assertEqual(w.mood.text(), w.book["emotions"][emotion][0])
                self.assertEqual([bar.value() for bar, _ in w.meters], w.actor.levels)
                w.step(ms - ms // 2)
        self.assertEqual(len(seen), 15)

    def test_controls_remain_reachable_in_small_windows(self):
        w = self.w
        for width, height in ((1060, 724), (810, 600), (530, 400)):
            w.resize(width, height)
            self.app.processEvents()
            scroll = w.findChild(QScrollArea)
            self.assertLessEqual(w.width(), width)
            self.assertGreaterEqual(w.stage.height(), 185)
            scroll.ensureWidgetVisible(w.checks[-1])
            self.app.processEvents()
            pos = w.checks[-1].mapTo(scroll.viewport(), w.checks[-1].rect().center())
            self.assertTrue(scroll.viewport().rect().contains(pos))

    def test_sound_device_error_preserves_animation(self):
        self.output.open.return_value = False
        self.w.checks[1].setChecked(True)
        self.assertFalse(self.w.actor.sound)
        self.assertTrue(self.w.message.isVisible())
        self.assertTrue(self.w.timer.isActive())

    def test_microphone_and_speaker_not_needed_for_waveforms(self):
        pcm = synthesize(300, 1200, 300)
        self.assertEqual(len(pcm), RATE * 2 * 3 // 10)
        self.assertEqual(pcm[:2], b"\x00\x00")
        self.assertEqual(pcm[-2:], b"\x00\x00")
        speaker = Speaker(self.w.book)
        source = speaker._stream()
        next(source)
        speaker.play("sol")
        self.assertNotEqual(source.send(360), bytes(720))
        speaker.stop()
        self.assertEqual(source.send(100), bytes(200))
        speaker.close()
