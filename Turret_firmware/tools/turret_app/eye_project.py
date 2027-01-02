"""An animation of the Eye studio (no Qt here): where its pictures come from, how they are
changed, and the stickers laid on them.

    base      an animation of the eye ("library", number), poses made by hand ("poses"),
              or nothing at all ("blank": text and pictures on a dark eye)
    change    speed, part kept, direction, mirror, turn, colours, size of the pupil
    stickers  hearts, stars, texts, pictures... with their place, time and movement

Project.frame(t) gives the picture at t seconds, Project.pack() the file for the eye.
Saved as JSON (*.eye.json): readable, and complete (the outlines of the texts and of the
pictures are in it).
"""

import colorsys
import functools
import json
import math
from dataclasses import asdict, dataclass, field, fields, replace

try:
    from . import eye_draw as ed
    from . import eye_frames as ef
except ImportError:  # run as a script from tools/turret_app
    import eye_draw as ed  # type: ignore
    import eye_frames as ef  # type: ignore

FORMAT = "portal-eye-animation"
SUFFIX = ".eye.json"
NAMELESS = "My animation"  # until it is given a name
LONGEST = 60.0    # seconds
LIDS_TURN = .9    # the eye draws its lids column by column: 52 degrees at most (vecto.h: VOLETS_MAX)
TURN = {"smooth": "Smooth", "linear": "Steady", "spring": "Spring", "jump": "Jump"}
LAYERS = {"top": "On everything", "lids": "On the lids", "lens": "With the gaze, behind the lids"}
EFFECTS = {"none": "Still", "pulse": "Heartbeat", "float": "Floating", "twinkle": "Twinkling", "pop": "Pops up",
           "swing": "Swinging", "spin": "Spinning", "orbit": "Around the eye", "rise": "Rising", "fall": "Falling",
           "scroll": "Passing by", "shake": "Shaking", "flash": "Flashing"}
CROWDS = ("rise", "fall", "orbit", "scroll")  # their copies follow each other; the others make a crown around the eye

# What the sliders allow: lowest, highest, decimals, title.
POSE_RANGES = {
    "x": (-110, 110, 0, "Look left / right"), "y": (-100, 100, 0, "Look up / down"),
    "pupil": (.3, 2, 2, "Pupil size"), "opening": (0, 1.6, 2, "Lids open"), "blink": (0, 1, 2, "Lids closed"),
    "tilt": (-40, 40, 0, "Head tilt"), "squint": (0, 1, 2, "Suspicious"), "droop": (-1, 1, 2, "Tired"),
    "anger": (0, 1, 2, "Angry"), "laugh": (0, 1, 2, "Laughing"), "joy": (0, 1, 2, "Laugh harder"), "sad": (0, 1, 2, "Sad"),
    "light": (0, 1, 2, "Light"), "charge": (0, 1, 2, "White hot"), "beam": (0, 1, 2, "Bright side"),
    "beam_at": (-2, 2, 2, "Bright side, turns"), "turn": (-360, 360, 0, "Iris turned"), "awake": (0, 1, 2, "Awake"),
}
FACES = {
    "Neutral": {}, "Surprised": dict(opening=1.42, pupil=.67, y=-15, charge=.33),
    "Suspicious": dict(squint=1, tilt=-13, pupil=.79, x=39, y=2), "Angry": dict(anger=1, pupil=.71, y=21, charge=.14, tilt=-2),
    "Laughing": dict(laugh=1, opening=.09, joy=.5, y=-8), "Bored": dict(droop=1, opening=.37, pupil=.76, y=26, tilt=5),
    "Sad": dict(sad=.91, opening=.67, pupil=1.15, x=-21, y=35, tilt=8),
    "In love": dict(pupil=1.3, opening=1.04, y=-12, tilt=6, color="#ff2866", slits="#ff2866"),
    "Shy": dict(x=-49, y=47, tilt=13, opening=.47, droop=.56, pupil=1.12),
    "Amazed": dict(pupil=1.48, opening=1.24, x=18, y=-19, tilt=-8), "Asleep": dict(blink=1, droop=.7, y=40, tilt=7, light=.4),
    "Closed": dict(blink=1, pupil=.78), "At rest": dict(awake=0),
}


def gate(t, a, b, c, d):
    """Up from a to b, down from c to d."""
    return ef.smooth(a, b, t) * (1 - ef.smooth(c, d, t))


def scatter(i):
    """A number from 0 to 1, always the same for i."""
    value = math.sin(i * 86.381 + 107.33) * 7417.315
    return value - math.floor(value)


