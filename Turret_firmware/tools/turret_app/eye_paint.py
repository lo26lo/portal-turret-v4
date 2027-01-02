"""Draws the pictures of the AMOLED eye on the PC (eye_frames.Frame) with QPainter: the same
layers, in the same order and with the same colours as the eye's own engine.

paint_eye draws the whole eye, its fixed ring included, around the painter's origin, one
unit per pixel of the eye: the caller scales it. For a view that plays, paint_behind and
paint_ring never change: only paint_moving has to be drawn again.
"""

import functools
import math

from PySide6.QtCore import QPointF, QRectF, Qt
from PySide6.QtGui import (
    QBrush,
    QColor,
    QImage,
    QLinearGradient,
    QPainter,
    QPainterPath,
    QPainterPathStroker,
    QPen,
    QPolygonF,
    QRadialGradient,
)

try:
    from . import eye_frames as ef
except ImportError:  # run as a script from tools/turret_app
    import eye_frames as ef  # type: ignore

BLACK, WHITE, FACE, ENAMEL = (0, 0, 0), (255, 255, 255), ef.rgb("#15191e"), ef.rgb("#f4f4ef")
SHARD_TAIL, SHARD_BODY = ((-.625, -1), (.625, -1)), ((-58, -45), (56, -93), (34, 37), (-14, 82))
REFLECTIONS = ((-57, 14, "#c6c9ca", 1.7, .7), (120, 156, "#6f5b5f", 1.3, 1))
# Where the edge of a lid is drawn through: every 2 pixels in the middle, where it bends, every 17 at its ends.
STATIONS = [math.copysign(270 * (abs(i) / 24) ** 1.5, i) for i in range(-24, 25)]


def qcolor(color, alpha=1.0):
    return QColor.fromRgbF(*(ef.sat(c / 255) for c in color), ef.sat(alpha))


def radial(x, y, r, stops):
    """A gradient from the centre: [(place, colour, strength)]."""
    gradient = QRadialGradient(QPointF(x, y), max(r, .01))
    for place, color, alpha in stops:
        gradient.setColorAt(place, qcolor(color, alpha))
    return QBrush(gradient)


def circle(p, x, y, r, brush):
    p.setPen(Qt.PenStyle.NoPen)
    p.setBrush(brush)
    p.drawEllipse(QPointF(x, y), r, r)


def stroke(p, shape, color, width, alpha=1.0):
    """The outline of a path, or a radius for a circle around the origin."""
    pen = QPen(color if isinstance(color, QBrush) else qcolor(color, alpha), width)
    pen.setCapStyle(Qt.PenCapStyle.RoundCap)
    pen.setJoinStyle(Qt.PenJoinStyle.RoundJoin)
    p.setPen(pen)
    p.setBrush(Qt.BrushStyle.NoBrush)
    if isinstance(shape, QPainterPath):
        p.drawPath(shape)
    else:
        p.drawEllipse(QPointF(0, 0), shape, shape)


def glow(p, x, y, r, color, alpha, profile=0):
    middle, left = (.44, .4) if profile else (.5, .38)
    circle(p, x, y, r, radial(x, y, r, [(0, color, alpha), (middle, color, alpha * left), (1, color, 0)]))


def arc(p, r, start, end, color, width, alpha=1.0):
    """Angles in degrees, from the top, clockwise."""
    pen = QPen(qcolor(color, alpha), width)
    pen.setCapStyle(Qt.PenCapStyle.RoundCap)
    p.setPen(pen)
    p.setBrush(Qt.BrushStyle.NoBrush)
    p.drawArc(QRectF(-r, -r, 2 * r, 2 * r), round((90 - end) * 16), round((end - start) * 16))


@functools.lru_cache(maxsize=1)
def backdrop():
    return radial(0, -164, 365, [(0, ef.mix(FACE, WHITE, .063), 1), (.51, ef.mix(FACE, BLACK, .57), 1),
                                 (1, ef.mix(FACE, BLACK, .14), 1)])


@functools.lru_cache(maxsize=1)
def porcelain():
    stops = [(0, "#ffffff", .7), (.25, "#fffefb", .5), (.53, "#252629", .035), (.83, "#34383e", .17), (.98, "#2f3b49", .51),
             (1, "#2f3947", .67)]
    return radial(-79, -155, 375, [(place, ef.mix(ENAMEL, ef.rgb(c), t), 1) for place, c, t in stops])


