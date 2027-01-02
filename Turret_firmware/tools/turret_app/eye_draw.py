"""Draws new pictures for the AMOLED eye (no Qt here): a Pen that adds shapes to a Frame, the
eye itself from a Pose (gaze, lids, mood, light, colours), and the stickers laid on it.

The poses and most stickers are those of the eye's own clips (Eye_firmware/Sources/
vectoriel.js: rayons, lens, ceramic, gem, drop, sign...), with the same settings.
"""

import functools
import math
import re
from contextlib import contextmanager
from dataclasses import dataclass, fields

try:
    from . import eye_frames as ef
except ImportError:  # run as a script from tools/turret_app
    import eye_frames as ef  # type: ignore

TOLERANCE = 0.12  # pixels between a curve and the broken line that stands for it
RED, RING_RED, HOT = ef.rgb("#ff2515"), ef.rgb("#ff2016"), ef.rgb("#ff4719")
WHITE, INK, ICE = ef.rgb("#fffdf0"), ef.rgb("#101625"), ef.rgb("#c1f9ff")
BLACK, SNOW = (0, 0, 0), (255, 255, 255)
LID = ef.rgb("#f4f4ef")


# ------------------------------------------------------------------ paths
TOKEN = re.compile(r"[a-zA-Z]|[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?")
FLAG = re.compile(r"[\s,]*([01])")


def _tokens(text):
    """Commands and numbers of an SVG path; the two flags of an arc may touch what follows them."""
    at, command, count, out = 0, "", 0, []
    while at < len(text):
        if command in "aA" and command and count % 7 in (3, 4):
            found = FLAG.match(text, at)
            if not found:
                raise ValueError("arc without its flags")
            out.append(float(found[1]))
            at, count = found.end(), count + 1
            continue
        found = TOKEN.search(text, at)
        if not found:
            break
        word, at = found[0], found.end()
        if word.isalpha():
            command, count = word, 0
            out.append(word)
        else:
            out.append(float(word))
            count += 1
    return out


def _arc(x0, y0, rx, ry, turn, large, sweep, x1, y1):
    """An SVG arc as cubic curves: [(control, control, end)]."""
    rx, ry = abs(rx), abs(ry)
    if not rx or not ry or (x0 == x1 and y0 == y1):
        return [((x0, y0), (x1, y1), (x1, y1))]
    c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
    dx, dy = (x0 - x1) / 2, (y0 - y1) / 2
    px, py = c * dx + s * dy, c * dy - s * dx
    scale = (px / rx) ** 2 + (py / ry) ** 2
    if scale > 1:
        rx, ry, scale = rx * math.sqrt(scale), ry * math.sqrt(scale), 1
    k = (-1 if large == sweep else 1) * math.sqrt(max(0.0, 1 / scale - 1))
    qx, qy = k * rx * py / ry, -k * ry * px / rx
    cx, cy = c * qx - s * qy + (x0 + x1) / 2, s * qx + c * qy + (y0 + y1) / 2
    start = math.atan2((py - qy) / ry, (px - qx) / rx)
    span = math.atan2((-py - qy) / ry, (-px - qx) / rx) - start
    if sweep and span < 0:
        span += ef.TAU
    elif not sweep and span > 0:
        span -= ef.TAU
    count = max(1, math.ceil(abs(span) / (math.pi / 2) - 1e-9))
    step = span / count
    pull = 4 / 3 * math.tan(step / 4)
    out = []
    for i in range(count):
        a, b = start + i * step, start + (i + 1) * step
        points = ((math.cos(a) - pull * math.sin(a), math.sin(a) + pull * math.cos(a)),
                  (math.cos(b) + pull * math.sin(b), math.sin(b) - pull * math.cos(b)), (math.cos(b), math.sin(b)))
        out.append(tuple((cx + c * rx * u - s * ry * v, cy + s * rx * u + c * ry * v) for u, v in points))
    return out


