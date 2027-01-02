"""Texts and pictures turned into the outlines the AMOLED eye draws (eye_import)."""

import math
import os
import struct
import tempfile
import unittest

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PySide6.QtCore import QPointF, QRectF, Qt
from PySide6.QtGui import QColor, QFontDatabase, QImage, QLinearGradient, QPainter, QPainterPath
from PySide6.QtWidgets import QApplication

from tools.turret_app import eye_import as ei
from tools.turret_app import eye_outline as eo

FONTS = ("C:/Windows/Fonts/arial.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/Library/Fonts/Arial.ttf")


def filled(outline, x, y):
    return ei.polygon(outline).containsPoint(QPointF(x, y), Qt.FillRule.WindingFill)


def size(shapes):
    """What these outlines cover, their holes taken away."""
    return sum(abs(eo.area(points)) for points in shapes)


def picture(width, height, ground, draw):
    """An image drawn by draw(painter)."""
    image = QImage(width, height, QImage.Format.Format_ARGB32)
    image.fill(QColor(ground))
    painter = QPainter(image)
    painter.setRenderHint(QPainter.RenderHint.Antialiasing)
    painter.setPen(Qt.PenStyle.NoPen)
    draw(painter)
    painter.end()
    return image


def ring(painter):
    """A red disc of 120 pixels with a hole of 40."""
    path = QPainterPath()
    path.addEllipse(QPointF(200, 200), 120, 120)
    path.addEllipse(QPointF(200, 200), 40, 40)
    painter.fillPath(path, QColor("#d02010"))