@functools.lru_cache(maxsize=8)
def slit_shapes(inner, outer):
    """A slit of the iris, upwards, and the same with the dark edge around it, 1.5 pixels wide."""
    tip = .7 * ef.MM
    slit = QPolygonF([QPointF(0, -inner), QPointF(tip, tip - outer), QPointF(0, -outer), QPointF(-tip, tip - outer)])
    path, pen = QPainterPath(), QPainterPathStroker()
    path.addPolygon(slit)
    path.closeSubpath()
    pen.setWidth(3)
    pen.setJoinStyle(Qt.PenJoinStyle.RoundJoin)
    return slit, pen.createStroke(path).united(path).toFillPolygon()


def paint_iris(p, iris):
    p.save()
    p.translate(iris.x, iris.y)
    if iris.flat:
        p.scale(*ef.flattened(iris.x, iris.y))
    p.setOpacity(iris.opacity)
    if iris.glow_alpha:
        glow(p, 0, 0, 204, iris.glow, iris.glow_alpha)
    p.rotate(math.degrees(iris.rot))
    p.setPen(Qt.PenStyle.NoPen)
    out = iris.outer
    slit, edged = slit_shapes(iris.inner, out)
    edge, dark = qcolor(ef.rgb("#060409")), qcolor(ef.rgb("#0e0808"))
    brushes = {}
    for i in range(30):
        color, strength, white, extent = iris.slits[i if len(iris.slits) == 30 else 0]
        if color not in brushes:
            rim = ef.mix(color, ef.rgb("#fff1e5"), .31) if iris.cream else color
            brushes[color] = radial(0, 0, out, [(0, ef.mix(color, BLACK, .85), 1), (.36, ef.mix(color, BLACK, .62), 1),
                                                (.65, ef.mix(color, BLACK, .12), 1), (.84, color, 1), (.985, rim, 1),
                                                (1, color, 1)])
        p.setBrush(edge)
        p.drawPolygon(edged)
        if strength < .9 or extent < .995:  # else there is nothing of it to be seen
            p.setBrush(dark)
            p.drawPolygon(slit)
        p.save()
        if extent < .995:
            p.scale(max(extent, .01), max(extent, .01))
        p.setOpacity(iris.opacity * strength)
        p.setBrush(brushes[color])
        p.drawPolygon(slit)
        p.restore()
        if white > .002:
            p.setOpacity(iris.opacity * white)
            p.setBrush(qcolor(ef.rgb("#fff4df")))
            p.drawPolygon(slit)
        p.setOpacity(iris.opacity)
        p.rotate(12)
    p.restore()


def paint_lens(p, lens):
    r, k, color, bright = lens.r, lens.light, lens.color, lens.bright
    p.save()
    p.translate(lens.x, lens.y)
    p.rotate(math.degrees(lens.rot))
    circle(p, 0, 0, r + 13, qcolor(ef.rgb("#050709")))
    stroke(p, r + 12, ef.rgb("#535153"), 1.2)
    stroke(p, r + 7, ef.rgb("#1c252d"), 3)
    for start, end, tone, width, alpha in REFLECTIONS:
        arc(p, r + 7, start, end, ef.rgb(tone), width, alpha)
    glow(p, 0, 0, r * 3.45, color, lens.halo)
    glow(p, 0, 0, r * 1.63, color, lens.core)
    p.setOpacity(k)
    glass = [(0, ef.rgb("#fffce8")), (.18, ef.mix(bright, ef.rgb("#fffde0"), .87)), (.35, ef.mix(bright, ef.rgb("#fff9e7"), .53)),
             (.56, bright), (.79, ef.mix(bright, ef.rgb("#170000"), .22)), (1, ef.mix(bright, ef.rgb("#09070b"), .76))]
    circle(p, 0, 0, r, radial(.02 * r, -.13 * r, r * 1.18, [(place, c, 1) for place, c in glass]))
    stroke(p, max(r - 1, .1), ef.mix(color, ef.rgb("#fff6ee"), .2), 2.2, .85)
    p.scale(r / 40, r / 40)
    path = QPainterPath(QPointF(-32, -10))
    for control, end in (((-22, -36), (6, -32)), ((-20, -25), (-23, -11)), ((-27, -5), (-32, -10))):
        path.quadTo(QPointF(*control), QPointF(*end))
    p.fillPath(path, qcolor(ef.rgb("#fff6ec"), .78))
    circle(p, -16, -20, 3.2, qcolor(WHITE))
    arc(p, 32, 115, 162, ef.mix(color, ef.rgb("#ffffdb"), .55), 2.8, .64)
    p.restore()


def lid_edge(lids, side):
    """The edge of a lid, from left to right."""
    if isinstance(lids, ef.FreeLids):
        points = [QPointF(x, lids.height(side, abs(x) / ef.RADIUS) + lids.slope * x) for x in STATIONS]
        path = QPainterPath(points[0])
        for point in points[1:]:
            path.lineTo(point)
        return path
    y, a, c, v = lids.bottom if side else lids.top
    path = QPainterPath(QPointF(-270, y))
    path.cubicTo(QPointF(-184, a), QPointF(-62, c), QPointF(0, v))
    path.cubicTo(QPointF(62, c), QPointF(184, a), QPointF(270, y))
    return path