@functools.lru_cache(maxsize=512)
def parse_path(text):
    """An SVG path as [(start, [control points of each piece, its end last], closed)]."""
    words, at, command = _tokens(text), 0, ""
    x = y = 0.0
    parts, pieces, start, last = [], [], None, None

    def finish(closed):
        if start is not None and (pieces or closed):
            parts.append((start, tuple(pieces), closed))

    while at < len(words):
        if isinstance(words[at], str):
            command, at = words[at], at + 1
        kind, rel = command.upper(), command.islower()
        if kind == "Z":
            finish(True)
            if start is not None:
                x, y = start
            pieces, last = [], None
            continue
        need = {"M": 2, "L": 2, "H": 1, "V": 1, "C": 6, "S": 4, "Q": 4, "T": 2, "A": 7}.get(kind)
        values = words[at:at + (need or 0)]
        if need is None or len(values) < need or any(isinstance(v, str) for v in values):
            raise ValueError(f"path not understood near {command!r}")
        at += need
        ox, oy = (x, y) if rel else (0.0, 0.0)
        if kind == "H":
            values = [values[0] + ox, y]
        elif kind == "V":
            values = [x, values[0] + oy]
        elif kind == "A":
            values[5:] = [values[5] + ox, values[6] + oy]
        else:
            values = [v + (oy if i % 2 else ox) for i, v in enumerate(values)]
        if kind == "M":
            finish(False)
            pieces, last = [], None
            x, y = start = (values[0], values[1])
            command = "l" if rel else "L"
            continue
        if start is None:
            start = (x, y)
        points = [(values[i], values[i + 1]) for i in range(0, len(values) - 1, 2)] if kind != "A" else []
        if kind in "ST":  # the first control point mirrors the last one
            degree = 4 if kind == "S" else 3
            mirror = (2 * x - last[0], 2 * y - last[1]) if last is not None and last[2] == degree else (x, y)
            points.insert(0, mirror)
        if kind == "A":
            curves = _arc(x, y, *values[:3], values[3] != 0, values[4] != 0, *values[5:])
            pieces += curves
            points, last = [curves[-1][-1]], None
        else:
            pieces.append(tuple(points))
            last = (*points[-2], len(points) + 1) if len(points) > 1 else None
        x, y = points[-1]
    finish(False)
    return parts


def multiply(m, n):
    """Transformations (a, b, c, d, e, f): x' = a x + c y + e, y' = b x + d y + f; n first, then m."""
    return (m[0] * n[0] + m[2] * n[1], m[1] * n[0] + m[3] * n[1], m[0] * n[2] + m[2] * n[3], m[1] * n[2] + m[3] * n[3],
            m[0] * n[4] + m[2] * n[5] + m[4], m[1] * n[4] + m[3] * n[5] + m[5])


def placement(x=0.0, y=0.0, sx=1.0, sy=1.0, angle=0.0):
    """Scaled, turned (degrees, clockwise), then moved."""
    c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    return c * sx, s * sx, -s * sy, c * sy, x, y


def flatten(parts, m=(1, 0, 0, 1, 0, 0), tolerance=TOLERANCE):
    """Broken lines of a parsed path, placed by m: [(points, closed)]."""
    def to(p):
        return m[0] * p[0] + m[2] * p[1] + m[4], m[1] * p[0] + m[3] * p[1] + m[5]

    out = []
    for start, pieces, closed in parts:
        points = [to(start)]
        for piece in pieces:
            curve = [points[-1], *map(to, piece)]
            degree = len(curve) - 1
            bend = max((math.hypot(curve[k - 1][0] - 2 * curve[k][0] + curve[k + 1][0],
                                   curve[k - 1][1] - 2 * curve[k][1] + curve[k + 1][1]) for k in range(1, degree)), default=0)
            count = max(1, math.ceil(math.sqrt(bend * degree * (degree - 1) / 8 / tolerance)))
            (x0, y0), (x1, y1) = curve[0], curve[1]
            for k in range(1, count):
                t = k / count
                u = 1 - t
                if degree == 2:
                    x2, y2 = curve[2]
                    points.append((u * u * x0 + 2 * u * t * x1 + t * t * x2, u * u * y0 + 2 * u * t * y1 + t * t * y2))
                else:
                    (x2, y2), (x3, y3) = curve[2], curve[3]
                    a, b, c, d = u * u * u, 3 * u * u * t, 3 * u * t * t, t * t * t
                    points.append((a * x0 + b * x1 + c * x2 + d * x3, a * y0 + b * y1 + c * y2 + d * y3))
            points.append(curve[-1])
        kept = points[:1]
        for p in points[1:]:
            if math.hypot(p[0] - kept[-1][0], p[1] - kept[-1][1]) > .05:
                kept.append(p)
        if closed and len(kept) > 1 and math.hypot(kept[0][0] - kept[-1][0], kept[0][1] - kept[-1][1]) < .05:
            kept.pop()
        out.append((kept, closed))
    return out


