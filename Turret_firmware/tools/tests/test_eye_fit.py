"""The dialog that turns the picture of the AMOLED eye and fits it to its hole (eye_fit), with an eye made of paper."""

import os
import time
import unittest
from unittest import mock

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PySide6.QtCore import QPoint, Qt
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication, QLabel

from tools.tests.paper_eye import PaperEye, until
from tools.turret_app import amoled_eye
from tools.turret_app.amoled_eye import AmoledEyeBox, EyeConsole
from tools.turret_app.eye_fit import TURNS, EyeFit, room

LEFT = Qt.MouseButton.LeftButton


class FitTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.qt = QApplication.instance() or QApplication([])

    def setUp(self):
        self.paper, pause = PaperEye(), time.sleep
        for patcher in (mock.patch.object(amoled_eye, "list_serial_ports", return_value=[("COM7", "eye")]),
                        mock.patch.object(EyeConsole, "_open_link", side_effect=self.link),
                        mock.patch.object(time, "sleep", side_effect=lambda seconds: pause(min(seconds, .02)))):  # before it tries again
            patcher.start()
            self.addCleanup(patcher.stop)
        self.eye = AmoledEyeBox()
        self.addCleanup(self.eye.close)
        self.addCleanup(self.eye.console.close)
        self.eye.live.setChecked(False)
        self.fit = EyeFit(self.eye)
        self.addCleanup(self.fit.close)

    def link(self, port):
        if self.paper.unplugged:
            raise OSError("no such port")
        return self.paper

    def until(self, condition):
        self.assertTrue(until(self.qt, condition), (self.fit.state.text(), self.fit.value, self.paper.typed[-5:]))

    def shown(self):
        """The dialog, once the eye has said what it has."""
        self.fit.show()
        self.until(lambda: self.fit.known)

    def test_it_starts_from_what_the_eye_has(self):
        self.paper.fit = (94.5, 2.0, -1.5)
        self.assertFalse(self.fit.view.isEnabled())
        self.shown()  # the console opens by itself
        self.assertEqual(self.fit.value, (94.5, 2.0, -1.5))
        self.assertEqual((self.fit.size.value(), self.fit.x.value(), self.fit.y.value()), (94.5, 2, -1.5))
        self.assertTrue(self.fit.view.isEnabled() and self.fit.x.isEnabled())
        self.assertEqual(self.paper.typed, ["tourner", "cadre"])
        self.assertFalse(self.fit.view.grab().toImage().isNull())

    def test_keys_mouse_wheel_and_numbers(self):
        self.shown()
        view = self.fit.view
        self.assertFalse(self.fit.x.isEnabled())  # the whole screen: no room to move
        for key in (Qt.Key.Key_Minus,) * 10 + (Qt.Key.Key_Left,) * 3 + (Qt.Key.Key_Down,):
            QTest.keyClick(view, key)
        self.assertEqual(self.fit.value, (95, -1.5, .5))
        QTest.mousePress(view, LEFT, pos=QPoint(100, 100))
        for i in range(30):
            QTest.mouseMove(view, QPoint(100 + i // 10, 100))
        QTest.mouseRelease(view, LEFT, pos=QPoint(103, 100))
        self.assertAlmostEqual(self.fit.value[1], -1.5 + 2 / view.unit(), delta=.1)
        self.fit.size.box.setValue(90)
        self.until(lambda: self.paper.fit == self.fit.value)
        self.assertEqual(self.fit.value[0], 90)
        # Every change is not sent: the eye draws its ring again for each.
        self.assertLess(len(self.paper.typed), 12)
        self.fit.whole.click()
        self.until(lambda: self.paper.fit == (100, 0, 0))

    def test_it_turns_by_quarters(self):
        self.paper.turned, self.paper.fit = 90, (94.0, 3.0, -1.0)
        self.assertFalse(any(one.isEnabled() for one in self.fit.turns.buttons()))
        self.shown()
        self.assertEqual([self.fit.turns.button(angle).isChecked() for angle in TURNS], [False, True, False, False])
        QTest.mouseClick(self.fit.turns.button(180), LEFT)
        self.until(lambda: self.paper.turned == 180 and self.fit.value == (94, -1, -3))  # the same place in the hole
        self.assertEqual(self.fit.turns.checkedId(), 180)
        self.assertIn("keeps it", self.fit.state.text())
        QTest.mouseClick(self.fit.turns.button(0), LEFT)
        self.until(lambda: self.paper.turned == 0 and self.fit.value == (94, 1, 3))
        self.assertEqual(self.paper.typed, ["tourner", "cadre", "tourner 180", "tourner 0"])

    def test_a_warning_stands_with_the_rotation(self):
        self.shown()
        said = self.fit.warning
        self.assertTrue(said.isVisible() and said.text().startswith("Warning: turn the mount"))
        self.assertGreater(said.y(), self.fit.turns.button(90).geometry().bottom())
        for width in (900, self.fit.minimumWidth()):  # no text is cut, in a narrow window either
            self.fit.resize(width, 200)
            self.qt.processEvents()
            self.assertEqual(self.fit.width(), width)
            for text in self.fit.findChildren(QLabel):
                self.assertTrue(not text.wordWrap() or text.height() >= text.heightForWidth(text.width()), (width, text.text()))

    def test_a_place_just_changed_is_turned_too(self):
        self.shown()
        self.fit.put(90, 2, 0)
        self.fit.put(90, 4, 0)  # too soon after the other: not sent yet
        QTest.mouseClick(self.fit.turns.button(90), LEFT)
        self.until(lambda: self.paper.turned == 90 and self.fit.value == (90, 0, -4))
        self.assertEqual(self.paper.fit, (90, 0, -4))

    def test_turned_by_hand_in_the_console(self):
        self.shown()
        self.eye.send("tourner 270")
        self.until(lambda: self.fit.turns.checkedId() == 270)

    def test_the_picture_stays_on_the_screen(self):
        self.shown()
        self.fit.put(70, 500, -500)
        self.assertEqual(self.fit.value, (70, room(70), -room(70)))
        self.fit.put(20, 0, 0)
        self.assertEqual(self.fit.value, (60, 0, 0))
        self.fit.put(130, 5, 5)
        self.assertEqual(self.fit.value, (100, 0, 0))
        for size in range(600, 1001):  # the rule of the eye (ecran.cpp: cadrer)
            self.assertTrue(room(size / 10) == 0 or room(size / 10) + 2.135 * size / 10 <= 212.9 + 1e-9, size)

    def test_the_eye_says_when_it_keeps_it(self):
        self.shown()
        self.fit.put(92, 1, 1)
        self.assertIn("will keep it", self.fit.state.text())
        self.until(lambda: self.paper.fit == (92, 1, 1))
        self.eye.console.line.emit("CADRE MEMORISE")
        self.assertIn("keeps it", self.fit.state.text())
        self.eye.console.line.emit("Echec sauvegarde cadre")
        self.assertIn("could not keep it", self.fit.state.text())

    def test_an_eye_with_an_older_firmware(self):
        self.paper.older = True
        self.fit.answer.setInterval(50)
        self.fit.show()
        self.until(lambda: self.fit.known is False)
        self.assertIn("flash its new firmware", self.fit.state.text())
        self.assertFalse(self.fit.size.isEnabled() or self.fit.turns.button(90).isEnabled())

    def test_the_cable_goes_and_comes_back(self):
        self.shown()
        self.paper.unplugged = True
        self.until(lambda: self.fit.known is None)
        self.assertIn("not connected", self.fit.state.text())
        self.assertFalse(self.fit.size.isEnabled())
        self.paper.fit, self.paper.unplugged = (88.0, 0.0, 3.0), False
        self.until(lambda: self.fit.known)
        self.assertEqual(self.fit.value, (88, 0, 3))

    def test_opened_from_the_box_its_answers_stay_out_of_the_console(self):
        self.eye.set_connected(True)
        self.eye.open_fit()
        self.addCleanup(self.eye.fit.close)
        self.until(lambda: self.eye.fit.known)
        first = self.eye.fit
        self.assertNotIn("CADRE", self.eye.output.toPlainText())
        self.assertNotIn("TOURNE", self.eye.output.toPlainText())
        first.close()
        self.eye.send("cadre")  # typed by hand: shown
        self.until(lambda: "CADRE 100.0 0.0 0.0" in self.eye.output.toPlainText())
        self.eye.open_fit()
        self.assertIs(self.eye.fit, first)
        self.assertTrue(first.isVisible())


if __name__ == "__main__":
    unittest.main()
