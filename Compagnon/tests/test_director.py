"""Run with python -m unittest discover -s Compagnon/tests from the repo root."""

import json
import random
import sys
import unittest
from types import SimpleNamespace
from unittest.mock import patch

from Compagnon.build_microbit import ROOT, compact, firmware
from Compagnon.director import Director

BOOK = json.loads((ROOT / "personality.json").read_text(encoding="utf-8"))


class DirectorTests(unittest.TestCase):
    def setUp(self):
        self.actor = Director(BOOK, rng=random.Random(47))

    def test_unique_scenes_and_valid_scores(self):
        scenes = BOOK["scenes"]
        self.assertEqual(len(BOOK["profiles"]), 7)
        self.assertEqual(len(BOOK["emotions"]), 15)
        self.assertEqual(len(scenes), 40)
        self.assertEqual(len({s["title"] for s in scenes}), 40)
        self.assertEqual(len({str(s["beats"]) for s in scenes}), 40)
        self.assertEqual(sum(s["secret"] for s in scenes), 10)
        self.assertEqual({b[0] for s in scenes for b in s["beats"]}, set(BOOK["emotions"]))
        for scene in scenes:
            self.assertEqual(scene["beats"][-1][1], "0")
            for emotion, pose, duration, tone in scene["beats"]:
                self.assertIn(pose, ("0", "1", "2", "3"))
                self.assertIn(emotion, BOOK["emotions"])
                self.assertGreater(duration, BOOK["sounds"][tone][2])

    def test_entire_catalogue_at_beat_boundaries_and_single_use_audio(self):
        a = self.actor
        a.configure(False, True, True, True)
        for i, scene in enumerate(BOOK["scenes"]):
            self.assertTrue(a.play(i))
            for emotion, pose, ms, sound in scene["beats"]:
                self.assertEqual(a.emotion, emotion)
                self.assertEqual(a.wings(), (int(pose) & 1 != 0, int(pose) & 2 != 0))
                self.assertEqual(a.take_sound(), sound if sound != "silence" else None)
                self.assertIsNone(a.take_sound())
                a.advance(ms - 1)
                self.assertEqual(a.emotion, emotion)
                a.advance(1)
            self.assertIsNone(a.scene)
            self.assertEqual(a.wings(), (False, False))

    def test_automatic_selection_remembers_history_and_separates_secrets(self):
        a = self.actor
        last_rare = -9
        count = 0
        for index in range(1200):
            chosen = a.choose()
            self.assertNotIn(chosen, a.recent)
            a.play(chosen)
            if a.scene["secret"]:
                count += 1
                self.assertGreater(index - last_rare, 8)
                last_rare = index
        self.assertGreater(count, 0)
        self.assertLess(count, 90)

    def test_two_hours_for_each_profile_with_variable_steps(self):
        for profile in range(7):
            self.actor.set_profile(profile)
            start = self.actor.sequence
            slept = False
            for i in range(18000):
                self.actor.advance(267 if i % 2 else 533)
                slept |= self.actor.napping
                self.assertTrue(all(0 <= x <= 100 for x in self.actor.levels))
                self.assertTrue(0 <= self.actor.eye() <= 100)
            self.assertGreater(self.actor.sequence - start, 20)
            self.assertTrue(slept)

    def test_no_spontaneous_scenes_and_no_nap(self):
        a = self.actor
        a.configure(False, False, False, False)
        for _ in range(600):
            a.advance(4000)
            self.assertFalse(a.napping)
            self.assertIsNone(a.scene)
            s = BOOK["scenes"][a.choose()]
            self.assertFalse(s["sleep"] or s["secret"])
        self.assertFalse(a.play(39))
        self.assertTrue(a.play(0))
        self.assertIsNone(a.take_sound())

    def test_nap_recovers_and_manual_choice_wakes(self):
        a = self.actor
        a.levels[0] = 8
        a.advance(1)
        self.assertTrue(a.napping)
        self.assertLess(a.eye(), 18)
        a.play(1)
        self.assertFalse(a.napping)
        a.reset_pose()
        a.levels[0] = 4
        a.advance(1)
        a.advance(60000)
        self.assertFalse(a.napping)
        self.assertGreaterEqual(a.levels[0], 78)

    def test_changes_during_playback(self):
        a = self.actor
        a.configure(True, True, True, True)
        a.play(30)
        a.configure(True, False, False, False)
        self.assertIsNone(a.scene)
        self.assertIsNone(a.take_sound())
        a.play(2)
        a.advance(3200)
        self.assertEqual(a.beat, 2)
        self.assertEqual(a.elapsed, 100)
        a.set_profile(4)
        self.assertIsNone(a.scene)
        self.assertEqual(a.levels, BOOK["profiles"][4][1])
        for call in (lambda: a.set_profile(-1), lambda: a.play(40), lambda: a.advance(-1)):
            with self.assertRaises(ValueError):
                call()

    def test_microcontroller_and_desktop_scores_stay_synchronized(self):
        a = self.actor
        other = Director(compact(BOOK), rng=random.Random(47))
        for i in range(8000):
            for actor in (a, other):
                if i % 1130 == 0:
                    actor.set_profile((i // 1130) % 7)
                    actor.configure(True, True, True, True)
                actor.advance(145)
            self.assertEqual(
                (a.levels, a.emotion, a.wings(), a.eye(), a.take_sound(), a.recent),
                (other.levels, other.emotion, other.wings(), other.eye(), other.take_sound(), other.recent),
            )


class MicrobitTests(unittest.TestCase):
    def test_program_with_virtual_leds_speaker_buttons_and_touch(self):
        program = firmware()
        self.assertLess(len(program.encode("ascii")), 19300)
        frames = []
        sounds = []
        badges = []
        pixels = {}
        ticks = 0

        class EndOfShow(Exception):
            pass

        def sleep(ms):
            nonlocal ticks
            frames.append(dict(pixels))
            ticks += 1
            if ticks == 240:
                raise EndOfShow

        def pixel(x, y, value):
            self.assertIn(value, range(10))
            pixels[x, y] = value

        board = SimpleNamespace(
            button_a=SimpleNamespace(is_pressed=lambda: ticks in (10, 120)),
            button_b=SimpleNamespace(is_pressed=lambda: ticks in (90, 120)),
            display=SimpleNamespace(set_pixel=pixel, clear=pixels.clear, show=badges.append),
            pin_logo=SimpleNamespace(is_touched=lambda: ticks in (3, 4)),
            set_volume=lambda value: None,
            running_time=lambda: ticks * 30,
            sleep=sleep,
        )
        music = SimpleNamespace(stop=lambda: None, pitch=lambda *args, **kw: sounds.append(args))
        with patch.dict(sys.modules, microbit=board, music=music), self.assertRaises(EndOfShow):
            exec(compile(program, "main.py", "exec"), {})
        self.assertEqual(badges, ["3"])
        self.assertEqual(len(frames[1]), 25)
        self.assertFalse(frames[-1])
        self.assertTrue(sounds)
        self.assertTrue(all(hz > 0 and 0 < dt <= 40 for hz, dt in sounds))