def eased(kind, u):
    if kind == "linear":
        return u
    if kind == "jump":
        return float(u >= 1)
    if kind == "spring":  # goes a little too far, comes back
        return 1 - math.exp(-6.5 * u) * math.cos(9.4 * u) * (1 - u) if u < 1 else 1.0
    return u * u * (3 - 2 * u)


# ------------------------------------------------------------------ the changes
@dataclass(slots=True)
class Change:
    speed: float = 1.0
    start: float = 0.0        # seconds of the original
    end: float = 0.0          # 0: its end
    reverse: bool = False
    back: bool = False        # there and back
    repeat: int = 1
    mirror: bool = False
    rotate: float = 0.0       # degrees, clockwise
    hue: float = 0.0          # degrees
    saturation: float = 1.0
    light: float = 1.0
    pupil: float = 1.0

    def part(self, length):
        """What is kept of an original of `length` seconds: (start, seconds)."""
        end = min(self.end, length) if self.end > 0 else length
        start = max(0.0, min(self.start, end - 1 / ef.IPS))
        return start, max(1 / ef.IPS, end - start)

    def seconds(self, length):
        return min(LONGEST, self.part(length)[1] / self.speed * (2 if self.back else 1) * self.repeat)

    def source(self, t, length):
        """The moment of the original shown at t."""
        start, kept = self.part(length)
        once = kept / self.speed
        u = t % (once * (2 if self.back else 1)) if self.repeat > 1 else t
        u = min(u, 2 * once - u) if self.back else min(u, once)
        u = max(0.0, u) * self.speed
        return start + (kept - u if self.reverse else u)

    def shown(self, t, length):
        """When the moment t of the original shows for the first time."""
        start, kept = self.part(length)
        u = min(kept, max(0.0, t - start))
        return (kept - u if self.reverse else u) / self.speed

    def painter(self):
        """The change of the colours, or None."""
        if not self.hue and self.saturation == 1 and self.light == 1:
            return None
        seen = {}

        def paint(color):
            if color not in seen:
                h, s, v = colorsys.rgb_to_hsv(*(c / 255 for c in color))
                r, g, b = colorsys.hsv_to_rgb((h + self.hue / 360) % 1, min(1, s * self.saturation), min(1, v * self.light))
                seen[color] = (r * 255, g * 255, b * 255)
            return seen[color]
        return paint

    def apply(self, frame, paint=None):
        if self.mirror or self.rotate:
            place(frame, self.mirror, math.radians(self.rotate))
        if self.pupil != 1 and frame.lens is not None:
            frame.lens.r = min(120.0, max(2.0, frame.lens.r * self.pupil))
        if paint is not None:
            recolor(frame, paint)
        return frame


def recolor(frame, paint):
    """Every colour of a picture through `paint` (not the shards, whose sixteen tints are in the eye)."""
    if frame.iris is not None:
        frame.iris.glow = paint(frame.iris.glow)
        frame.iris.slits = [(paint(slit[0]), *slit[1:]) for slit in frame.iris.slits]
    if frame.lens is not None:
        frame.lens.color, frame.lens.bright = paint(frame.lens.color), paint(frame.lens.bright)
    if frame.lids is not None:
        frame.lids.color = paint(frame.lids.color)
        if isinstance(frame.lids, ef.FreeLids):
            frame.lids.graze_color = paint(frame.lids.graze_color)
    for layer in frame.shapes:
        for shape in layer:
            if shape.kind == ef.SHADED:
                if shape.ramp != ef.GLINT:
                    shape.ramp = painted_ramp(shape.ramp, paint)
            elif shape.kind != ef.BACKDROP:
                shape.color = paint(shape.color)


@functools.lru_cache(maxsize=64)
def painted_ramp(ramp, paint):
    return ef.make_ramp([((i + .5) / 64, paint(color)) for i, color in enumerate(ef.ramp_colors(ramp))])


