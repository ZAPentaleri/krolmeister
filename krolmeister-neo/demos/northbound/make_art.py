"""Part of the Krolmeister Project (2019-2026).

Draws The Northbound Mail's pictures in code: flat shapes on a canvas (krolmeister-engine/tools/neo_art.py), written
as PNG with Python's own zlib. Scenes and close-ups are 1280x720 (the scene's part), laid out on a 640 by 400 grid
(Big) with round shapes and lettering kept true; photos 640x400, items 64x64, flags 120x80, the receiver's
loudspeaker 340x300. Short words on the pictures use a small block alphabet drawn here.

    python krolmeister-neo/demos/northbound/make_art.py
"""
import math
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "krolmeister-engine", "tools"))
from neo_art import Canvas  # noqa: E402

# ── the shared palette (the Aurora and the coast) ──
SEA_DEEP, SEA_MID, FOAM = (46, 74, 85), (79, 116, 128), (169, 195, 199)
SKY_DAY, SKY_EVE, SKY_NIGHT = (201, 214, 220), (108, 125, 154), (28, 35, 51)
WHITE, HULL, FUNNEL, TEAK, BRASS = (242, 239, 230), (30, 30, 30), (181, 51, 42), (138, 90, 51), (201, 162, 74)
FJELL, ROCK, SAND = (63, 94, 58), (110, 106, 99), (216, 210, 196)
PAPER, INK, WAX = (233, 223, 199), (43, 43, 43), (158, 31, 31)
CREAM, GREEN_WALL, BROWN = (232, 226, 210), (127, 163, 142), (120, 84, 56)

# ── a small block alphabet, five by seven ──
GLYPHS = {
    "A": ".###.#...##...#######...##...##...#", "B": "####.#...##...#####.#...##...#####.",
    "C": ".###.#...##....#....#....#...#.###.", "D": "####.#...##...##...##...##...#####.",
    "E": "######....#....####.#....#....#####", "F": "######....#....####.#....#....#....",
    "G": ".###.#...##....#.####...##...#.####", "H": "#...##...##...#######...##...##...#",
    "I": ".###...#....#....#....#....#...###.", "J": "..###...#....#....#....#.#..#..##..",
    "K": "#...##..#.#.#..##...#.#..#..#.#...#", "L": "#....#....#....#....#....#....#####",
    "M": "#...###.###.#.##.#.##...##...##...#", "N": "#...##...###..##.#.##..###...##...#",
    "O": ".###.#...##...##...##...##...#.###.", "P": "####.#...##...#####.#....#....#....",
    "Q": ".###.#...##...##...##.#.##..#..##.#", "R": "####.#...##...#####.#.#..#..#.#...#",
    "S": ".#####....#.....###.....#....#####.", "T": "#####..#....#....#....#....#....#..",
    "U": "#...##...##...##...##...##...#.###.", "V": "#...##...##...##...##...#.#.#...#..",
    "W": "#...##...##...##.#.##.#.##.#.#.#.#.", "X": "#...##...#.#.#...#...#.#.#...##...#",
    "Y": "#...##...#.#.#...#....#....#....#..", "Z": "#####....#...#...#...#...#....#####",
    "0": ".###.#...##..###.#.###..##...#.###.", "1": "..#...##....#....#....#....#...###.",
    "2": ".###.#...#....#...#...#...#...#####", "3": "####.....#....#.###.....#....#####.",
    "4": "...#...##..#.#.#..#.#####...#....#.", "5": "######....####.....#....##...#.###.",
    "6": ".###.#....#....####.#...##...#.###.", "7": "#####....#...#...#...#....#....#...",
    "8": ".###.#...##...#.###.#...##...#.###.", "9": ".###.#...##...#.####....#....#.###.",
    ".": "..........................##...##..", ",": ".....................##....#...#...",
    "-": "................###................", ":": "......##...##........##...##.......",
    "'": "..#....#...#.......................", "/": "....#...#....#...#...#....#...#....",
    "?": ".###.#...#....#...#...#.........#..", "&": ".##..#..#.#.#...#...#.#.##..#..##.#",
    "!": "..#....#....#....#....#.........#..", "(": "...#...#...#....#....#.....#.....#.",
    ")": ".#.....#.....#....#....#...#...#...", '"': ".#.#..#.#..........................",
    "*": ".................#.................", " ": "...................................",
}


class Big(Canvas):
    """A canvas laid out on a grid of w by h points and drawn at sx by sy pixels to a point (shifted ox pixels right).
    Positions and straight edges follow the grid; round shapes, ring and line widths and lettering keep one scale
    (k), so circles stay round and letters true."""

    def __init__(self, w, h, background=(0, 0, 0, 0), sx=2.0, sy=1.8, ox=0):
        super().__init__(int(round(w * sx + 2 * ox)), int(round(h * sy)), background)
        self.sx, self.sy, self.ox = sx, sy, ox
        self.k = (sx + sy) / 2

    def dev(self, x, y):
        return self.ox + x * self.sx, y * self.sy

    def thick(self, t):
        return max(1, int(round(t * self.k)))

    def polar(self, cx, cy, r, a):
        """The grid point r points from (cx, cy) at angle a, measured true on the picture."""
        return cx + r * self.k * math.cos(a) / self.sx, cy + r * self.k * math.sin(a) / self.sy

    def rect(self, x, y, w, h, color):
        x0, y0 = self.dev(x, y)
        x1, y1 = self.dev(x + w, y + h)
        Canvas.rect(self, x0, y0, x1 - x0, y1 - y0, color)

    def frame(self, x, y, w, h, color, t=2):
        x0, y0 = self.dev(x, y)
        x1, y1 = self.dev(x + w, y + h)
        t = self.thick(t)
        Canvas.rect(self, x0, y0, x1 - x0, t, color)
        Canvas.rect(self, x0, y1 - t, x1 - x0, t, color)
        Canvas.rect(self, x0, y0 + t, t, y1 - y0 - 2 * t, color)
        Canvas.rect(self, x1 - t, y0 + t, t, y1 - y0 - 2 * t, color)

    def gradient(self, x, y, w, h, top, bottom):
        x0, y0 = self.dev(x, y)
        x1, y1 = self.dev(x + w, y + h)
        Canvas.gradient(self, x0, y0, x1 - x0, y1 - y0, top, bottom)

    def poly(self, points, color):
        Canvas.poly(self, [self.dev(px, py) for px, py in points], color)

    def ellipse(self, cx, cy, rx, ry, color):
        x, y = self.dev(cx, cy)
        if rx == ry:
            Canvas.ellipse(self, x, y, rx * self.k, rx * self.k, color)
        else:
            Canvas.ellipse(self, x, y, rx * self.sx, ry * self.sy, color)

    def line(self, x1, y1, x2, y2, color, t=2):
        a, b = self.dev(x1, y1)
        c, d = self.dev(x2, y2)
        Canvas.line(self, a, b, c, d, color, self.thick(t))


def text_at(c, x, y, s, color, cell, jitter=0, rng=None):
    """Block letters in pixels, top left at x, y, each pixel of a letter cell by cell."""
    for ch in s.upper():
        g = GLYPHS.get(ch, GLYPHS["?"])
        g = g.ljust(35, ".")
        for row in range(7):
            for col in range(5):
                if g[row * 5 + col] == "#":
                    jx = rng.randint(-jitter, jitter) * cell if jitter else 0
                    jy = rng.randint(-jitter, jitter) * cell if jitter else 0
                    Canvas.rect(c, x + col * cell + jx, y + row * cell + jy, cell, cell, color)
        x += 6 * cell


def cell_of(c, scale):
    return max(1, int(round(scale * c.k)))


def text(c, x, y, s, color, scale=1, jitter=0, rng=None):
    """Block letters, top left at grid point x, y; each letter six cells wide."""
    dx, dy = c.dev(x, y)
    text_at(c, dx, dy, s, color, cell_of(c, scale), jitter, rng)


