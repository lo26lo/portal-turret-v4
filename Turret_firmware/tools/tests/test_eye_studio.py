"""The Eye studio tab, off screen: the project being changed, undone, saved; the mouse on the eye and on the line of time;
what goes to the eye (one made of paper) and comes back from it."""

import os
import tempfile
import unittest
from unittest import mock

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PySide6.QtCore import QPoint, QPointF, Qt
from PySide6.QtGui import QColor, QImage, QWheelEvent
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication, QDialog

from tools.tests.paper_eye import PaperEye, until
from tools.turret_app import amoled_eye, eye_paint, eye_shelf, eye_studio
from tools.turret_app import eye_draw as ed
from tools.turret_app import eye_frames as ef
from tools.turret_app import eye_project as ep
from tools.turret_app.amoled_eye import AmoledEyeBox, EyeConsole
from tools.turret_app.eye_studio import PictureDialog, StudioPanel
from tools.turret_app.eye_widgets import EyeView

LEFT = Qt.MouseButton.LeftButton


class StudioCase(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.qt = QApplication.instance() or QApplication([])
        cls.library = ef.Library()

    def setUp(self):
        for patcher in (mock.patch.object(amoled_eye, "list_serial_ports", return_value=[("COM7", "eye")]),
                        mock.patch.object(ef, "Library", return_value=self.library)):
            patcher.start()
            self.addCleanup(patcher.stop)
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.mine, self.draft = os.path.join(folder.name, "mine"), os.path.join(folder.name, "kept", "draft.eye.json")
        self.eye = AmoledEyeBox()
        self.addCleanup(self.eye.close)
        self.studio = self.opened()

    def opened(self):
        studio = StudioPanel(self.eye, self.mine, self.draft)
        studio.resize(1100, 700)
        self.addCleanup(studio.close)
        self.addCleanup(studio.timer.stop)
        return studio

    def said(self):
        return self.studio.said.text()


class ProjectTests(StudioCase):
    def test_it_starts_with_a_living_eye_then_with_its_draft(self):
        self.assertEqual(self.studio.project, eye_studio.new_eye())
        self.studio.close_work()
        self.assertFalse(os.path.exists(self.draft))  # nothing was made: nothing is kept
        self.studio.add_sticker("star")
        self.studio.close_work()
        self.assertEqual(self.opened().project, self.studio.project)
        with open(self.draft, "w", encoding="utf-8") as target:
            target.write("half a fi")
        self.assertEqual(self.opened().project, eye_studio.new_eye())

    def test_undo_and_redo(self):
        first = self.studio.project.copy()
        for value in (10, 20, 30):  # one slider moved: one step
            self.studio.eye_page.rows["x"].box.setValue(value)
        self.studio.add_sticker("heart")
        self.assertEqual((self.studio.project.keys[0].pose.x, len(self.studio.project.stickers)), (30, 1))
        self.studio.undo()
        self.assertEqual((self.studio.project.keys[0].pose.x, len(self.studio.project.stickers)), (30, 0))
        self.studio.undo()
        self.assertEqual(self.studio.project, first)
        self.assertFalse(self.studio.undo_button.isEnabled())
        self.assertEqual(self.studio.eye_page.rows["x"].value(), 0)
        self.studio.redo()
        self.studio.redo()
        self.assertEqual(len(self.studio.project.stickers), 1)
        self.assertFalse(self.studio.redo_button.isEnabled())

    def test_one_of_the_eyes_own_is_changed(self):
        self.studio.open_own(22)
        self.assertEqual((self.studio.project.base, self.studio.project.number), ("library", 22))
        self.assertEqual(self.studio.name.text(), self.library[22].name)
        seconds, page = self.studio.seconds, self.studio.change_page
        page.rows["speed"].box.setValue(.5)
        self.assertAlmostEqual(self.studio.seconds, 2 * seconds)
        page.checks["back"].click()
        self.assertAlmostEqual(self.studio.seconds, 4 * seconds)
        page.rows["rotate"].box.setValue(-30)
        page.checks["down"].click()
        self.assertEqual(self.studio.project.change.rotate, 150)
        page.sync()
        self.assertEqual((page.rows["rotate"].value(), page.checks["down"].isChecked()), (-30, True))
        page.rows["end"].box.setValue(seconds)
        self.assertEqual(self.studio.project.change.end, 0)  # till its end, whatever it is
        page.reset()
        self.assertEqual(self.studio.project.change, ep.Change())
        self.studio.eye_page.set_base("blank")
        self.assertEqual(self.studio.frame_now().iris, None)
        self.studio.eye_page.set_base("library")
        self.assertEqual(self.studio.project.number, 22)

    def test_poses(self):
        self.studio.eye_page.set_length(3)
        self.studio.seek(2)
        self.studio.add_pose()
        self.studio.eye_page.set_face("Angry")
        self.assertEqual([key.t for key in self.studio.project.keys], [0, 2])
        self.assertEqual(self.studio.project.keys[1].pose.anger, 1)
        self.studio.eye_page.set_ease("spring")
        self.studio.move_pose(1, 9)
        self.assertEqual(self.studio.project.keys[1].t, 3)  # not after the end
        self.studio.seek(3)
        self.studio.add_pose()
        self.assertEqual(len(self.studio.project.keys), 2)
        self.assertIn("already a pose", self.said())
        self.studio.remove_pose()
        self.studio.remove_pose()  # the last one stays
        self.assertEqual([key.t for key in self.studio.project.keys], [0])
        self.studio.eye_page.set_length(.5)
        self.assertEqual(self.studio.seconds, .5)

    def test_stickers(self):
        studio, page = self.studio, self.studio.stickers_page
        studio.add_sticker("text")
        self.assertEqual(studio.project.stickers[0].text, "Hello")
        page.text.setText("Aperture")
        page.text.textEdited.emit("Aperture")
        self.assertEqual(studio.project.stickers[0].title(), "Text: Aperture")
        page.around.box.setValue(150)
        page.edge.click()
        art = studio.project.stickers[0].art
        self.assertEqual(len(art[0][1]), 1)  # no dark edge any more
        page.set_text("text", " ")
        self.assertEqual(studio.project.stickers[0].art, [])
        studio.add_sticker("heart")
        page.rows["copies"].box.setValue(5)
        page.set("effect", "orbit")
        studio.double_sticker()
        self.assertEqual([s.kind for s in studio.project.stickers], ["text", "heart", "heart"])
        self.assertEqual((studio.sticker, studio.project.stickers[2].copies), (2, 5))
        studio.shift_sticker(-1)
        studio.shift_sticker(-1)
        studio.shift_sticker(-1)  # the first one already
        self.assertEqual([s.kind for s in studio.project.stickers], ["heart", "text", "heart"])
        studio.pages.setCurrentIndex(1)
        for _ in range(4):
            studio.asked("delete")
        self.assertEqual(studio.project.stickers, [])
        self.assertFalse(page.one.isVisibleTo(page))

    def test_files(self):
        self.studio.rename('A/B: "C"')
        self.studio.add_sticker("star")
        self.studio.save()
        path = os.path.join(self.mine, "A_B_ _C_.eye.json")
        self.assertEqual(os.listdir(self.mine), [os.path.basename(path)])
        self.studio.add_sticker("star")
        self.studio.save()  # the same one, again
        self.assertEqual(os.listdir(self.mine), [os.path.basename(path)])
        saved = self.studio.project.copy()
        self.studio.new()
        self.studio.rename('A/B: "C"')
        self.studio.save()  # another one of the same name: beside it
        self.assertEqual(sorted(os.listdir(self.mine)), ["A_B_ _C_ 2.eye.json", "A_B_ _C_.eye.json"])
        self.studio.open(path)
        self.assertEqual(self.studio.project, saved)
        self.studio.undo()
        self.assertEqual(self.studio.project.stickers, [])
        with open(path, "w", encoding="utf-8") as target:
            target.write("[]")
        self.studio.open(path)
        self.assertIn("not an animation", self.said())
        self.studio.shelves.sorts.setCurrentIndex(2)
        self.studio.later.all()  # the damaged one has no picture
        self.assertEqual(self.studio.shelves.list.count(), 2)
        self.studio.shelves.list.setCurrentRow(0)
        with mock.patch.object(eye_studio.QFile, "moveToTrash", return_value=True) as trash:
            self.studio.shelves.delete()
        trash.assert_called_once_with(os.path.join(self.mine, "A_B_ _C_ 2.eye.json"))
        self.studio.folder = self.draft_as_folder()
        self.studio.path = ""
        self.studio.save()
        self.assertIn("Not saved", self.said())

    def draft_as_folder(self):
        """A folder that cannot be made: a file has its name."""
        path = os.path.join(self.mine, "file")
        with open(path, "w", encoding="utf-8"):
            return path

    def test_a_picture_is_brought_in(self):
        path = os.path.join(os.path.dirname(self.mine), "red.png")
        image = QImage(80, 80, QImage.Format.Format_RGB32)
        image.fill(QColor("#c01818"))
        image.save(path)

        def chosen(dialog):
            self.assertTrue(until(self.qt, dialog.buttons.button(dialog.buttons.StandardButton.Ok).isEnabled))
            self.assertIn("1 shapes, 4 points", dialog.about.text())
            return QDialog.DialogCode.Accepted

        with mock.patch.object(PictureDialog, "exec", chosen):
            self.studio.import_picture(path)
        sticker, = self.studio.project.stickers
        self.assertEqual((sticker.kind, sticker.text, sticker.art[0][1][0][0]), ("picture", "red.png", "#c01818"))
        with mock.patch.object(PictureDialog, "exec", return_value=QDialog.DialogCode.Rejected):
            self.studio.import_picture(path)
        self.studio.import_picture(path + ".nothing")
        self.assertEqual(len(self.studio.project.stickers), 1)
        self.assertIn("red.png.nothing: ", self.said())


class MouseTests(StudioCase):
    def setUp(self):
        super().setUp()
        self.studio.show()
        self.studio.later.clear()  # the pictures of the library
        self.studio.pause()
        self.view = self.studio.view
        self.qt.processEvents()

    def place(self, x, y):
        """Pixels of the eye to those of the view."""
        return QPoint(round(self.view.width() / 2 + x * self.view.unit()), round(self.view.height() / 2 + y * self.view.unit()))

    def drag(self, widget, start, end):
        QTest.mousePress(widget, LEFT, pos=start)
        for step in (1, 2):
            QTest.mouseMove(widget, start + (end - start) * step / 2)
        QTest.mouseRelease(widget, LEFT, pos=end)

    def wheel(self, notches):
        at = QPointF(self.view.width() / 2, self.view.height() / 2)
        self.qt.sendEvent(self.view, QWheelEvent(at, self.view.mapToGlobal(at), QPoint(), QPoint(0, 120 * notches), Qt.MouseButton.NoButton,
                                                 Qt.KeyboardModifier.NoModifier, Qt.ScrollPhase.NoScrollPhase, False))

    def test_the_eye_looks_where_the_mouse_goes(self):
        steps = len(self.studio.past)
        self.drag(self.view, self.place(0, 0), self.place(60, -59))
        pose = self.studio.project.keys[0].pose
        self.assertAlmostEqual(pose.x, 50, delta=1)
        self.assertAlmostEqual(pose.y, -50, delta=1)
        self.assertEqual(len(self.studio.past), steps + 1)
        self.wheel(2)
        self.assertAlmostEqual(self.studio.project.keys[0].pose.pupil, 1.1)
        self.studio.project.change.mirror = True
        self.drag(self.view, self.place(0, 0), self.place(60, 0))
        self.assertAlmostEqual(self.studio.project.keys[0].pose.x, -50, delta=1)

    def test_a_sticker_is_caught_moved_and_made_larger(self):
        self.studio.add_sticker("heart")
        self.studio.add_sticker("star")
        self.studio.pages.setCurrentIndex(1)
        star = self.studio.project.stickers[1]
        self.drag(self.view, self.place(0, 0), self.place(-40, 30))
        heart = self.studio.project.stickers[0]
        self.assertEqual(self.studio.sticker, 0)
        self.assertAlmostEqual(heart.x, -40, delta=1)
        self.assertAlmostEqual(heart.y, 30, delta=1)
        self.assertEqual(self.studio.project.stickers[1], star)
        self.assertIsNotNone(self.view.mark)
        frame = self.view.grab().toImage()
        self.assertNotEqual(frame, (self.view.show_frame(self.view.frame), self.view.grab().toImage())[1])  # a frame around it
        self.wheel(1)
        self.assertAlmostEqual(self.studio.project.stickers[0].size, 1.08)
        QTest.keyClick(self.view, Qt.Key.Key_Delete)
        self.assertEqual([s.kind for s in self.studio.project.stickers], ["star"])
        QTest.keyClick(self.view, Qt.Key.Key_Space)
        self.assertTrue(self.studio.playing)

    def test_the_line_of_time(self):
        studio, line = self.studio, self.studio.line
        studio.add_sticker("heart")
        studio.seek(1)
        studio.add_pose()
        self.qt.processEvents()

        def at(t, y):
            return QPoint(round(line.x(t)), y)

        QTest.mousePress(line, LEFT, pos=at(3, 5))
        QTest.mouseRelease(line, LEFT, pos=at(3, 5))
        self.assertAlmostEqual(studio.time, 3, delta=.02)
        self.drag(line, at(1, 24), at(2, 24))
        self.assertAlmostEqual(studio.project.keys[1].t, 2, delta=.03)
        bar = line.TOP + 6
        self.drag(line, at(4, bar), at(2.5, bar))
        self.assertAlmostEqual(studio.project.stickers[0].end, 2.5, delta=.03)
        self.drag(line, at(0, bar), at(.5, bar))
        self.assertAlmostEqual(studio.project.stickers[0].start, .5, delta=.03)
        self.drag(line, at(1.5, bar), at(3, bar))  # as a whole, till the end and no further
        heart = studio.project.stickers[0]
        self.assertAlmostEqual(heart.start, 2, delta=.05)
        self.assertEqual((heart.end, studio.sticker, studio.pages.currentIndex()), (0, 0, 1))
        self.assertFalse(line.grab().toImage().isNull())

    def test_it_plays(self):
        self.studio.eye_page.set_length(.2)
        self.studio.seek(0)
        self.studio.play()
        seen = set()
        self.assertTrue(until(self.qt, lambda: seen.add(round(self.studio.time, 3)) or len(seen) > 5))
        self.studio.hide()
        self.assertFalse(self.studio.timer.isActive())  # nothing is drawn while another tab is shown
        self.studio.show()
        self.studio.later.clear()
        self.assertTrue(self.studio.timer.isActive())


class PictureTests(StudioCase):
    def test_everything_there_is_to_choose_draws(self):
        icons = self.studio.shelves
        for sort, count in ((0, 37), (1, 15)):
            icons.sorts.setCurrentIndex(sort)
            icons.fill()
            self.assertEqual(icons.list.count(), count)
            self.studio.later.all()
            self.assertTrue(all(not icons.list.item(i).icon().isNull() for i in range(count)))
        self.studio.eye_page.draw_faces()
        self.studio.later.all()
        self.assertTrue(all(not face.icon().isNull() for face in self.studio.eye_page.faces.values()))

    def test_the_view_shows_the_same_eye_as_the_whole_picture(self):
        """What never changes is drawn once, behind and before the rest: the view must not show it."""
        view, size = EyeView(), 472
        view.resize(size, size)
        for frame in (self.library[22].frame(60), self.library[3].frame(40), self.library[47].frame(90), ed.eye(ed.Pose(x=40))):
            view.show_frame(frame)
            shown = view.grab().toImage().convertToFormat(QImage.Format.Format_RGB32)
            whole = eye_paint.picture(frame, 466)
            scale = shown.width() / size
            for x, y in ((0, 0), (80, 20), (-120, 60), (30, -160), (0, 150), (200, 0), (-222, 0), (0, 222), (150, -150)):
                here = shown.pixelColor(round((236 + x) * scale), round((236 + y) * scale))
                there = whole.pixelColor(233 + x, 233 + y)
                self.assertTrue(all(abs(a - b) < 40 for a, b in zip(here.getRgb(), there.getRgb())), (x, y, here.name(), there.name()))


class ShelfTests(StudioCase):
    """With an eye made of paper at the end of the cable."""

    def setUp(self):
        self.paper = PaperEye()
        patcher = mock.patch.object(EyeConsole, "_open_link", side_effect=self.link)
        patcher.start()
        self.addCleanup(patcher.stop)
        super().setUp()
        self.addCleanup(self.eye.console.close)
        self.shelf = self.studio.shelf
        self.asked = []
        self.shelf.confirm = lambda text: self.asked.append(text) or True
        self.studio.eye_page.set_length(.5)
        self.studio.show()
        self.studio.later.clear()

    def link(self, port):
        if self.paper.unplugged:
            raise OSError("no such port")
        return self.paper

    def until(self, condition, seconds=10.0):
        self.assertTrue(until(self.qt, condition, seconds), (self.said(), self.paper.typed[-5:], self.shelf.status.text()))

    def connect(self):
        self.shelf.connect_button.click()
        self.until(lambda: self.shelf.known is not None or self.paper.older)

    def test_shown_kept_played_replaced_and_deleted(self):
        self.assertFalse(self.shelf.show_button.isEnabled())
        self.connect()
        self.assertFalse(self.shelf.keeps.isVisible())
        self.shelf.show_button.click()
        self.until(lambda: self.paper.shown is not None and "shows it" in self.said())
        self.assertEqual((self.paper.shown.images, self.paper.shown.name), (30, "My animation"))
        self.assertEqual(self.paper.shown.data, self.studio.project.pack(self.library))
        self.shelf.keep_button.click()  # already there: only to be kept
        self.until(lambda: self.shelf.kept)
        self.assertEqual(self.shelf.kept, [(60, 30, len(self.paper.shown.data), "My animation")])
        self.assertEqual(sum(line.startswith("atelier recevoir") for line in self.paper.typed), 1)
        self.assertEqual(self.shelf.place.currentData(), 60)  # the same name: kept instead of it next time
        self.studio.add_sticker("heart")
        before = self.paper.shown.data
        self.shelf.keep_button.click()
        self.until(lambda: self.paper.kept[60] != before)
        self.until(lambda: not self.eye.console.busy() and self.shelf.kept[0][2] == len(self.paper.kept[60]))
        self.assertEqual(list(self.paper.kept), [60])
        self.shelf.place.setCurrentIndex(self.shelf.place.findData(13))
        self.shelf.keep()
        self.until(lambda: [one[0] for one in self.shelf.kept] == [13, 60])
        self.assertIn("2.1 MB free", self.shelf.room.text())
        self.shelf.list.setCurrentRow(1)
        play, delete = self.shelf.buttons
        play.click()
        self.until(lambda: self.paper.typed[-1] == "boucle 60")
        self.shelf.back.click()
        self.until(lambda: self.paper.typed[-1] == "auto")
        delete.click()
        self.until(lambda: [one[0] for one in self.shelf.kept] == [13])
        self.assertIn("My animation", self.asked[0])

    def test_it_never_takes_the_place_of_another_one_unasked(self):
        frames = [ed.eye(ed.Pose())]
        self.paper.kept = {60: ef.pack(frames, "Hello"), 61: ef.pack(frames, "My animation"), 62: ef.pack(frames, "Veille")}
        before = dict(self.paper.kept)
        place = self.shelf.place

        def keep(*numbers):
            self.shelf.keep_button.click()
            self.until(lambda: sorted(one[0] for one in self.shelf.kept) == list(numbers) and not self.eye.console.busy())

        self.connect()
        self.assertEqual(place.currentText(), "New, number 63")  # a name nobody chose does not tell which one it is
        keep(60, 61, 62, 63)
        self.assertEqual(place.currentData(), 63)
        self.studio.open_own(1)  # "Veille" too, and nobody chose that either
        self.assertEqual(place.currentText(), "New, number 64")
        self.studio.undo()       # the first one is back, with its number
        self.assertEqual(place.currentData(), 63)
        self.studio.redo()
        place.activated.emit(place.findData(61))  # chosen by hand: it stays chosen
        self.shelf.ask()
        self.until(lambda: self.shelf.coming is None and not self.shelf.answer.isActive())
        self.assertEqual(place.currentData(), 61)
        self.assertEqual(self.asked, [])
        self.shelf.confirm = lambda text: self.asked.append(text)  # no
        self.shelf.keep()
        self.assertIn("“My animation” under number 61", self.asked[0])
        self.assertEqual((self.shelf.wanted, {n: self.paper.kept[n] for n in before}), ("", before))
        self.studio.new()
        self.studio.name.setText("Hello")
        self.studio.rename("Hello")
        self.shelf.show_places()
        self.assertEqual(place.currentData(), 60)  # as after a restart: the name somebody chose tells
        self.shelf.keep_button.click()
        self.until(lambda: self.paper.kept[60] != before[60])
        self.assertEqual(len(self.asked), 1)

    def test_a_long_name_and_another_animation_right_after(self):
        self.connect()
        self.studio.rename("Éclats de rire à répétition, le soir")
        self.shelf.keep_button.click()
        self.studio.new()  # at once: it is the first one that is kept
        self.until(lambda: self.shelf.kept)
        self.assertEqual(self.shelf.kept[0][::3], (60, "Éclats de rire à rép"))  # 23 bytes
        self.assertEqual(self.shelf.place.currentText(), "New, number 61")
        self.studio.undo()
        self.assertEqual(self.shelf.place.currentData(), 60)
        self.assertEqual(ef.eye_name("a" * 22 + " b"), "a" * 22)

    def test_live(self):
        self.connect()
        self.studio.pause()
        self.shelf.live.click()
        self.until(lambda: self.paper.shown is not None)
        self.assertEqual(self.paper.shown.images, 1)  # paused: the picture on the screen
        first = self.paper.shown.data
        self.studio.eye_page.set_face("Angry")
        self.until(lambda: self.paper.shown.data != first)
        self.studio.play()
        self.until(lambda: self.paper.shown.images == 30)
        self.assertTrue(all(line.startswith("atelier direct") for line in self.paper.typed if line.startswith("atelier ")))
        self.shelf.to_normal()
        self.assertFalse(self.shelf.live.isChecked())

    def test_what_goes_wrong_is_said(self):
        self.connect()
        self.paper.damage = True
        self.shelf.show_button.click()
        self.until(lambda: "damaged on its way" in self.said())
        self.assertEqual(self.shelf.on_eye, -1)  # so that it is sent again
        self.paper.kept[7] = b"OEIL" + bytes(2 << 20)
        with mock.patch.object(ef, "Packed", side_effect=lambda data: mock.Mock(data=data, images=1)):
            self.shelf.keep_button.click()
            self.until(lambda: "not enough room" in self.said() or "keeps it" in self.said())
        with mock.patch.object(eye_shelf, "MOST", 2000):
            self.studio.add_sticker("star")
            self.shelf.show_button.click()
            self.until(lambda: "Too much for the eye" in self.said())
            self.assertIn("too much", self.shelf.size.text())
        self.paper.unplugged = True
        self.until(lambda: self.shelf.status.text() == "The eye is not connected.")
        self.assertTrue(self.shelf.connect_button.isVisible())
        self.assertFalse(self.shelf.show_button.isEnabled())

    def test_an_eye_with_an_older_firmware(self):
        self.paper.older = True
        self.shelf.answer.setInterval(50)
        self.shelf.connect_button.click()
        self.until(lambda: self.shelf.known is False)
        self.assertIn("flash its new firmware", self.shelf.status.text())
        self.assertFalse(self.shelf.show_button.isEnabled())


if __name__ == "__main__":
    unittest.main()
