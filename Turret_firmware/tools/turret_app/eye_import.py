"""Texts and pictures for the Eye studio, as the outlines the AMOLED eye draws: sharp at any size.

text_art: the letters of a font, on a line or around the eye, with a dark edge if wanted.
picture_art: a PNG, JPG, GIF, SVG... reduced to a few flat colours, each patch of colour
becoming an outline. Made for logos, drawings, emojis and animated GIFs; a photo looks like a poster.

Both give the `art` of a sticker (eye_project.Sticker): [(seconds, [(colour or None, [outline])])],
around its centre; None is the colour of the sticker.
"""

import math
from dataclasses import dataclass

import numpy as np
from PySide6.QtCore import QPointF, QSize, Qt
from PySide6.QtGui import (
    QFont,
    QFontMetricsF,
    QImage,
    QImageReader,
    QPainterPath,
    QPainterPathStroker,
    QPolygonF,
    QTransform,
)

try:
    from . import eye_outline
except ImportError:  # run as a script from tools/turret_app
    import eye_outline  # type: ignore

EDGE = "#0b0d12"          # around the letters
LETTERS = 60              # pixels, the height of a text at size 1
SIDE = 240                # pixels, the larger side of a picture at size 1
STILL, MOVING = 960, 480  # the same when it is traced: one picture, one of an animated GIF
PICTURES = 150            # of an animated GIF
SHAPES, POINTS = 150, 8000  # of one picture; the smallest patches are left out
# Detail, in pixels of the eye: blur of the patches before their outline, gap allowed to the outline, smallest patch, thinnest one.
DETAILS = {"Simple": (.5, .4, 30, 1), "Normal": (.3, .2, 8, .4), "Fine": (.15, .1, 2, .1)}
SUFFIXES = ("png", "jpg", "jpeg", "gif", "svg", "bmp", "webp", "ico")


def polygon(points):
    return QPolygonF([QPointF(x, y) for x, y in points])


# ------------------------------------------------------------------ texts
def outlines(path, gap=.1):
    """The filled outlines of a QPainterPath, each with its holes."""
    path.setFillRule(Qt.FillRule.WindingFill)
    zoom = 1.6 / gap  # Qt breaks the curves for the pixels of the screen: finer for us
    loops = []
    for polygon in path.simplified().toSubpathPolygons(QTransform.fromScale(zoom, zoom)):
        points = [(p.x() / zoom, p.y() / zoom) for p in polygon]
        if len(points) > 1 and math.dist(points[0], points[-1]) < .01:
            points.pop()
        points = eye_outline.simplified(points, gap)
        if len(points) > 2 and abs(eye_outline.area(points)) > .2:
            loops.append(points)
    return nested(loops)


def nested(loops):
    """Loops inside one another: the first ones are filled, those right inside are holes, and so on."""
    shapes = [polygon(loop) for loop in loops]
    sizes = [abs(eye_outline.area(loop)) for loop in loops]
    around = [[j for j in range(len(loops)) if sizes[j] > sizes[i]
               and shapes[j].containsPoint(QPointF(*loops[i][0]), Qt.FillRule.OddEvenFill)] for i in range(len(loops))]
    out = []
    for i, loop in enumerate(loops):
        if len(around[i]) % 2 == 0:
            holes = [loops[j] for j in range(len(loops)) if i in around[j] and len(around[j]) == len(around[i]) + 1]
            out.append(eye_outline.with_holes(loop, holes) if holes else loop)
    return out