def centered(c, cx, y, s, color, scale=1):
    cell = cell_of(c, scale)
    dx, dy = c.dev(cx, y)
    text_at(c, dx - len(s) * 6 * cell // 2, dy, s, color, cell)


def circle(c, cx, cy, r, color, t=2):
    """A ring, round on the picture."""
    x, y = c.dev(cx, cy)
    r, t = r * c.k, c.thick(t)
    steps = max(24, int(r * 6))
    for i in range(steps):
        a = 2 * math.pi * i / steps
        Canvas.rect(c, int(x + r * math.cos(a)) - t // 2, int(y + r * math.sin(a)) - t // 2, t, t, color)


def shade(color, k):
    return tuple(max(0, min(255, int(v * k))) for v in color[:3])


def person(c, x, y, h, coat, skin=(232, 200, 170), hair=(80, 70, 60)):
    """A simple standing figure, true to shape: x is the middle, y the feet, h the height (grid points)."""
    x, y = c.dev(x, y)
    h = h * c.sy
    hw = h * 0.16
    eye = max(2, c.thick(1))
    Canvas.poly(c, [(x - hw * 1.3, y), (x - hw, y - h * 0.62), (x + hw, y - h * 0.62), (x + hw * 1.3, y)], coat)
    Canvas.ellipse(c, x, y - h * 0.75, h * 0.13, h * 0.15, skin)
    Canvas.ellipse(c, x, y - h * 0.85, h * 0.13, h * 0.07, hair)
    Canvas.rect(c, x - h * 0.05, y - h * 0.76, eye, eye, INK)
    Canvas.rect(c, x + h * 0.04, y - h * 0.76, eye, eye, INK)


def darken(c, alpha, light=None):
    """Lays black over the picture, except (with light) inside a soft circle: (cx, cy, r, feather) in grid points."""
    if light:
        lx, ly = c.dev(light[0], light[1])
        light = (lx, ly, light[2] * c.k, light[3] * c.k)
    for y in range(c.h):
        for x in range(c.w):
            a = alpha
            if light:
                cx, cy, r, feather = light
                d = math.hypot(x - cx, y - cy)
                if d < r:
                    a = 0
                elif d < r + feather:
                    a = alpha * (d - r) / feather
            if a > 0:
                p = c.px[y * c.w + x]
                k = 1 - a
                p[0], p[1], p[2] = int(p[0] * k), int(p[1] * k), int(p[2] * k)


def porthole(c, cx, cy, r, view):
    c.ellipse(cx, cy, r + 7, r + 7, BRASS)
    c.ellipse(cx, cy, r, r, view[0])
    if len(view) > 1:
        # (The sea, kept inside the round glass, below its horizon.)
        x, y = c.dev(cx, cy)
        rr = r * c.k
        for yy in range(int(y + 4 * c.k), int(y + rr) + 1):
            dy = yy + 0.5 - y
            if abs(dy) < rr:
                half = (rr * rr - dy * dy) ** 0.5
                c._span(yy, int(x - half + 0.5), int(x + half + 0.5), (*view[1][:3], 255))
    circle(c, cx, cy, r + 3, shade(BRASS, 0.7), 2)


def flag_draw(c, kind, x, y, w, h):
    """One flag of the coast pilot code (pattern and color both)."""
    red, yellow, blue, green, black = (196, 40, 40), (238, 200, 40), (40, 70, 160), (40, 130, 70), (20, 20, 20)
    if kind == "good":
        c.rect(x, y, w, h, WHITE)
        c.rect(x + w * 0.3, y + h * 0.25, w * 0.4, h * 0.5, blue)
    elif kind == "voyage":
        for i in range(5):
            c.rect(x, y + i * h / 5, w, h / 5 + 1, blue if i % 2 == 0 else WHITE)
    elif kind == "thanks":
        c.rect(x, y, w, h, yellow)
        c.poly([(x, y), (x + w * 0.2, y), (x + w, y + h * 0.8), (x + w, y + h), (x + w * 0.8, y + h), (x, y + h * 0.2)], red)
    elif kind == "mail":
        c.rect(x, y, w, h, red)
        c.ellipse(x + w / 2, y + h / 2, h * 0.3, h * 0.3, WHITE)
    elif kind == "no":
        n = 4
        for i in range(n):
            for j in range(3):
                c.rect(x + i * w / n, y + j * h / 3, w / n + 1, h / 3 + 1, black if (i + j) % 2 == 0 else WHITE)
    elif kind == "yes":
        c.rect(x, y, w, h, green)
        c.rect(x + w * 0.42, y, w * 0.16, h, WHITE)
        c.rect(x, y + h * 0.4, w, h * 0.2, WHITE)
    elif kind == "help":
        c.rect(x, y, w / 2, h, red)
        c.rect(x + w / 2, y, w / 2, h, yellow)
    elif kind == "coming":
        c.rect(x, y, w, h, WHITE)
        c.poly([(x, y), (x + w * 0.6, y + h / 2), (x, y + h)], blue)
    elif kind == "land":
        c.rect(x, y, w, h, yellow)
        c.rect(x + w * 0.15, y + h * 0.2, w * 0.7, h * 0.6, green)
    elif kind == "ship":
        c.rect(x, y, w, h, red)
        c.rect(x + w * 0.15, y + h * 0.2, w * 0.7, h * 0.6, WHITE)
    elif kind == "wait":
        c.rect(x, y, w, h, yellow)
        c.ellipse(x + w / 2, y + h / 2, h * 0.18, h * 0.18, black)
    elif kind == "allwell":
        c.rect(x, y, w, h, blue)
        c.poly([(x, y + h), (x + w * 0.2, y + h), (x + w, y + h * 0.2), (x + w, y), (x + w * 0.8, y), (x, y + h * 0.8)], WHITE)
    elif kind == "query":
        c.poly([(x, y), (x + w, y + h / 2), (x, y + h)], red)


FLAG_KINDS = ["good", "voyage", "thanks", "mail", "no", "yes", "help", "coming", "land", "ship", "wait", "allwell"]


# ── scenes ──────────────────────────────────────────────────────────────────
def cabin(variant):
    walls = {"day": (236, 232, 220), "evening": (232, 217, 181), "night": (58, 66, 80)}[variant]
    c = Big(640, 400, walls)
    floor = shade(TEAK, 0.8 if variant != "night" else 0.45)
    c.rect(0, 310, 640, 90, floor)
    for x in range(0, 640, 48):
        c.line(x, 310, x - 30, 400, shade(floor, 0.85), 2)
    dim = 1.0 if variant != "night" else 0.5
    # (The bunks.)
    c.rect(20, 110, 200, 220, shade(TEAK, dim))
    c.rect(30, 130, 180, 70, shade(walls, 0.9))
    c.rect(30, 150, 180, 40, shade(WHITE, dim))
    c.rect(30, 240, 180, 70, shade(walls, 0.9))
    c.rect(30, 260, 180, 40, shade(WHITE, dim))
    c.rect(60, 236, 70, 28, shade((110, 110, 116), dim))
    c.ellipse(96, 236, 16, 8, shade((90, 90, 96), dim))
    c.rect(140, 252, 50, 10, shade((190, 40, 50), dim))
    # (The porthole.)
    if variant == "day":
        view = (SKY_DAY, SEA_MID)
    elif variant == "evening":
        view = (SKY_EVE, SEA_DEEP)
    else:
        view = ((8, 10, 16),)
    porthole(c, 320, 140, 50, view)
    if variant == "night":
        c.ellipse(340, 150, 2, 2, (250, 220, 120))
    # (The desk, the telephone, the lamp.)
    c.rect(430, 260, 150, 18, shade(TEAK, dim * 1.1))
    c.rect(440, 278, 14, 50, shade(TEAK, dim * 0.8))
    c.rect(556, 278, 14, 50, shade(TEAK, dim * 0.8))
    c.ellipse(500, 238, 32, 18, shade((236, 226, 200), dim))
    c.rect(472, 238, 56, 22, shade((236, 226, 200), dim))
    c.ellipse(500, 222, 30, 7, shade((220, 208, 180), dim))
    c.line(528, 250, 548, 262, shade((200, 190, 160), dim), 2)
    c.rect(556, 210, 6, 50, shade(BRASS, dim))
    lamp = (250, 220, 140) if variant != "day" else (230, 210, 170)
    c.poly([(540, 214), (578, 214), (570, 190), (548, 190)], lamp)
    if variant == "night":
        c.ellipse(559, 230, 50, 40, (250, 220, 140, 60))
    # (The bell card.)
    c.rect(450, 80, 120, 80, shade(TEAK, dim))
    c.rect(456, 86, 108, 68, shade(PAPER, dim))
    for i in range(8):
        bx = 462 + i * 13
        c.poly([(bx, 128), (bx + 9, 128), (bx + 7, 116), (bx + 2, 116)], shade(BRASS, dim))
    text(c, 470, 96, "BELLS", shade(INK, dim), 2)
    # (The door.)
    c.rect(600, 40, 40, 270, shade(TEAK, dim))
    c.rect(606, 160, 6, 14, shade(BRASS, dim))
    return c


def mailroom(variant):
    c = Big(640, 400, GREEN_WALL)
    c.rect(0, 0, 640, 30, shade(GREEN_WALL, 0.8))
    c.rect(0, 14, 640, 8, (150, 150, 140))
    c.rect(0, 26, 640, 5, (120, 120, 110))
    c.rect(0, 330, 640, 70, (90, 96, 90))
    # (Racks of parcels.)
    c.rect(20, 70, 190, 280, shade(TEAK, 0.9))
    rng = random.Random(3)
    for shelf in range(4):
        sy = 80 + shelf * 68
        c.rect(24, sy + 56, 182, 6, shade(TEAK, 0.7))
        x = 28
        while x < 196:
            w = rng.choice([30, 40, 52])
            h = rng.choice([24, 34, 44])
            if x + w > 204:
                break
            c.rect(x, sy + 56 - h, w, h, (176, 136, 92))
            c.line(x + w // 2, sy + 56 - h, x + w // 2, sy + 56, (90, 70, 50), 1)
            x += w + 4
    # (The route code chart.)
    c.rect(230, 50, 150, 90, (220, 206, 140))
    text(c, 240, 56, "ROUTE CODES", INK)
    for i in range(6):
        c.rect(240, 70 + i * 11, 130, 1, (150, 140, 100))
    for i, code in enumerate(["KVH-1", "KVH-2", "KVH-R", "KVH-PR"]):
        text(c, 242, 74 + i * 11, code, INK)
    # (Sacks on hooks.)
    for i, code in enumerate(["KVH-1", "KVH-2", "KVH-R", "KVH-PR"]):
        sx = 232 + i * 42
        c.poly([(sx + 4, 150), (sx + 34, 150), (sx + 38, 220), (sx, 220)], (200, 190, 160))
        c.rect(sx + 6, 188, 26, 10, BRASS)
        text(c, sx + 6, 190, code[:5], INK)
    # (The cage.)
    c.rect(410, 60, 170, 200, (40, 44, 48))
    for gx in range(410, 581, 12):
        c.line(gx, 60, gx, 260, (160, 160, 150), 1)
    for gy in range(60, 261, 12):
        c.line(410, gy, 580, gy, (160, 160, 150), 1)
    c.frame(410, 60, 170, 200, (120, 120, 110), 3)
    if variant != "brick":
        c.rect(480, 150, 18, 16, BRASS)
        c.frame(483, 140, 12, 12, BRASS, 2)
    else:
        c.poly([(410, 60), (360, 80), (360, 240), (410, 260)], (60, 64, 68))
    # (The sorting table and its lamp.)
    c.line(330, 30, 330, 150, (40, 40, 40), 2)
    c.poly([(306, 170), (354, 170), (344, 150), (316, 150)], (40, 110, 70))
    c.rect(220, 250, 220, 20, shade(TEAK, 1.1))
    c.rect(230, 270, 14, 60, shade(TEAK, 0.8))
    c.rect(416, 270, 14, 60, shade(TEAK, 0.8))
    if variant == "brick":
        c.poly([(260, 250), (300, 230), (390, 236), (400, 252)], (180, 140, 96))
        c.rect(300, 226, 70, 24, (230, 226, 210))
        c.rect(306, 228, 58, 20, (142, 59, 46))
        c.ellipse(282, 240, 10, 6, WAX)
    # (The query shelf and the door.)
    c.rect(470, 300, 80, 8, shade(TEAK, 0.9))
    text(c, 486, 310, "QUERY", INK)
    c.rect(592, 90, 48, 240, (90, 110, 100))
    c.rect(600, 110, 30, 40, (170, 190, 190))
    for i in range(4):
        c.line(600, 110 + i * 10, 630, 110 + i * 10, (120, 130, 130), 1)
    return c


def mailroom_watch():
    c = mailroom("day")
    # (Vestby, gloved, at the cage, in a flashlight's circle.)
    person(c, 470, 330, 190, (110, 112, 118), hair=(170, 170, 170))
    c.ellipse(462, 194, 8, 6, (240, 240, 230))
    c.ellipse(482, 194, 8, 6, (240, 240, 230))
    c.rect(500, 240, 16, 14, (30, 30, 30))
    darken(c, 0.92, (480, 190, 70, 30))
    # (The door's wired glass, in the foreground.)
    for gx in range(0, 640, 40):
        c.line(gx, 0, gx, 400, (60, 70, 70), 1)
    for gy in range(0, 400, 40):
        c.line(0, gy, 640, gy, (60, 70, 70), 1)
    return c


def mailroom_dark():
    c = mailroom("day")
    darken(c, 0.8, (330, 300, 60, 60))
    return c


def lounge_forward(evening):
    wall = (214, 200, 176) if not evening else (140, 112, 90)
    c = Big(640, 400, wall)
    sky = SKY_DAY if not evening else SKY_EVE
    sea = SEA_MID if not evening else SEA_DEEP
    c.rect(30, 20, 580, 130, shade(wall, 0.7))
    for i in range(7):
        x = 40 + i * 82
        c.rect(x, 26, 74, 118, sky)
        c.rect(x, 92, 74, 52, sea)
        c.poly([(x, 92), (x + 30, 76), (x + 50, 84), (x + 74, 70), (x + 74, 92)], FJELL if not evening else (40, 60, 50))
    c.rect(40, 126, 556, 4, WHITE)
    c.rect(0, 150, 640, 10, shade(TEAK, 0.9))
    c.rect(0, 280, 640, 120, (110, 60, 50) if not evening else (80, 44, 38))
    for i, x in enumerate([60, 250, 440]):
        chair = (120, 70, 40)
        c.rect(x, 240, 140, 70, chair)
        c.rect(x, 200, 140, 46, shade(chair, 1.2))
        c.rect(x - 10, 230, 20, 80, shade(chair, 0.8))
        c.rect(x + 130, 230, 20, 80, shade(chair, 0.8))
    rng = random.Random(5)
    for _ in range(14):
        sx, sy = 440 + rng.randint(0, 130), 340 + rng.randint(0, 20)
        c.ellipse(sx, sy, 5, 3, (240, 226, 190))
    if evening:
        for x in (20, 620):
            c.ellipse(x, 180, 30, 30, (250, 220, 140, 90))
    return c


def painting(full=True):
    """The rescue painting of 1903: a gray cove under two peaks, the men, the Gerda, and on the left headland the hoist."""
    c = Big(640, 400, (190, 196, 196))
    c.gradient(0, 0, 640, 200, (200, 206, 206), (170, 178, 180))
    # (Two peaks, the left taller; the same profile as the cove.)
    c.poly([(150, 260), (300, 40), (400, 170), (470, 90), (600, 260)], (96, 104, 100))
    c.poly([(270, 86), (300, 40), (330, 86)], (226, 228, 226))
    c.poly([(450, 120), (470, 90), (490, 120)], (226, 228, 226))
    # (The left headland, and on it the hoist.)
    c.poly([(0, 200), (60, 150), (140, 170), (180, 260), (0, 280)], (80, 84, 80))
    c.line(70, 152, 70, 60, (40, 40, 40), 2)
    flag_draw(c, "help", 72, 62, 30, 20)
    flag_draw(c, "coming", 72, 86, 30, 20)
    flag_draw(c, "land", 72, 110, 30, 20)
    # (A tiny figure on the ridge, walking down.)
    person(c, 40, 176, 18, (40, 40, 40))
    # (The sea and the rock shelf with the men.)
    c.rect(0, 260, 640, 140, (120, 136, 140))
    c.poly([(330, 300), (620, 280), (640, 320), (340, 330)], (70, 70, 66))
    for i in range(11):
        person(c, 360 + i * 22, 300 - (i % 3) * 2, 26 if i % 4 else 18, (30, 30, 34))
    # (The Gerda.)
    c.poly([(170, 320), (330, 320), (310, 345), (186, 345)], (24, 24, 24))
    c.rect(200, 300, 80, 20, (220, 220, 210))
    c.rect(236, 250, 12, 50, (170, 40, 36))
    c.rect(236, 250, 12, 8, (24, 24, 24))
    c.line(212, 300, 212, 240, (30, 30, 30), 2)
    c.line(268, 300, 268, 244, (30, 30, 30), 2)
    # (Fog in pale bands.)
    for y, a in ((210, 110), (240, 90), (350, 80)):
        c.rect(0, y, 640, 14, (217, 222, 224, a))
    # (The frame.)
    c.frame(0, 0, 640, 400, (176, 140, 60), 10)
    c.frame(10, 10, 620, 380, (120, 92, 40), 2)
    return c


def poster(p):
    """The Line's poster: the painting with its left quarter cut off, and a caption band."""
    c = Big(640, 400, (240, 236, 228))
    band = int(round(340 * c.sy))
    for y in range(band):
        for x in range(c.w):
            sx = p.w // 4 + int(x * (p.w * 3 // 4) / c.w)
            sy = int(y * p.h / band)
            c.px[y * c.w + x] = list(p.px[min(p.h - 1, sy) * p.w + min(p.w - 1, sx)])
    c.rect(0, 340, 640, 60, (180, 40, 40))
    centered(c, 320, 352, "RASK OF THE GERDA: THE RESCUE", WHITE, 2)
    centered(c, 320, 375, "21 AUGUST 1901", WHITE, 2)
    c.frame(0, 0, 640, 400, (60, 50, 40), 6)
    return c


def crest(c, cx, cy, r):
    c.ellipse(cx, cy, r, r, (180, 40, 40))
    circle(c, cx, cy, r - 3, BRASS, 2)
    circle(c, cx, cy, r * 0.5, BRASS, 2)
    for i in range(8):
        a = i * math.pi / 4
        px, py = c.polar(cx, cy, r * 0.75, a)
        c.line(cx, cy, px, py, BRASS, 2)


def small(src, w, h):
    """A picture shrunk (nearest point), for a picture inside a picture."""
    out = Canvas(w, h)
    for y in range(h):
        for x in range(w):
            out.px[y * w + x] = list(src.px[int(y * src.h / h) * src.w + int(x * src.w / w)])
    return out


def paste_fit(c, src, x, y, w, h):
    """A picture shrunk into the grid box x, y, w, h."""
    x0, y0 = c.dev(x, y)
    x1, y1 = c.dev(x + w, y + h)
    paste(c, small(src, int(round(x1 - x0)), int(round(y1 - y0))), int(round(x0)), int(round(y0)))


def paste(c, src, x0, y0):
    for y in range(src.h):
        for x in range(src.w):
            p = src.px[y * src.w + x]
            if p[3] > 0 and 0 <= x0 + x < c.w and 0 <= y0 + y < c.h:
                c.px[(y0 + y) * c.w + x0 + x] = list(p)


def lounge_aft(music, poster_pic):
    wall = (214, 200, 176) if not music else (110, 86, 70)
    c = Big(640, 400, wall)
    c.rect(0, 280, 640, 120, (110, 60, 50) if not music else (70, 40, 34))
    # (Bookshelf.)
    c.rect(20, 50, 90, 250, shade(TEAK, 0.9))
    rng = random.Random(9)
    for s in range(5):
        sy = 60 + s * 48
        c.rect(24, sy + 40, 82, 4, shade(TEAK, 0.6))
        x = 26
        while x < 100:
            w = rng.randint(5, 10)
            c.rect(x, sy + 40 - rng.randint(26, 36), w, 40, rng.choice([(140, 50, 40), (50, 70, 110), (60, 100, 70), (180, 150, 90)]))
            x += w + 1
    # (The stage and piano.)
    c.rect(120, 300, 220, 50, shade(TEAK, 0.8))
    c.rect(150, 200, 120, 100, (59, 42, 32))
    c.rect(150, 250, 120, 14, (230, 226, 210))
    for k in range(150, 270, 8):
        c.rect(k + 4, 250, 3, 8, (20, 20, 20))
    c.rect(184, 300, 50, 10, (59, 42, 32))
    # (The poster under the crest.)
    crest(c, 445, 34, 16)
    c.rect(350, 54, 190, 122, (60, 50, 40))
    paste_fit(c, poster_pic, 354, 58, 182, 114)
    # (The stairs down.)
    c.rect(545, 90, 40, 210, shade(wall, 0.7))
    for i in range(6):
        c.rect(545, 110 + i * 32, 40, 6, shade(TEAK, 0.9))
    if music:
        c.poly([(170, 0), (250, 0), (330, 300), (100, 300)], (243, 217, 160, 100))
        person(c, 380, 330, 150, (120, 122, 128), hair=(170, 170, 170))
    return c


def saloon(dinner):
    wall = (236, 230, 214) if not dinner else (200, 180, 150)
    c = Big(640, 400, wall)
    view = (SKY_DAY, SEA_MID) if not dinner else (SKY_EVE, SEA_DEEP)
    for row, y in enumerate((60, 120)):
        for i in range(6):
            porthole(c, 130 + i * 76 + (row * 38), y, 16, view)
    c.rect(0, 280, 640, 120, (120, 40, 40) if dinner else (150, 60, 56))
    for x, y in ((90, 250), (560, 250)):
        c.ellipse(x, y, 60, 18, WHITE)
        c.rect(x - 4, y, 8, 50, shade(TEAK, 0.8))
    c.ellipse(320, 290, 160, 44, WHITE)
    c.rect(170, 290, 300, 30, WHITE)
    c.ellipse(320, 320, 150, 14, shade(WHITE, 0.85))
    for i in range(8):
        a = math.pi + i * math.pi / 7
        px, py = 320 + 140 * math.cos(a) * 0.95, 296 + 30 * math.sin(a) * -0.4
        c.ellipse(px, py, 10, 5, (210, 210, 214))
    if dinner:
        for x in (260, 320, 380):
            c.rect(x - 2, 262, 4, 20, (240, 236, 220))
            c.ellipse(x, 258, 3, 5, (250, 210, 80))
    else:
        for x in (270, 370):
            c.rect(x - 8, 266, 16, 22, (200, 200, 205))
            c.rect(x - 2, 258, 4, 8, (200, 200, 205))
    # (The ship's bell on its post, and the door.)
    c.rect(564, 150, 12, 150, TEAK)
    c.rect(548, 140, 44, 10, TEAK)
    c.poly([(556, 150), (584, 150), (594, 200), (546, 200)], BRASS)
    c.ellipse(570, 202, 26, 6, shade(BRASS, 0.8))
    c.line(570, 202, 566, 236, PAPER, 3)
    c.rect(10, 80, 70, 240, TEAK)
    c.rect(20, 92, 50, 90, shade(TEAK, 1.15))
    return c


def bridgewing(day):
    c = Big(640, 400, SKY_DAY)
    c.rect(0, 200, 640, 200, SEA_MID)
    if day == 3:
        # (The Skua, small, with flags at her yardarm.)
        c.poly([(470, 196), (560, 196), (550, 208), (478, 208)], WHITE)
        c.rect(500, 182, 30, 14, WHITE)
        c.rect(512, 168, 8, 14, (40, 70, 160))
        c.line(540, 196, 540, 150, INK, 1)
        flag_draw(c, "good", 542, 152, 12, 8)
        flag_draw(c, "voyage", 542, 162, 12, 8)
    else:
        # (The approach to Kvalhamn: two peaks to the left, the town and its spire.)
        c.poly([(0, 200), (60, 110), (110, 170), (150, 130), (220, 200)], FJELL)
        c.poly([(250, 200), (330, 150), (520, 160), (640, 200)], (90, 120, 80))
        for i in range(10):
            hx = 300 + i * 20
            c.rect(hx, 172 - (i % 3) * 6, 14, 12, [(200, 60, 50), (230, 190, 80), (240, 240, 230), (70, 110, 160)][i % 4])
        c.rect(440, 140, 12, 30, WHITE)
        c.poly([(438, 140), (446, 112), (454, 140)], (60, 130, 90))
    # (The wing: deck, rail, locker, halyard, chart table.)
    c.rect(0, 300, 640, 100, (200, 200, 196))
    c.rect(0, 296, 640, 8, WHITE)
    for x in range(0, 640, 60):
        c.rect(x, 296, 6, 40, WHITE)
    c.rect(30, 120, 150, 180, shade(TEAK, 0.9))
    for i, kind in enumerate(FLAG_KINDS):
        cx, cy = 38 + (i % 4) * 35, 130 + (i // 4) * 55
        c.rect(cx, cy, 30, 46, shade(TEAK, 0.6))
        flag_draw(c, kind, cx + 2, cy + 30, 26, 12)
    c.rect(250, 30, 140, 6, (80, 80, 80))
    c.line(320, 36, 320, 290, (70, 70, 70), 3)
    for i in range(3):
        c.ellipse(320, 60 + i * 30, 4, 4, BRASS)
    c.rect(420, 250, 170, 50, shade(TEAK, 0.9))
    c.rect(426, 236, 158, 16, (190, 220, 226))
    c.frame(426, 236, 158, 16, (120, 120, 120), 2)
    c.rect(470, 210, 24, 18, (30, 30, 34))
    c.rect(498, 210, 24, 18, (30, 30, 34))
    c.rect(490, 214, 12, 8, (60, 60, 64))
    c.rect(590, 40, 46, 200, (220, 220, 216))
    return c


def lighthouse(paint):
    c = Big(640, 400, (244, 244, 238))
    for x in (0, 520):
        c.rect(x + 20, 40, 100, 170, SKY_DAY)
        c.rect(x + 20, 170, 100, 40, (110, 150, 90))
        c.frame(x + 20, 40, 100, 170, WHITE, 6)
    c.rect(0, 320, 640, 80, (170, 150, 120))
    c.rect(120, 240, 400, 90, shade(TEAK, 1.0))
    c.rect(120, 232, 400, 10, shade(TEAK, 1.2))
    c.rect(150, 214, 60, 20, (60, 60, 60))
    c.rect(460, 186, 30, 48, (180, 180, 186))
    c.rect(200, 46, 240, 158, (176, 140, 60))
    paste_fit(c, paint, 204, 50, 232, 150)
    c.rect(380, 216, 70, 22, PAPER)
    c.rect(20, 100, 60, 220, (220, 220, 214))
    return c


def cove():
    c = Big(640, 400, SKY_DAY)
    c.poly([(100, 230), (250, 30), (330, 130), (400, 60), (560, 230)], FJELL)
    c.poly([(220, 70), (250, 30), (280, 70)], (236, 238, 240))
    c.poly([(385, 82), (400, 60), (415, 82)], (236, 238, 240))
    c.poly([(240, 120), (260, 80), (300, 140), (280, 170)], ROCK)
    c.poly([(390, 150), (420, 110), (450, 170)], ROCK)
    c.rect(0, 220, 640, 180, (79, 116, 128))
    for y in (250, 280, 330):
        c.line(20, y, 200, y + 4, FOAM, 2)
    c.poly([(0, 200), (80, 190), (130, 230), (110, 280), (0, 300)], (50, 52, 50))
    c.ellipse(60, 240, 14, 7, (20, 20, 22))
    c.poly([(150, 260), (600, 240), (640, 400), (120, 400)], SAND)
    c.poly([(330, 300), (620, 270), (640, 330), (340, 340)], (60, 60, 58))
    rng = random.Random(14)
    for i in range(12):
        sx = 400 + (i % 5) * 18 + (i // 5) * 9
        sy = 300 - (i // 5) * 14
        c.ellipse(sx, sy, 11, 8, (150, 150, 146))
        c.ellipse(sx + rng.randint(-4, 4), sy - 2, 2, 2, BRASS)
    return c


def museum(end):
    c = Big(640, 400, (244, 244, 240))
    c.rect(0, 320, 640, 80, (200, 196, 188))
    c.poly([(180, 40), (460, 40), (430, 70), (210, 70)], BROWN)
    c.line(200, 0, 220, 40, (60, 60, 60), 1)
    c.line(440, 0, 420, 40, (60, 60, 60), 1)
    for x in (40, 500):
        c.rect(x, 200, 100, 100, (210, 230, 234))
        c.frame(x, 200, 100, 100, (150, 150, 150), 2)
        c.rect(x + 20, 260, 60, 10, BROWN)
    c.ellipse(320, 170, 70, 110, (250, 240, 200, 90))
    c.rect(270, 220, 100, 90, (210, 230, 234))
    c.frame(270, 220, 100, 90, (150, 150, 150), 2)
    c.rect(280, 300, 80, 20, (120, 120, 120))
    words = ["HE", "BROUGHT", "US HOME"] if end else ["BROUGHT", "HOME:", "THE FULMAR", "AT 125"]
    for bx in (140, 410):
        c.rect(bx, 80, 90, 110, (30, 50, 110))
        for i, w in enumerate(words):
            centered(c, bx + 45, 96 + i * 16, w, WHITE)
    c.line(480, 230, 480, 330, (40, 40, 40), 3)
    c.ellipse(480, 226, 6, 8, (40, 40, 40))
    for i in range(8):
        person(c, 60 + i * 74, 390, 90 if i % 2 else 80, (40 + i * 5, 44, 56))
    return c


# ── close-ups ───────────────────────────────────────────────────────────────
def rope(c, pts, w=10):
    for i in range(len(pts) - 1):
        c.line(pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1], (150, 120, 80), w + 2)
    for i in range(len(pts) - 1):
        c.line(pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1], (210, 180, 140), w)


def knot(c, kind, x, y):
    """A knot drawn simply in a cell's middle (x, y)."""
    if kind == 1:  # reef knot
        rope(c, [(x - 40, y - 10), (x - 10, y - 10), (x + 5, y + 5), (x + 40, y + 5)], 6)
        rope(c, [(x - 40, y + 10), (x - 5, y + 10), (x + 10, y - 5), (x + 40, y - 5)], 6)
    elif kind == 2:  # bowline
        circle(c, x, y + 8, 18, (210, 180, 140), 6)
        rope(c, [(x, y - 30), (x, y - 10), (x + 8, y - 16), (x - 4, y - 18)], 6)
    elif kind == 3:  # clove hitch
        c.rect(x - 45, y - 4, 90, 8, (120, 90, 60))
        rope(c, [(x - 20, y - 20), (x - 6, y + 20)], 6)
        rope(c, [(x + 6, y - 20), (x + 20, y + 20)], 6)
    elif kind == 4:  # sheet bend
        rope(c, [(x - 45, y), (x, y), (x + 10, y - 14), (x - 4, y - 10)], 6)
        c.line(x, y + 8, x + 45, y + 8, (140, 110, 160), 6)
    elif kind == 5:  # round turn
        circle(c, x, y, 10, BRASS, 4)
        circle(c, x, y, 16, (210, 180, 140), 6)
        circle(c, x, y, 22, (210, 180, 140), 6)
    elif kind == 6:  # figure eight
        circle(c, x, y - 12, 12, (210, 180, 140), 6)
        circle(c, x, y + 12, 12, (210, 180, 140), 6)
    elif kind == 7:  # post office knot: a neat cross with a bow on top
        rope(c, [(x - 40, y), (x + 40, y)], 6)
        rope(c, [(x, y - 30), (x, y + 30)], 6)
        circle(c, x - 10, y - 8, 8, (210, 180, 140), 4)
        circle(c, x + 10, y - 8, 8, (210, 180, 140), 4)
    elif kind == 8:  # fisherman's knot
        c.ellipse(x - 10, y, 8, 8, (210, 180, 140))
        c.ellipse(x + 10, y, 8, 8, (210, 180, 140))
        rope(c, [(x - 45, y), (x + 45, y)], 4)
    elif kind == 9:  # timber hitch
        c.rect(x - 45, y - 8, 90, 16, (120, 90, 60))
        rope(c, [(x - 20, y - 20), (x, y + 14), (x + 10, y - 14), (x + 20, y + 14), (x + 30, y - 16)], 5)
    elif kind == 10:  # sheepshank
        rope(c, [(x - 45, y - 12), (x + 45, y - 12)], 5)
        rope(c, [(x - 45, y), (x + 45, y)], 5)
        rope(c, [(x - 45, y + 12), (x + 45, y + 12)], 5)
        circle(c, x - 40, y - 6, 6, (210, 180, 140), 4)
        circle(c, x + 40, y + 6, 6, (210, 180, 140), 4)
    elif kind == 11:  # rolling hitch
        c.rect(x - 45, y - 4, 90, 8, (120, 90, 60))
        for k in range(3):
            rope(c, [(x - 22 + k * 14, y - 18), (x - 14 + k * 14, y + 18)], 5)
        rope(c, [(x + 22, y - 18), (x + 6, y + 18)], 5)
    elif kind == 12:  # packet hitch: a cross with a little two-rung ladder, tail tucked under on the right
        rope(c, [(x - 40, y), (x + 40, y)], 6)
        rope(c, [(x, y - 30), (x, y + 30)], 6)
        rope(c, [(x - 14, y - 14), (x + 14, y - 14)], 4)
        rope(c, [(x - 14, y + 14), (x + 14, y + 14)], 4)
        rope(c, [(x + 40, y), (x + 30, y + 16), (x + 18, y + 6)], 4)


KNOT_NAMES = ["REEF KNOT", "BOWLINE", "CLOVE HITCH", "SHEET BEND", "ROUND TURN", "FIGURE EIGHT", "POST OFFICE KNOT",
              "FISHERMAN'S KNOT", "TIMBER HITCH", "SHEEPSHANK", "ROLLING HITCH", "PACKET HITCH"]


def knotboard():
    c = Big(640, 400, (60, 44, 32))
    c.rect(40, 56, 560, 290, TEAK)
    c.frame(40, 56, 560, 290, shade(TEAK, 0.6), 4)
    for i in range(12):
        col, row = i % 4, i // 4
        x, y = 40 + col * 140, 56 + row * 96
        knot(c, i + 1, x + 70, y + 38)
        c.rect(x + 14, y + 74, 112, 14, BRASS)
        centered(c, x + 70, y + 78, KNOT_NAMES[i], INK)
    return c


def knot_inset():
    c = Big(144, 92, (180, 140, 96), 2, 2)
    knot(c, 12, 72, 46)
    c.ellipse(72, 46, 12, 10, (158, 31, 31, 200))
    return c


def brick_closeup():
    c = Big(640, 400, shade(TEAK, 0.7))
    c.poly([(80, 60), (560, 40), (600, 330), (60, 340)], (180, 138, 90))
    c.poly([(160, 100), (520, 90), (540, 300), (150, 310)], (226, 222, 206))
    for y in range(140, 300, 10):
        c.line(170, y, 520, y - 4, (170, 166, 150), 1)
    text(c, 180, 104, "SILVIK POSTEN", INK, 3)
    text(c, 420, 280, "MON. 17 AUG", INK, 1)
    c.rect(220, 150, 230, 110, (142, 59, 46))
    for bx in range(230, 440, 50):
        c.rect(bx, 150, 2, 110, (110, 44, 34))
    c.rect(220, 200, 230, 2, (110, 44, 34))
    # (The string in a Packet Hitch, and the smeared seal.)
    rope(c, [(120, 210), (520, 210)], 5)
    rope(c, [(235, 60), (235, 340)], 5)
    rope(c, [(220, 190), (250, 190)], 4)
    rope(c, [(220, 230), (250, 230)], 4)
    c.ellipse(345, 145, 40, 30, (158, 31, 31))
    c.ellipse(360, 152, 30, 18, (140, 26, 26))
    for i in range(6):
        c.line(345, 150, 330 + i * 6, 168, (110, 20, 20), 2)
    return c


def engraving():
    rng = random.Random(1901)
    c = Big(640, 400, (70, 48, 34))
    # (The lid, open on the left: scratched words, initials and a little sketch.)
    c.ellipse(190, 200, 150, 150, (156, 122, 46))
    c.ellipse(190, 200, 138, 138, BRASS)
    for deg in (-130, -50, 10, 170):
        sx, sy = c.polar(190, 200, 128, math.radians(deg))
        c.ellipse(sx, sy, 4, 4, (90, 70, 30))
    scratch = (92, 74, 30)
    for i, line in enumerate(["FULMAR MEN", "CAMP AT SISTERS COVE", "SPIRE 60 SKERRY 310", "N.A. WENT FOR HELP",
                              "14 AUG 1901", "HE BROUGHT US HOME"]):
        centered(c, 190, 104 + i * 16, line, scratch)
    for i in range(11):
        a = math.pi * (0.15 + i * 0.07)
        ix, iy = c.polar(190, 200, 118, a)
        text(c, ix - 6, iy - 3, rng.choice("ABEHJKLMNOST") + rng.choice("ABDEHKLMNORST"), scratch)
    c.line(140, 250, 170, 230, scratch, 1)
    c.line(170, 230, 185, 245, scratch, 1)
    c.line(185, 245, 200, 236, scratch, 1)
    c.line(200, 236, 240, 250, scratch, 1)
    c.line(150, 262, 230, 262, scratch, 1)
    text(c, 186, 254, "X", scratch)
    # (The compass itself, on the right.)
    c.ellipse(470, 200, 140, 140, (156, 122, 46))
    c.ellipse(470, 200, 124, 124, (236, 230, 212))
    for i in range(36):
        a = i * math.pi / 18
        if i == 27:
            continue  # (North: the letter stands there.)
        r1 = 110 if i % 9 else 96
        x0, y0 = c.polar(470, 200, r1, a)
        x1, y1 = c.polar(470, 200, 120, a)
        c.line(x0, y0, x1, y1, INK, 1)
    top, bottom = c.polar(470, 200, 92, -math.pi / 2), c.polar(470, 200, 92, math.pi / 2)
    east, west = c.polar(470, 200, 12, 0), c.polar(470, 200, 12, math.pi)
    c.poly([top, east, bottom, west], (60, 60, 70))
    c.poly([top, east, west], (180, 40, 40))
    nx, ny = c.polar(470, 200, 108, -math.pi / 2)
    centered(c, nx, ny - 4, "N", INK, 2)
    # (The plate, taken off, neat and polished.)
    c.rect(240, 12, 180, 36, (226, 196, 110))
    c.frame(240, 12, 180, 36, (150, 120, 50), 2)
    centered(c, 330, 18, "PRESENTED TO CAPT. T. RASK", INK)
    centered(c, 330, 32, "BY THE GRATEFUL MEN, 1901", INK)
    return c


CHART_SHORE = [(420, 0), (400, 60), (360, 120), (345, 175), (350, 210), (330, 250), (345, 290), (325, 325), (340, 400)]


def chart():
    # (Drawn at one scale both ways, so that bearings stay true; the margins left and right carry on the sea and land.)
    c = Big(640, 400, (237, 230, 211), 1.8, 1.8, 64)
    c.poly([(-40, 0)] + CHART_SHORE + [(-40, 400)], (207, 224, 227))
    for i in range(len(CHART_SHORE) - 1):
        a, b = CHART_SHORE[i], CHART_SHORE[i + 1]
        c.line(a[0], a[1], b[0], b[1], (120, 140, 140), 2)
    rng = random.Random(412)
    for _ in range(40):
        x, y = rng.randint(20, 300), rng.randint(90, 290)
        text(c, x, y, str(rng.randint(4, 60)), (150, 170, 176))
    # (Landmarks.)
    c.line(442, 185, 442, 166, INK, 2)
    c.poly([(436, 170), (442, 154), (448, 170)], INK)
    c.line(437, 176, 447, 176, INK, 2)
    text(c, 452, 172, "CHURCH SPIRE", INK)
    for i in range(14):
        c.rect(410 + (i % 7) * 24, 140 + (i // 7) * 60 + (i % 3) * 6, 10, 8, (180, 170, 150))
    text(c, 470, 120, "KVALHAMN", INK, 2)
    c.ellipse(246, 179, 8, 5, (90, 90, 86))
    text(c, 200, 162, "SEAL SKERRY", INK)
    c.poly([(365, 108), (369, 116), (378, 118), (369, 121), (365, 129), (361, 121), (352, 118), (361, 116)], (200, 60, 40))
    text(c, 376, 104, "LIGHT", INK)
    for (sx, sy, h) in ((392, 236, "412"), (395, 270, "398"), (390, 330, "455")):
        c.poly([(sx - 7, sy + 6), (sx, sy - 6), (sx + 7, sy + 6)], (110, 90, 60))
        text(c, sx + 10, sy - 3, h, INK)
    text(c, 300, 254, "SKARSUND", INK)
    text(c, 356, 168, "NORDBUKTA", INK)
    text(c, 268, 318, "SANDVIK", INK)
    # (The compass rose and the margin note.)
    circle(c, 580, 76, 46, INK, 1)
    for i in range(36):
        a = math.radians(i * 10) - math.pi / 2
        r1 = 38 if i % 9 else 30
        c.line(580 + r1 * math.cos(a), 76 + r1 * math.sin(a), 580 + 46 * math.cos(a), 76 + 46 * math.sin(a), INK, 1)
    centered(c, 580, 18, "N", INK)
    c.rect(10, 10, 210, 76, (250, 246, 232))
    c.frame(10, 10, 210, 76, INK, 1)
    for i, line in enumerate(["A BEARING TAKEN FROM", "A PLACE TO A MARK IS", "DRAWN BACK FROM THE", "MARK: ADD OR TAKE",
                              "AWAY 180."]):
        text(c, 18, 16 + i * 13, line, INK)
    return c


# The receiver's coast stations, by the Tuning dial's channel (Kalvoy's is the puzzle's answer, NB.KALVOY_CHANNEL).
RECEIVER_STATIONS = (("SILVIK", 2), ("BRANNFJORD", 5), ("KALVOY", 4), ("LYSNES", 6), ("KVALHAMN", 3))
STEEL, STEEL_DARK = (86, 96, 102), (44, 50, 56)


def receiver_dial(c, cx, cy, marks, wrap):
    """A dial's brass plate, ticks and numbers, and a dark window under it for the dial's own label: the engine draws
    the knob over the middle and its label in the window."""
    c.ellipse(cx, cy, 36, 36, shade(BRASS, 0.55))
    c.ellipse(cx, cy, 33, 33, BRASS)
    c.ellipse(cx, cy, 25, 25, shade(STEEL_DARK, 0.8))
    n = len(marks)
    for i, label in enumerate(marks):
        if wrap:
            a = i / n * 2 * math.pi - math.pi / 2
        else:
            a = math.radians(-135 + (i / max(1, n - 1)) * 270) - math.pi / 2
        x0, y0 = c.polar(cx, cy, 26, a)
        x1, y1 = c.polar(cx, cy, 31, a)
        c.line(x0, y0, x1, y1, INK, 1)
        if label:
            tx, ty = c.polar(cx, cy, 44, a)
            centered(c, tx, ty - 3, label, WHITE)
    c.rect(cx - 26, cy + 26, 52, 13, STEEL_DARK)


def receiver_panel():
    """The ship-to-shore receiver's front, behind its puzzle: the scope's bezel, the two dial plates, the loudspeaker's
    bezel, and the card of coast stations taped to the panel."""
    c = Big(640, 400, STEEL)
    c.gradient(0, 0, 640, 400, STEEL, shade(STEEL, 0.7))
    c.rect(0, 0, 640, 48, STEEL_DARK)
    for x in (10, 630):
        for y in (10, 390):
            c.ellipse(x, y, 3, 3, shade(STEEL, 1.25))
    # (The scope's bezel, with room for the match meter below the glass.)
    c.rect(22, 50, 396, 198, (30, 34, 38))
    c.frame(22, 50, 396, 198, shade(STEEL, 1.3), 2)
    # (The dial plates: Tuning by channel, the Clarifier by degrees; a key to the scope's two traces beside them.)
    receiver_dial(c, 120, 297, [str(n) for n in range(1, 7)], False)
    receiver_dial(c, 290, 297, [str(d) if d % 90 == 0 else "" for d in range(0, 360, 30)], True)
    c.rect(362, 280, 12, 3, (120, 200, 140))
    text(c, 380, 277, "CARRIER", WHITE)
    c.rect(362, 296, 12, 3, (220, 190, 90))
    text(c, 380, 293, "VOICE", WHITE)
    # (The power lamp.)
    c.ellipse(40, 297, 9, 9, shade(BRASS, 0.6))
    c.ellipse(40, 297, 6, 6, (230, 150, 50))
    text(c, 26, 311, "POWER", WHITE)
    # (The loudspeaker's bezel; its cloth is the speaker's own picture.)
    c.rect(434, 50, 182, 178, (30, 34, 38))
    c.frame(434, 50, 182, 178, shade(STEEL, 1.3), 2)
    # (The card of coast stations.)
    c.rect(440, 307, 116, 82, (244, 238, 220))
    c.frame(440, 307, 116, 82, (150, 140, 120), 1)
    c.rect(486, 303, 24, 8, (220, 210, 170))
    text(c, 446, 312, "COAST STATIONS", INK)
    for i, (name, ch) in enumerate(RECEIVER_STATIONS):
        text(c, 446, 326 + i * 12, name, INK)
        text(c, 538, 326 + i * 12, str(ch), INK)
    return c


def receiver_speaker():
    """The loudspeaker: brown cloth behind brass slats, and a maker's badge."""
    c = Big(170, 150, (88, 64, 46), 2, 2)
    rng = random.Random(235)
    for _ in range(900):
        x, y = rng.uniform(4, 166), rng.uniform(4, 146)
        c.rect(x, y, 1, 1, (104, 78, 56))
    for i in range(9):
        y = 16 + i * 14
        c.rect(10, y, 150, 4, shade(BRASS, 0.85))
        c.rect(10, y + 4, 150, 1, shade(BRASS, 0.5))
    c.frame(0, 0, 170, 150, shade(BRASS, 0.7), 3)
    c.rect(55, 128, 60, 14, shade(BRASS, 0.9))
    centered(c, 85, 131, "MARINE R/T", INK)
    return c


def record():
    c = Big(640, 400, (122, 74, 42))
    c.rect(40, 30, 560, 340, (90, 54, 30))
    c.rect(70, 50, 500, 300, PAPER)
    rng = random.Random(21)
    for _ in range(9):
        c.ellipse(rng.randint(90, 550), rng.randint(70, 330), rng.randint(10, 30), rng.randint(8, 20), (200, 184, 143, 120))
    c.line(320, 50, 320, 350, (200, 186, 150), 1)
    lines = ["SISTERS COVE, 21 AUGUST 1901.", "NILS AUNE LEFT THIS CAMP ON 14", "AUGUST TO CROSS THE MOUNTAIN",
             "FOR HELP. TODAY CAPT. RASK OF", "THE GERDA CAME, FETCHED BY HIM.", "IF NONE OF US LIVES TO SAY IT,",
             "LET THIS SAY IT: N. AUNE BROUGHT", "US HOME.   A. MORKEDAL, LEADER."]
    for i, line in enumerate(lines):
        text(c, 96, 70 + i * 22, line, (50, 44, 60), 2, 0, rng)
    for i in range(11):
        x, y = 96 + (i % 6) * 76, 270 + (i // 6) * 30
        c.line(x, y + 8, x + 20, y, (50, 44, 60), 2)
        c.line(x + 20, y, x + 40, y + 10, (50, 44, 60), 2)
        c.line(x + 40, y + 10, x + 60, y + 2, (50, 44, 60), 2)
    return c


# ── photos for the journal ──────────────────────────────────────────────────
def photo_handover():
    c = Big(320, 200, (180, 186, 190), 2, 2)
    c.rect(0, 0, 320, 120, (60, 60, 62))
    c.rect(0, 120, 320, 80, (130, 110, 90))
    c.rect(0, 100, 320, 22, WHITE)
    person(c, 110, 190, 120, (60, 80, 120))
    person(c, 220, 190, 120, (40, 110, 110))
    c.rect(130, 120, 60, 40, (176, 136, 92))
    c.ellipse(160, 140, 8, 8, WAX)
    c.line(130, 140, 190, 140, (230, 220, 200), 2)
    c.line(160, 120, 160, 160, (230, 220, 200), 2)
    return c


def photo_postoffice():
    c = Big(320, 200, SKY_DAY, 2, 2)
    c.rect(0, 160, 320, 40, (120, 110, 100))
    c.rect(60, 50, 200, 120, (246, 246, 240))
    c.poly([(50, 50), (160, 10), (270, 50)], (150, 50, 40))
    c.rect(140, 110, 40, 60, TEAK)
    circle(c, 160, 82, 12, BRASS, 3)
    c.line(146, 82, 172, 82, BRASS, 3)
    text(c, 110, 62, "POSTKONTOR", INK)
    return c


def photo_oldcodes():
    c = Big(320, 200, (200, 190, 170), 2, 2)
    c.rect(30, 14, 260, 172, (90, 70, 50))
    c.rect(40, 24, 240, 152, (236, 224, 180))
    text(c, 60, 32, "ROUTE CODES OF THE COAST", INK)
    text(c, 120, 44, "1952-2009", INK)
    rows = ["SV-02 SILVIK", "BF-04 BRANNFJORD", "KV-01 KALVOY", "LY-03 LYSNES", "KH-01 KVALHAMN TOWN",
            "KH-07 KVALHAMN, TO BE", "      CALLED FOR"]
    for i, r in enumerate(rows):
        text(c, 56, 64 + i * 14, r, (150, 30, 30) if r.startswith("KH-07") or r.startswith("      C") else INK)
    return c


def photo_vestby_window():
    c = Big(320, 200, (210, 200, 180), 2, 2)
    c.rect(20, 20, 280, 170, (40, 50, 60))
    text(c, 40, 30, "K. VESTBY", (210, 170, 60), 2)
    text(c, 40, 52, "ANTIQUES & FINE OLD THINGS", (210, 170, 60))
    c.rect(150, 80, 110, 90, (176, 140, 60))
    c.rect(156, 86, 98, 78, PAPER)
    text(c, 160, 92, "WITH THANKS", INK)
    text(c, 160, 104, "FOR DISCREET", INK)
    text(c, 160, 116, "SERVICES.", INK)
    text(c, 160, 136, "THE RASK", INK)
    text(c, 160, 148, "LINE, 2019", INK)
    c.rect(50, 120, 60, 40, (140, 100, 60))
    return c


def photo_lunds_table():
    c = Big(320, 200, (200, 180, 150), 2, 2)
    c.ellipse(160, 150, 140, 40, WHITE)
    for i, x in enumerate([50, 100, 150, 210, 260]):
        if i == 3:
            c.rect(x - 14, 90, 28, 50, (120, 40, 40))
            continue
        person(c, x, 150, 90, [(60, 80, 120), (40, 110, 110), (180, 80, 90), (90, 120, 70), (120, 90, 60)][i])
    text(c, 220, 10, "21:02", (250, 240, 200))
    return c


def photo_lunds_stern():
    c = Big(320, 200, SKY_EVE, 2, 2)
    c.rect(0, 140, 320, 60, SEA_DEEP)
    c.poly([(0, 60), (320, 40), (320, 160), (0, 170)], HULL)
    c.rect(0, 50, 320, 14, WHITE)
    for x in range(30, 320, 50):
        c.ellipse(x, 120, 7, 7, (50, 50, 56))
    c.ellipse(180, 120, 8, 8, (250, 220, 120))
    c.rect(178, 116, 4, 8, (40, 30, 20))
    text(c, 220, 10, "21:10", (250, 240, 200))
    return c


def photo_log1901():
    c = Big(320, 200, (90, 70, 50), 2, 2)
    c.rect(20, 14, 280, 172, (236, 226, 196))
    c.line(160, 14, 160, 186, (180, 170, 140), 2)
    for y in range(30, 180, 12):
        c.line(26, y, 154, y, (200, 190, 160), 1)
        c.line(166, y, 294, y, (200, 190, 160), 1)
    text(c, 30, 20, "AUGUST 1901", INK)
    text(c, 30, 46, "18 AUG. SENT:", INK)
    text(c, 30, 58, "ELEVEN FULMAR", (40, 50, 110))
    text(c, 30, 70, "MEN ALIVE AT", (40, 50, 110))
    text(c, 30, 82, "SISTERS COVE.", (40, 50, 110))
    text(c, 30, 94, "SEND SHIP.", (40, 50, 110))
    text(c, 30, 106, "N. AUNE", (40, 50, 110))
    text(c, 170, 46, "19 AUG. RECD:", INK)
    text(c, 170, 58, "COMING. RASK.", (40, 50, 110))
    return c


def photo_grave():
    c = Big(320, 200, SKY_DAY, 2, 2)
    c.rect(0, 120, 320, 80, (100, 140, 80))
    c.poly([(100, 190), (100, 60), (160, 40), (220, 60), (220, 190)], (150, 150, 146))
    centered(c, 160, 72, "NILS AUNE", INK, 2)
    centered(c, 160, 96, "1872-1938", INK)
    centered(c, 160, 116, "HAN BAR", INK)
    centered(c, 160, 128, "DEM HEIM", INK)
    for x in (20, 280):
        c.rect(x, 20, 8, 110, (240, 240, 236))
        c.ellipse(x + 4, 30, 20, 26, (120, 160, 90))
    return c


# ── items, flags, the icon ──────────────────────────────────────────────────
def item_pencil():
    c = Canvas(64, 64)
    c.poly([(10, 50), (46, 14), (54, 22), (18, 58)], (230, 190, 60))
    c.poly([(10, 50), (18, 58), (6, 60)], (230, 200, 160))
    c.poly([(46, 14), (54, 22), (58, 10)], (220, 120, 120))
    return c


def item_flagcard():
    c = Canvas(64, 64)
    c.rect(6, 12, 52, 40, (242, 239, 230))
    c.frame(6, 12, 52, 40, (120, 120, 120), 2)
    for i, k in enumerate(["help", "coming", "land", "good"]):
        flag_draw(c, k, 10 + (i % 2) * 24, 16 + (i // 2) * 17, 20, 13)
    return c


def item_dinnerphoto():
    c = Canvas(64, 64)
    c.rect(8, 16, 36, 30, WHITE)
    c.rect(11, 19, 30, 22, (200, 180, 150))
    c.rect(20, 22, 36, 30, WHITE)
    c.rect(23, 25, 30, 22, SKY_EVE)
    c.ellipse(40, 38, 3, 3, (250, 220, 120))
    return c


def item_knife():
    c = Canvas(64, 64)
    c.poly([(8, 44), (34, 30), (38, 36), (12, 50)], (200, 170, 120))
    c.poly([(34, 30), (58, 14), (56, 20), (38, 36)], (200, 204, 210))
    c.ellipse(14, 46, 3, 3, BRASS)
    return c


def item_tin():
    c = Canvas(64, 64)
    c.rect(8, 18, 48, 30, (122, 74, 42))
    c.rect(8, 14, 48, 8, (150, 96, 56))
    c.ellipse(32, 18, 8, 3, (180, 150, 80))
    return c


def icon():
    """The launcher's and the stores' icon, drawn on a grid of 128 points at 1024 pixels."""
    c = Big(128, 128, SKY_EVE, 8, 8)
    c.rect(0, 84, 128, 44, SEA_DEEP)
    c.poly([(14, 70), (114, 70), (104, 92), (24, 92)], HULL)
    c.rect(30, 56, 70, 14, WHITE)
    c.rect(56, 36, 14, 20, FUNNEL)
    c.rect(56, 36, 14, 5, HULL)
    for x in range(36, 96, 12):
        c.ellipse(x, 63, 3, 3, (60, 70, 90))
    c.ellipse(96, 26, 10, 10, (240, 220, 150))
    return c


def main():
    for folder in ("pictures", "photos", "items", "flags"):
        os.makedirs(os.path.join(HERE, folder), exist_ok=True)

    def save(c, path):
        c.save(os.path.join(HERE, path))
        print("drawn:", path)

    for v in ("day", "evening", "night"):
        save(cabin(v), "pictures/cabin_%s.png" % v)
    save(mailroom("day"), "pictures/mailroom.png")
    save(mailroom("brick"), "pictures/mailroom_brick.png")
    save(mailroom_dark(), "pictures/mailroom_dark.png")
    save(mailroom_watch(), "pictures/mailroom_watch.png")
    save(lounge_forward(False), "pictures/lounge_forward.png")
    save(lounge_forward(True), "pictures/lounge_forward_evening.png")
    paint = painting()
    post = poster(paint)
    save(paint, "pictures/c_painting.png")
    save(post, "pictures/c_poster.png")
    save(lounge_aft(False, post), "pictures/lounge_aft.png")
    save(lounge_aft(True, post), "pictures/lounge_aft_music.png")
    save(saloon(False), "pictures/saloon_breakfast.png")
    save(saloon(True), "pictures/saloon_dinner.png")
    save(bridgewing(3), "pictures/bridgewing_day3.png")
    save(bridgewing(5), "pictures/bridgewing_day5.png")
    save(lighthouse(paint), "pictures/lighthouse.png")
    save(cove(), "pictures/cove.png")
    save(museum(False), "pictures/museum.png")
    save(museum(True), "pictures/museum_end.png")
    save(knotboard(), "pictures/c_knotboard.png")
    save(knot_inset(), "pictures/knot_inset.png")
    save(brick_closeup(), "pictures/c_brick.png")
    save(engraving(), "pictures/c_engraving.png")
    save(chart(), "pictures/c_chart.png")
    save(receiver_panel(), "pictures/c_receiver.png")
    save(receiver_speaker(), "pictures/receiver_speaker.png")
    save(record(), "pictures/doc_record.png")
    for name, f in (("handover", photo_handover), ("postoffice", photo_postoffice), ("oldcodes", photo_oldcodes),
                    ("vestby_window", photo_vestby_window), ("lunds_table", photo_lunds_table),
                    ("lunds_stern", photo_lunds_stern), ("log1901", photo_log1901), ("grave", photo_grave)):
        save(f(), "photos/%s.png" % name)
    for name, f in (("pencil", item_pencil), ("flagcard", item_flagcard), ("dinnerphoto", item_dinnerphoto),
                    ("knife", item_knife), ("tin", item_tin)):
        save(f(), "items/%s.png" % name)
    for kind in FLAG_KINDS:
        c = Big(60, 40, (0, 0, 0, 0), 2, 2)
        flag_draw(c, kind, 0, 0, 60, 40)
        save(c, "flags/%s.png" % kind)
    c = Big(30, 40, (0, 0, 0, 0), 2, 2)
    flag_draw(c, "query", 0, 0, 30, 40)
    save(c, "flags/query.png")
    save(icon(), "icon.png")


if __name__ == "__main__":
    main()