def place(frame, mirror, angle):
    """The picture flipped left to right, then turned around its centre."""
    side, c, s = -1 if mirror else 1, math.cos(angle), math.sin(angle)

    def to(x, y):
        return side * x * c - y * s, side * x * s + y * c

    for part in (frame.iris, frame.lens):
        if part is not None:
            part.x, part.y = to(part.x, part.y)
            part.rot = side * part.rot + angle
    if mirror and frame.iris is not None and len(frame.iris.slits) == 30:
        frame.iris.slits = [frame.iris.slits[-i % 30] for i in range(30)]
    lids = frame.lids
    if lids is not None:
        lids.rot = math.remainder(side * lids.rot + angle, ef.TAU)
        if isinstance(lids, ef.FreeLids):
            lids.slope, lids.light_x, lids.graze_x = side * lids.slope, side * lids.light_x, side * lids.graze_x
        if abs(lids.rot) > math.pi / 2:  # upside down: the upper lid takes the place of the lower one
            lids.rot = math.remainder(lids.rot + math.pi, ef.TAU)
            lids.top, lids.bottom = tuple(-v for v in lids.bottom), tuple(-v for v in lids.top)
            if isinstance(lids, ef.FreeLids):
                lids.light_x, lids.graze_x, lids.graze_y = -lids.light_x, -lids.graze_x, -lids.graze_y
                lids.graze = lids.graze[::-1]
        lids.rot = min(LIDS_TURN, max(-LIDS_TURN, lids.rot))
    for layer in frame.shapes:
        for shape in layer:
            shape.x, shape.y = to(shape.x, shape.y)
            shape.rot = side * shape.rot + angle
            shape.points = [to(x, y) for x, y in shape.points]
            if shape.axis:
                shape.axis = (*to(*shape.axis[:2]), *to(*shape.axis[2:]))
    shards, turn = [], round(angle / ef.TAU * 256)
    for where, what in frame.shards:
        x, y = to((where & 4095) / 8 - ef.CENTER, ((where >> 12) & 4095) / 8 - ef.CENTER)
        x, y = ef.half_up((x + ef.CENTER) * 8), ef.half_up((y + ef.CENTER) * 8)
        if 0 <= x <= 4095 and 0 <= y <= 4095:
            first, second = (side * (what & 255) + turn) & 255, (side * ((what >> 16) & 255) + turn) & 255
            shards.append((x | y << 12 | where & 0xFF000000, first | what & 0xFF00FF00 | second << 16))
    frame.shards = shards