def around(r, angle):
    """A point at r from the centre; the angle in radians from the top, clockwise."""
    return r * math.sin(angle), -r * math.cos(angle)


# ------------------------------------------------------------------ the pen
class Pen:
    """Adds shapes to one layer of a picture. Everything is placed by the current
    transformation, and fades with the current opacity (at)."""

    def __init__(self, frame, layer=ef.ON_TOP):
        self.out, self.m, self.alpha = frame.shapes[layer], (1.0, 0.0, 0.0, 1.0, 0.0, 0.0), 1.0

    @contextmanager
    def at(self, x=0.0, y=0.0, size=1.0, angle=0.0, alpha=1.0, flat=1.0):
        before = self.m, self.alpha
        self.m = multiply(self.m, placement(x, y, size, size * flat, angle))
        self.alpha *= ef.sat(alpha)
        yield self
        self.m, self.alpha = before

    def place(self, x, y):
        m = self.m
        return m[0] * x + m[2] * y + m[4], m[1] * x + m[3] * y + m[5]

    def scale(self):
        return math.sqrt(abs(self.m[0] * self.m[3] - self.m[1] * self.m[2]))

    def _ellipse(self, r):
        """What a circle becomes: its two radii and its slope."""
        a, b, c, d = self.m[:4]
        xx, yy, xy = a * a + c * c, b * b + d * d, a * b + c * d
        mean, gap = (xx + yy) / 2, math.hypot((xx - yy) / 2, xy)
        slope = 0.0 if gap < 1e-4 * mean else .5 * math.atan2(2 * xy, xx - yy)
        return r * math.sqrt(mean + gap), r * math.sqrt(max(0.0, mean - gap)), slope

    def _add(self, kind, alpha, **values):
        alpha = self.alpha * ef.sat(alpha)
        if alpha > .004:
            self.out.append(ef.Shape(kind, alpha, **values))

    def glow(self, x, y, r, color, alpha=1.0):
        rx, ry, slope = self._ellipse(r)
        x, y = self.place(x, y)
        self._add(ef.GLOW, alpha, color=color, x=x, y=y, rx=rx, ry=ry, rot=slope)

    def disc(self, x, y, r, color, alpha=1.0):
        rx, ry, _ = self._ellipse(r)
        if rx - ry > .15:
            self.area([around(r, ef.TAU * i / 40) for i in range(40)], color, alpha, x, y)
        else:
            x, y = self.place(x, y)
            self._add(ef.DISC, alpha, color=color, x=x, y=y, rx=rx)

    def ring(self, x, y, r, color, width, alpha=1.0):
        if r > .1:
            x, y = self.place(x, y)
            self._add(ef.RING, alpha, color=color, x=x, y=y, rx=r * self.scale(), ry=width * self.scale())

    def _lines(self, path, x=0.0, y=0.0):
        if isinstance(path, str):
            return flatten(parse_path(path), multiply(self.m, (1, 0, 0, 1, x, y)))
        return [([self.place(px + x, py + y) for px, py in path], False)]

    def line(self, path, color, width, alpha=1.0):
        """`path`: an SVG path, or a list of points."""
        for points, closed in self._lines(path):
            self._add(ef.LINE, alpha, color=color, rx=width * self.scale(), points=points + points[:1] if closed else points)

    def area(self, path, color, alpha=1.0, x=0.0, y=0.0, edge=None, width=0.0):
        """A filled outline; color: one colour, or (x0, y0, x1, y1, [(place, colour)]), a gradient."""
        lines = self._lines(path, x, y)
        for points, _ in lines:
            if len(points) < 3:
                continue
            if len(color) == 5:
                axis = (*self.place(*color[:2]), *self.place(*color[2:4]))
                self._add(ef.SHADED, alpha, points=points, ramp=ramp(tuple(color[4])), axis=axis)
            else:
                self._add(ef.AREA, alpha, color=color, points=points)
        for points, _ in lines if edge else ():
            self._add(ef.LINE, alpha, color=edge, rx=width * self.scale(), points=points + points[:1])

    def arc(self, r, start, end, color, width, alpha=1.0):
        """Degrees from the top, clockwise."""
        count = max(2, math.ceil((end - start) / 9))
        self.line([around(r, math.radians(start + (end - start) * i / count)) for i in range(count + 1)], color, width, alpha)