def text_art(text, family="", bold=True, edge=True, radius=0.0, size=1.0):
    """The letters of a text, several lines centred under each other; `radius`: written around the
    eye at this distance from its centre, the middle of the text at the top (one line).
    `size`: how large it will be shown, for curves without facets."""
    font = QFont(family) if family else QFont()
    font.setPixelSize(LETTERS)
    font.setBold(bold)
    font.setHintingPreference(QFont.HintingPreference.PreferNoHinting)
    metrics = QFontMetricsF(font)
    path = QPainterPath()
    if radius > 0:
        line = " ".join(text.split("\n"))
        at = -metrics.horizontalAdvance(line) / 2
        for i, letter in enumerate(line):
            # Where the letter starts within the word: with the kerning of the font.
            start = at + metrics.horizontalAdvance(line[:i + 1]) - metrics.horizontalAdvance(letter)
            width = metrics.horizontalAdvance(letter)
            one = QPainterPath()
            one.addText(-width / 2, metrics.capHeight() / 2, font, letter)
            turn = (start + width / 2) / radius
            path.addPath(QTransform().rotateRadians(turn).translate(0, -radius).map(one))
    else:
        lines = text.split("\n")
        for i, line in enumerate(lines):
            y = (i - (len(lines) - 1) / 2) * metrics.lineSpacing() * .9 + metrics.capHeight() / 2
            path.addText(-metrics.horizontalAdvance(line) / 2, y, font, line)
    gap = .1 / max(1.0, size)
    layers = [(None, outlines(path, gap))]
    if edge:
        stroker = QPainterPathStroker()
        stroker.setWidth(LETTERS * .2)
        stroker.setJoinStyle(Qt.PenJoinStyle.RoundJoin)
        path.setFillRule(Qt.FillRule.WindingFill)
        layers.insert(0, (EDGE, outlines(stroker.createStroke(path).united(path), gap)))
    return [(0.0, [(tone, shapes) for tone, shapes in layers if shapes])]


# ------------------------------------------------------------------ pictures
@dataclass
class Source:
    """The pictures of a file: (seconds, array of red, green, blue, opacity, how many times it was enlarged).
    `clean`: without the noise of the formats that lose something."""

    pictures: list
    clean: bool


def read_pictures(path):
    """The Source of a file, for picture_art; ValueError if it cannot be read."""
    reader = QImageReader(path)
    reader.setAutoTransform(True)
    moving = reader.supportsAnimation() and reader.imageCount() != 1
    side, size, kind = MOVING if moving else STILL, reader.size(), bytes(reader.format())
    if kind.startswith(b"svg") and size.isValid():
        reader.setScaledSize(size.scaled(QSize(side, side), Qt.AspectRatioMode.KeepAspectRatio))
    out = []
    while len(out) < (PICTURES if moving else 1):
        image = reader.read()
        if image.isNull():
            break
        zoom = side / max(image.width(), image.height())
        out.append((max(.02, reader.nextImageDelay() / 1000) if moving else 0.0, pixels(image, side), max(1.0, zoom)))
    if not out:
        raise ValueError(reader.errorString())
    return Source(out, kind in (b"svg", b"svgz", b"png", b"bmp", b"ico"))


