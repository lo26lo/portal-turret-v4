"""An animation of the Eye studio (eye_project, eye_draw; no Qt): its time once changed, its poses, its stickers, what
the eye receives of it and what goes to disk."""

import json
import math
import unittest

from tools.turret_app import eye_draw as ed
from tools.turret_app import eye_frames as ef
from tools.turret_app import eye_project as ep


def written(frame):
    """The bytes of a picture."""
    return ef.write_frame(ef.limited(frame), ef.Ramps())


class WithLibrary(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.library = ef.Library()


class ChangeTests(WithLibrary):
    def test_speed_and_part_kept(self):
        change = ep.Change(speed=2, start=1, end=3)
        self.assertEqual(change.seconds(5), 1)
        self.assertEqual([change.source(t, 5) for t in (0, .5, 1, 9)], [1, 2, 3, 3])
        self.assertEqual(ep.Change(speed=.5).seconds(5), 10)
        self.assertEqual(ep.Change(speed=.1, repeat=20).seconds(5), ep.LONGEST)
        self.assertEqual(ep.Change(start=4, end=2).seconds(5), 1 / ef.IPS)  # nothing left: one picture

    def test_backwards_there_and_back_and_again(self):
        backwards = ep.Change(reverse=True)
        self.assertEqual([backwards.source(t, 4) for t in (0, 1, 4)], [4, 3, 0])
        both = ep.Change(back=True, repeat=2)
        self.assertEqual(both.seconds(4), 16)
        self.assertEqual([both.source(t, 4) for t in (0, 3, 4, 5, 8, 11, 13)], [0, 3, 4, 3, 0, 3, 3])

    def test_where_a_moment_of_the_original_shows(self):
        for change in (ep.Change(), ep.Change(speed=3, start=.5, end=3.5), ep.Change(reverse=True, speed=.7), ep.Change(back=True)):
            start, kept = change.part(4)
            for u in (0, .3, .9):
                moment = start + u * kept
                self.assertAlmostEqual(change.source(change.shown(moment, 4), 4), moment)

    def test_mirrored_or_turned_twice_nothing_changed(self):
        for number in (4, 6, 7, 13, 22, 29, 41, 47, 52):
            item = self.library[number]
            for k in range(3, item.images, max(1, item.images // 4)):
                before = written(item.frame(k))
                twice = item.frame(k)
                for _ in range(2):
                    ep.place(twice, True, 0)
                self.assertEqual(written(twice), before, f"{number}, picture {k}")
                once = item.frame(k)
                ep.place(once, True, 0)
                self.assertAlmostEqual(once.lens.x if once.lens else 0, -(item.frame(k).lens.x if once.lens else 0))

    def test_upside_down_the_lids_change_places(self):
        frame = ed.eye(ed.Pose(y=40, tilt=10, opening=.6))
        turned = ep.Change(rotate=180).apply(ed.eye(ed.Pose(y=40, tilt=10, opening=.6)))
        self.assertAlmostEqual(turned.lens.y, -frame.lens.y)
        self.assertAlmostEqual(turned.lids.top[3], -frame.lids.bottom[3])
        self.assertAlmostEqual(turned.lids.bottom[0], -frame.lids.top[0])
        self.assertLessEqual(abs(turned.lids.rot), ep.LIDS_TURN)

    def test_colours_and_pupil(self):
        frame = ep.Change(hue=120, pupil=1.5).apply(ef.Frame(lens=ef.Lens(color=(255, 0, 0))), ep.Change(hue=120).painter())
        self.assertEqual([round(c) for c in frame.lens.color], [0, 255, 0])
        self.assertAlmostEqual(frame.lens.r, 44.6 * 1.5)
        self.assertIsNone(ep.Change().painter())
        dark = ep.Change(light=0).painter()
        for number in (3, 22, 45):
            frame = self.library[number].frame(40)
            ep.recolor(frame, dark)
            self.assertEqual(frame.iris.slits[0][0], (0, 0, 0))
        grey = ep.Change(saturation=0).painter()((200, 40, 10))
        self.assertEqual(len({round(c) for c in grey}), 1)

    def test_slow_motion_shows_pictures_between_two(self):
        item = self.library[22]
        a, b = item.frame(40), item.frame(41)
        half = ep.between(a, b, .5)
        self.assertAlmostEqual(half.lens.x, (a.lens.x + b.lens.x) / 2)
        self.assertEqual(written(ep.between(a, b, 0)), written(a))
        for number in (3, 9, 13, 20, 33):  # shapes come and go: never a picture the eye cannot take
            item = self.library[number]
            project = ep.Project(base="library", number=number, change=ep.Change(speed=.37, start=.5, end=1))
            self.assertGreater(ef.Packed(project.pack(self.library)).images, 60)


class PoseTests(WithLibrary):
    KEYS = [ep.Key(.5, ed.Pose(x=-50)), ep.Key(1.5, ed.Pose(x=50)), ep.Key(2, ed.Pose(x=0), "jump")]

    def at(self, t, loop=True):
        return ep.pose_at(self.KEYS, t, 3, loop).x

    def test_every_pose_is_reached_on_time(self):
        self.assertEqual([self.at(t) for t in (0, .5, 1, 1.5, 1.99, 2)], [-50, -50, 0, 50, 50, 0])
        self.assertAlmostEqual(self.at(2.9999), -50, delta=.1)  # back to the first one
        self.assertEqual(self.at(2.9999, loop=False), 0)

    def test_how_it_gets_there(self):
        for kind in ep.TURN:
            self.assertEqual((ep.eased(kind, 0), ep.eased(kind, 1)), (0, 1))
        self.assertGreater(max(ep.eased("spring", i / 50) for i in range(50)), 1.05)  # a little too far
        self.assertEqual(ep.eased("linear", .3), .3)

    def test_an_eye_that_lives_loops_without_a_jump(self):
        project = ep.Project(length=4, blinks=1.3, life=1)
        last, first = (project.base_frame(self.library, t) for t in (4 - 1e-6, 0))
        self.assertAlmostEqual(last.lens.x, first.lens.x, delta=7.5)  # it settles elsewhere, it does not jump
        closed = [project.base_frame(self.library, k / 60).lids for k in range(240)]
        gaps = [lids.bottom[3] - lids.top[3] for lids in closed]
        self.assertEqual(sum(a > 8 >= b for a, b in zip(gaps, gaps[1:])), 3)  # three blinks

    def test_every_face_goes_into_the_file(self):
        for name, values in ep.FACES.items():
            pose = ed.Pose(**values)
            self.assertEqual(ef.Packed(ef.pack([ed.eye(pose)], name)).images, 1, name)
            for field, (low, high, *_) in ep.POSE_RANGES.items():
                self.assertTrue(low <= getattr(pose, field) <= high, (name, field))


class StickerTests(WithLibrary):
    def test_it_comes_and_goes_with_its_bar(self):
        heart = ep.Sticker(start=1, end=3)
        strength = [heart.places(ef.Frame(), t, 5) for t in (.9, 1, 1.5, 2.95, 3.1)]
        self.assertEqual([len(places) for places in strength], [0, 1, 1, 1, 0])
        self.assertEqual([round(places[0][4], 2) for places in strength[1:4]], [0, 1, .26])
        self.assertEqual(ep.Sticker().places(ef.Frame(), 0, 5)[0][4], 1)  # from the start: no fade

    def test_copies_make_a_crown(self):
        places = ep.Sticker(x=0, y=-100, copies=4).places(ef.Frame(), 0, 1)
        self.assertEqual([(round(x), round(y)) for x, y, *_ in places], [(0, -100), (100, 0), (0, 100), (-100, 0)])

    def test_it_follows_the_gaze_or_the_lids(self):
        frame = ed.eye(ed.Pose(x=60, tilt=20))
        x, y, *_ = ep.Sticker(x=0, y=0, on="lens").places(frame, 0, 1)[0]
        self.assertAlmostEqual(x, frame.lens.x)
        self.assertAlmostEqual(y, frame.lens.y)
        self.assertAlmostEqual(ep.Sticker(on="lids").places(frame, 0, 1)[0][3], 20)
        for on, layer in (("lens", ef.ON_LENS), ("lids", ef.ON_LIDS), ("top", ef.ON_TOP)):
            picture, before = ed.eye(ed.Pose()), ed.eye(ed.Pose())
            ep.Sticker(on=on).draw(picture, 0, 1)
            self.assertEqual([i for i in range(4) if len(picture.shapes[i]) > len(before.shapes[i])], [layer])

    def test_a_text_that_passes_by_crosses_the_whole_eye(self):
        art = [(0.0, [(None, [[(-70, -20), (70, -20), (70, 20), (-70, 20)]])])]
        text = ep.Sticker("text", art=art, effect="scroll")
        half = ef.SIGHT + 70
        xs = [text.places(ef.Frame(), t / 50, 10)[0][0] for t in range(500)]
        self.assertAlmostEqual(max(xs), half, delta=3)
        self.assertAlmostEqual(min(xs), -half, delta=3)

    def test_every_sticker_with_every_movement_goes_into_the_file(self):
        square = [(0.1, [("#ff0000", [[(-50, -50), (50, -50), (50, 50), (-50, 50)]])]), (0.2, [(None, [[(0, 0), (9, 0), (9, 9)]])])]
        for i, kind in enumerate(ed.KINDS):
            for j, effect in enumerate(ep.EFFECTS):
                sticker = ep.Sticker(kind, 60, -40, 1.4, 20, .8, copies=1 + (i + j) % 5, effect=effect, art=square)
                project = ep.Project(base="blank", length=2, stickers=[sticker])
                packer = ef.Packer()
                for t in (0, .37, 1.2, 1.99):
                    frame = project.frame(self.library, t)
                    self.assertTrue(all(math.isfinite(v) for layer in frame.shapes for shape in layer
                                        for v in (shape.x, shape.y, shape.alpha, *(w for p in shape.points for w in p))))
                    packer.add(frame)
                self.assertEqual(ef.Packed(packer.file("")).images, 4, (kind, effect))

    def test_a_moving_picture_plays_at_its_own_pace(self):
        moving = ep.Sticker("picture", art=[(.1, "a"), (.3, "b")])
        self.assertEqual([moving.picture(q) for q in (0, .05, .15, .39, .45, .55)], ["a", "a", "b", "b", "a", "b"])


class PathTests(unittest.TestCase):
    """The drawings of the stickers are SVG paths."""

    @staticmethod
    def points(path):
        return [(round(x, 2) + 0, round(y, 2) + 0) for _, pieces, _ in ed.parse_path(path) for piece in pieces for x, y in piece]

    def test_a_square_written_in_several_ways(self):
        for path in ("M0 0 10 0 10 10 0 10z", "m0,0h10v10h-10Z", "M0 0H10V10H0Z", "M0 0L1e1 0l0 10-10 0z"):
            self.assertEqual(self.points(path), [(10, 0), (10, 10), (0, 10)], path)
            self.assertTrue(ed.parse_path(path)[0][2])
        self.assertEqual(len(ed.parse_path("M0 0L5 5M9 9l1 1z")), 2)

    def test_curves_that_follow_each_other(self):
        self.assertEqual(self.points("M0 0C0 5 5 5 5 0S10-5 10 0"), self.points("M0 0C0 5 5 5 5 0C5-5 10-5 10 0"))
        self.assertEqual(self.points("M0 0Q5 5 10 0T20 0"), self.points("M0 0q5 5 10 0q5-5 10 0"))

    def test_arcs(self):
        for path in ("M-5 0A5 5 0 0 1 5 0", "M-5 0a5 5 0 0110 0", "M-5 0A1 1 0 0 1 5 0"):  # the last one is too small: made larger
            (*_, top), (*_, end) = ed.parse_path(path)[0][1]
            self.assertEqual([round(v, 6) + 0 for v in (*top, *end)], [0, -5, 5, 0], path)
        self.assertEqual(self.points("M0 0A0 5 0 0 1 9 9")[-1], (9, 9))  # no radius: a straight line

    def test_mistakes(self):
        for path in ("M0 0X5", "M0 0L5", "M0 0L5 z", "M0 0a5 5 0 2 1 1 1"):
            with self.assertRaises(ValueError, msg=path):
                ed.parse_path(path)


class DiskTests(WithLibrary):
    def project(self):
        return ep.Project("Œil ému", "poses", 0, 2.5, [ep.Key(0, ed.Pose(pupil=1.2)), ep.Key(1.25, ed.Pose(x=30), "spring")],
                          False, 2.0, .3, ep.Change(hue=40, repeat=2), [ep.Sticker(copies=3, effect="orbit"), ep.Sticker(
                              "picture", text="a.png", art=[(0.0, [("#102030", [[(1.5, 2.0), (3.0, 4.0), (5.0, 1.0)]])])])])

    def test_a_project_reads_back(self):
        project = self.project()
        back = ep.Project.read(project.text())
        self.assertEqual(back, project)
        self.assertEqual(back.pack(self.library), project.pack(self.library))
        copy = project.copy()
        copy.keys[0].pose.x, copy.stickers[0].x, copy.change.hue = 9, 9, 9
        self.assertEqual(ep.Project.read(back.text()), project)  # a copy changes alone

    def test_values_out_of_range_are_brought_back(self):
        data = json.loads(self.project().text())
        data.update(length=900, unknown=1)
        data["change"]["speed"] = 1000
        data["keys"][0]["pose"]["x"] = -5000
        data["keys"][0]["ease"] = "?"
        data["stickers"][0]["copies"] = 500
        project = ep.Project.read(json.dumps(data))
        self.assertEqual((project.length, project.change.speed, project.keys[0].pose.x, project.keys[0].ease,
                          project.stickers[0].copies), (ep.LONGEST, 8, -110, "smooth", 24))

    def test_anything_else_is_refused(self):
        def changed(*path, to):
            data = json.loads(self.project().text())
            place = data
            for name in path[:-1]:
                place = place[name]
            place[path[-1]] = to
            return json.dumps(data)

        for text in ("", "{", "[]", "{}", "null", changed("format", to="other"), changed("version", to=2), changed("base", to="film"),
                     changed("change", to=3), changed("length", to=float("nan")), changed("stickers", 0, "kind", to="cat"),
                     changed("stickers", 0, "color", to="red"), changed("keys", 0, "pose", "color", to="#12"),
                     changed("stickers", 1, "art", to=[1]), changed("stickers", 1, "art", to=[[0, [["#102030", [[[0, 1e400]]]]]]]),
                     changed("stickers", 1, "art", to=[[0, [["blue", []]]]]), changed("keys", to=[4])):
            with self.assertRaises(ValueError, msg=text[:80]):
                ep.Project.read(text)
        with self.assertRaises(ValueError):
            ep.Project.read(ep.Project(base="library", number=38).text())


if __name__ == "__main__":
    unittest.main()
