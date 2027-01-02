"""The pictures of the AMOLED eye, as its drawing engine reads them (no Qt here).

The eye shows no photo: each picture is a base the engine knows how to draw (the iris with
its 30 slits, the lens, the two lids), described by a few numbers, plus a list of shapes
laid on it in four layers: on the iris, on the lens, on the lids, on everything.
Eye_firmware/OeilTourelle/src/vecto.h draws them, docs/oeil-moteur.md describes the format.

Here a picture is a Frame, in pixels from the centre of the eye (x to the right, y down),
angles in radians, strengths from 0 to 1, colours as (red, green, blue) from 0 to 255.
read_frame and write_frame go from and to the bytes of the engine; pack makes the file the
eye receives (an animation: header, gradients, pictures); Library holds the 37 clips and
the 15 scenes of the eye's own firmware (assets/eye_clips.xz, written by tools/eye_library.py).
"""

import lzma
import math
import os
import struct
import zlib
from dataclasses import dataclass, field, replace

try:
    from . import eye_outline
except ImportError:  # run as a script from tools/turret_app
    import eye_outline  # type: ignore

IPS = 60        # pictures per second of everything the eye plays
CENTER = 233    # of its 466 x 466 screen
RADIUS = 213    # what moves; the fixed ring is around it
TAU = 2 * math.pi
MAX_SHAPES = 224  # per picture (vecto.h: NB_FORMES, NB_POINTS)
MAX_POINTS = 184  # per shape
MAX_SHARDS = 1600
MAX_RAMPS = 8     # gradients of one animation (perso.h)
LENS_SHAPES, LENS_SIZES = 5, (1.0, 200.0)  # the engine adds five of its own on a lens; its radius
SIGHT, FAR = RADIUS + 2, 300.0  # what is further does not show; where outlines are cut
LONGEST, WIDEST = 400.0, 30.0   # segments and lines the engine draws exactly

GLOW, DISC, RING, LINE, AREA, SHADED, BACKDROP = range(1, 8)  # Shape.kind
ON_IRIS, ON_LENS, ON_LIDS, ON_TOP = range(4)                  # Frame.shapes
GLINT = b"glint"  # the one gradient that is not opaque: the flash of the scenes, clear at both ends
GLINT_NUMBER = 0xFFFF

_IRIS, _LIDS, _SLITS, _SHARDS, _PLAIN, _FREE, _NO_LENS, _FLAT = (1 << bit for bit in range(8))
_IRIS_HEAD = struct.Struct("<3h2H3B3B")
_LENS = struct.Struct("<3hH3B3B4B")
_LIDS_BEZIER = struct.Struct("<9h6B")
_LIDS_FREE = struct.Struct("<9h2hH2h4B3B3B2B")
_HEADER = struct.Struct("<4sHHIIHHHH24s")
MAGIC, VERSION = b"OEIL", 1


def half_up(value):
    """Rounded like the recorder of the clips (JavaScript) and the engine do."""
    return math.floor(value + 0.5)


def sat(value):
    return 0.0 if value < 0 else 1.0 if value > 1 else value


def mix(a, b, t):
    """From colour a to colour b."""
    t = sat(t)
    return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t)


def smooth(a, b, t):
    """0 before a, 1 after b, without a corner."""
    u = sat((t - a) / (b - a)) if b != a else float(t >= b)
    return u * u * (3 - 2 * u)


def rgb(text):
    """'#rrggbb' as a colour."""
    return int(text[1:3], 16), int(text[3:5], 16), int(text[5:7], 16)


def hexa(color):
    return "#" + "".join(f"{max(0, min(255, half_up(c))):02x}" for c in color)


def to_565(color):
    r, g, b = (max(0, min(255, c)) for c in color)
    return half_up(r * 31 / 255) << 11 | half_up(g * 63 / 255) << 5 | half_up(b * 31 / 255)


def from_565(value):
    return (value >> 11) * 255 / 31, ((value >> 5) & 63) * 255 / 63, (value & 31) * 255 / 31