def pixels(image, side):
    """An image as an array, its larger side near `side`. The pixels of a small drawing stay square."""
    image = image.convertToFormat(QImage.Format.Format_RGBA8888)
    longest = max(image.width(), image.height())
    if longest <= 64 and is_pixel_art(as_array(image)):
        zoom = max(1, side // longest)
        image = image.scaled(image.size() * zoom, Qt.AspectRatioMode.IgnoreAspectRatio, Qt.TransformationMode.FastTransformation)
    elif longest != side:
        image = image.convertToFormat(QImage.Format.Format_RGBA8888_Premultiplied).scaled(
            QSize(side, side), Qt.AspectRatioMode.KeepAspectRatio,
            Qt.TransformationMode.SmoothTransformation).convertToFormat(QImage.Format.Format_RGBA8888)
    return as_array(image)


def as_array(image):
    rows = np.frombuffer(image.constBits(), np.uint8).reshape(image.height(), image.bytesPerLine())
    return rows[:, :4 * image.width()].reshape(image.height(), image.width(), 4).copy()


def is_pixel_art(pixel):
    shown = pixel[pixel[..., 3] > 0]
    return bool(np.isin(pixel[..., 3], (0, 255)).all()) and len(np.unique(shown[:, :3], axis=0)) <= 24


WEIGHTS = np.sqrt(np.array([2.0, 4.0, 3.0]))  # how much the eye sees red, green and blue


def is_drawing(colors):
    """Patches of colour, and not the thousand shades of a photo."""
    counts = np.unique(colors // 8 @ np.array([1, 32, 1024]), return_counts=True)[1]
    return bool(np.sort(counts)[-24:].sum() > .5 * len(colors))


def palette(colors, count):
    """The few colours that stand best for many (n, 3): the most seen and the most different, then k-means."""
    bins, where = np.unique(colors // 8 @ np.array([1, 32, 1024]), return_inverse=True)
    weight = np.bincount(where).astype(float)
    mean = np.stack([np.bincount(where, colors[:, i]) for i in range(3)], 1) / weight[:, None]
    spot = mean * WEIGHTS
    centers = [spot[weight.argmax()]]
    gap = ((spot - centers[0]) ** 2).sum(1)
    while len(centers) < min(count, len(bins)) and gap.max() > 200:
        centers.append(spot[(gap * np.sqrt(weight)).argmax()])
        gap = np.minimum(gap, ((spot - centers[-1]) ** 2).sum(1))
    centers = np.array(centers)
    for _ in range(12):
        nearest = distances(spot, centers).argmin(1)
        for k in range(len(centers)):
            mine = nearest == k
            if mine.any():
                centers[k] = np.average(spot[mine], axis=0, weights=weight[mine])
    kept = []
    for center in centers:  # two that look the same are one
        if all(((center - other) ** 2).sum() > 400 for other in kept):
            kept.append(center)
    return np.array(kept) / WEIGHTS


def distances(spots, centers):
    return ((spots[:, None, :] - centers[None]) ** 2).sum(-1)


def without_blends(tones, pictures):
    """The colours less those only seen along the edge between two others: their mix, not a patch."""
    spots = (tones * WEIGHTS).astype(np.float32)
    seen, thick = np.zeros(len(tones)), np.zeros(len(tones))
    for _, pixel, zoom in pictures:
        labels = np.stack([((pixel[..., :3] * WEIGHTS - spot) ** 2).sum(-1) for spot in spots]).argmin(0)
        for k in range(len(tones)):
            mask = (labels == k) & (pixel[..., 3] > 127)
            seen[k] += mask.sum()
            thick[k] += (~widen(~mask, 3 if zoom < 2.5 else 7)).sum()
    kept = list(range(len(tones)))
    for k in np.argsort(thick / np.maximum(seen, 1)).tolist():
        others = [i for i in kept if i != k]
        if thick[k] < .1 * seen[k] and any(blend(spots[k], spots[a], spots[b]) for a in others for b in others if a < b):
            kept = others
    return tones[kept]


def blend(c, a, b):
    """c is a mix of a and b."""
    way = b - a
    t = ((c - a) @ way) / max(1e-6, way @ way)
    return -.02 < t < 1.02 and ((a + t * way - c) ** 2).sum() < 2500


def even(pixel, zoom):
    """Where the picture does not change from a pixel to the next: away from the edges."""
    image = pixel.astype(np.int16)
    quiet = np.ones(image.shape[:2], bool)
    for axis in (0, 1):
        same = np.abs(np.diff(image, axis=axis)).max(-1) <= max(2, 18 / zoom)
        first, second = [slice(None)] * 2, [slice(None)] * 2
        first[axis], second[axis] = slice(None, -1), slice(1, None)
        quiet[tuple(first)] &= same
        quiet[tuple(second)] &= same
    return quiet


def widen(mask, reach):
    """The mask and what is within `reach` pixels of it (in a diamond-like square)."""
    for axis in (0, 1):
        for step in (1, 2, 4, 8)[:reach.bit_length()]:
            grown = mask.copy()
            first, second = [slice(None)] * 2, [slice(None)] * 2
            first[axis], second[axis] = slice(None, -step), slice(step, None)
            grown[tuple(first)] |= mask[tuple(second)]
            grown[tuple(second)] |= mask[tuple(first)]
            mask = grown
    return mask


def shares(pixel, zoom, tones, plain):
    """How much of each pixel belongs to each colour, then to the outside: (colours + 1, height, width).
    `plain`: a drawing, where a pixel on an edge is a mix of the two patches it separates."""
    height, width = pixel.shape[:2]
    spots = (pixel[..., :3] * WEIGHTS).astype(np.float32)
    centers = (tones * WEIGHTS).astype(np.float32)
    gaps = np.stack([((spots - center) ** 2).sum(-1) for center in centers])
    first = gaps.argmin(0)
    out = np.zeros((len(tones) + 1, height, width), np.float32)
    if plain and len(tones) > 1:
        quiet = even(pixel, zoom)
        near = np.stack([widen(quiet & (first == k), 7 if zoom < 2.5 else 15) for k in range(len(tones))])
        gaps[~near & near.any(0)] = np.inf  # only the colours found around
        first = gaps.argmin(0)
        np.put_along_axis(gaps, first[None], np.inf, 0)
        second = gaps.argmin(0)
        way = centers[second] - centers[first]
        part = ((spots - centers[first]) * way).sum(-1) / np.maximum((way ** 2).sum(-1), 1)
        part[quiet | np.isinf(gaps.min(0))] = 0
        np.put_along_axis(out, second[None], np.clip(part, 0, .5)[None], 0)
        np.put_along_axis(out, first[None], 1 - np.clip(part, 0, .5)[None], 0)
    else:
        np.put_along_axis(out, first[None], 1, 0)
    opacity = pixel[..., 3].astype(np.float32) / 255
    out *= opacity
    out[-1] = 1 - opacity
    return out


def flood(same, start):
    """What can be reached from `start` without leaving `same`."""
    inner = np.pad(same, 1)
    rows = np.cumsum(~inner.ravel()).reshape(inner.shape)  # a number for each run of pixels
    columns = np.cumsum(~inner.T.ravel()).reshape(inner.T.shape).T
    reached, before = np.pad(start, 1) & inner, -1
    while (count := int(reached.sum())) != before:
        before = count
        for runs in (rows, columns):
            reached = (np.bincount(runs.ravel(), reached.ravel()) > 0)[runs] & inner
    return reached[1:-1, 1:-1]


def without_background(share):
    """The colour that surrounds the picture goes to the outside, from the border inwards."""
    labels = share.argmax(0)
    outside = len(share) - 1
    border = np.concatenate([labels[0], labels[-1], labels[:, 0], labels[:, -1]])
    border = border[border != outside]
    if not len(border):
        return share
    k = int(np.bincount(border).argmax())
    edge = np.zeros(labels.shape, bool)
    edge[0] = edge[-1] = edge[:, 0] = edge[:, -1] = True
    around = widen(flood(labels == k, edge), 7)  # the mixed pixels of its edge too
    share[outside][around] += share[k][around]
    share[k][around] = 0
    return share


def soften(field, times):
    """A light blur, `times` times."""
    for _ in range(times):
        for axis in (0, 1):
            wide = np.pad(field, [(1, 1) if i == axis else (0, 0) for i in (0, 1)], mode="edge")
            left, middle, right = ([slice(None)] * 2 for _ in range(3))
            left[axis], middle[axis], right[axis] = slice(None, -2), slice(1, -1), slice(2, None)
            field = (wide[tuple(left)] + 2 * wide[tuple(middle)] + wide[tuple(right)]) / 4
    return field


# Marching squares. Corners inside a square: 1 upper left, 2 upper right, 4 lower right, 8 lower left;
# its sides: 0 top, 1 left, 2 bottom, 3 right. From which side to which the outline goes, inside on its right.
_WAYS = {1: [(0, 1)], 2: [(3, 0)], 3: [(3, 1)], 4: [(2, 3)], 5: [(0, 1), (2, 3)], 6: [(2, 0)], 7: [(2, 1)], 8: [(1, 2)],
         9: [(0, 2)], 10: [(3, 0), (1, 2)], 11: [(3, 2)], 12: [(1, 3)], 13: [(0, 3)], 14: [(1, 0)]}


def contours(field, level=.5):
    """The closed outlines of what is above `level`, in pixels; those of the holes turn the other way."""
    v = np.pad(field, 1)
    width = v.shape[1]
    up = (v > level).astype(np.int8)
    case = up[:-1, :-1] + 2 * up[:-1, 1:] + 4 * up[1:, 1:] + 8 * up[1:, :-1]
    following = {}
    for kind, ways in _WAYS.items():
        i, j = np.nonzero(case == kind)
        cell = i * width + j
        side = (2 * cell, 2 * cell + 1, 2 * (cell + width), 2 * (cell + 1) + 1)  # a number for each side of the grid
        for start, end in ways:
            following.update(zip(side[start].tolist(), side[end].tolist()))
    flat, out = v.ravel(), []
    while following:
        first, at = following.popitem()
        loop = [first]
        while at != first:
            loop.append(at)
            at = following.pop(at)
        ids = np.array(loop)
        cell, down = ids // 2, ids % 2
        a, b = flat[cell], flat[cell + np.where(down, width, 1)]
        t = (level - a) / (b - a)
        out.append(np.stack([cell % width + np.where(down, 0, t) - .5, cell // width + np.where(down, t, 0) - .5], 1))
    return out


def trace(share, order, scale, blur, gap, smallest, thinnest):
    """[(colour number, [outlines])] of a picture given by shares(). Each colour is laid over the ones
    before it, which go on below: no gap between two patches."""
    height, width = share.shape[1:]
    times = round(2 * (blur / scale) ** 2)  # of soften(): each adds half a pixel squared
    found = []  # (size, rank of its colour, outline with its holes)
    for rank, k in enumerate(order):
        if not (share[k] > .5).any():
            continue
        outer, holes = [], []
        for loop in contours(soften(share[order[rank:]].sum(0), times)):
            loop = (loop - (width / 2, height / 2)) * scale
            size = eye_outline.area(loop)
            length = np.hypot(*(loop - np.roll(loop, 1, 0)).T).sum()
            if abs(size) >= smallest and 2 * abs(size) >= thinnest * length:  # not a speck, not a thread between two patches
                (outer if size > 0 else holes).append((abs(size), eye_outline.simplified(loop, gap)))
        outer.sort(key=lambda item: item[0])
        mine, patches = [[] for _ in outer], [polygon(points) for _, points in outer]
        for size, hole in holes:
            for i, patch in enumerate(patches):
                if outer[i][0] > size and patch.containsPoint(QPointF(*hole[0]), Qt.FillRule.OddEvenFill):
                    mine[i].append([(x, y) for x, y in hole])
                    break
        for (size, points), inside in zip(outer, mine):
            points = [(x, y) for x, y in points]
            if len(points) > 2:
                found.append((size, rank, eye_outline.with_holes(points, inside) if inside else points))
    found.sort(key=lambda item: -item[0])
    points, kept = 0, []
    for item in found[:SHAPES]:
        points += len(item[2])
        if points > POINTS:
            break
        kept.append(item)
    layers = {}
    for _, rank, points in kept:
        layers.setdefault(rank, []).append([(round(float(x), 2), round(float(y), 2)) for x, y in points])
    return [(order[rank], layers[rank]) for rank in sorted(layers)]


def picture_art(source, colors=6, detail="Normal", remove_background=False):
    """The art of a Source, one picture after the other (a generator: a GIF takes a few seconds)."""
    pictures = source.pictures
    step = max(1, len(pictures) // 4)
    shown = np.concatenate([pixel[pixel[..., 3] > 127] for _, pixel, _ in pictures[::step]])[:, :3].astype(np.int64)
    if not len(shown):
        raise ValueError("this picture is empty")
    flat = np.concatenate([pixel[(pixel[..., 3] > 127) & even(pixel, zoom)] for _, pixel, zoom in pictures[::step]])[:, :3]
    plain, order = is_drawing(shown), None
    tones = palette(flat.astype(np.int64) if plain and len(flat) > .1 * len(shown) else shown, colors)
    if plain:
        tones = without_blends(tones, pictures[::step])
    blur, gap, smallest, thinnest = DETAILS[detail]
    if not plain or len(pictures) > 1:  # the grain of a photo, the scattered dots of a GIF
        blur *= 2.5
    elif source.clean:  # its edges are exact: thin lines stay
        blur, thinnest = blur / 3, thinnest / 4
    for seconds, pixel, zoom in pictures:
        share = shares(pixel, zoom, tones, plain)
        if remove_background:
            share = without_background(share)
        if order is None:  # the most seen first, the others over it
            order = np.argsort(-share[:-1].sum((1, 2))).tolist()
        art = trace(share, order, SIDE / max(pixel.shape[:2]), blur, gap, smallest, thinnest)
        yield seconds, [("#%02x%02x%02x" % tuple(int(round(c)) for c in tones[k]), shapes) for k, shapes in art]


def weight(art):
    """(shapes, points) of the heaviest picture of an art."""
    return max(((sum(len(shapes) for _, shapes in layers), sum(len(points) for _, shapes in layers for points in shapes))
                for _, layers in art), key=lambda item: item[1], default=(0, 0))