@functools.lru_cache(maxsize=256)
def ramp(stops):
    return ef.make_ramp(stops)


# ------------------------------------------------------------------ the eye
@dataclass(slots=True)
class Pose:
    """What the eye does at a moment. Angles in degrees, colours as text, the rest from 0 to 1 or in pixels."""

    x: float = 0.0        # gaze
    y: float = 0.0
    pupil: float = 1.0    # size of the lens
    opening: float = 1.0  # of the lids
    blink: float = 0.0
    tilt: float = 0.0
    squint: float = 0.0
    droop: float = 0.0
    anger: float = 0.0
    laugh: float = 0.0
    joy: float = 0.0
    sad: float = 0.0
    light: float = 1.0
    charge: float = 0.0   # the light whitens
    beam: float = 0.0     # a brighter part of the iris, and where it is (turns)
    beam_at: float = 0.0
    turn: float = 0.0     # of the iris
    awake: float = 1.0    # 0: the eye at rest, a small lens and no lids
    color: str = "#ff2515"
    slits: str = "#ff2016"


POSE_FIELDS = [f.name for f in fields(Pose)]
COLORS = ("color", "slits")


def blend_poses(a, b, t):
    """From pose a to pose b."""
    return Pose(*(ef.hexa(ef.mix(ef.rgb(u), ef.rgb(v), t)) if name in COLORS else u + (v - u) * t
                  for name, u, v in ((name, getattr(a, name), getattr(b, name)) for name in POSE_FIELDS)))


def shade(a, b, t):
    """A mix in whole levels, like the drawing program of the clips."""
    return tuple(ef.half_up(c) for c in ef.mix(a, b, t))


def hot(color):
    """The colour of an angry or a charging eye."""
    return HOT if color in (RED, RING_RED) else shade(color, SNOW, .16)


def eye(pose):
    """The picture of a pose."""
    p, frame = pose, ef.Frame()
    color, ring = ef.rgb(p.color), ef.rgb(p.slits)
    k, mm = ef.sat(p.awake), ef.MM
    tilt = math.radians(p.tilt)
    c, s = math.cos(tilt), math.sin(tilt)
    x, y = p.x * c - p.y * s, p.x * s + p.y * c
    # The iris: thirty slits, brighter on the side of the beam.
    slits, base = [], shade(ring, hot(ring), p.anger * .68)
    for i in range(30 if p.beam > 0 else 1):
        peak = (.5 + .5 * math.cos(ef.TAU * (i / 30 - p.beam_at))) ** 15 * p.beam if p.beam > 0 else 0.0
        strength = ef.sat(.84 - .22 * p.beam + .36 * peak + .14 * p.charge + .1 * p.anger) * p.light
        slits.append((base, strength, ef.sat(.79 * peak + .36 * p.charge) * strength, 1.0))
    outer = 13 * mm + (174 - 13 * mm) * k
    inner = 3.7 * mm + (79 - (p.pupil - 1) * 26 + p.anger * 10 - 3.7 * mm) * k
    frame.iris = ef.Iris(x, y, tilt + math.radians(p.turn), max(4.0, min(outer - 12, inner)), outer, color,
                         .2 * ef.sat(p.light), 1.0, slits)
    if p.beam > 0:
        bx, by = around(150, ef.TAU * p.beam_at + tilt + math.radians(p.turn))
        frame.shapes[ef.ON_IRIS].append(ef.Shape(ef.GLOW, ef.sat(.34 * p.beam * p.light), ring, x=x + bx, y=y + by, rx=94, ry=94))
    # The lens, a little ahead of the iris.
    warm = shade(color, hot(color), p.anger * .43)
    gx, gy = p.x * 1.2, p.y * 1.18
    frame.lens = ef.Lens(gx * c - gy * s, gx * s + gy * c, tilt, max(2.0, (2.5 * mm + (44.6 - 2.5 * mm) * k) * p.pupil), warm,
                         shade(warm, ef.rgb("#ffede1"), .48 * ef.sat(p.charge)), ef.sat(p.light),
                         ef.sat((.63 + p.anger * .22 + p.joy * .08 + p.charge * .35) * p.light), .98 * ef.sat(p.light))
    if k > 0:
        lids(frame, p, tilt, color, k)
    return frame