def make_ramp(stops):
    """64 colours of a gradient as the engine reads them, from [(place 0..1, colour)]."""
    out = []
    for i in range(64):
        u = (i + 0.5) / 64
        j = 0
        while j < len(stops) - 1 and stops[j][0] < u:
            j += 1
        k = max(0, j - 1)
        (u0, a), (u1, b) = stops[k], stops[j]
        color = mix(a, b, (u - u0) / (u1 - u0) if u1 > u0 else 1)
        out += [half_up(color[0] * 31744 / 255), half_up(color[1] * 32256 / 255), half_up(color[2] * 31744 / 255), 0]
    return struct.pack("<256H", *out)


def ramp_colors(ramp):
    """The 64 colours of a gradient, from 0 to 255."""
    values = struct.unpack("<256H", ramp)
    return [(values[i] * 255 / 31744, values[i + 1] * 255 / 32256, values[i + 2] * 255 / 31744)
            for i in range(0, 256, 4)]


@dataclass(slots=True)
class Shape:
    """A glow (ellipse, strongest at its centre), a disc, a ring, a line with round ends, a
    filled polygon: one colour (AREA), a gradient along an axis (SHADED) or the dark
    background of the eye (BACKDROP), which rubs out what is under it."""

    kind: int
    alpha: float = 1.0
    color: tuple = (255, 255, 255)
    add: bool = False     # light added to what is below instead of covering it
    profile: int = 0      # of a glow: 0 for the usual one, 1 for the halo of the shots
    x: float = 0.0        # centre of a glow, a disc or a ring
    y: float = 0.0
    rx: float = 0.0       # radius; width of a line
    ry: float = 0.0       # second radius of a glow; width of a ring
    rot: float = 0.0      # slope of a glow
    points: list = field(default_factory=list)  # of a line or a polygon
    ramp: bytes = b""     # SHADED: make_ramp's 64 colours, or GLINT
    axis: tuple = ()      # SHADED: x, y where the gradient starts, x, y where it ends


@dataclass(slots=True)
class Iris:
    """The 30 slits around the lens. Each slit: (colour, strength, white over it, length)."""

    x: float = 0.0
    y: float = 0.0
    rot: float = 0.0
    inner: float = 79.0   # where the slits start and end
    outer: float = 174.0
    glow: tuple = (255, 37, 21)
    glow_alpha: float = 0.2
    opacity: float = 1.0
    slits: list = field(default_factory=list)  # one for all, or thirty
    cream: bool = True    # a light edge at their end (not with the colours of the LED ring)
    flat: bool = False    # a little flattened when it looks aside (the scenes)


@dataclass(slots=True)
class Lens:
    x: float = 0.0
    y: float = 0.0
    rot: float = 0.0
    r: float = 44.6
    color: tuple = (255, 37, 21)
    bright: tuple = (255, 37, 21)  # of its glass, whiter when it charges
    light: float = 1.0
    halo: float = 0.63             # strength of its wide glow, then of the near one
    core: float = 0.98


@dataclass(slots=True)
class Lids:
    """Both lids. The edge of each is a curve through four heights: at 270, 184 and 62 px from
    the middle along the lids, and in the middle (Bezier control points)."""

    rot: float = 0.0
    top: tuple = (-94.0, -97.0, -124.0, -124.0)
    bottom: tuple = (94.0, 97.0, 124.0, 124.0)
    color: tuple = (255, 37, 21)
    glow: float = 0.07
    opacity: float = 1.0