def gif(pictures, side, colors):
    """An animated GIF of four colours, [(hundredths of a second, rows of colour numbers)]: Qt reads them but writes none."""
    out = b"GIF89a" + struct.pack("<2H3B", side, side, 0xF1, 0, 0) + bytes(v for color in colors for v in color)
    for delay, rows in pictures:
        codes = []
        for i, pixel in enumerate(p for row in rows for p in row):
            codes += [4, pixel] if i % 2 == 0 else [pixel]  # forgets everything every other pixel: codes stay 3 bits long
        bits = sum(code << 3 * i for i, code in enumerate([*codes, 5]))
        data = bits.to_bytes(3 * (len(codes) + 1) // 8 + 1, "little")
        out += b"\x21\xF9\x04" + struct.pack("<BHB", 0, delay, 0) + b"\0\x2C" + struct.pack("<4HB", 0, 0, side, side, 0) + b"\x02"
        out += b"".join(bytes([len(data[i:i + 255])]) + data[i:i + 255] for i in range(0, len(data), 255)) + b"\0"
    return out + b"\x3B"


class ImportTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.qt = QApplication.instance() or QApplication([])
        folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(folder.cleanup)
        cls.folder = folder.name

    def saved(self, image, name="picture.png"):
        path = os.path.join(self.folder, name)
        if isinstance(image, bytes):
            with open(path, "wb") as target:
                target.write(image)
        else:
            self.assertTrue(image.save(path))
        return path

    def art(self, image, name="picture.png", **options):
        return list(ei.picture_art(ei.read_pictures(self.saved(image, name)), **options))

    # ---- outlines
    def test_what_is_inside_a_hole_is_filled_again(self):
        shapes = ei.nested([[(r * math.cos(a / 20 * math.pi), r * math.sin(a / 20 * math.pi)) for a in range(40)]
                            for r in (30, 100, 60)])
        self.assertEqual(len(shapes), 2)
        where = [[filled(shape, x, 0) for shape in shapes].count(True) for x in (0, 45, 80, 120)]
        self.assertEqual(where, [1, 0, 1, 0])

    def test_curves_have_no_facets(self):
        path = QPainterPath()
        path.addEllipse(QPointF(0, 0), 50, 50)
        for gap in (.1, .02):
            shape, = ei.outlines(path, gap)
            self.assertAlmostEqual(size([shape]), math.pi * 2500, delta=2 * math.pi * 50 * gap)
        self.assertLess(len(ei.outlines(path, .1)[0]), 80)

    # ---- texts
    def font(self):
        for path in FONTS:
            number = QFontDatabase.addApplicationFont(path) if os.path.exists(path) else -1
            if number >= 0:
                self.addCleanup(QFontDatabase.removeApplicationFont, number)
                return QFontDatabase.applicationFontFamilies(number)[0]
        self.skipTest("no known font on this computer")

    def test_letters_and_their_dark_edge(self):
        family = self.font()
        (_, layers), = ei.text_art("O", family, bold=False)
        (edge, around), (tone, letter) = layers
        self.assertEqual((edge, tone), (ei.EDGE, None))  # None: the colour of the sticker
        self.assertEqual(len(letter), 1)
        self.assertFalse(filled(letter[0], 0, 0))  # its hole
        self.assertGreater(size(around), size(letter) * 1.5)
        (_, layers), = ei.text_art("Oi!", family, edge=False)
        self.assertEqual([color for color, _ in layers], [None])
        self.assertEqual(len(layers[0][1]), 5)  # the O, two pieces of the i, two of the !
        xs = [x for points in layers[0][1] for x, _ in points]
        self.assertAlmostEqual(min(xs), -max(xs), delta=6)  # in the middle
        self.assertEqual(ei.text_art("  ", family), [(0.0, [])])

    def test_around_the_eye_and_on_two_lines(self):
        family = self.font()
        (_, layers), = ei.text_art("ABC ABC", family, edge=False, radius=150)
        points = [point for shape in layers[0][1] for point in shape]
        far = [math.hypot(x, y) for x, y in points]
        self.assertTrue(110 < min(far) < 150 < max(far) < 190, (min(far), max(far)))
        self.assertLess(min(y for _, y in points), -150)  # its middle at the top
        (_, layers), = ei.text_art("A\nA", family, edge=False)
        first, second = ([y for _, y in shape] for shape in layers[0][1])
        self.assertGreater(abs(sum(first) / len(first) - sum(second) / len(second)), 40)

    # ---- pictures
    def test_a_drawing_keeps_its_patches_and_its_holes(self):
        (seconds, layers), = self.art(picture(400, 400, "#ffffff", ring), colors=4)
        self.assertEqual(seconds, 0)
        self.assertEqual([color for color, _ in layers], ["#ffffff", "#d02010"])  # no colour for the blended edges
        scale = ei.SIDE / 400
        red, = layers[1][1]
        self.assertAlmostEqual(size([red]), math.pi * (120 ** 2 - 40 ** 2) * scale ** 2, delta=60)
        self.assertEqual([filled(red, x * scale, 0) for x in (0, 80, 130)], [False, True, False])
        self.assertEqual(ei.weight([(0, layers)])[0], 2)

    def test_without_its_background(self):
        image = picture(400, 400, "#ffffff", ring)
        (_, layers), = self.art(image, colors=4, remove_background=True)
        self.assertEqual({color for color, _ in layers}, {"#ffffff", "#d02010"})  # what the ring holds stays
        where = [any(filled(points, x, 0) for _, shapes in layers for points in shapes) for x in (0, 48, 110)]
        self.assertEqual(where, [True, True, False])

    def test_what_is_clear_in_a_picture_stays_clear(self):
        (_, layers), = self.art(picture(400, 200, "#00000000", lambda p: p.fillRect(QRectF(0, 0, 200, 200), QColor("#10c040"))))
        self.assertEqual([color for color, _ in layers], ["#10c040"])
        points = layers[0][1][0]
        self.assertAlmostEqual(max(x for x, _ in points), 0, delta=.6)
        self.assertAlmostEqual(min(x for x, _ in points), -ei.SIDE / 2, delta=.6)
        with self.assertRaisesRegex(ValueError, "empty"):
            self.art(picture(50, 50, "#00000000", lambda p: None))

    def test_a_photo_becomes_a_poster(self):
        def shades(painter):
            gradient = QLinearGradient(0, 0, 300, 220)
            gradient.setColorAt(0, QColor("#102060"))
            gradient.setColorAt(1, QColor("#ffe0a0"))
            painter.fillRect(QRectF(0, 0, 300, 220), gradient)

        (_, layers), = self.art(picture(300, 220, "#000000", shades), colors=5, detail="Simple")
        shapes, points = ei.weight([(0, layers)])
        self.assertEqual(len(layers), 5)
        self.assertTrue(5 <= shapes <= 20 and points < 1500, (shapes, points))

    def test_an_animated_gif(self):
        side = 16
        rows = [[[1 if (x < 6) == first and 4 <= y < 12 and (x < 6 or x > 9) else 0 for x in range(side)] for y in range(side)]
                for first in (True, False)]
        data = gif([(10, rows[0]), (30, rows[1])], side, [(255, 255, 255), (20, 60, 200), (0, 0, 0), (0, 0, 0)])
        art = self.art(data, "moving.gif", colors=3, remove_background=True)
        self.assertEqual([seconds for seconds, _ in art], [.1, .3])
        middles = []
        for _, layers in art:
            self.assertEqual([color for color, _ in layers], ["#143cc8"])
            points, = layers[0][1]
            middles.append(sum(x for x, _ in points) / len(points))
            self.assertLessEqual(len(points), 12)  # a square, its corners hardly softened
        self.assertTrue(middles[0] < -50 < 50 < middles[1], middles)

    def test_what_is_not_a_picture(self):
        for name, data in (("a.png", b"not a picture"), ("empty.gif", b"")):
            with self.assertRaises(ValueError):
                ei.read_pictures(self.saved(data, name))
        with self.assertRaises(ValueError):
            ei.read_pictures(os.path.join(self.folder, "nowhere.png"))


if __name__ == "__main__":
    unittest.main()
