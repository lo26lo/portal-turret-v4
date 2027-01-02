"""Broken lines and outlines for the AMOLED eye (plain geometry, no Qt): what its drawing engine
cannot take as it is, cut or redrawn with what it can; the holes of letters and pictures.

Points are (x, y) in pixels from the centre of the eye, y down. The engine fills an outline
where it goes around in one direction or the other; a hole turns the other way, and is tied to
its outline by a path there and back, which draws nothing (with_holes).
"""

import math

import numpy as np


def area(points):
    """Signed: the sign tells which way the outline turns."""
    total = 0.0
    x0, y0 = points[-1]
    for x, y in points:
        total += x0 * y - x * y0
        x0, y0 = x, y
    return total / 2


def part(points, a, b, c):
    """What is left of an outline where a x + b y <= c."""
    out = []
    x0, y0 = points[-1]
    d0 = a * x0 + b * y0 - c
    for x, y in points:
        d = a * x + b * y - c
        if (d > 0) != (d0 > 0):
            t = d0 / (d0 - d)
            out.append((x0 + (x - x0) * t, y0 + (y - y0) * t))
        if d <= 0:
            out.append((x, y))
        x0, y0, d0 = x, y, d
    return out


def inside(points, reach):
    """What is left of an outline in the square of +-reach around the centre."""
    for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        if len(points) < 3:
            return []
        points = part(points, a, b, reach)
    return points if len(points) > 2 else []