@dataclass(slots=True)
class FreeLids:
    """The lids of the scenes: at a distance u (in radii) from the middle, the edge is at
    c0 + c1 u + c2 u² + c3 √(u² + 0.009), and leans by `slope`."""

    rot: float = 0.0
    top: tuple = (0.0, 0.0, 0.0, 0.0)
    bottom: tuple = (0.0, 0.0, 0.0, 0.0)
    slope: float = 0.0
    light_x: float = 0.0   # where the glow of the edges is strongest, and how far it goes
    light_r: float = 168.0
    graze_x: float = 0.0   # where the light that grazes the lids comes from
    graze_y: float = 0.0
    light: float = 0.0
    shadow: float = 1.0
    graze: tuple = (0.0, 0.0)  # its strength on the upper and the lower lid
    color: tuple = (255, 37, 21)
    graze_color: tuple = (251, 59, 26)
    opacity: float = 1.0

    def height(self, side, u):
        a, b, c, d = self.bottom if side else self.top
        return a + b * u + c * u * u + d * math.sqrt(u * u + 0.009)


@dataclass(slots=True)
class Frame:
    iris: Iris | None = None
    lens: Lens | None = None
    lids: Lids | FreeLids | None = None
    shapes: list = field(default_factory=lambda: [[], [], [], []])
    shards: list = field(default_factory=list)  # (place, shape) words of the clips 03 and 13

    def count(self):
        return sum(len(layer) for layer in self.shapes)


# ------------------------------------------------------------------ reading
def _angle(value):
    return value * TAU / 65536


def _read_shape(data, at, ramps):
    head, alpha, color = struct.unpack_from("<BBH", data, at)
    shape = Shape(head & 15, alpha / 255, add=bool(head & 16), profile=(head >> 5) & 1)
    at += 4
    if shape.kind == SHADED:
        shape.ramp = GLINT if color == GLINT_NUMBER else ramps[color]
        shape.axis = tuple(v / 16 - CENTER for v in struct.unpack_from("<4h", data, at))
        at += 8
    else:
        shape.color = from_565(color)
    if shape.kind == GLOW:
        x, y, rx, ry, rot = struct.unpack_from("<2h2Hh", data, at)
        shape.x, shape.y, shape.rx, shape.ry, shape.rot = x / 16 - CENTER, y / 16 - CENTER, rx / 16, ry / 16, _angle(rot)
        return shape, at + 10
    if shape.kind == DISC:
        x, y, r = struct.unpack_from("<2hH", data, at)
        shape.x, shape.y, shape.rx = x / 16 - CENTER, y / 16 - CENTER, r / 16
        return shape, at + 6
    if shape.kind == RING:
        x, y, r, w = struct.unpack_from("<2h2H", data, at)
        shape.x, shape.y, shape.rx, shape.ry = x / 16 - CENTER, y / 16 - CENTER, r / 16, w / 16
        return shape, at + 8
    if shape.kind == LINE:
        shape.rx = struct.unpack_from("<H", data, at)[0] / 16
        at += 2
    count = struct.unpack_from("<H", data, at)[0]
    values = struct.unpack_from(f"<{2 * count}h", data, at + 2)
    shape.points = [(values[i] / 16 - CENTER, values[i + 1] / 16 - CENTER) for i in range(0, 2 * count, 2)]
    return shape, at + 2 + 4 * count