def lids(frame, p, tilt, color, shown):
    opened = 1 - p.blink
    h = p.opening * opened
    middle = p.droop * 25 - p.laugh * (22 + 22 * p.joy) + p.blink * 7
    z = 124 * h
    top, bottom = middle - z + 65 * p.anger * opened, middle + z
    bend = (33 + 27 * p.squint - 21 * p.droop) * min(1.0, h * 2.1)
    high, low = top + bend - 152 * p.anger * opened + 145 * p.sad * opened, bottom - bend

    def edge(u, v, upper):
        """Heights at 270, 184 and 62 px from the middle, then in the middle."""
        fold = p.anger * opened if upper else 0.0

        def toward(a, b):
            return a + (b - a) * p.laugh

        return toward(u, v + 82), toward(u - 25 * fold, v + 27), toward(v - 21 * fold, v), v

    glow = .07 + .12 * p.anger if p.laugh <= 0 and z > 4 else 0.0
    frame.lids = ef.Lids(tilt, edge(high, top, True), edge(low, bottom, False), color, ef.sat(glow), ef.sat(shown * 2))
    pen = Pen(frame, ef.ON_LIDS)
    with pen.at(angle=p.tilt, alpha=shown):
        dark = shade(LID, ef.rgb("#222e35"), .47)
        for i in (-1, 0, 1):
            pen.line([(i * 10 - 4, -169), (i * 10 + 3, -183)], dark, 3, ef.smooth(-167, -144, top))
        under = ef.smooth(159, 134, bottom)
        pen.line([(-61, 178), (61, 178)], dark, 1.45, under)
        pen.line([(-12, 178), (12, 178)], ef.rgb("#303a3f"), 6, under)
        if p.laugh > .001:  # the line of light of a laughing eye
            y, a, c, v = edge((high + low) / 2, middle, False)
            path = f"M-270 {y} C-184 {a} -62 {c} 0 {v} C62 {c} 184 {a} 270 {y}"
            pen.line(path, color, 20, .33 * p.laugh)
            pen.line(path, color, 9, p.laugh)
            pen.line(path, shade(color, ef.rgb("#fffbd7"), .6), 3.5, p.laugh)


# ------------------------------------------------------------------ the stickers
HEART = "M0 42 C-11 33 -48 11 -48 -15 C-48 -40 -17 -49 0 -26 C17 -49 48 -40 48 -15 C48 11 11 33 0 42Z"
STEAM = "M-3 32Q-6 22 -22 19C-43 17 -42 -10 -25 -13C-26 -36 5 -43 14 -25C42 -27 43 7 25 11Q12 17 -3 32Z"
DROP = "M0 -37 C-6 -18 -24 -1 -24 13 A24 24 0 0 0 24 13 C24 -1 6 -18 0 -37Z"
BOLT = "M-2 -52L-30 7L-6 5L-13 49L28 -12L5 -9L23 -52Z"
SPARK = "M0 -1 Q.09 -.12 .83 0 Q.08 .09 0 1 Q-.1 .11 -.83 0 Q-.09 -.1 0 -1Z"
SIGNS = {"?": "M-22 -14 Q-21 -40 3 -39 C34 -38 31 -6 12 1 Q0 5 0 15", "!": "M0 -37 L0 10", "Z": "M-22 -23H22L-22 23H22"}
STAR = [around(1 if j % 2 == 0 else .49, j * math.pi / 5) for j in range(10)]


