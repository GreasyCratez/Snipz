"""art.py - the print on Snipz, drawn from code: strips of tape cut out of paper, snipped apart and laid down a little
askew, a pair of scissors' cut lines, and our own cut-paper lettering. Flat page pixels. MIT, (c) 2026 GreasyCratez."""
import math
import random

# cut-paper capitals on a 6 x 9 grid: straight scissor cuts only (outline, then holes)
LETTERS = {
    "S": [[(0.4, 0), (6, .2), (5.7, 2.2), (2.2, 2.1), (2.1, 3.3), (5.8, 3.5), (6, 8.6), (5.3, 9), (0, 8.8), (.3, 6.7), (3.8, 6.9), (3.9, 5.5), (.2, 5.4), (0, .5)]],
    "N": [[(0, .2), (2.2, 0), (3.9, 4.2), (3.8, 0), (6, .2), (5.8, 9), (3.8, 8.8), (2.1, 4.9), (2.2, 9), (0, 8.8)]],
    "I": [[(1.6, 0), (4.3, .2), (4.5, 9), (1.8, 8.8)]],
    "P": [[(0, 0), (5.4, .2), (6, 1), (5.8, 5.6), (5, 6), (2.3, 5.9), (2.2, 9), (0, 8.8)], [(2.2, 2), (3.8, 2.1), (3.7, 3.9), (2.2, 3.8)]],
    "Z": [[(.2, 0), (6, .3), (5.8, 2.4), (2.9, 6.7), (6, 6.8), (5.8, 9), (0, 8.8), (.1, 6.6), (3.1, 2.3), (0, 2.1)]],
}


def word(d, text, cx, y, step, fill, shadow, hole):
    """Cut-paper letters, each tipped its own way, with a paper shadow. Returns the box."""
    rnd = random.Random(5)
    w = len(text) * 6 * step + (len(text) - 1) * step * 1.3
    x = cx - w / 2
    for c in text:
        a = math.radians(rnd.uniform(-5, 5))
        dy = rnd.uniform(-1.5, 1.5)
        mx, my = x + 3 * step, y + 4.5 * step + dy

        def place(p, off=0.0):
            u, v = (p[0] - 3) * step, (p[1] - 4.5) * step
            return (mx + u * math.cos(a) - v * math.sin(a) + off, my + u * math.sin(a) + v * math.cos(a) + off)
        polys = LETTERS[c]
        d.polygon([place(p, 3.0) for p in polys[0]], fill=shadow)
        d.polygon([place(p) for p in polys[0]], fill=fill)
        for h in polys[1:]:
            d.polygon([place(p) for p in h], fill=hole)
        x += 7.3 * step
    return (cx - w / 2, y - 3, cx + w / 2, y + 9 * step + 4)


def tape(d, x0, y0, x1, y1, width, fill, shadow, mark, seed=1):
    """One length of tape from (x0, y0) to (x1, y1), both ends snipped on a slant, with a shadow and two fine edge lines."""
    rnd = random.Random(seed)
    dx, dy = x1 - x0, y1 - y0
    n = math.hypot(dx, dy)
    tx, ty, nx, ny = dx / n, dy / n, -dy / n, dx / n
    h = width / 2
    s0, s1 = rnd.uniform(-.8, .8) * h, rnd.uniform(-.8, .8) * h
    q = [(x0 + nx * h + tx * s0, y0 + ny * h + ty * s0), (x1 + nx * h + tx * s1, y1 + ny * h + ty * s1),
         (x1 - nx * h - tx * s1, y1 - ny * h - ty * s1), (x0 - nx * h - tx * s0, y0 - ny * h - ty * s0)]
    d.polygon([(px + 2.5, py + 3) for px, py in q], fill=shadow)
    d.polygon(q, fill=fill)
    for k in (-.62, .62):
        d.line([(x0 + nx * h * k, y0 + ny * h * k), (x1 + nx * h * k, y1 + ny * h * k)], fill=mark, width=1)


def cutline(d, pts, fill, dash=7.0, gap=5.0, width=1.6):
    """A dashed "cut here" line."""
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        n = math.hypot(bx - ax, by - ay)
        t = 0.0
        while t < n:
            e = min(n, t + dash)
            d.line([(ax + (bx - ax) * t / n, ay + (by - ay) * t / n), (ax + (bx - ax) * e / n, ay + (by - ay) * e / n)], fill=fill, width=width)
            t += dash + gap


def scissors(d, x, y, s, ang, fill, hole):
    """Our own small pair of scissors, blades towards `ang` degrees."""
    a = math.radians(ang)
    P = lambda u, v: (x + (u * math.cos(a) - v * math.sin(a)) * s, y + (u * math.sin(a) + v * math.cos(a)) * s)  # noqa: E731
    for side in (-1, 1):
        d.polygon([P(-2, side * 1), P(22, side * -5), P(20, side * -1.5), P(1, side * 3)], fill=fill)
        d.line([P(0, side * 1), P(-9, side * 6)], fill=fill, width=max(1, 2.4 * s))
        cx, cy = P(-13, side * 8)
        d.ellipse([cx - 6 * s, cy - 6 * s, cx + 6 * s, cy + 6 * s], fill=fill)
        d.ellipse([cx - 2.8 * s, cy - 2.8 * s, cx + 2.8 * s, cy + 2.8 * s], fill=hole)
    d.ellipse([x - 1.6 * s, y - 1.6 * s, x + 1.6 * s, y + 1.6 * s], fill=hole)