def read_frame(data, at, ramps):
    """The picture written at `at` in `data`; `ramps`: the gradients it may use."""
    flags = struct.unpack_from("<H", data, at)[0]
    at += 2
    frame = Frame()
    if flags & _IRIS:
        x, y, rot, inner, outer, r, g, b, glow, opacity, _ = _IRIS_HEAD.unpack_from(data, at)
        at += _IRIS_HEAD.size
        count = 30 if flags & _SLITS else 1
        slits = []
        for i in range(count):
            a, b2, c, strength, white, extent = data[at + 6 * i:at + 6 * i + 6]
            slits.append(((a, b2, c), strength / 255, white / 255, extent / 255))
        at += 6 * count
        frame.iris = Iris(x / 32 - CENTER, y / 32 - CENTER, _angle(rot), inner / 32, outer / 32, (r, g, b), glow / 255,
                          opacity / 255, slits, not flags & _PLAIN, bool(flags & _FLAT))
    x, y, rot, r, *rest = _LENS.unpack_from(data, at)
    at += _LENS.size
    if not flags & _NO_LENS:
        frame.lens = Lens(x / 32 - CENTER, y / 32 - CENTER, _angle(rot), r / 32, tuple(rest[:3]), tuple(rest[3:6]),
                          rest[6] / 255, rest[7] / 255, rest[8] / 255)
    if flags & _LIDS and flags & _FREE:
        v = _LIDS_FREE.unpack_from(data, at)
        at += _LIDS_FREE.size
        frame.lids = FreeLids(_angle(v[0]), tuple(c / 16 for c in v[1:5]), tuple(c / 16 for c in v[5:9]), v[9] / 8192,
                              v[10] / 16, v[11] / 16, v[12] / 16, v[13] / 16, v[14] / 255, v[15] / 255,
                              (v[16] / 255, v[17] / 255), tuple(v[18:21]), tuple(v[21:24]), v[24] / 255)
    elif flags & _LIDS:
        v = _LIDS_BEZIER.unpack_from(data, at)
        at += _LIDS_BEZIER.size
        frame.lids = Lids(_angle(v[0]), tuple(c / 16 for c in v[1:5]), tuple(c / 16 for c in v[5:9]), tuple(v[9:12]),
                          v[12] / 255, v[13] / 255)
    counts = struct.unpack_from("<4H", data, at)
    at += 8
    for layer, count in zip(frame.shapes, counts):
        for _ in range(count):
            shape, at = _read_shape(data, at, ramps)
            layer.append(shape)
    if flags & _SHARDS:
        at = (at + 3) & ~3
        count = struct.unpack_from("<I", data, at)[0]
        words = struct.unpack_from(f"<{2 * count}I", data, at + 4)
        frame.shards = list(zip(words[::2], words[1::2]))
    return frame


# ------------------------------------------------------------------ writing
def _i16(value):
    return max(-32768, min(32767, half_up(value)))


def _u16(value):
    return max(0, min(65535, half_up(value)))


def _u8(value):
    return max(0, min(255, half_up(value)))


def _turn(angle):
    return _i16(math.remainder(angle, TAU) / TAU * 65536)


class Ramps:
    """The gradients of an animation, numbered as they come; the eye takes eight, and the ones
    after that are replaced by the most alike."""

    def __init__(self):
        self.list, self.numbers = [], {GLINT: GLINT_NUMBER}

    def number(self, ramp):
        if ramp not in self.numbers:
            if len(self.list) < MAX_RAMPS:
                self.numbers[ramp] = len(self.list)
                self.list.append(ramp)
            else:
                colors = ramp_colors(ramp)
                self.numbers[ramp] = min(range(MAX_RAMPS), key=lambda i: sum(
                    abs(u - v) for p, q in zip(ramp_colors(self.list[i]), colors) for u, v in zip(p, q)))
        return self.numbers[ramp]


def _write_shape(shape, ramps):
    def place(value):
        return _i16((value + CENTER) * 16)

    out = struct.pack("<BBH", shape.kind | (16 if shape.add else 0) | (32 if shape.profile else 0), _u8(shape.alpha * 255),
                      ramps.number(shape.ramp) if shape.kind == SHADED else 0 if shape.kind == BACKDROP
                      else to_565(shape.color))
    if shape.kind == SHADED:
        out += struct.pack("<4h", *(place(v) for v in shape.axis))
    if shape.kind == GLOW:
        return out + struct.pack("<2h2Hh", place(shape.x), place(shape.y), _u16(shape.rx * 16), _u16(shape.ry * 16),
                                 _turn(shape.rot))
    if shape.kind == DISC:
        return out + struct.pack("<2hH", place(shape.x), place(shape.y), _u16(shape.rx * 16))
    if shape.kind == RING:
        return out + struct.pack("<2h2H", place(shape.x), place(shape.y), _u16(shape.rx * 16), _u16(shape.ry * 16))
    if shape.kind == LINE:
        out += struct.pack("<H", _u16(shape.rx * 16))
    values = [place(v) for point in shape.points for v in point]
    return out + struct.pack(f"<H{len(values)}h", len(shape.points), *values)


