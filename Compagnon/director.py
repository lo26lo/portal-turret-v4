"""Small event loop shared by the desktop and the standalone MicroPython display.

Time is elapsed milliseconds. No wall clock, transport, pins or desktop imports.
The host calls advance() and reads the pose. A cue can be consumed exactly once.
"""

import random


class Director:
    def __init__(self, book, profile=1, rng=None):
        self.book = book
        self.rng = rng if rng is not None else random
        self.automatic = True
        self.sound = False
        self.allow_nap = True
        self.secrets = True
        self.recent = []
        self.secret_wait = 0
        self.sequence = 0
        self.set_profile(profile)

    def set_profile(self, index):
        if not 0 <= index < len(self.book["profiles"]):
            raise ValueError("unknown profile")
        self.profile = index
        self.levels = list(self.book["profiles"][index][1])
        self.meter_ms = 0
        self.reset_pose()
        self.wait_ms = 3500

    def reset_pose(self):
        self.scene = None
        self.beat = 0
        self.elapsed = 0
        self.napping = False
        self.cue = None
        self.pose = "0"
        self.emotion = "C"
        self.blink_at = self.rng.randrange(2300, 5400)
        self.wait_ms = self._pause()

    def configure(self, automatic, sound, nap, secrets):
        self.automatic = automatic
        self.sound = sound
        self.allow_nap = nap
        self.secrets = secrets
        if not sound:
            self.cue = None
        if (not nap and self.napping) or (self.scene is not None and not secrets and self.scene["secret"]):
            self.reset_pose()

    def _pause(self):
        gap = self.book["profiles"][self.profile][2]
        # Restless, impatient companions leave shorter pauses.
        scale = 95 + self.levels[3] // 3 - self.levels[4] // 2
        return gap * 10 * scale + self.rng.randrange(0, 4000)

    def _change(self, index, delta):
        self.levels[index] = min(100, max(0, self.levels[index] + delta))

    def _weight(self, scene):
        energy, mood, curiosity, patience, boredom = self.levels
        primary = scene["beats"][0][0]
        favorite = primary in self.book["profiles"][self.profile][3]
        weight = 12 if favorite else 2
        if primary in "AF":
            weight += (200 - mood - patience) // 12
        if primary in "JVR":
            weight += (energy + mood) // 18
        if primary in "MQP":
            weight += (curiosity + boredom) // 16
        if primary in "THLDC":
            weight += (100 - energy + patience) // 17
        if scene["sleep"] and energy < 30:
            weight += 28
        return weight

    def choose(self):
        rare = self.secrets and not self.secret_wait and self.rng.randrange(32) == 0
        choices = []
        total = 0
        for i, scene in enumerate(self.book["scenes"]):
            if i in self.recent or scene["secret"] != rare:
                continue
            if scene["sleep"] and not self.allow_nap:
                continue
            total += self._weight(scene)
            choices.append((i, total))
        ticket = self.rng.randrange(total)
        for i, limit in choices:
            if ticket < limit:
                return i

    def play(self, index):
        if not 0 <= index < len(self.book["scenes"]):
            raise ValueError("unknown scene")
        scene = self.book["scenes"][index]
        if scene["secret"] and not self.secrets:
            return False
        self.recent = (self.recent + [index])[-5:]
        self.secret_wait = 8 if scene["secret"] else max(0, self.secret_wait - 1)
        self.napping = False
        self.scene = scene
        self.beat = 0
        self.sequence += 1
        self._change(0, 6 if scene["sleep"] else -4)
        self._change(1, -6 if scene["beats"][0][0] in "FTA" else 3)
        self._change(2, -7)
        self._change(3, 4 if self.levels[4] > 40 else -4)
        self._change(4, -30)
        self._step()
        return True

    def _step(self):
        self.elapsed = 0
        self.emotion, self.pose, self.duration, sound = self.scene["beats"][self.beat]
        self.cue = sound if self.sound and sound != "silence" else None

    def take_sound(self):
        cue = self.cue
        self.cue = None
        return cue

    def _life(self):
        base = self.book["profiles"][self.profile][1]
        self._change(0, 7 if self.napping else -1)
        self._change(1, 1 if self.levels[1] < base[1] else -int(self.levels[1] > base[1]))
        self._change(2, 1 + base[2] // 40)
        self._change(3, -2 if self.levels[4] > 60 else 1)
        self._change(4, -4 if self.napping else 3)
        if not self.allow_nap and self.levels[0] < 12:
            self._change(0, 18)

    def advance(self, ms):
        if ms < 0:
            raise ValueError("negative time")
        self.elapsed += ms
        self.meter_ms += ms
        while self.meter_ms >= 5000:
            self.meter_ms -= 5000
            self._life()
        if self.scene is not None:
            while self.elapsed >= self.duration:
                left = self.elapsed - self.duration
                self.beat += 1
                if self.beat == len(self.scene["beats"]):
                    self.reset_pose()
                    break
                self._step()
                self.elapsed = left
            return
        if self.napping:
            if self.levels[0] >= 78:
                self.reset_pose()
            return
        if self.allow_nap and self.levels[0] <= 10:
            self.napping = True
            self.emotion = "D"
            self.pose = "0"
            self.elapsed = 0
            return
        if self.elapsed > self.blink_at + 200:
            self.blink_at = self.elapsed + self.rng.randrange(2600, 6700)
        if self.automatic and self.elapsed >= self.wait_ms:
            self.play(self.choose())
        elif self.levels[0] < 26:
            self.emotion = "D"
        elif self.levels[4] > 67:
            self.emotion = "A" if self.levels[3] < 45 else "Q"
        else:
            self.emotion = "C" if self.levels[1] > 44 else "P"

    def eye(self):
        # Scale 0..100, triangular breathing with occasional irregular blinks.
        _, _, period, floor = self.book["emotions"][self.emotion]
        phase = (self.elapsed % period) * 200 // period
        intensity = floor + (100 - abs(phase - 100)) * (100 - floor) // 100
        if self.napping:
            return intensity // 6
        if self.scene is None:
            distance = abs(self.elapsed - self.blink_at)
            if distance < 110:
                return intensity * distance // 110
        elif self.emotion == "M" and self.elapsed % 1300 // 185 in (1, 3):
            return intensity // 4
        return intensity

    def wings(self):
        return (self.pose in "13", self.pose in "23")
