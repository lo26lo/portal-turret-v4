"""The pictures of the AMOLED eye (eye_frames, eye_outline; no Qt): the eye's own clips read and written back byte for
byte, the file of an animation, and what the engine cannot take, cut or redrawn with what it can."""

import math
import struct
import unittest

from tools import eye_library
from tools.turret_app import eye_frames as ef
from tools.turret_app import eye_outline as eo


def star(points, radius=180.0, inner=90.0):
    """An outline with many points."""
    return [((radius if i % 2 else inner) * math.cos(ef.TAU * i / points),
             (radius if i % 2 else inner) * math.sin(ef.TAU * i / points)) for i in range(points)]


class LibraryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.library = ef.Library()

    def test_it_holds_what_the_firmware_is_compiled_from(self):
        self.assertTrue(eye_library.up_to_date(), "the clips changed: run python tools/eye_library.py")
        self.assertEqual([item.number for item in self.library], [*range(1, 38), *range(40, 55)])
        self.assertEqual((self.library[3].name, self.library[3].images), ("Éclats", 102))
        self.assertTrue(all(item.name and item.images >= 30 for item in self.library))

    def test_the_clips_are_written_back_byte_for_byte(self):
        ramps, bank = ef.Ramps(), self.library.bank
        ramps.list = list(self.library.ramps)
        ramps.numbers.update({ramp: i for i, ramp in enumerate(ramps.list)})
        seen = 0
        for number in range(1, ef.CLIPS + 1):
            clip = self.library[number]
            for k in range(number % 7, clip.images, 19):
                at = struct.unpack_from("<I", bank, clip.table + 4 * k)[0]
                written = ef.write_frame(clip.frame(k), ramps)
                self.assertEqual(written, bank[at:at + len(written)], f"clip {number}, picture {k}")
                seen += 1
        self.assertGreater(seen, 250)

    def test_a_picture_out_of_the_animation_is_its_first_or_its_last(self):
        for number in (5, 45):
            item, ramps = self.library[number], ef.Ramps()
            first, last = (ef.write_frame(item.frame(k), ramps) for k in (0, item.images - 1))
            self.assertEqual(ef.write_frame(item.frame(-3), ramps), first)
            self.assertEqual(ef.write_frame(item.frame(10 ** 6), ramps), last)

    def test_the_scenes_keep_their_shape_in_the_file(self):
        """Their pictures are made from seventeen settings: what the file rounds is less than a pixel."""
        for number in range(40, 55):
            scene = self.library[number]
            frames = [scene.frame(k) for k in range(0, scene.images, 37)]
            back = ef.Packed(ef.pack(frames, scene.name))
            for k, frame in enumerate(frames):
                read = back.frame(k)
                self.assertAlmostEqual(read.lens.x, frame.lens.x, delta=.02)
                self.assertAlmostEqual(read.lens.r, frame.lens.r, delta=.02)
                self.assertEqual([len(layer) for layer in read.shapes], [len(layer) for layer in frame.shapes])
                self.assertEqual(read.lids is None, frame.lids is None)
                if frame.lids is not None:
                    for side in (0, 1):
                        self.assertAlmostEqual(read.lids.height(side, .4), frame.lids.height(side, .4), delta=.2)


class FileTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.library = ef.Library()

    def test_an_animation_reads_back(self):
        frames = [self.library[22].frame(k) for k in range(60)]
        data = ef.pack(frames + frames[:10], "Cœur " * 9 + "\n", 61)
        back = ef.Packed(data)
        self.assertEqual((back.number, back.images, back.ips), (61, 70, ef.IPS))
        self.assertEqual(back.places[:10], back.places[60:])  # a picture seen again is written once
        self.assertEqual(back.name, ("Cœur " * 9)[:len(back.name)])
        self.assertLess(20, len(back.name.encode("utf-8")))
        self.assertLessEqual(len(back.name.encode("utf-8")), 23)  # a whole number of letters
        self.assertLessEqual(len(back.ramps), ef.MAX_RAMPS)
        self.assertEqual(ef.pack([back.frame(k) for k in range(70)], back.name, 61), data)
        packer = ef.Packer()
        for frame in frames:
            packer.add(frame)
        self.assertEqual(packer.size(), len(packer.file("")))

    def test_a_damaged_file_is_refused(self):
        data = ef.pack([self.library[5].frame(0)], "one")
        for at in (0, 4, 9, 13, 20, 40, len(data) // 2, len(data) - 1):
            broken = bytearray(data)
            broken[at] ^= 4
            with self.assertRaises(ValueError, msg=at):
                ef.Packed(bytes(broken))
        with self.assertRaises(ValueError):
            ef.Packed(data[:-4])
        with self.assertRaises(ValueError):
            ef.pack([], "nothing")

    def test_the_ninth_gradient_is_the_most_alike_of_the_eight(self):
        ramps = ef.Ramps()
        tones = [(30 * i, 20, 20) for i in range(8)]
        self.assertEqual([ramps.number(ef.make_ramp([(0, tone), (1, tone)])) for tone in tones], list(range(8)))
        self.assertEqual(ramps.number(ef.make_ramp([(0, (124, 24, 20)), (1, (118, 20, 20))])), 4)
        self.assertEqual(len(ramps.list), ef.MAX_RAMPS)
        self.assertEqual(ramps.number(ef.GLINT), ef.GLINT_NUMBER)

    def test_colours(self):
        for value in (0, 0x1234, 0xFFFF, 0xF81F):
            self.assertEqual(ef.to_565(ef.from_565(value)), value)
        self.assertEqual(ef.hexa(ef.rgb("#fa3c07")), "#fa3c07")
        with self.assertRaises(ValueError):
            ef.rgb("#xyzxyz")
        ramp = ef.ramp_colors(ef.make_ramp([(0, (0, 0, 0)), (1, (255, 128, 0))]))
        self.assertEqual(len(ramp), 64)
        self.assertTrue(all(a[0] < b[0] for a, b in zip(ramp, ramp[1:])))


class LimitTests(unittest.TestCase):
    """limited(): what the engine draws, whatever the picture."""

    def check(self, shapes):
        """Nothing in these shapes is beyond the engine."""
        for shape in shapes:
            self.assertLessEqual(len(shape.points), ef.MAX_POINTS)
            self.assertTrue(all(abs(v) <= ef.FAR + .01 for point in shape.points for v in point))
            if shape.kind == ef.LINE:
                self.assertLessEqual(shape.rx, ef.WIDEST)
                for p, q in zip(shape.points, shape.points[1:]):
                    self.assertLessEqual(math.dist(p, q), ef.LONGEST + .01)
        return shapes

    def test_what_fits_is_not_touched(self):
        for shape in (ef.Shape(ef.LINE, rx=4, points=[(-100, 0), (100, 30)]), ef.Shape(ef.AREA, points=star(100)),
                      ef.Shape(ef.GLOW, x=250, rx=60, ry=20), ef.Shape(ef.DISC, x=10, rx=5), ef.Shape(ef.RING, rx=100, ry=4)):
            self.assertEqual(ef.fitted(shape), [shape])
            self.assertIs(ef.fitted(shape)[0], shape)

    def test_what_is_out_of_sight_is_left_out(self):
        for shape in (ef.Shape(ef.GLOW, x=300, rx=60, ry=20), ef.Shape(ef.DISC, y=-230, rx=5), ef.Shape(ef.AREA),
                      ef.Shape(ef.LINE, rx=4, points=[(-900, 400), (900, 400)]), ef.Shape(ef.AREA, points=[(0, 0), (1, 1)]),
                      ef.Shape(ef.AREA, points=[(220, 0), (260, 0), (240, 30)])):
            self.assertEqual(ef.fitted(shape), [])

    def test_a_long_line_is_cut(self):
        pieces = self.check(ef.fitted(ef.Shape(ef.LINE, rx=4, points=[(-900, 10), (900, 10), (900, 50), (-900, 50)])))
        points = [point for piece in pieces for point in piece.points]
        self.assertEqual({y for _, y in points}, {10, 50})
        self.assertEqual((min(x for x, _ in points), max(x for x, _ in points)), (-ef.FAR, ef.FAR))
        many = [(i % 2 * 50, i / 5) for i in range(500)]
        pieces = self.check(ef.fitted(ef.Shape(ef.LINE, rx=2, points=many)))
        self.assertEqual(sum(len(piece.points) - 1 for piece in pieces), len(many) - 1)  # every segment, once
        for a, b in zip(pieces, pieces[1:]):
            self.assertEqual(a.points[-1], b.points[0])

    def test_a_wide_line_becomes_an_outline(self):
        piece, = self.check(ef.fitted(ef.Shape(ef.LINE, rx=60, points=[(-80, 0), (80, 0)])))
        self.assertEqual((piece.kind, piece.rx), (ef.AREA, 0))
        self.assertAlmostEqual(abs(eo.area(piece.points)), 160 * 60 + math.pi * 30 ** 2, delta=20)

    def test_an_outline_of_many_points_is_cut_without_losing_anything(self):
        whole = star(700)
        pieces = self.check(ef.fitted(ef.Shape(ef.AREA, points=whole)))
        self.assertGreater(len(pieces), 3)
        self.assertAlmostEqual(sum(eo.area(piece.points) for piece in pieces), eo.area(whole), delta=1)
        self.check(ef.fitted(ef.Shape(ef.AREA, points=[(900 * x, 900 * y) for x, y in star(300, 1, .9)])))

    def test_shapes_in_excess_are_dropped(self):
        frame = ef.Frame(lens=ef.Lens(r=500))
        for layer in frame.shapes:
            layer += [ef.Shape(ef.DISC, rx=3) for _ in range(90)]
        frame.shards = [(0, 0)] * 2000
        kept = ef.limited(frame)
        self.assertEqual([len(layer) for layer in kept.shapes], [90, 90, ef.MAX_SHAPES - ef.LENS_SHAPES - 180, 0])
        self.assertEqual((kept.lens.r, len(kept.shards)), (ef.LENS_SIZES[1], ef.MAX_SHARDS))
        self.assertEqual((frame.count(), frame.lens.r), (360, 500))  # the one given is as it was
        frame.lens = None
        self.assertEqual(ef.limited(frame).count(), ef.MAX_SHAPES)
        self.assertIsNone(ef.Packed(ef.pack([frame], "")).frame(0).lens)


class OutlineTests(unittest.TestCase):
    SQUARE = [(0, 0), (100, 0), (100, 100), (0, 100)]
    HOLE = [(40, 40), (60, 40), (60, 60), (40, 60)]

    def test_a_hole_is_taken_away_whichever_way_it_turns(self):
        for hole in (self.HOLE, self.HOLE[::-1]):
            self.assertAlmostEqual(eo.area(eo.with_holes(self.SQUARE, [hole])), 10000 - 400)
        self.assertEqual(eo.with_holes(self.SQUARE, []), self.SQUARE)

    def test_simplified_keeps_the_corners(self):
        dense = [(x, 0) for x in range(100)] + [(100, y) for y in range(100)] + [(x, 100) for x in range(100, 0, -1)] + [
            (0, y) for y in range(100, 0, -1)]
        self.assertEqual(sorted(eo.simplified(dense, .5)), sorted(self.SQUARE))
        self.assertEqual(eo.simplified(self.SQUARE[:3], 50), self.SQUARE[:3])

    def test_the_outline_of_a_closed_line_has_a_hole(self):
        frame = eo.wide_line([*self.SQUARE, self.SQUARE[0]], 10)
        corners = 4 * (25 - math.pi * 25 / 4)  # round outside
        self.assertAlmostEqual(abs(eo.area(frame)), 110 ** 2 - corners - 90 ** 2, delta=2)
        self.assertAlmostEqual(abs(eo.area(eo.wide_line([(5, 5), (5, 5)], 20))), math.pi * 100, delta=3)  # a dot


if __name__ == "__main__":
    unittest.main()