def _same_slits(slits):
    color, strength, white, _ = slits[0]
    return all(s[0] == color and abs(s[1] - strength) < .002 and abs(s[2] - white) < .002 and s[3] == 1 for s in slits)


def write_frame(frame, ramps):
    """The bytes of a picture for the engine; `ramps` (Ramps) collects its gradients."""
    iris, lens, lids = frame.iris, frame.lens, frame.lids
    single = iris is not None and (len(iris.slits) == 1 or _same_slits(iris.slits))
    flags = 0
    if iris is not None:
        flags |= _IRIS | (0 if single else _SLITS) | (0 if iris.cream else _PLAIN) | (_FLAT if iris.flat else 0)
    if lids is not None:
        flags |= _LIDS | (_FREE if isinstance(lids, FreeLids) else 0)
    if lens is None:
        flags |= _NO_LENS
        lens = Lens()
    if frame.shards:
        flags |= _SHARDS
    out = bytearray(struct.pack("<H", flags))
    if iris is not None:
        out += _IRIS_HEAD.pack(_i16((iris.x + CENTER) * 32), _i16((iris.y + CENTER) * 32), _turn(iris.rot),
                               _u16(iris.inner * 32), _u16(iris.outer * 32), *map(_u8, iris.glow),
                               _u8(iris.glow_alpha * 255), _u8(iris.opacity * 255), 0)
        for color, strength, white, extent in iris.slits[:1] if single else iris.slits:
            out += bytes((*map(_u8, color), _u8(strength * 255), _u8(white * 255), _u8(extent * 255)))
    out += _LENS.pack(_i16((lens.x + CENTER) * 32), _i16((lens.y + CENTER) * 32), _turn(lens.rot), _u16(lens.r * 32),
                      *map(_u8, lens.color), *map(_u8, lens.bright), _u8(lens.light * 255), _u8(lens.halo * 255),
                      _u8(lens.core * 255), 0)
    if isinstance(lids, FreeLids):
        out += _LIDS_FREE.pack(_turn(lids.rot), *(_i16(v * 16) for v in (*lids.top, *lids.bottom)), _i16(lids.slope * 8192),
                               _i16(lids.light_x * 16), _u16(lids.light_r * 16), _i16(lids.graze_x * 16),
                               _i16(lids.graze_y * 16), _u8(lids.light * 255), _u8(lids.shadow * 255),
                               _u8(lids.graze[0] * 255), _u8(lids.graze[1] * 255), *map(_u8, lids.color),
                               *map(_u8, lids.graze_color), _u8(lids.opacity * 255), 0)
    elif lids is not None:
        out += _LIDS_BEZIER.pack(_turn(lids.rot), *(_i16(v * 16) for v in (*lids.top, *lids.bottom)), *map(_u8, lids.color),
                                 _u8(lids.glow * 255), _u8(lids.opacity * 255), 0)
    out += struct.pack("<4H", *(len(layer) for layer in frame.shapes))
    for layer in frame.shapes:
        for shape in layer:
            out += _write_shape(shape, ramps)
    if frame.shards:
        out += bytes(-len(out) % 4) + struct.pack("<I", len(frame.shards))
        out += struct.pack(f"<{2 * len(frame.shards)}I", *(word for shard in frame.shards for word in shard))
    return bytes(out + bytes(-len(out) % 4))


def limited(frame):
    """The picture within what the engine takes: nothing out of sight, long outlines and lines cut,
    shapes in excess dropped. What it already takes does not change."""
    room = MAX_SHAPES - (LENS_SHAPES if frame.lens is not None else 0)
    layers = []
    for layer in frame.shapes:
        kept = [piece for shape in layer for piece in fitted(shape)][:room]
        room -= len(kept)
        layers.append(kept)
    lens = frame.lens
    if lens is not None and not LENS_SIZES[0] <= lens.r <= LENS_SIZES[1]:
        lens = replace(lens, r=min(LENS_SIZES[1], max(LENS_SIZES[0], lens.r)))
    return replace(frame, lens=lens, shapes=layers, shards=frame.shards[:MAX_SHARDS])