def between(a, b, t):
    """The picture between two that follow each other: slow motion stays smooth."""
    def number(u, v):
        return u + (v - u) * t

    def angle(u, v):
        return u + math.remainder(v - u, ef.TAU) * t

    def part(u, v, angles=("rot",)):
        if u is None or v is None or type(u) is not type(v):
            return u if t < .5 else v
        values = {}
        for f in fields(u):
            p, q = getattr(u, f.name), getattr(v, f.name)
            if f.name in angles:
                values[f.name] = angle(p, q)
            elif isinstance(p, float):
                values[f.name] = number(p, q)
            elif isinstance(p, tuple) and len(p) == len(q):
                values[f.name] = tuple(number(m, n) for m, n in zip(p, q))
        return replace(u, **values)

    out = replace(a, iris=part(a.iris, b.iris), lens=part(a.lens, b.lens), lids=part(a.lids, b.lids))
    if a.iris is not None and b.iris is not None:
        count = max(len(a.iris.slits), len(b.iris.slits))
        first, second = (slits * (count // len(slits)) for slits in (a.iris.slits, b.iris.slits))
        out.iris.slits = [(ef.mix(p[0], q[0], t), *(number(m, n) for m, n in zip(p[1:], q[1:]))) for p, q in zip(first, second)]
    out.shapes = []
    for first, second in zip(a.shapes, b.shapes):
        if len(first) == len(second) and all(alike(p, q) for p, q in zip(first, second)):
            layer = []
            for p, q in zip(first, second):
                shape = part(p, q)
                shape.points = [(number(x, u), number(y, v)) for (x, y), (u, v) in zip(p.points, q.points)]
                layer.append(shape)
            out.shapes.append(layer)
        else:
            out.shapes.append(first if t < .5 else second)
    out.shards = a.shards if t < .5 else b.shards
    return out


def alike(p, q):
    return (p.kind == q.kind and p.add == q.add and p.profile == q.profile and p.ramp == q.ramp
            and len(p.points) == len(q.points))


# ------------------------------------------------------------------ the poses
@dataclass(slots=True)
class Key:
    """A pose, when it is reached, and how."""

    t: float = 0.0
    pose: ed.Pose = field(default_factory=ed.Pose)
    ease: str = "smooth"


def pose_at(keys, t, length, loop):
    """The pose at t; `loop`: after the last one, back to the first at the end."""
    if t <= keys[0].t:
        return keys[0].pose
    following = keys[1:] + ([replace(keys[0], t=length)] if loop and length > keys[-1].t + .01 else [])
    for a, b in zip(keys, following):
        if t < b.t:
            return ed.blend_poses(a.pose, b.pose, eased(b.ease, (t - a.t) / max(1e-6, b.t - a.t)))
    return following[-1].pose if following else keys[-1].pose


def alive(pose, t, length, blinks, life):
    """Blinks every `blinks` seconds (0: none) and small movements (life, 0 to 1); loops without a jump."""
    values = {}
    if blinks > 0:
        count = max(1, round(length / blinks))
        for i in range(count):
            at = (i + .5 + .3 * (scatter(i) - .5)) * length / count - .12
            values["blink"] = max(values.get("blink", pose.blink), gate(t, at, at + .079, at + .116, at + .247))
    if life > 0:
        def wave(turns, shift):
            return math.sin(ef.TAU * (max(1, round(turns * length)) * t / length + shift))
        jump = math.floor(t / length * max(1, round(length * 1.3)))  # the eye settles a little aside, now and then
        values["x"] = pose.x + life * (2.2 * wave(.31, 0) + 1.3 * wave(.83, .3) + 7 * (scatter(jump) - .5))
        values["y"] = pose.y + life * (1.8 * wave(.27, .5) + 1.1 * wave(.71, .1) + 5 * (scatter(jump + 40) - .5))
        values["pupil"] = pose.pupil * (1 + life * .025 * wave(.45, .2))
    return replace(pose, **values) if values else pose


# ------------------------------------------------------------------ the stickers
@dataclass(slots=True)
class Sticker:
    kind: str = "heart"
    x: float = 0.0
    y: float = 0.0
    size: float = 1.0
    angle: float = 0.0
    opacity: float = 1.0
    color: str = "#ff3a76"
    start: float = 0.0      # seconds; end 0: till the end
    end: float = 0.0
    effect: str = "none"
    speed: float = 1.0
    copies: int = 1
    on: str = "top"
    text: str = ""          # what a text says, the file name of a picture
    font: str = ""          # of a text: its family, then bold, with a dark edge, written around the eye at this radius
    bold: bool = True
    edge: bool = True
    around: float = 0.0
    art: list = field(default_factory=list)  # their outlines: [(seconds, [(colour or None, [points])])]

    def title(self):
        name = ed.KINDS[self.kind].title
        return f"{name}: {self.text}" if self.text else name

    def places(self, frame, t, length):
        """Where its copies are at t seconds of an animation of `length`: [(x, y, size, angle, strength)]."""
        end = self.end if 0 < self.end < length else length
        if not self.start <= t <= end:
            return []
        q = t - self.start
        fade = ef.smooth(0, .15, q) if self.start > 0 else 1.0
        if end < length:
            fade = min(fade, ef.smooth(0, .15, end - t))
        x0, y0, turn = 0.0, 0.0, 0.0
        if self.on == "lens" and frame.lens is not None:
            x0, y0, turn = frame.lens.x, frame.lens.y, math.degrees(frame.lens.rot)
        elif self.on == "lids" and frame.lids is not None:
            turn = math.degrees(frame.lids.rot)
        out = []
        for i in range(max(1, self.copies)):
            x, y, size, angle, alpha = self.moved(i, q * self.speed, (end - t) * self.speed)
            x, y = turned(x, y, turn)
            out.append((x0 + x, y0 + y, self.size * size, self.angle + angle + turn, self.opacity * fade * alpha))
        return out

    def draw(self, frame, t, length):
        places = self.places(frame, t, length)
        if not places:
            return
        pen = ed.Pen(frame, ef.ON_LENS if self.on == "lens" else ef.ON_LIDS if self.on == "lids" else ef.ON_TOP)
        color, draw = ef.rgb(self.color), ed.KINDS[self.kind].draw
        art = self.picture((t - self.start) * self.speed) if draw is None and self.art else None
        for x, y, size, angle, alpha in places:
            with pen.at(x, y, size, angle, alpha):
                if draw is not None:
                    draw(pen, color, t)
                elif art is not None:
                    ed.draw_art(pen, art, color)

    def reach(self):
        """Half its width and half its height, size 1."""
        points = [p for _, art in self.art[:1] for _, outlines in art for points in outlines for p in points]
        if not points:
            return REACHES.get(self.kind, (50.0, 50.0))
        return max(abs(x) for x, _ in points), max(abs(y) for _, y in points)

    def picture(self, q):
        """The picture of a GIF at q seconds."""
        total = sum(seconds for seconds, _ in self.art)
        if len(self.art) > 1 and total > 0:
            q %= total
            for seconds, art in self.art:
                if q < seconds:
                    return art
                q -= seconds
        return self.art[0][1]

    def moved(self, i, q, left):
        """Copy i at q seconds: x, y, size, turn, strength."""
        x, y, n, kind = self.x, self.y, max(1, self.copies), self.effect
        if n > 1 and kind not in CROWDS:
            x, y = turned(x, y, 360 * i / n)
        if kind == "pulse":
            u = (q + .13 * i) % .9
            return x, y, 1 + .17 * (math.exp(-((u - .2) / .075) ** 2) + .6 * math.exp(-((u - .45) / .08) ** 2)), 0, 1
        if kind == "float":
            return x + 4 * math.sin(1.7 * q + 2.1 * i), y + 7 * math.sin(2.3 * q + 1.3 * i), 1, 3 * math.sin(1.3 * q + i), 1
        if kind == "twinkle":
            a = .5 + .5 * math.sin(6 * q + 12.4 * i)
            return x, y, .35 + .65 * a, 10 * math.sin(3 * q + i), .4 + .6 * a
        if kind == "pop":
            u = min(1.0, max(0.0, q - .06 * i) / .5)
            return x, y, max(.001, eased("spring", u) * ef.smooth(0, .18, left)), 0, 1
        if kind == "swing":
            return x, y, 1, 14 * math.sin(4.2 * q + .7 * i), 1
        if kind == "spin":
            return x, y, 1, 150 * q, 1
        if kind == "orbit":
            return (*turned(x, y or (-120 if not x else 0), 360 * (i / n + q / 3)), 1, 0, 1)
        if kind in ("rise", "fall"):
            u = (q / 1.7 + i / n + .37 * (scatter(i) - .5) * (n > 1)) % 1
            aside = 130 * (scatter(i + 7) - .5) if n > 1 else 0
            if kind == "rise":
                return x + aside + 8 * math.sin(6 * u + i), y - 125 * u, .6 + .5 * u, 12 * math.sin(4 * u + i), gate(u, 0, .18, .6, 1)
            return x + aside, y + 30 * u + 120 * u * u, 1, 10 * math.sin(5 * u + i), gate(u, 0, .1, .75, 1)
        if kind == "scroll":  # from the right to the left, like a strip of paper
            wide, high = self.reach()
            turn = math.radians(self.angle)
            half = ef.SIGHT + self.size * (wide * abs(math.cos(turn)) + high * abs(math.sin(turn)))
            return half * (1 - 2 * ((q * 120 / (2 * half) + i / n) % 1)), y, 1, 0, 1
        if kind == "shake":
            return x + 3.5 * math.sin(47 * q), y + 3.5 * math.cos(39 * q), 1, 2 * math.sin(33 * q), 1
        if kind == "flash":
            return x, y, 1, 0, float((q * 2.5 + .5 * (i % 2)) % 1 < .55)
        return x, y, 1, 0, 1


REACHES = {"cheeks": (165.0, 30.0), "radar": (186.0, 186.0), "pulse": (175.0, 70.0), "target": (64.0, 64.0),
           "glow": (70.0, 70.0), "dot": (20.0, 20.0), "sleep": (30.0, 30.0), "fly": (36.0, 40.0)}


def turned(x, y, degrees):
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    return x * c - y * s, x * s + y * c


# ------------------------------------------------------------------ the whole animation
@dataclass(slots=True)
class Project:
    name: str = NAMELESS
    base: str = "poses"       # "library", "poses" or "blank"
    number: int = 0           # of the library
    length: float = 3.0       # seconds, of poses and blank
    keys: list = field(default_factory=lambda: [Key()])
    loop: bool = True         # back to the first pose at the end
    blinks: float = 0.0
    life: float = 0.0
    change: Change = field(default_factory=Change)
    stickers: list = field(default_factory=list)

    def copy(self):
        """To keep it as it is now; the outlines of texts and pictures, never changed in place, are shared."""
        return replace(self, keys=[replace(key, pose=replace(key.pose)) for key in self.keys], change=replace(self.change),
                       stickers=[replace(sticker) for sticker in self.stickers])

    def original(self, library):
        """Seconds of the base, before the changes."""
        return library[self.number].images / ef.IPS if self.base == "library" else self.length

    def seconds(self, library):
        return self.change.seconds(self.original(library))

    def images(self, library):
        return max(1, round(self.seconds(library) * ef.IPS))

    def base_frame(self, library, t):
        if self.base == "blank":
            return ef.Frame()
        if self.base == "library":
            item, at = library[self.number], max(0.0, t * ef.IPS)
            k = math.floor(at + 1e-6)
            part = at - k
            if part < .02 or k + 1 >= item.images:
                return item.frame(k)
            return between(item.frame(k), item.frame(k + 1), part)
        pose = pose_at(self.keys, t, self.length, self.loop)
        return ed.eye(alive(pose, t, self.length, self.blinks, self.life))

    def frame(self, library, t, paint=...):
        """The picture at t seconds. `paint`: self.change.painter(), kept by who asks for many."""
        frame = self.base_frame(library, self.change.source(t, self.original(library)))
        self.change.apply(frame, self.change.painter() if paint is ... else paint)
        seconds = self.seconds(library)
        for sticker in self.stickers:
            sticker.draw(frame, t, seconds)
        return frame

    def frames(self, library):
        """Every picture, sixty per second."""
        paint = self.change.painter()
        for k in range(self.images(library)):
            yield self.frame(library, k / ef.IPS, paint)

    def pack(self, library, number=0):
        """The file the eye plays."""
        return ef.pack(self.frames(library), self.name, number)

    # ---- on disk
    def text(self):
        data = {"format": FORMAT, "version": 1, **asdict(self)}
        return json.dumps(data, ensure_ascii=False, separators=(",", ":"))

    @classmethod
    def read(cls, text):
        """A project from its text; ValueError if it is not one."""
        try:
            data = json.loads(text)
            if data["format"] != FORMAT or data["version"] != 1:
                raise ValueError("another format")
            project = filled(cls, data)
            project.keys = [filled(Key, key) for key in data.get("keys", [])] or [Key()]
            for key, source in zip(project.keys, data.get("keys", [])):
                key.pose = filled(ed.Pose, source.get("pose", {}))
            project.keys.sort(key=lambda key: key.t)
            project.change = filled(Change, data.get("change", {}))
            project.stickers = [filled(Sticker, sticker) for sticker in data.get("stickers", [])]
            project.check()
        except (KeyError, TypeError, AttributeError) as error:
            raise ValueError(f"not an animation of the Eye studio ({error})") from None
        return project

    def check(self):
        """Values within what the rest of the program expects."""
        if self.base not in ("library", "poses", "blank") or (self.base == "library" and not in_library(self.number)):
            raise ValueError(f"unknown base: {self.base} {self.number}")
        self.length = min(LONGEST, max(.1, self.length))
        change = self.change
        change.speed = min(8.0, max(.1, change.speed))
        change.repeat = min(20, max(1, int(change.repeat)))
        for key in self.keys:
            key.ease = key.ease if key.ease in TURN else "smooth"
            for name, (low, high, *_) in POSE_RANGES.items():
                setattr(key.pose, name, min(high, max(low, float(getattr(key.pose, name)))))
            for name in ed.COLORS:
                ef.rgb(getattr(key.pose, name))
        for sticker in self.stickers:
            if sticker.kind not in ed.KINDS or sticker.effect not in EFFECTS or sticker.on not in LAYERS:
                raise ValueError(f"unknown sticker: {sticker.kind}, {sticker.effect}, {sticker.on}")
            sticker.copies = min(24, max(1, int(sticker.copies)))
            ef.rgb(sticker.color)
            sticker.art = [(float(seconds), [(color, [[(float(x), float(y)) for x, y in points] for points in outlines])
                                             for color, outlines in art]) for seconds, art in sticker.art]
            for seconds, art in sticker.art:
                for color, outlines in art:
                    ef.rgb(color or sticker.color)
                    if not math.isfinite(seconds + sum(x + y for points in outlines for x, y in points)):
                        raise ValueError("a place that is not a number")


def in_library(number):
    return 1 <= number <= ef.CLIPS or ef.SCENE0 <= number < ef.SCENE0 + 15


def filled(cls, data):
    """A dataclass from a dictionary: known names only, each of the kind of its default value."""
    blank, values = cls(), {}
    for f in fields(cls):
        if f.name not in data:
            continue
        usual, value = getattr(blank, f.name), data[f.name]
        if isinstance(usual, bool):
            values[f.name] = bool(value)
        elif isinstance(usual, (int, float)):
            number = float(value)
            if not math.isfinite(number):
                raise ValueError(f"{f.name}: {value}")
            values[f.name] = type(usual)(number)
        elif isinstance(usual, str):
            values[f.name] = str(value)
        elif isinstance(usual, list):
            values[f.name] = list(value)
    return cls(**values)
