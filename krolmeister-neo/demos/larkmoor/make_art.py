"""Part of the Krolmeister Project (2019-2026). MIT license.

Draws The Escape Room at Larkmoor's pictures in code: flat shapes on the engine's canvas (krolmeister-engine/tools/
neo_art.py), pure Python, written as PNG with zlib. Scenes are 1280 by 720 (the scene's part of a 1280 by 800 screen);
the boxes of click places and the puzzle drawings in the Lua scripts match the shapes drawn here.

The drawings below are laid out in plan points, 640 by 400, and a Sheet carries them to the picture:
- a room (the study, the workshop) spreads 2 across and 1.8 down, so walls, floors and furniture fill the wide scene,
  while every circle, every line's width and everything inside figure() (people, toys, birds, the owl) keeps its true
  shape at 1.8 about its anchor;
- a close-up (one thing seen near: a lock, a cage, a box) is the whole plan at 1.8, centered, and the shapes that
  reach the plan's left or right edge carry on to the picture's;
- the old photographs are their plans at 2, and the journal photos, item icons and launcher icon at their own size.
A place's box in a room is its plan box spread (x 2x, y 1.8y); in a close-up it is x 1.8x + 64, y 1.8y.

    python make_art.py
"""
import math
import os
import sys
from contextlib import contextmanager

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "krolmeister-engine", "tools"))
from neo_art import Canvas  # noqa: E402

# The house palette.
OAK = (107, 74, 47)
DARK_OAK = (62, 42, 27)
BRASS = (201, 162, 63)
BRASS_SHADOW = (140, 109, 34)
CREAM = (241, 230, 204)
SAGE = (126, 154, 120)
DEEP_GREEN = (47, 74, 58)
NIGHT = (28, 42, 68)
MOON = (169, 184, 214)
LAMP = (245, 210, 122)
BRICK = (154, 78, 58)
TIN = (120, 136, 160)
INK = (30, 28, 30)
STEEL = (112, 124, 138)


class Sheet:
    """A picture drawn in plan points: positions spread by (sx, sy) and moved right by ox; circles, line widths and
    figures kept true at k."""

    def __init__(self, plan_w, plan_h, background, sx, sy, k, ox=0.0, size=None):
        self.pw, self.ph = plan_w, plan_h
        self.sx, self.sy, self.k, self.ox = sx, sy, k, ox
        w, h = size or (int(round(plan_w * sx + 2 * ox)), int(round(plan_h * sy)))
        self.w, self.h = w, h
        self.c = Canvas(w, h, background)
        self.anchor = None

    @contextmanager
    def figure(self, ax, ay):
        """Everything drawn inside keeps its true shape at k about the anchor (ax, ay)."""
        outer = self.anchor
        if outer is None:
            self.anchor = (ax, ay)
        try:
            yield
        finally:
            self.anchor = outer

    def _x(self, x):
        if self.anchor:
            return self.anchor[0] * self.sx + self.ox + (x - self.anchor[0]) * self.k
        if x <= 0:
            return min(0.0, x * self.sx + self.ox)
        if x >= self.pw:
            return max(float(self.w), x * self.sx + self.ox)
        return x * self.sx + self.ox

    def _y(self, y):
        if self.anchor:
            return self.anchor[1] * self.sy + (y - self.anchor[1]) * self.k
        return y * self.sy

    def _t(self, t):
        return max(1, int(round(t * self.k)))

    def rect(self, x, y, w, h, color):
        x0, x1, y0, y1 = self._x(x), self._x(x + w), self._y(y), self._y(y + h)
        self.c.rect(x0, y0, x1 - x0, y1 - y0, color)

    def frame(self, x, y, w, h, color, t=2):
        x0, x1, y0, y1 = self._x(x), self._x(x + w), self._y(y), self._y(y + h)
        self.c.frame(x0, y0, x1 - x0, y1 - y0, color, self._t(t))

    def poly(self, points, color):
        self.c.poly([(self._x(px), self._y(py)) for px, py in points], color)

    def ellipse(self, cx, cy, rx, ry, color):
        self.c.ellipse(self._x(cx), self._y(cy), rx * self.k, ry * self.k, color)

    def line(self, x1, y1, x2, y2, color, t=2):
        self.c.line(self._x(x1), self._y(y1), self._x(x2), self._y(y2), color, self._t(t))

    def save(self, path):
        self.c.save(path)


def room(background):
    return Sheet(640, 400, background, 2.0, 1.8, 1.8)


def closeup(background):
    return Sheet(640, 400, background, 1.8, 1.8, 1.8, ox=64.0, size=(1280, 720))


def plain(w, h, background=(0, 0, 0, 0), scale=1.0):
    return Sheet(w, h, background, scale, scale, scale)


def night(c):
    """A color as it looks by moonlight."""
    return (int(c[0] * 0.32 + 18), int(c[1] * 0.36 + 28), int(c[2] * 0.45 + 52)) + tuple(c[3:])


def sepia(c):
    """A color as an old brown photograph has it."""
    lum = (0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2]) / 255.0
    dark, light = (58, 40, 26), (240, 226, 196)
    return tuple(int(dark[i] + (light[i] - dark[i]) * lum) for i in range(3)) + tuple(c[3:])


def same(c):
    return c