def fitted(shape):
    """The shape, or those that show the same thing within the limits of the engine."""
    if shape.kind in (GLOW, DISC, RING):
        reach = max(shape.rx, shape.ry) if shape.kind == GLOW else shape.rx + shape.ry / 2
        return [shape] if math.hypot(shape.x, shape.y) < SIGHT + reach else []
    if not shape.points:
        return []
    xs, ys = [x for x, _ in shape.points], [y for _, y in shape.points]
    left, right, top, bottom = min(xs), max(xs), min(ys), max(ys)
    half = shape.rx / 2 if shape.kind == LINE else 0
    if left > SIGHT + half or right < -SIGHT - half or top > SIGHT + half or bottom < -SIGHT - half:
        return []
    far = max(right, bottom, -left, -top) > FAR
    if shape.kind == LINE:
        if shape.rx > WIDEST:
            return fitted(replace(shape, kind=AREA, rx=0.0, points=eye_outline.wide_line(shape.points, shape.rx)))
        long = right - left + bottom - top > LONGEST and any(
            math.dist(p, q) > LONGEST for p, q in zip(shape.points, shape.points[1:]))
        if not far and not long and len(shape.points) <= MAX_POINTS:
            return [shape]
        lines = eye_outline.cut_line(shape.points, FAR, LONGEST, MAX_POINTS)
        return [replace(shape, points=points) for points in lines]
    points = eye_outline.inside(shape.points, FAR) if far else shape.points
    if len(points) < 3:
        return []
    return [shape if piece is shape.points else replace(shape, points=piece)
            for piece in eye_outline.pieces(points, MAX_POINTS)]


class Packer:
    """The file of an animation for the eye (Eye_firmware/OeilTourelle/src/perso.h): its pictures
    one after the other, 60 per second, then file()."""

    def __init__(self):
        self.ramps, self.seen, self.places, self.pictures, self.length = Ramps(), {}, [], [], 0

    def add(self, frame):
        data = write_frame(limited(frame), self.ramps)
        if data not in self.seen:  # a picture already seen is written once: same place, same picture for the eye
            self.seen[data] = self.length
            self.pictures.append(data)
            self.length += len(data)
        self.places.append(self.seen[data])

    def size(self):
        """Bytes so far."""
        return _HEADER.size + 512 * len(self.ramps.list) + 4 * len(self.places) + self.length

    def file(self, name, number=0):
        if not self.places:
            raise ValueError("an animation needs at least one picture")
        ramps, count = self.ramps.list, len(self.places)
        start = _HEADER.size + 512 * len(ramps) + 4 * count
        body = b"".join([*ramps, struct.pack(f"<{count}I", *(start + place for place in self.places)), *self.pictures])
        tail = struct.pack("<HHHH24s", count, IPS, len(ramps), 0, eye_name(name).encode("utf-8")) + body
        return struct.pack("<4sHHII", MAGIC, VERSION, number, _HEADER.size + len(body), zlib.crc32(tail)) + tail


def eye_name(name):
    """A name as the eye keeps it: 23 bytes at most."""
    return "".join(c for c in name if c.isprintable()).strip().encode("utf-8")[:23].decode("utf-8", "ignore").rstrip()


def pack(frames, name, number=0):
    packer = Packer()
    for frame in frames:
        packer.add(frame)
    return packer.file(name, number)