def pieces(points, most, depth=8):
    """An outline of more than `most` points as several, cut between two rows or two columns of
    pixels: together they show the same thing."""
    if len(points) <= most:
        return [points]
    xs, ys = sorted(x for x, _ in points), sorted(y for _, y in points)
    wide = xs[-1] - xs[0] > ys[-1] - ys[0]
    middle = round((xs if wide else ys)[len(points) // 2])
    halves = [half for half in (part(points, wide, not wide, middle), part(points, -wide, -(not wide), -middle))
              if len(half) > 2]
    if not depth or any(len(half) >= len(points) for half in halves):  # no good cut: thinned out
        step = len(points) / most
        return [[points[int(i * step)] for i in range(most)]]
    return [piece for half in halves for piece in pieces(half, most, depth - 1)]


def cut_line(points, reach, longest, most):
    """A broken line as several: inside the square of +-reach, without a segment longer than
    `longest`, of `most` points each at most."""
    out, current = [], []
    if len(points) == 1:
        return [points] if max(abs(points[0][0]), abs(points[0][1])) <= reach else []
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        dx, dy, start, end = x1 - x0, y1 - y0, 0.0, 1.0
        for step, room in ((-dx, x0 + reach), (dx, reach - x0), (-dy, y0 + reach), (dy, reach - y0)):
            if step < 0:
                start = max(start, room / step)
            elif step > 0:
                end = min(end, room / step)
            elif room < 0:
                end = -1.0
        if start > end:
            current = []
            continue
        first, last = (x0 + dx * start, y0 + dy * start), (x0 + dx * end, y0 + dy * end)
        if not current or current[-1] != first or len(current) >= most:
            current = [first]
            out.append(current)
        count = max(1, math.ceil(math.dist(first, last) / longest))
        for i in range(1, count + 1):
            if len(current) >= most:
                current = [current[-1]]
                out.append(current)
            current.append(last if i == count else (first[0] + (last[0] - first[0]) * i / count,
                                                    first[1] + (last[1] - first[1]) * i / count))
        if end < 1:
            current = []
    return out


def _bow(x, y, r, start, turn):
    """Points of a round joint or end, without the first one."""
    count = max(1, math.ceil(abs(turn) / (2 * math.acos(max(0.0, 1 - .06 / max(r, .1))))))
    return [(x + r * math.cos(start + turn * i / count), y + r * math.sin(start + turn * i / count)) for i in range(1, count + 1)]


def _side(path, r, closed):
    """The path seen from its left, r away; round where it turns away from that side."""
    count = len(path)
    headings = [math.atan2(path[(i + 1) % count][1] - path[i][1], path[(i + 1) % count][0] - path[i][0]) for i in range(count)]
    out = []
    if not closed:
        x, y = path[0]
        out.append((x + r * math.sin(headings[0]), y - r * math.cos(headings[0])))
    for i in range(0 if closed else 1, count if closed else count - 1):
        x, y = path[i]
        before, after = headings[i - 1], headings[i]
        turn = math.remainder(after - before, 2 * math.pi)
        if turn > 0:  # to the right (y goes down): this side opens
            out.append((x + r * math.sin(before), y - r * math.cos(before)))
            out += _bow(x, y, r, before - math.pi / 2, turn)
            continue
        back = r * math.tan(min(-turn, 3.1) / 2)
        if back <= min(math.dist(path[i - 1], path[i]), math.dist(path[i], path[(i + 1) % count])):  # both sides meet
            out.append((x + r * math.sin(before) - back * math.cos(before), y - r * math.cos(before) - back * math.sin(before)))
        else:
            out += [(x + r * math.sin(before), y - r * math.cos(before)), (x, y),
                    (x + r * math.sin(after), y - r * math.cos(after))]
    if not closed:
        x, y = path[-1]
        heading = headings[-2]
        out.append((x + r * math.sin(heading), y - r * math.cos(heading)))
        out += _bow(x, y, r, heading - math.pi / 2, math.pi)
    return out


def wide_line(points, width):
    """The outline of a broken line with round joints and ends; closed if it ends where it starts."""
    path = [points[0]]
    for p in points[1:]:
        if math.dist(p, path[-1]) > .02:
            path.append(p)
    r = width / 2
    closed = len(path) > 3 and math.dist(path[0], path[-1]) < .02
    if closed:
        path.pop()
        sides = sorted((_side(path, r, True), _side(path[::-1], r, True)), key=lambda side: abs(area(side)))
        return with_holes(sides[1], [sides[0]])
    if len(path) == 1:
        (x, y), = path
        return _bow(x, y, r, 0, 2 * math.pi)
    return _side(path, r, False) + _side(path[::-1], r, False)


def with_holes(outline, holes):
    """One outline for a shape and its holes."""
    out, way = list(outline), area(outline)
    for hole in holes:
        if (area(hole) > 0) == (way > 0):
            hole = hole[::-1]
        x, y = hole[0]
        k = min(range(len(outline)), key=lambda i: (outline[i][0] - x) ** 2 + (outline[i][1] - y) ** 2)
        k = out.index(outline[k])
        out[k + 1:k + 1] = [*hole, hole[0], out[k]]
    return out


def simplified(points, tolerance):
    """The outline with fewer points, nowhere further than `tolerance` from the first one (Douglas-Peucker)."""
    count = len(points)
    if count < 4:
        return list(points)
    ring = np.array(points, float)
    first = int(((ring - ring.mean(0)) ** 2).sum(1).argmax())  # a corner: the first point is always kept
    points = [*points[first:], *points[:first]]
    ring = np.array([*points, points[0]], float)
    far = int(((ring[:-1] - ring[0]) ** 2).sum(1).argmax())
    keep, todo = {0, far}, [(0, far), (far, count)]
    while todo:
        a, b = todo.pop()
        if b - a < 2:
            continue
        way = ring[b] - ring[a]
        inner = ring[a + 1:b] - ring[a]
        length = math.hypot(*way)
        gaps = np.abs(inner[:, 0] * way[1] - inner[:, 1] * way[0]) / length if length > 1e-9 else np.hypot(*inner.T)
        where = int(gaps.argmax())
        if gaps[where] > tolerance:
            keep.add(a + 1 + where)
            todo += [(a, a + 1 + where), (a + 1 + where, b)]
    return [points[i] for i in sorted(keep)]