def paint_lids(p, lids):
    free = isinstance(lids, ef.FreeLids)
    p.save()
    p.rotate(math.degrees(lids.rot))
    p.setOpacity(lids.opacity)
    edges = [lid_edge(lids, side) for side in (0, 1)]
    shadows = [(39, (0, 0, 0), .3 * lids.shadow), (29, ef.rgb("#040408"), .6 * lids.shadow), (19, ef.rgb("#101215"), .96)
               ] if free else [(36, (0, 0, 0), .46), (19, ef.rgb("#101215"), 1)]
    for edge in edges:
        for width, color, alpha in shadows:
            stroke(p, edge, color, width, alpha)
    for side, edge in enumerate(edges):
        shell = QPainterPath(edge)
        shell.lineTo(270, 400 if side else -400)
        shell.lineTo(-270, 400 if side else -400)
        shell.closeSubpath()
        p.fillPath(shell, porcelain())
        if free and lids.graze[side]:
            p.save()
            p.setClipPath(shell, Qt.ClipOperation.IntersectClip)
            glow(p, lids.graze_x, lids.graze_y, 154, lids.graze_color, lids.graze[side])
            p.restore()
    stroke(p, edges[0], ef.mix(ENAMEL, ef.rgb("#202d39"), .32), 4)
    stroke(p, edges[1], ef.mix(ENAMEL, WHITE, .68), 4)
    stroke(p, edges[0], ef.rgb("#33353b"), 1.4)
    light, x, reach = (lids.light, lids.light_x, lids.light_r) if free else (lids.glow, 0, 210)
    if light:
        gradient = QLinearGradient(x - reach, 0, x + reach, 0)
        for place, alpha in ((0, 0), (.5, light), (1, 0)):
            gradient.setColorAt(place, qcolor(lids.color, alpha))
        for edge in edges:
            stroke(p, edge, QBrush(gradient), 7)
    p.restore()


@functools.lru_cache(maxsize=32)
def _ramp_stops(ramp):
    if ramp == ef.GLINT:
        return [(0, qcolor(ef.rgb("#ff4220"), 0)), (.38, qcolor(ef.rgb("#ff4620"), .78)), (.5, qcolor(ef.rgb("#fffce7"))),
                (.62, qcolor(ef.rgb("#ff4620"), .78)), (1, qcolor(ef.rgb("#ff4220"), 0))]
    return [((i + .5) / 64, qcolor(color)) for i, color in enumerate(ef.ramp_colors(ramp))]


def polygon(points):
    return QPolygonF([QPointF(x, y) for x, y in points])


def paint_shape(p, shape):
    p.setOpacity(shape.alpha)
    p.setCompositionMode(QPainter.CompositionMode.CompositionMode_Plus if shape.add
                         else QPainter.CompositionMode.CompositionMode_SourceOver)
    kind = shape.kind
    if kind == ef.GLOW:
        if shape.rx > .05 and shape.ry > .05:
            p.save()
            p.translate(shape.x, shape.y)
            p.rotate(math.degrees(shape.rot))
            p.scale(1, shape.ry / shape.rx)
            glow(p, 0, 0, shape.rx, shape.color, 1, shape.profile)
            p.restore()
    elif kind == ef.DISC:
        circle(p, shape.x, shape.y, shape.rx, qcolor(shape.color))
    elif kind == ef.RING:
        p.setPen(QPen(qcolor(shape.color), shape.ry))
        p.setBrush(Qt.BrushStyle.NoBrush)
        p.drawEllipse(QPointF(shape.x, shape.y), shape.rx, shape.rx)
    elif kind == ef.LINE:
        pen = QPen(qcolor(shape.color), shape.rx)
        pen.setCapStyle(Qt.PenCapStyle.RoundCap)
        pen.setJoinStyle(Qt.PenJoinStyle.RoundJoin)
        p.setPen(pen)
        p.setBrush(Qt.BrushStyle.NoBrush)
        p.drawPolyline(polygon(shape.points))
    else:
        p.setPen(Qt.PenStyle.NoPen)
        if kind == ef.AREA:
            p.setBrush(qcolor(shape.color))
        elif kind == ef.BACKDROP:
            p.setBrush(backdrop())
        else:
            gradient = QLinearGradient(*shape.axis)
            gradient.setStops(_ramp_stops(shape.ramp))
            p.setBrush(QBrush(gradient))
        p.drawPolygon(polygon(shape.points), Qt.FillRule.WindingFill)