class Packed:
    """An animation read back from its file."""

    def __init__(self, data):
        magic, version, self.number, size, crc, self.images, self.ips, ramps, _, name = _HEADER.unpack_from(data)
        if magic != MAGIC or version != VERSION or size != len(data) or zlib.crc32(data[16:]) != crc:
            raise ValueError("not an animation of the eye")
        self.data, self.name = data, name.rstrip(b"\0").decode("utf-8", "replace")
        at = _HEADER.size
        self.ramps = [data[at + 512 * i:at + 512 * i + 512] for i in range(ramps)]
        self.places = struct.unpack_from(f"<{self.images}I", data, at + 512 * ramps)

    def frame(self, k):
        return read_frame(self.data, self.places[max(0, min(self.images - 1, k))], self.ramps)


# ------------------------------------------------------------------ what the eye already has
LIBRARY_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "assets", "eye_clips.xz")
CLIPS = 37
SCENE0 = 40
LENGTH, DAMP, SPAN = 1024, 1 / 1024, 1 / 64


class Clip:
    """One of the 37 clips: its pictures as the eye draws them."""

    def __init__(self, library, number, name):
        self.library, self.number, self.name = library, number, name
        self.images, self.table = struct.unpack_from("<2I", library.bank, 8 * (number - 1))

    def frame(self, k):
        k = max(0, min(self.images - 1, k))
        return read_frame(self.library.bank, struct.unpack_from("<I", self.library.bank, self.table + 4 * k)[0],
                          self.library.ramps)


class Scene:
    """One of the 15 scenes: seventeen settings noted sixty times a second."""

    def __init__(self, library, number, name, first, images):
        self.library, self.number, self.name, self.first, self.images = library, number, name, first, images

    def settings(self, k):
        at = 34 * (self.first + max(0, min(self.images - 1, k)))
        values = struct.unpack_from("<17h", self.library.scores, at)
        return [v * (DAMP if 7 <= i <= 14 else SPAN) for i, v in enumerate(values)]

    def frame(self, k):
        return scene_frame(self.settings(k))


class Library:
    """The clips 1 to 37 and the scenes 40 to 54, by number."""

    def __init__(self, path=LIBRARY_PATH):
        with lzma.open(path) as source:
            data = source.read()
        magic, head, bank, scores = struct.unpack_from("<4s3I", data)
        if magic != b"OCLI":
            raise ValueError(f"{path}: not the eye's library")
        names = data[16:16 + head].decode("utf-8").split("\n")
        self.bank = data[16 + head:16 + head + bank]
        columns = struct.unpack_from(f"<{scores // 2}h", data, 16 + head + bank)
        count = len(columns) // 17
        self.scores = struct.pack(f"<{17 * count}h", *(columns[j * count + i] for i in range(count) for j in range(17)))
        ramps, ramp_count = struct.unpack_from("<2I", self.bank, 8 * CLIPS)
        self.ramps = [self.bank[ramps + 512 * i:ramps + 512 * i + 512] for i in range(ramp_count)]
        self.items = {number: Clip(self, number, names[number - 1]) for number in range(1, CLIPS + 1)}
        first = 0
        for i, line in enumerate(names[CLIPS:]):
            milliseconds, name = line.split(" ", 1)
            images = int(milliseconds) * IPS // 1000
            self.items[SCENE0 + i] = Scene(self, SCENE0 + i, name, first, images)
            first += images + 1  # one more, to draw between two

    def __getitem__(self, number):
        return self.items[number]

    def __iter__(self):
        return iter(self.items.values())