def lighter(color, t):
    return ef.mix(color, SNOW, t)


def darker(color, t):
    return ef.mix(color, BLACK, t)


def draw_heart(pen, color, t):
    pen.glow(0, 0, 78, color, .8)
    pen.area(HEART, (0, -42, 0, 42, ((0, lighter(color, .55)), (.32, color), (1, darker(color, .28)))), edge=ef.rgb("#fff4eb"),
             width=4)
    pen.line("M-37 -12 Q-35 -29 -20 -28", WHITE, 5.5, .94)
    pen.disc(-35, -4, 2, WHITE)


def draw_sparkle(pen, color, t):
    with pen.at(size=45):
        pen.glow(0, 0, 1.9, color, .55)
        pen.area(SPARK, color)
        pen.disc(0, 0, .145, WHITE)


def draw_star(pen, color, t):
    with pen.at(size=45):
        pen.area(STAR, color, edge=darker(color, .55), width=.09)
        pen.line([(-.45, -.22), (-.17, -.27), (0, -.63)], WHITE, .09)


def draw_drop(pen, color, t):
    pen.area(DROP, (-10, -33, 6, 34, ((0, lighter(color, .75)), (.53, color), (.78, darker(color, .12)), (1, lighter(color, .7)))),
             .96, edge=darker(color, .6), width=3.1)
    pen.line("M-13 11 Q-12 4 -6 -5", SNOW, 5.5)
    pen.line("M4 26Q11 24 13 19", ICE, 3.2)


def draw_sign(text):
    def draw(pen, color, t):
        pen.line(SIGNS[text], ef.rgb("#192334"), 18)
        pen.line(SIGNS[text], color, 10)
        if text != "Z":
            pen.disc(0, 36, 11, ef.rgb("#162033"))
            pen.disc(0, 36, 6, color)
    return draw


def draw_cheeks(pen, color, t):
    """A pair of blushing cheeks, 109 px on each side."""
    for side in (-109, 109):
        with pen.at(side, 0, 1.35, flat=.53):
            pen.glow(0, 0, 49, color, .65)
        for j in (-1, 0, 1):
            pen.line([(side + 12 * j - 4, 7), (side + 12 * j + 4, -8)], color, 4, .77)


def draw_steam(pen, color, t):
    pen.area(STEAM, color, edge=darker(color, .5), width=2.8)
    pen.line("M-28 3Q-30 -6 -16 -5Q-19 -18 -4 -23", darker(color, .14), 5)


def draw_bolt(pen, color, t):
    pen.area(BOLT, color, edge=INK, width=4)


def draw_fly(pen, color, t):
    for side in (-1, 1):
        flap = math.radians(12 + 26 * math.sin(79 * t))
        wing = [(side * (x * math.cos(flap) - y * math.sin(flap) + 6), x * math.sin(flap) + y * math.cos(flap) - 9)
                for x, y in flatten(parse_path("M0 0 C-5 -26 23 -39 25 -22 C28 -9 11 1 0 0Z"))[0][0]]
        pen.area(wing, ef.rgb("#a8ecff"), .93, edge=INK, width=3.5)
    pen.disc(0, 0, 19, INK)
    pen.disc(0, 0, 15, color)
    pen.line("M-4 -13Q5 -1 -3 13", INK, 7)
    pen.disc(-14, 0, 13, INK)
    pen.disc(-18, -3, 4.6, WHITE)
    for x in (-10, -2, 6):
        pen.line([(x, 8), (x - (7 if x < -5 else 1 if x < 0 else -3), 21)], INK, 3.3)


def draw_note(pen, color, t):
    pen.line("M14 24V-36L42 -28V-10", INK, 15)
    pen.disc(2, 26, 19, INK)
    pen.line("M14 24V-36L42 -28V-10", color, 8)
    pen.disc(2, 26, 15, color)
    pen.disc(-3, 21, 4, lighter(color, .7))