def _shard_tints():
    """Eight pieces of light, from red to white, then eight of the plate, the lightest with a reflection."""
    shine = ef.rgb("#fffdec")
    for i in range(16):
        u = (i - 8) / 7
        yield qcolor(ef.mix(ef.rgb("#ff2515"), shine, i / 7) if i < 8 else
                     ef.mix(ef.mix(FACE, ef.rgb("#cde4f7"), .7 * u), shine, (u - .49) * 1.6 if u > .57 else 0))


def paint_shards(p, shards):
    p.setPen(Qt.PenStyle.NoPen)
    tints = list(_shard_tints())
    plus, over = QPainter.CompositionMode.CompositionMode_Plus, QPainter.CompositionMode.CompositionMode_SourceOver
    for where, what in shards:
        x, y = (where & 4095) / 8 - ef.CENTER, ((where >> 12) & 4095) / 8 - ef.CENTER
        tone, alpha = (where >> 24) & 15, (where >> 28) / 15
        angle, length, r = (what & 255) * ef.TAU / 256, ((what >> 8) & 255) / 6, ((what >> 24) & 63) / 6
        c, s = math.cos(angle), math.sin(angle)
        p.setCompositionMode(plus)
        p.setOpacity(.44 * alpha)
        p.setBrush(tints[0 if tone < 8 else tone])
        p.drawPolygon([QPointF(x + r * (u * c - v * s), y + r * (u * s + v * c)) for u, v in SHARD_TAIL]
                      + [QPointF(x - length * s, y + length * c)])
        angle, wide = ((what >> 16) & 255) * ef.TAU / 256, r * (.24 + .76 * (what >> 30) / 3) / 64
        c, s = math.cos(angle), math.sin(angle)
        p.setCompositionMode(plus if tone < 8 else over)
        p.setOpacity(alpha)
        p.setBrush(tints[tone])
        p.drawPolygon([QPointF(x + u * wide * c - v * r / 64 * s, y + u * wide * s + v * r / 64 * c) for u, v in SHARD_BODY])


def paint_ring(p):
    """The fixed ring around what moves, and the edge of the screen."""
    hole = QPainterPath()
    hole.addEllipse(QPointF(0, 0), 233, 233)
    hole.addEllipse(QPointF(0, 0), ef.RADIUS, ef.RADIUS)
    p.fillPath(hole, qcolor(ef.rgb("#050708")))
    metal = QLinearGradient(-95, -212, 102, 215)
    for place, color in ((0, "#838e97"), (.035, "#242b30"), (.16, "#14181b"), (.48, "#06070a"), (.84, "#181c20"), (1, "#4b5156")):
        metal.setColorAt(place, QColor(color))
    stroke(p, 222, QBrush(metal), 18)
    stroke(p, 222, ef.rgb("#010305"), 6)
    stroke(p, 215, ef.rgb("#373b40"), 1.5)
    for angle in (60, 180, 300):
        arc(p, 226, angle - 3, angle + 3, ef.rgb("#06080b"), 3.6)


def paint_behind(p):
    """The dark behind the eye."""
    circle(p, 0, 0, ef.RADIUS + 1, backdrop())


def paint_moving(p, frame):
    """What lies between that dark and the ring. It goes past the ring: to be cut, or covered."""
    if frame.iris is not None:
        paint_iris(p, frame.iris)
    for layer in range(4):
        if layer == ef.ON_LENS and frame.lens is not None:
            paint_lens(p, frame.lens)
        elif layer == ef.ON_LIDS and frame.lids is not None:
            paint_lids(p, frame.lids)
        elif layer == ef.ON_TOP and frame.shards:
            p.save()
            paint_shards(p, frame.shards)
            p.restore()
        for shape in frame.shapes[layer]:
            paint_shape(p, shape)
        p.setOpacity(1)
        p.setCompositionMode(QPainter.CompositionMode.CompositionMode_SourceOver)


def paint_eye(p, frame):
    """The picture, and the ring around it."""
    p.save()
    p.setRenderHint(QPainter.RenderHint.Antialiasing)
    round_clip = QPainterPath()
    round_clip.addEllipse(QPointF(0, 0), ef.RADIUS + 1, ef.RADIUS + 1)
    p.save()
    p.setClipPath(round_clip, Qt.ClipOperation.IntersectClip)
    paint_behind(p)
    paint_moving(p, frame)
    p.restore()
    paint_ring(p)
    p.restore()


def picture(frame, size=466):
    """The eye as an image, `size` pixels wide, on black."""
    image = QImage(size, size, QImage.Format.Format_RGB32)
    image.fill(Qt.GlobalColor.black)
    p = QPainter(image)
    p.translate(size / 2, size / 2)
    p.scale(size / 466, size / 466)
    paint_eye(p, frame)
    p.end()
    return image