def out(name):
    path = os.path.join(HERE, name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    return path


# ── figures used in several pictures ───────────────────────────────────────
def clerk_figure(c, x, y, w, h, f=same, panel_open=False):
    """The Clerk: brass and black enamel, top hat, round spectacles, joints as circles, in a box; he stands on its
    bottom edge."""
    cx = x + w / 2
    black, brass = f((34, 32, 36)), f(BRASS)
    with c.figure(cx, y + h):
        c.rect(cx - w * 0.28, y, w * 0.56, h * 0.08, black)               # hat crown
        c.rect(cx - w * 0.42, y + h * 0.08, w * 0.84, h * 0.02, black)    # hat brim
        c.ellipse(cx, y + h * 0.16, w * 0.26, h * 0.06, brass)            # head
        c.ellipse(cx - w * 0.1, y + h * 0.15, w * 0.07, w * 0.07, f(CREAM))
        c.ellipse(cx + w * 0.1, y + h * 0.15, w * 0.07, w * 0.07, f(CREAM))
        c.rect(cx - w * 0.06, y + h * 0.22, w * 0.12, h * 0.04, brass)    # neck
        c.poly([(cx - w * 0.36, y + h * 0.26), (cx + w * 0.36, y + h * 0.26), (cx + w * 0.28, y + h * 0.6),
                (cx - w * 0.28, y + h * 0.6)], black)                     # coat
        c.rect(cx - w * 0.08, y + h * 0.28, w * 0.16, h * 0.3, brass)     # waistcoat
        if panel_open:
            c.rect(cx - w * 0.2, y + h * 0.32, w * 0.4, h * 0.2, f((10, 10, 14)))
            c.frame(cx - w * 0.2, y + h * 0.32, w * 0.4, h * 0.2, brass, 2)
        for side in (-1, 1):
            c.line(cx + side * w * 0.36, y + h * 0.28, cx + side * w * 0.44, y + h * 0.5, brass, 4)   # arms
            c.ellipse(cx + side * w * 0.36, y + h * 0.28, 3, 3, brass)
            c.rect(cx + side * w * 0.14 - w * 0.07, y + h * 0.6, w * 0.14, h * 0.36, black)          # legs
            c.ellipse(cx + side * w * 0.14, y + h * 0.78, 3, 3, brass)
            c.rect(cx + side * w * 0.14 - w * 0.1, y + h * 0.96, w * 0.2, h * 0.04, brass)           # feet


def elephant(c, x, y, s, f=same, trunk="up", ears="forward", tail="curled"):
    """A tin elephant in side view facing right; (x, y) is her body's middle, s her scale."""
    tin, dark = f(TIN), f((84, 98, 122))
    with c.figure(x, y):
        for dx in (-0.6, -0.25, 0.25, 0.6):
            c.rect(x + dx * 60 * s - 8 * s, y + 30 * s, 16 * s, 34 * s, dark)
        c.ellipse(x, y, 70 * s, 42 * s, tin)
        c.ellipse(x + 70 * s, y - 18 * s, 30 * s, 28 * s, tin)
        for dx in (-40, -10, 20, 50):
            c.ellipse(x + dx * s, y - 30 * s, 2.5 * s, 2.5 * s, f(BRASS))
        hx, hy = x + 96 * s, y - 12 * s
        if trunk == "up":
            c.line(hx, hy, hx + 20 * s, hy - 30 * s, tin, max(2, 11 * s))
            c.line(hx + 20 * s, hy - 30 * s, hx + 26 * s, hy - 62 * s, tin, max(2, 9 * s))
            c.ellipse(hx + 22 * s, hy - 66 * s, 7 * s, 7 * s, tin)
        else:
            c.line(hx, hy, hx + 8 * s, hy + 50 * s, tin, max(2, 11 * s))
        if ears == "forward":
            c.ellipse(x + 82 * s, y - 40 * s, 26 * s, 26 * s, dark)
            c.ellipse(x + 82 * s, y - 40 * s, 18 * s, 18 * s, tin)
        else:
            c.ellipse(x + 62 * s, y - 16 * s, 18 * s, 18 * s, dark)
        c.ellipse(x + 80 * s, y - 26 * s, 3 * s, 3 * s, f(INK))
        if tail == "curled":
            c.line(x - 68 * s, y - 6 * s, x - 92 * s, y - 24 * s, tin, max(2, 4 * s))
            for k in range(14):
                a = k * 0.5
                r = 10 * s * (1 - k / 16)
                c.ellipse(x - 98 * s + math.cos(a) * r, y - 18 * s + math.sin(a) * r, 2 * s + 1, 2 * s + 1, tin)
        else:
            c.line(x - 68 * s, y - 6 * s, x - 74 * s, y + 40 * s, tin, max(2, 4 * s))


def skylark(c, x, y, s, f=same, wings="up"):
    """Ada's Skylark in side view facing right: head forward, wings raised in a V (or beating down), tail fanned;
    (x, y) its body."""
    brass, silk, rib = f(BRASS), f(CREAM), f(BRASS_SHADOW)
    tips = ((x - 34 * s, y - 92 * s), (x + 14 * s, y - 96 * s)) if wings == "up" else ((x - 46 * s, y + 52 * s), (x + 4 * s, y + 60 * s))
    with c.figure(x, y):
        for k in range(-2, 3):
            a = math.pi + k * 0.3
            c.poly([(x - 40 * s, y), (x - 40 * s + math.cos(a - 0.12) * 40 * s, y + math.sin(a - 0.12) * 40 * s),
                    (x - 40 * s + math.cos(a + 0.12) * 40 * s, y + math.sin(a + 0.12) * 40 * s)], silk)
        for tip in tips:
            c.poly([(x - 14 * s, y - 4 * s), (tip[0] - 10 * s, tip[1]), (tip[0] + 12 * s, tip[1] + 6 * s), (x + 10 * s, y - 4 * s)], silk)
            c.line(x - 2 * s, y - 4 * s, tip[0], tip[1], rib, max(1, 2 * s))
        c.ellipse(x, y, 46 * s, 11 * s, brass)
        c.ellipse(x + 48 * s, y - 6 * s, 12 * s, 11 * s, brass)
        c.poly([(x + 58 * s, y - 9 * s), (x + 80 * s, y - 5 * s), (x + 58 * s, y - 1 * s)], rib)
        c.ellipse(x + 50 * s, y - 9 * s, 2 * s + 1, 2 * s + 1, f(INK))
        c.ellipse(x - 6 * s, y + 2 * s, 5 * s, 5 * s, rib)   # the winding key


# ── the study ──────────────────────────────────────────────────────────────
def study(path, light, bookcase_open, clerk_in_corner):
    f = night if light == "night" else same
    c = room(f((92, 64, 44)))
    # Paneled walls and the floor.
    c.rect(0, 0, 640, 300, f((86, 60, 40)))
    for x in range(0, 640, 80):
        c.frame(x + 6, 120, 68, 150, f((70, 48, 32)), 3)
    c.rect(0, 300, 640, 100, f((74, 50, 34)))
    for x in range(-60, 700, 60):
        c.line(x, 300, x - 30, 400, f((62, 42, 28)), 2)
    c.rect(0, 296, 640, 6, f(DARK_OAK))
    c.ellipse(330, 360, 170, 30, f((128, 48, 44)))     # the rug
    c.ellipse(330, 360, 150, 22, f((150, 70, 52)))
    # The window and its curtains.
    c.rect(0, 40, 50, 220, f((150, 190, 214)) if light != "night" else MOON)
    c.rect(0, 40, 14, 230, f(DEEP_GREEN))
    c.rect(38, 40, 14, 230, f(DEEP_GREEN))
    if light == "night":
        c.poly([(60, 310), (150, 310), (190, 390), (80, 390)], (150, 166, 200, 90))
    # The parade poster.
    c.rect(130, 48, 100, 110, f(BRASS))
    c.rect(136, 54, 88, 98, f(CREAM))
    c.rect(140, 60, 80, 12, f(BRICK))
    elephant(c, 160, 110, 0.28, f)
    c.rect(140, 136, 80, 4, f(BRICK))
    # The Clerk in his corner, at a slanted standing desk.
    if clerk_in_corner:
        c.poly([(98, 200), (124, 190), (124, 196), (98, 206)], f(OAK))
        c.rect(112, 196, 6, 100, f(DARK_OAK))
        clerk_figure(c, 56, 90, 60, 214, f)
    # The desk and the tin elephant on it.
    c.rect(88, 232, 152, 20, f(OAK))
    c.rect(96, 252, 136, 50, f((96, 66, 42)))
    c.rect(150, 266, 30, 6, f(BRASS))
    c.rect(96, 302, 12, 28, f(DARK_OAK))
    c.rect(220, 302, 12, 28, f(DARK_OAK))
    elephant(c, 164, 214, 0.18, f, trunk="down", ears="flat", tail="down")
    # The fireplace, the mantel and its clock.
    c.rect(280, 170, 112, 18, f(DARK_OAK))
    c.rect(290, 188, 92, 100, f((140, 136, 128)))
    c.rect(310, 210, 52, 78, f((24, 20, 20)))
    c.rect(304, 138, 42, 32, f(OAK))
    c.rect(310, 144, 30, 18, LAMP if light == "act1" else f((40, 40, 44)))
    if light == "act1":
        for k in range(4):
            c.rect(313 + k * 7, 150, 4, 6, (200, 60, 40))
    # The bookcase and its owl.
    bx = 376 if bookcase_open else 384
    if bookcase_open:
        c.rect(446, 72, 24, 230, (6, 6, 8))
    c.rect(bx, 72, 70, 230, f(DARK_OAK))
    for row in range(5):
        y = 82 + row * 44
        c.rect(bx + 6, y + 36, 58, 4, f(OAK))
        for k in range(8):
            col = [(150, 60, 50), (60, 90, 70), (170, 140, 80), (70, 70, 110)][(row + k) % 4]
            c.rect(bx + 8 + k * 7, y + 4 + (k % 3) * 3, 6, 32 - (k % 3) * 3, f(col))
    with c.figure(422, 72):
        c.ellipse(422, 54, 18, 17, f((120, 90, 60)))
        c.ellipse(415, 50, 5, 5, f(LAMP))
        c.ellipse(429, 50, 5, 5, f(LAMP))
        c.poly([(408, 38), (412, 30), (416, 38)], f((120, 90, 60)))
        c.poly([(428, 38), (432, 30), (436, 38)], f((120, 90, 60)))
    # The songbird's cage on its plinth.
    with c.figure(498, 304):
        c.rect(482, 220, 32, 84, f(DARK_OAK))
        c.ellipse(498, 150, 26, 40, f((40, 30, 20)))
        for k in range(7):
            xx = 474 + k * 8
            c.line(xx, 120 + abs(3 - k) * 6, xx, 218, f(BRASS), 2)
        c.ellipse(498, 112, 22, 10, f(BRASS))
        c.rect(472, 214, 52, 6, f(BRASS))
        c.ellipse(494, 168, 10, 7, f(SAGE))
    # The glass cabinet.
    c.rect(530, 80, 58, 210, f((150, 184, 196)))
    c.frame(530, 80, 58, 210, f(BRASS), 3)
    c.line(559, 80, 559, 250, f(BRASS), 2)
    c.ellipse(546, 140, 10, 14, f((110, 84, 60)))
    c.rect(564, 150, 16, 40, f(CREAM))
    for k, col in enumerate([(196, 64, 56), (222, 132, 56), (230, 200, 80), (72, 156, 88), (64, 104, 196)]):
        c.ellipse(538 + k * 10, 270, 4, 4, f(col))
    # The toy shelf.
    c.rect(392, 340, 180, 10, f(OAK))
    c.rect(392, 350, 180, 10, f(DARK_OAK))
    for tx, toy in ((420, "elephant"), (480, "horse"), (520, "top"), (554, "soldier")):
        with c.figure(tx, 340):
            if toy == "elephant":
                c.ellipse(420, 328, 14, 10, f(TIN))
            elif toy == "horse":
                c.poly([(462, 338), (470, 318), (490, 318), (498, 338)], f((140, 90, 50)))
            elif toy == "top":
                c.poly([(520, 314), (534, 338), (506, 338)], f((110, 72, 110)))
            else:
                c.rect(548, 312, 12, 28, f((180, 50, 44)))
    # The iron-banded door and the intercom horn.
    c.rect(594, 70, 46, 262, f((120, 82, 50)))
    for y in (100, 200, 300):
        c.rect(594, y, 46, 8, f((50, 50, 56)))
    c.ellipse(604, 210, 5, 5, f(BRASS))
    with c.figure(617, 46):
        c.poly([(598, 30), (636, 40), (636, 54), (598, 62)], f(BRASS))
        c.ellipse(600, 46, 6, 16, f(BRASS_SHADOW))
    if light == "act1":
        for cx, cy, rx, ry in ((164, 250, 110, 50), (326, 165, 90, 40)):
            c.ellipse(cx, cy, rx, ry, LAMP + (50,))
    c.save(path)


def clerk_standing(path):
    c = plain(62, 198, scale=1.8)
    clerk_figure(c, 0, 0, 62, 198, night, panel_open=True)
    c.save(path)


# ── close-ups in the study ─────────────────────────────────────────────────
def poster(path):
    c = closeup((60, 44, 32))
    c.rect(100, 14, 440, 372, BRASS)
    c.rect(112, 26, 416, 348, CREAM)
    c.rect(130, 40, 380, 40, BRICK)
    for k in range(14):
        c.rect(146 + k * 25, 52, 16, 16, CREAM)
    c.rect(112, 300, 416, 26, BRICK)
    elephant(c, 220, 230, 0.9)
    # The rocking horse, the spinning top and the soldier, smaller, behind her.
    c.ellipse(350, 288, 40, 8, OAK)
    c.ellipse(350, 262, 28, 14, (140, 90, 50))
    c.ellipse(378, 246, 10, 10, (140, 90, 50))
    c.poly([(430, 250), (452, 296), (408, 296)], (110, 72, 110))
    c.rect(428, 236, 4, 16, (110, 72, 110))
    c.rect(482, 236, 18, 50, (180, 50, 44))
    c.ellipse(491, 226, 9, 9, (232, 200, 170))
    c.rect(482, 210, 18, 10, INK)
    c.rect(484, 286, 6, 12, INK)
    c.rect(494, 286, 6, 12, INK)
    c.save(path)


def desk(path, open_drawer):
    c = closeup((36, 26, 20))
    c.rect(20, 20, 600, 330, (54, 92, 64))
    c.frame(20, 20, 600, 330, BRASS_SHADOW, 3)
    c.rect(0, 350, 640, 50, OAK)
    if open_drawer:
        elephant(c, 330, 190, 1.0)
        c.rect(250, 300, 140, 64, DARK_OAK)
        c.rect(256, 306, 128, 52, (90, 62, 40))
        c.rect(270, 322, 44, 10, BRASS)
        c.ellipse(272, 327, 8, 8, BRASS)
        c.rect(326, 314, 46, 34, CREAM)
        for k in range(4):
            c.rect(330, 318 + k * 7, 36, 2, (120, 110, 90))
    else:
        # (The body alone: trunk, ears and tail are drawn by the puzzle as they turn.)
        tin, dark = TIN, (84, 98, 122)
        for dx in (-0.6, -0.25, 0.25, 0.6):
            c.rect(330 + dx * 60 - 8, 220, 16, 34, dark)
        c.ellipse(330, 190, 100, 48, tin)
        c.ellipse(420, 168, 38, 34, tin)
        for dx in (-60, -20, 20, 60):
            c.ellipse(330 + dx, 160, 3, 3, BRASS)
        c.ellipse(434, 160, 4, 4, INK)
        c.rect(196, 298, 248, 30, BRASS)
        c.frame(196, 298, 248, 30, BRASS_SHADOW, 2)
        c.rect(300, 352, 40, 10, BRASS)
    c.save(path)


def songbird(path, drawer_open):
    c = closeup(DEEP_GREEN)
    c.rect(0, 330, 640, 70, (36, 56, 44))
    # The plinth, its drawer front and keyhole.
    c.rect(260, 246, 120, 124, DARK_OAK)
    c.rect(262, 248, 116, 26, OAK)
    c.ellipse(320, 261, 6, 4, BRASS)
    c.ellipse(364, 304, 9, 9, BRASS)
    c.rect(362, 304, 4, 14, INK)
    c.ellipse(364, 304, 4, 4, INK)
    if drawer_open:
        c.rect(252, 270, 136, 30, OAK)
        c.rect(262, 272, 50, 24, (150, 120, 84))
        c.rect(322, 274, 50, 20, CREAM)
    # The gilt cage.
    c.ellipse(320, 140, 110, 104, (24, 40, 32))
    for k in range(13):
        x = 214 + k * 17.6
        top = 140 - math.sqrt(max(0, 1 - ((x - 320) / 110.0) ** 2)) * 104
        c.line(x, top, x, 240, BRASS, 2)
    c.rect(206, 236, 228, 10, BRASS)
    c.ellipse(320, 36, 14, 8, BRASS)
    # The post, its dots, the perch and the bird.
    c.rect(378, 78, 6, 158, BRASS_SHADOW)
    dots = [(92, (64, 104, 196), "circle"), (122, (72, 156, 88), "square"), (152, (230, 200, 80), "triangle"),
            (182, (222, 132, 56), "diamond"), (212, (196, 64, 56), "star")]
    for y, col, mark in dots:
        if mark == "circle":
            c.ellipse(392, y, 9, 9, col)
        elif mark == "square":
            c.rect(384, y - 8, 16, 16, col)
        elif mark == "triangle":
            c.poly([(392, y - 10), (402, y + 8), (382, y + 8)], col)
        elif mark == "diamond":
            c.poly([(392, y - 10), (402, y), (392, y + 10), (382, y)], col)
        else:
            pts = []
            for k in range(10):
                r = 10 if k % 2 == 0 else 4
                a = -math.pi / 2 + k * math.pi / 5
                pts.append((392 + math.cos(a) * r, y + math.sin(a) * r))
            c.poly(pts, col)
    c.line(276, 168, 378, 168, BRASS_SHADOW, 3)
    c.poly([(296, 150), (270, 140), (276, 156)], SAGE)
    c.ellipse(316, 152, 26, 17, SAGE)
    c.ellipse(320, 158, 16, 9, CREAM)
    c.ellipse(334, 138, 12, 11, SAGE)
    c.poly([(344, 136), (352, 144), (342, 144)], BRASS)
    c.ellipse(336, 135, 2, 2, INK)
    c.ellipse(312, 150, 4, 3, (196, 64, 56))
    c.line(306, 168, 304, 176, BRASS, 2)
    c.line(322, 168, 324, 176, BRASS, 2)
    c.save(path)


# ── the parlor's music box ─────────────────────────────────────────────────
def lark_inlay(c, x, y, s):
    tones = [(196, 160, 110), (150, 104, 66), (107, 74, 47), CREAM, BRICK]
    with c.figure(x, y):
        c.poly([(x - 40 * s, y), (x - 6 * s, y - 26 * s), (x + 4 * s, y - 4 * s)], tones[0])
        c.poly([(x + 40 * s, y - 2 * s), (x + 6 * s, y - 28 * s), (x - 2 * s, y - 4 * s)], tones[1])
        c.ellipse(x, y, 20 * s, 7 * s, tones[2])
        c.ellipse(x + 20 * s, y - 4 * s, 6 * s, 6 * s, tones[3])
        c.poly([(x - 18 * s, y), (x - 32 * s, y + 8 * s), (x - 30 * s, y - 6 * s)], tones[4])


def musicbox(path, playing):
    f = night
    c = closeup(f((60, 84, 62)))
    c.ellipse(320, 360, 280, 50, f(DARK_OAK))
    c.rect(150, 200, 340, 110, f(OAK))
    c.frame(150, 200, 340, 110, f(DARK_OAK), 3)
    c.rect(300, 250, 40, 8, f(BRASS_SHADOW))
    if not playing:
        c.poly([(150, 200), (490, 200), (470, 150), (170, 150)], f((128, 88, 56)))
        lark_inlay(c, 320, 182, 1.2)
        c.save(path)
        return
    # The lid stands open; inside, the comb and the cylinder with its rows and pins.
    c.rect(160, 50, 320, 120, f((128, 88, 56)))
    c.frame(160, 50, 320, 120, f(DARK_OAK), 3)
    lark_inlay(c, 320, 120, 1.4)
    c.rect(164, 170, 312, 30, (30, 26, 22))
    for k in range(28):
        c.rect(196 + k * 9, 172, 5, 10, (186, 190, 196))
    c.rect(186, 182, 268, 96, BRASS)
    c.frame(186, 182, 268, 96, BRASS_SHADOW, 2)
    for row in range(1, 9):
        y = 272 - (row - 1) * 12
        c.line(190, y, 450, y, BRASS_SHADOW, 1)
    c.line(270, 184, 270, 276, (40, 30, 20), 3)          # the seam
    for col, row in enumerate([5, 3, 1, 3, 5, 8]):
        c.ellipse(300 + col * 28, 272 - (row - 1) * 12, 6, 6, (90, 60, 20))
    for x, row in ((206, 2), (222, 6), (238, 4), (252, 7), (214, 3)):
        c.ellipse(x, 272 - (row - 1) * 12, 2, 2, (110, 80, 30))
    c.save(path)


# ── the old photographs and Margo's new ones (600 by 450, from 300 by 225 plans) ──
def photo(background):
    return plain(300, 225, background, scale=2.0)


def pair_a(path, old):
    f = sepia if old else same
    c = photo(f((96, 68, 46)))
    c.rect(0, 205, 300, 20, f((74, 50, 34)))
    c.rect(50, 90, 100, 12, f(DARK_OAK))
    c.rect(60, 102, 80, 103, f((140, 136, 128)))
    c.rect(80, 125, 40, 80, f((24, 20, 20)))
    if old:
        c.rect(172, 44, 58, 161, f((120, 84, 54)))
        c.frame(172, 44, 58, 161, f(DARK_OAK), 3)
        c.ellipse(220, 128, 4, 4, f(BRASS))
        c.rect(186, 36, 30, 6, f(DARK_OAK))
        c.ellipse(201, 24, 12, 12, f((120, 90, 60)))
        c.ellipse(209, 22, 3, 3, f(LAMP))
        c.rect(244, 80, 30, 125, f((50, 44, 40)))         # Josiah
        c.ellipse(259, 66, 12, 14, f((220, 190, 160)))
        c.ellipse(259, 80, 10, 8, f((90, 80, 70)))
        c.line(246, 90, 214, 30, f((50, 44, 40)), 6)       # his arm, up to the owl's head
    else:
        c.rect(166, 40, 68, 165, f(DARK_OAK))
        for row in range(4):
            c.rect(170, 48 + row * 40 + 34, 60, 3, f(OAK))
            for k in range(7):
                c.rect(172 + k * 8, 52 + row * 40, 6, 30, f([(150, 60, 50), (60, 90, 70), (170, 140, 80)][k % 3]))
        c.ellipse(200, 26, 13, 13, f((120, 90, 60)))
        c.ellipse(195, 24, 3, 3, f(LAMP))
        c.ellipse(205, 24, 3, 3, f(LAMP))
    c.save(path)


def pair_b(path, old):
    f = sepia if old else same
    c = photo(f((150, 146, 136)))
    c.rect(0, 200, 300, 25, f((110, 106, 98)))
    c.rect(20, 80, 80, 120, f((30, 30, 34)))
    c.rect(24, 70, 72, 12, f((50, 50, 56)))
    c.rect(48, 20, 24, 50, f((40, 40, 44)))
    c.ellipse(40, 120, 8, 8, f(BRASS))
    if old:
        c.rect(150, 100, 52, 52, f(OAK))
        c.frame(150, 100, 52, 52, f(DARK_OAK), 3)
        c.rect(170, 124, 12, 4, f(BRASS))
    else:
        c.rect(114, 44, 156, 162, f((60, 100, 120)))
        for row in range(3):
            c.rect(118, 80 + row * 40, 148, 4, f(DARK_OAK))
            for k in range(6):
                c.ellipse(132 + k * 24, 66 + row * 40, 9, 11, f(CREAM))
        c.rect(118, 170, 148, 32, f((50, 86, 104)))
    c.save(path)


def pair_c(path, old):
    f = sepia if old else same
    c = photo(f((150, 180, 200)))
    c.rect(0, 190, 300, 35, f((90, 130, 80)))
    c.rect(50, 72, 200, 138, f((140, 140, 132)))
    c.poly([(90, 74), (150, 18), (210, 74)], f((120, 120, 114)))
    for row in range(3):
        for k in range(5):
            c.rect(62 + k * 38, 86 + row * 40, 18, 24, f((60, 70, 84)))
    if old:
        c.rect(140, 36, 20, 22, LAMP)                      # (the only color: hand-tinted)
        c.frame(140, 36, 20, 22, f(DARK_OAK), 2)
    else:
        c.rect(140, 36, 20, 22, f((90, 70, 50)))
        c.line(150, 36, 150, 58, f(DARK_OAK), 2)
        for k in range(16):
            c.ellipse(130 + (k * 7) % 40, 30 + (k * 11) % 36, 6, 5, f((60, 110, 60)))
    c.save(path)


# ── the passage's music lock and the Clerk's works ─────────────────────────
def winch_lock(path):
    c = closeup((22, 22, 26))
    c.ellipse(70, 70, 60, 60, (40, 40, 44))
    c.ellipse(70, 70, 26, 26, (16, 16, 18))
    for k in range(6):
        c.line(20, 30 + k * 16, 120, 34 + k * 16, (150, 130, 90), 3)
    c.rect(110, 80, 426, 250, BRASS_SHADOW)
    c.rect(116, 86, 414, 238, BRASS)
    c.rect(250, 92, 140, 26, CREAM)
    c.frame(250, 92, 140, 26, BRASS_SHADOW, 2)
    c.rect(124, 144, 400, 160, (40, 30, 20))
    c.rect(560, 160, 30, 120, (40, 40, 44))
    c.rect(570, 120, 10, 60, (60, 60, 66))
    c.save(path)


def clerk_back(path):
    c = closeup((20, 18, 22))
    for cx, cy, r in ((150, 120, 60), (500, 110, 50), (140, 300, 44), (510, 290, 56), (320, 60, 30)):
        c.ellipse(cx, cy, r, r, BRASS_SHADOW)
        c.ellipse(cx, cy, r - 8, r - 8, (20, 18, 22))
        for k in range(8):
            a = k * math.pi / 4
            c.line(cx, cy, cx + math.cos(a) * (r - 8), cy + math.sin(a) * (r - 8), BRASS_SHADOW, 3)
    for x in (230, 410):
        c.rect(x, 40, 8, 330, BRASS_SHADOW)
    c.ellipse(320, 180, 70, 70, (60, 50, 40))
    c.ellipse(320, 180, 14, 14, STEEL)
    # The four engraved marks: sun (top), moon (right), star (bottom), heart (left).
    c.ellipse(320, 110, 10, 10, BRASS)
    for k in range(8):
        a = k * math.pi / 4
        c.line(320 + math.cos(a) * 12, 110 + math.sin(a) * 12, 320 + math.cos(a) * 18, 110 + math.sin(a) * 18, BRASS, 2)
    c.ellipse(390, 180, 12, 12, BRASS)
    c.ellipse(396, 176, 10, 10, (60, 50, 40))
    pts = []
    for k in range(10):
        r = 13 if k % 2 == 0 else 5
        a = -math.pi / 2 + k * math.pi / 5
        pts.append((320 + math.cos(a) * r, 250 + math.sin(a) * r))
    c.poly(pts, BRASS)
    c.ellipse(244, 176, 7, 7, BRASS)
    c.ellipse(256, 176, 7, 7, BRASS)
    c.poly([(237, 178), (263, 178), (250, 194)], BRASS)
    c.rect(296, 294, 48, 48, (50, 50, 56))
    c.ellipse(320, 312, 7, 7, INK)
    c.poly([(316, 314), (324, 314), (327, 332), (313, 332)], INK)
    c.save(path)


# ── the workshop and the lark lock ─────────────────────────────────────────
def workshop(path, variant):
    f = same if variant == "day" else night
    c = room(f((90, 70, 52)))
    c.poly([(0, 0), (640, 0), (640, 60), (320, 0), (0, 60)], f((50, 36, 26)))
    for x in range(-200, 840, 80):
        c.line(320, -10, x, 300, f((60, 42, 28)), 5)
    c.rect(0, 300, 640, 100, f((80, 62, 46)))
    # The bricked stair door at the far end.
    c.rect(540, 80, 80, 210, f(BRICK))
    for row in range(14):
        y = 80 + row * 15
        c.line(540, y, 620, y, f((110, 60, 44)), 2)
        for k in range(4):
            x = 540 + (k * 20 + (10 if row % 2 else 0)) % 80
            c.line(x, y, x, y + 15, f((110, 60, 44)), 2)
    # The dumbwaiter door, the brass track and the trapdoor's latch.
    c.rect(20, 200, 50, 60, f(OAK))
    c.frame(20, 200, 50, 60, f(DARK_OAK), 3)
    c.line(70, 300, 172, 300, f(BRASS), 4)
    c.rect(130, 300, 100, 60, f((70, 52, 38)))
    c.frame(130, 300, 100, 60, f(DARK_OAK), 2)
    c.rect(168, 296, 12, 8, f(BRASS))
    clerk_figure(c, 150, 160, 44, 100, f)
    # Benches with tools under dust sheets.
    c.rect(30, 250, 190, 14, f(OAK))
    c.rect(40, 264, 10, 66, f(DARK_OAK))
    c.rect(200, 264, 10, 66, f(DARK_OAK))
    sheet = (200, 196, 186) if variant == "day" else night((200, 196, 186))
    c.poly([(40, 250), (80, 226), (130, 222), (170, 232), (210, 250)], sheet)
    c.rect(460, 250, 70, 14, f(OAK))
    # The center bench and the glass case.
    c.rect(240, 282, 160, 14, f(OAK))
    c.rect(250, 296, 10, 60, f(DARK_OAK))
    c.rect(380, 296, 10, 60, f(DARK_OAK))
    if variant != "launch":
        skylark(c, 320, 246, 0.55, f)
    c.rect(250, 186, 140, 96, (180, 210, 230, 60))
    c.frame(250, 186, 140, 96, f(BRASS), 3)
    c.ellipse(320, 178, 14, 7, f(BRASS))
    if variant == "night":
        for k in range(4):
            x = 120 + k * 120
            c.poly([(x, 0), (x + 14, 0), (x + 90, 400), (x + 60, 400)], (169, 184, 214, 40))
    elif variant == "ending":
        c.poly([(560, 120), (600, 110), (610, 170), (570, 180)], (10, 8, 8))
        c.poly([(582, 140), (590, 150), (330, 400), (200, 400)], (255, 252, 230, 70))
    else:
        c.rect(260, 20, 120, 40, (190, 220, 240))
        c.poly([(260, 60), (380, 60), (420, 300), (220, 300)], (255, 240, 200, 40))
    c.save(path)


def skylark_flight(path):
    """The Skylark flying, for the launch cutscene: a sprite sheet of two frames, 200 by 140 each (wings up, wings
    beating down), at the size the workshop's picture draws it."""
    c = plain(400, 140)
    skylark(c, 90, 98, 0.99)
    skylark(c, 290, 70, 0.99, wings="down")
    c.save(path)


def skylark_case(path):
    c = closeup(night((90, 70, 52)))
    c.rect(0, 330, 640, 70, night(OAK))
    c.rect(170, 140, 300, 190, (180, 210, 230, 50))
    c.frame(170, 140, 300, 190, BRASS, 4)
    c.rect(166, 134, 308, 10, BRASS)
    skylark(c, 320, 250, 1.0, night)
    # The brass lark on the lid: its body, legs and the pins its head, wings and tail turn on.
    c.line(312, 132, 308, 140, BRASS_SHADOW, 3)
    c.line(328, 132, 332, 140, BRASS_SHADOW, 3)
    c.ellipse(320, 120, 34, 15, BRASS)
    c.ellipse(320, 124, 22, 7, BRASS_SHADOW)
    for x, y in ((348, 112), (318, 108), (288, 122)):
        c.ellipse(x, y, 4, 4, BRASS_SHADOW)
    c.save(path)


# ── journal photos (300 by 225) ────────────────────────────────────────────
def ph_ada(path):
    f = sepia
    c = plain(300, 225, f((150, 130, 110)))
    c.rect(0, 150, 300, 75, f((110, 80, 54)))
    c.rect(0, 146, 300, 8, f((80, 56, 36)))
    # Ada at the bench: hair tied back, sleeves rolled.
    c.rect(30, 70, 60, 80, f((70, 80, 100)))
    c.ellipse(60, 52, 18, 20, f((220, 190, 160)))
    c.ellipse(52, 40, 18, 12, f((70, 50, 40)))
    c.ellipse(36, 44, 8, 8, f((70, 50, 40)))
    c.line(84, 100, 120, 130, f((220, 190, 160)), 6)
    c.line(66, 54, 74, 54, f((60, 40, 30)), 2)
    # The Skylark, large and clear: head forward, wings raised, tail fanned.
    skylark(c, 190, 128, 0.95, f)
    c.rect(150, 200, 120, 4, f((90, 70, 50)))
    c.save(path)


def ph_card(path):
    c = plain(300, 225, (60, 50, 42))
    c.rect(50, 40, 200, 140, CREAM)
    c.frame(50, 40, 200, 140, (180, 160, 120), 2)
    for k in range(4):
        c.line(70, 70 + k * 24, 230 - (k % 2) * 30, 70 + k * 24, (60, 50, 90), 2)
    c.line(190, 160, 230, 156, (60, 50, 90), 2)
    c.save(path)


def ph_cam(path):
    c = plain(300, 225, (60, 50, 42))
    c.rect(40, 50, 220, 130, CREAM)
    for k in range(3):
        c.line(60, 140 + k * 12, 240, 140 + k * 12, (90, 80, 100), 2)
    c.ellipse(130, 96, 26, 26, BRASS)
    c.poly([(116, 76), (210, 96), (116, 116)], BRASS)
    c.poly([(210, 96), (190, 86), (194, 96), (190, 106)], (60, 50, 42))
    c.ellipse(130, 96, 6, 6, BRASS_SHADOW)
    c.save(path)


def ph_bootprints(path):
    c = plain(300, 225, (120, 110, 96))
    for x in range(0, 300, 30):
        c.line(x, 0, x, 225, (100, 90, 78), 2)
    for k in range(4):
        x, y = 40 + k * 64, 150 - k * 30 + (k % 2) * 30
        c.ellipse(x, y, 14, 22, (70, 62, 52))
        c.ellipse(x, y + 30, 10, 10, (70, 62, 52))
    c.save(path)


def ph_notebook(path):
    c = plain(300, 225, (50, 40, 34))
    c.rect(30, 30, 240, 165, CREAM)
    c.line(150, 30, 150, 195, (180, 160, 120), 2)
    for k in range(9):
        c.line(44, 50 + k * 15, 136, 50 + k * 15, (60, 50, 70), 1)
        c.line(164, 50 + k * 15, 256 - (k % 3) * 20, 50 + k * 15, (60, 50, 70), 1)
    c.save(path)


def ph_julian(path):
    c = plain(300, 225, (86, 60, 40))
    c.rect(0, 150, 300, 75, (74, 50, 34))
    c.rect(200, 30, 60, 150, DARK_OAK)
    c.rect(110, 70, 60, 110, (60, 60, 70))
    c.ellipse(140, 52, 18, 22, (220, 190, 160))
    c.ellipse(140, 36, 18, 10, (40, 30, 26))
    c.rect(132, 70, 16, 40, CREAM)
    c.save(path)


# ── item icons (64 by 64): brass on a cream disk ───────────────────────────
def disk():
    c = plain(64, 64)
    c.ellipse(32, 32, 30, 30, CREAM)
    return c


def item_camera(path):
    c = disk()
    c.rect(14, 22, 36, 24, INK)
    c.rect(20, 18, 10, 6, INK)
    c.ellipse(34, 34, 9, 9, BRASS)
    c.ellipse(34, 34, 4, 4, INK)
    c.save(path)


def item_key(path, color, tag=False):
    c = disk()
    c.ellipse(20, 32, 9, 9, color)
    c.ellipse(20, 32, 4, 4, CREAM)
    c.rect(28, 29, 24, 6, color)
    c.rect(44, 35, 4, 8, color)
    c.rect(50, 35, 3, 6, color)
    if tag:
        c.line(16, 24, 12, 14, (120, 110, 90), 1)
        c.rect(4, 6, 16, 10, (236, 226, 200))
        c.frame(4, 6, 16, 10, (120, 110, 90), 1)
    c.save(path)


def item_drawing(path):
    c = disk()
    c.poly([(14, 44), (42, 16), (50, 24), (22, 52)], (236, 226, 200))
    c.line(14, 44, 42, 16, (120, 110, 90), 2)
    c.ellipse(46, 20, 6, 6, (210, 200, 176))
    c.line(24, 40, 40, 24, (60, 80, 140), 1)
    c.save(path)


def item_crank(path):
    c = disk()
    c.line(18, 44, 40, 22, BRASS, 5)
    c.line(40, 22, 48, 30, BRASS, 5)
    c.rect(44, 30, 8, 16, OAK)
    c.ellipse(18, 44, 5, 5, BRASS_SHADOW)
    c.save(path)


def item_photo(path, mark):
    c = disk()
    c.rect(12, 18, 40, 30, (240, 226, 196))
    c.rect(15, 21, 34, 24, sepia((120, 100, 80)))
    if mark == "girl":
        c.ellipse(24, 30, 4, 5, sepia((220, 190, 160)))
        c.poly([(34, 34), (40, 24), (44, 34)], sepia(CREAM))
    elif mark == "study":
        c.rect(34, 23, 8, 20, sepia(DARK_OAK))
        c.ellipse(38, 23, 3, 3, sepia(OAK))
    elif mark == "kitchen":
        c.rect(18, 28, 10, 16, sepia(INK))
        c.rect(32, 30, 8, 8, sepia(OAK))
    else:
        c.poly([(22, 30), (32, 22), (42, 30)], sepia(STEEL))
        c.rect(22, 30, 20, 14, sepia((140, 140, 132)))
        c.rect(30, 25, 4, 4, LAMP)
    c.save(path)


def item_cam(path):
    c = disk()
    c.ellipse(26, 32, 12, 12, BRASS)
    c.poly([(20, 22), (54, 32), (20, 42)], BRASS)
    c.poly([(54, 32), (46, 27), (48, 32), (46, 37)], CREAM)
    c.ellipse(26, 32, 3, 3, BRASS_SHADOW)
    c.save(path)


def item_clerk(path):
    c = disk()
    c.rect(22, 8, 20, 14, INK)
    c.rect(16, 21, 32, 4, INK)
    c.ellipse(32, 36, 14, 13, BRASS)
    c.ellipse(26, 34, 5, 5, CREAM)
    c.ellipse(38, 34, 5, 5, CREAM)
    c.line(30, 34, 34, 34, INK, 1)
    c.rect(26, 49, 12, 8, INK)
    c.save(path)


def icon(path):
    """The launcher's and the stores' icon, drawn on a plan of 128 points at 1024 pixels."""
    c = plain(128, 128, NIGHT, 8)
    c.ellipse(96, 30, 14, 14, MOON)
    skylark(c, 60, 84, 0.6)
    c.save(path)


def main():
    for light in ("act1", "day", "night"):
        for opened in (False, True):
            if light == "act1" and opened:
                continue
            name = "pictures/study-%s%s.png" % (light, "-open" if opened else "")
            study(out(name), light, opened, light != "night")
    clerk_standing(out("pictures/clerk-standing.png"))
    poster(out("pictures/poster.png"))
    desk(out("pictures/desk-lock.png"), False)
    desk(out("pictures/desk-open.png"), True)
    songbird(out("pictures/songbird.png"), False)
    songbird(out("pictures/songbird-drawer.png"), True)
    musicbox(out("pictures/musicbox-closed.png"), False)
    musicbox(out("pictures/musicbox-playing.png"), True)
    for name, fn in (("a", pair_a), ("b", pair_b), ("c", pair_c)):
        fn(out("pictures/pair-%s-old.png" % name), True)
        fn(out("pictures/pair-%s-now.png" % name), False)
    winch_lock(out("pictures/winch-lock.png"))
    clerk_back(out("pictures/clerk-back.png"))
    for variant in ("night", "ending", "day", "launch"):
        workshop(out("pictures/workshop-%s.png" % variant), variant)
    skylark_case(out("pictures/skylark-case.png"))
    skylark_flight(out("pictures/skylark-flight.png"))
    ph_ada(out("pictures/ph-ada.png"))
    ph_card(out("pictures/ph-card.png"))
    ph_cam(out("pictures/ph-cam.png"))
    ph_bootprints(out("pictures/ph-bootprints.png"))
    ph_notebook(out("pictures/ph-notebook.png"))
    ph_julian(out("pictures/ph-julian.png"))
    item_camera(out("items/camera.png"))
    item_key(out("items/winding-key.png"), BRASS)
    item_key(out("items/clerk-key.png"), (70, 70, 78), tag=True)
    item_drawing(out("items/drawing.png"))
    item_crank(out("items/crank.png"))
    item_photo(out("items/old-photo.png"), "girl")
    item_photo(out("items/old-study.png"), "study")
    item_photo(out("items/old-kitchen.png"), "kitchen")
    item_photo(out("items/old-lawn.png"), "lawn")
    item_cam(out("items/cam.png"))
    item_clerk(out("items/clerk.png"))
    icon(out("icon.png"))
    print("drawn: pictures/, items/ and icon.png")


if __name__ == "__main__":
    main()