def draw_dot(pen, color, t):
    pen.disc(0, 0, 20, color)


def draw_ring(pen, color, t):
    pen.ring(0, 0, 45, color, 7)


def draw_glow(pen, color, t):
    pen.glow(0, 0, 100, color)


def draw_target(pen, color, t):
    """A sight: four corners and a small cross."""
    for angle in (0, 90, 180, 270):
        with pen.at(angle=angle):
            pen.line("M22 -60H60V-22", INK, 11)
            pen.line("M22 -60H60V-22", color, 6)
            pen.line("M0 -10V-24", color, 4)


def draw_radar(pen, color, t):
    """A sweep around the eye; the whole disc at size 1."""
    a = t * ef.TAU * .5
    pen.ring(0, 0, 186, color, 2, .5)
    pen.ring(0, 0, 113, color, 2, .35)
    for j in range(12):
        b = a - j * .09
        pen.area([(0, 0), around(186, b), around(186, b - .045), around(186, b - .092)], color, .4 * (1 - j / 12) ** 2)
    pen.line([(0, 0), around(186, a)], lighter(color, .6), 3.5)


def draw_pulse(pen, color, t):
    """A heartbeat trace running across the eye."""
    head = -205 + 410 * (t / 1.18 % 1)
    points = []
    for x in range(-175, 176, 5):
        z = x - head
        points.append((x, 15 * math.exp(-((z + 27) / 8) ** 2) - 68 * math.exp(-((z + 7) / 10) ** 2)
                       + 45 * math.exp(-((z - 12) / 10) ** 2) - 13 * math.exp(-((z - 34) / 12) ** 2)))
    pen.line(points, INK, 8, .8)
    pen.line(points, color, 3.5)


@dataclass(frozen=True)
class Kind:
    """A sort of sticker: what the list shows, its first colour and place, and how it is drawn."""

    title: str
    draw: object
    color: str = "#ff3a76"
    x: float = 0.0
    y: float = 0.0
    size: float = 1.0


KINDS = {
    "heart": Kind("Heart", draw_heart, "#ff3a76"),
    "sparkle": Kind("Sparkle", draw_sparkle, "#ffce24", 95, -95),
    "star": Kind("Star", draw_star, "#ffcb2b", 95, -95),
    "drop": Kind("Tear", draw_drop, "#00b1f7", 79, 90),
    "question": Kind("Question mark", draw_sign("?"), "#ffb433", 100, -98),
    "exclamation": Kind("Exclamation mark", draw_sign("!"), "#ffcd36", -112, -100),
    "sleep": Kind("Z (asleep)", draw_sign("Z"), "#69cfff", 70, -80, .7),
    "cheeks": Kind("Blushing cheeks", draw_cheeks, "#ff5376", 0, 130),
    "steam": Kind("Steam", draw_steam, "#fcfdff", 110, -60),
    "bolt": Kind("Lightning", draw_bolt, "#ffdc32", -100, -80),
    "note": Kind("Music note", draw_note, "#40edff", 100, -90),
    "fly": Kind("Fly", draw_fly, "#ffb72b", 95, -60),
    "target": Kind("Sight", draw_target, "#4bf9ba"),
    "radar": Kind("Radar sweep", draw_radar, "#33ffd1"),
    "pulse": Kind("Heartbeat", draw_pulse, "#fff6df"),
    "dot": Kind("Dot", draw_dot, "#ffffff", 80, -80),
    "ring": Kind("Ring", draw_ring, "#40edff"),
    "glow": Kind("Glow", draw_glow, "#ffb433"),
    "text": Kind("Text", None, "#ffffff", 0, 0),        # drawn from its `art`, like a picture
    "picture": Kind("Picture", None, "#ffffff", 0, 0),
}


def draw_art(pen, art, color=None):
    """Polygons made beforehand from a text or a picture: [(colour or None, [points])]. None: the sticker's."""
    for tone, outlines in art:
        for points in outlines:
            pen.area(points, color if tone is None else ef.rgb(tone))