def scene_frame(q):
    """The picture of a scene from its seventeen settings (poserScene in pose.h)."""
    red, hot, ring = (255, 37, 21), (255, 71, 25), (255, 32, 22)
    lx, ly, a, b, middle, tilt, arc, tension = q[:8]
    wide, alive, charging, light = q[8], sat(q[9]), q[10], sat(q[11])
    sector = q[12] if q[12] > .002 else 0.0
    anger, charge, flare = tension * .55, charging * .75, charging * .26
    frame = Frame()
    base = mix(ring, hot, anger * .68)
    slits = []
    for i in range(30 if sector else 1):
        peak = 0.0
        if sector:
            angle = TAU * i / 30
            peak = max(0.0, .5 + .5 * (math.cos(angle) * q[14] + math.sin(angle) * q[13])) ** 15 * sector
        strength = sat(.84 - .22 * sector + .36 * peak + .14 * charge + .1 * anger) * light
        slits.append((base, strength, sat(.79 * peak + .36 * charge) * strength, 1.0))
    frame.iris = Iris(q[15], q[16], 0.0, MM * 3.7 + (79 - (wide - 1) * 26 + anger * 10 - MM * 3.7) * alive,
                      13 * MM + (174 - 13 * MM) * alive, red, .2 * light, 1.0, slits, True, True)
    color = mix(red, hot, anger * .43 + flare)
    frame.lens = Lens(lx, ly, 0.0, (2.5 * MM + (44.6 - 2.5 * MM) * alive) * wide, color,
                      mix(color, (255, 237, 225), .48 * sat(charge + flare)), light,
                      min(1.0, (.63 + anger * .22 + charge * .35) * light), .98 * light)
    if sector:
        sx, sy = flattened(q[15], q[16])
        frame.shapes[ON_IRIS].append(Shape(GLOW, .34 * sector * light, ring, x=q[15] + 150 * q[13] * sx,
                                           y=q[16] - 150 * q[14] * sy, rx=94 * sx, ry=94 * sy))
    if charging > .25:  # a flash grazes the lens: three very flat diamonds
        g, turn = smooth(.25, 1, charging), math.radians(tilt)
        w, c, s = 25 + 170 * g, math.cos(turn), math.sin(turn)
        for j in range(3):
            u = (j + 1) * 3.5 * g
            points = [(lx - w * c, ly - w * s), (lx + u * s, ly - u * c), (lx + w * c, ly + w * s), (lx - u * s, ly + u * c)]
            frame.shapes[ON_LENS].append(Shape(SHADED, (.31 if j else .93) * g, points=points, ramp=GLINT,
                                               axis=(*points[0], *points[2])))
    if a >= 226 and b >= 226:
        return frame  # the lids are out of sight
    edge, slope = smooth(0, 35, a + b), math.tan(math.radians(tilt))
    lids = FreeLids(0.0, (middle - a + tension * (54 + 107 * .095), 0.0, arc + min(29, a * .22), -107 * tension),
                    (middle + b, 0.0, arc - min(29, b * .22), 0.0), slope, lx, 168.0, lx, ly, (.12 + .49 * charging) * edge,
                    edge, color=red)
    graze = []
    for side in (0, 1):  # stronger when the edge is near the lens
        gap = lids.height(side, min(abs(lx), 272) / RADIUS) + slope * lx - ly
        force = (.13 + .33 * charging) * (1 - smooth(20, 139, abs(gap))) * edge * light
        graze.append(force if force > .002 else 0.0)
    lids.graze = tuple(graze)
    frame.lids = lids
    top, bottom = lids.height(0, 0), lids.height(1, 0)
    frame.shapes[ON_LIDS] += marks(smooth(-165, -137, top), smooth(166, 139, bottom), (144, 150, 153))
    return frame


MM = 466 / (1.32 * 25.4)  # pixels per millimetre


def flattened(x, y):
    """How much the iris of the scenes flattens when it looks aside."""
    return 1 - .055e-4 * x * x, 1 - .045 / 8100 * y * y


def marks(top, bottom, dark):
    """The marks engraved in the lids, as long as they are in sight."""
    out = []
    for alpha, color, width, line in [(top, dark, 3, [(i * 10 - 4, -169), (i * 10 + 3, -183)]) for i in (-1, 0, 1)] + [
            (bottom, dark, 1.45, [(-61, 178), (61, 178)]), (bottom, (48, 58, 63), 6, [(-12, 178), (12, 178)])]:
        if alpha > .004:
            out.append(Shape(LINE, alpha, color, rx=width, points=line))
    return out
