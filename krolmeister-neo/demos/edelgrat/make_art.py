"""Part of the Krolmeister Project (2019-2026). MIT license.

The Sealed Floor (Hotel Edelgrat), a NEO demo: draws the game's pictures, item icons and launcher icon in code.

Flat vector shapes on a canvas (krolmeister-engine/tools/neo_art.py), written as PNG with Python's own zlib; no
other libraries. Run from anywhere:

    python make_art.py

Everything not drawn here is a sketch scene, drawn by the engine from its description and click places.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "krolmeister-engine", "tools"))
from neo_art import Canvas  # noqa: E402


def hexc(s, a=255):
    s = s.lstrip("#")
    return (int(s[0:2], 16), int(s[2:4], 16), int(s[4:6], 16), a)


# The shared palette.
NIGHT = hexc("2E3A57")
STORM = hexc("5B6578")
SNOW = hexc("E8EEF4")
FROST = hexc("BFD3E6")
PINE = hexc("8A5A35")
DARKWOOD = hexc("4A2E1D")
MAHOGANY = hexc("5C1F1A")
BRASS = hexc("C8A24A")
BRASS_DARK = hexc("8E6F2A")
SILK = hexc("5E7F64")
STOVE = hexc("3F6E5A")
PAPER = hexc("EFE6CF")
INK = hexc("2A2622")
THREAD = hexc("B8322B")
MARK = hexc("C0392B")
WHITE = hexc("F5F5F0")
LAMP = hexc("F2C86B")
STONE = (128, 126, 122, 255)
STONE_DARK = (96, 94, 92, 255)
SEPIA = hexc("B49A72")
SEPIA_DARK = (110, 88, 60, 255)
SEPIA_LIGHT = (214, 196, 160, 255)
CLEAR = (0, 0, 0, 0)


def shade(c, k):
    return (max(0, min(255, int(c[0] * k))), max(0, min(255, int(c[1] * k))), max(0, min(255, int(c[2] * k))), c[3])


# ── a small 5x7 lettering, for plates, labels and signatures ─────────────────────
FONT = {
    "A": "01110 10001 10001 11111 10001 10001 10001", "B": "11110 10001 10001 11110 10001 10001 11110",
    "C": "01110 10001 10000 10000 10000 10001 01110", "D": "11110 10001 10001 10001 10001 10001 11110",
    "E": "11111 10000 10000 11110 10000 10000 11111", "F": "11111 10000 10000 11110 10000 10000 10000",
    "G": "01110 10001 10000 10111 10001 10001 01111", "H": "10001 10001 10001 11111 10001 10001 10001",
    "I": "01110 00100 00100 00100 00100 00100 01110", "J": "00111 00010 00010 00010 00010 10010 01100",
    "K": "10001 10010 10100 11000 10100 10010 10001", "L": "10000 10000 10000 10000 10000 10000 11111",
    "M": "10001 11011 10101 10101 10001 10001 10001", "N": "10001 10001 11001 10101 10011 10001 10001",
    "O": "01110 10001 10001 10001 10001 10001 01110", "P": "11110 10001 10001 11110 10000 10000 10000",
    "Q": "01110 10001 10001 10001 10101 10010 01101", "R": "11110 10001 10001 11110 10100 10010 10001",
    "S": "01111 10000 10000 01110 00001 00001 11110", "T": "11111 00100 00100 00100 00100 00100 00100",
    "U": "10001 10001 10001 10001 10001 10001 01110", "V": "10001 10001 10001 10001 10001 01010 00100",
    "W": "10001 10001 10001 10101 10101 10101 01010", "X": "10001 10001 01010 00100 01010 10001 10001",
    "Y": "10001 10001 01010 00100 00100 00100 00100", "Z": "11111 00001 00010 00100 01000 10000 11111",
    "0": "01110 10001 10011 10101 11001 10001 01110", "1": "00100 01100 00100 00100 00100 00100 01110",
    "2": "01110 10001 00001 00010 00100 01000 11111", "3": "11111 00010 00100 00010 00001 10001 01110",
    "4": "00010 00110 01010 10010 11111 00010 00010", "5": "11111 10000 11110 00001 00001 10001 01110",
    "6": "00110 01000 10000 11110 10001 10001 01110", "7": "11111 00001 00010 00100 01000 01000 01000",
    "8": "01110 10001 10001 01110 10001 10001 01110", "9": "01110 10001 10001 01111 00001 00010 01100",
    ".": "00000 00000 00000 00000 00000 01100 01100", ":": "00000 01100 01100 00000 01100 01100 00000",
    "-": "00000 00000 00000 11111 00000 00000 00000", ",": "00000 00000 00000 00000 01100 00100 01000",
    "'": "01100 00100 01000 00000 00000 00000 00000", "/": "00001 00010 00010 00100 01000 01000 10000",
    "\"": "01010 01010 00000 00000 00000 00000 00000", "?": "01110 10001 00001 00010 00100 00000 00100",
}


def text(c, x, y, s, color, scale=2):
    """Lettering from the 5x7 set, its top left at x, y; gives the width drawn."""
    cx = x
    for ch in s.upper():
        rows = FONT.get(ch)
        if rows:
            for r, bits in enumerate(rows.split()):
                for k, bit in enumerate(bits):
                    if bit == "1":
                        c.rect(cx + k * scale, y + r * scale, scale, scale, color)
        cx += 6 * scale
    return cx - x


def text_width(s, scale=2):
    return len(s) * 6 * scale


def text_center(c, cx, y, s, color, scale=2):
    text(c, cx - text_width(s, scale) // 2, y, s, color, scale)


# ── the founder's route marks, on a 48x48 cell ───────────────────────────────────
def mark(c, kind, x, y, color, size=48):
    k = size / 48.0
    cx = x + size / 2

    def r(a, b, w, h):
        c.rect(int(x + a * k), int(y + b * k), max(1, int(w * k)), max(1, int(h * k)), color)

    if kind == "bar":
        r(19, 6, 10, 36)
    elif kind == "hook-left":
        r(19, 6, 10, 36)
        r(3, 6, 26, 10)
    elif kind == "hook-right":
        r(19, 6, 10, 36)
        r(19, 6, 26, 10)
    elif kind == "double":
        r(10, 6, 8, 36)
        r(30, 6, 8, 36)
    elif kind == "dot":
        c.ellipse(cx, y + 24 * k, 9 * k, 9 * k, color)
    elif kind == "ring":
        for i in range(48):
            a = i / 48.0 * 2 * math.pi
            c.ellipse(cx + 10 * k * math.cos(a), y + 24 * k + 10 * k * math.sin(a), 3 * k, 3 * k, color)
    elif kind == "cross":
        c.line(x + 10 * k, y + 10 * k, x + 38 * k, y + 38 * k, color, max(2, int(8 * k)))
        c.line(x + 38 * k, y + 10 * k, x + 10 * k, y + 38 * k, color, max(2, int(8 * k)))


def mark_on_white(c, kind, x, y, size=48):
    c.rect(x - 4, y - 4, size + 8, size + 8, WHITE)
    c.frame(x - 4, y - 4, size + 8, size + 8, INK, 2)
    mark(c, kind, x, y, MARK, size)


def outlined_rect(c, x, y, w, h, fill, edge=INK, t=2):
    c.rect(x, y, w, h, fill)
    c.frame(x, y, w, h, edge, t)


def snow_streaks(c, x, y, w, h, n, seed=1, color=(255, 255, 255, 150)):
    s = seed
    for _ in range(n):
        s = (s * 1103515245 + 12345) & 0x7FFFFFFF
        px = x + s % w
        s = (s * 1103515245 + 12345) & 0x7FFFFFFF
        py = y + s % h
        c.line(px, py, px - 14, py + 10, color, 2)


def crest_bell_keys(c, cx, cy, color, r=10):
    """The hotel's crest: a bell over two crossed keys."""
    c.line(cx - r, cy + r, cx + r, cy + r * 2, color, 2)
    c.line(cx + r, cy + r, cx - r, cy + r * 2, color, 2)
    c.poly([(cx - r * 0.6, cy + r * 0.6), (cx - r * 0.4, cy - r * 0.5), (cx, cy - r * 0.8), (cx + r * 0.4, cy - r * 0.5),
            (cx + r * 0.6, cy + r * 0.6)], color)


# ── the four 1925 photographs and the founder's 06:10 photograph (sepia) ─────────
def photo_frame(c, ox, oy, w=280, h=190):
    c.rect(ox, oy, w, h, SEPIA)
    c.frame(ox, oy, w, h, SEPIA_DARK, 3)


def old_lobby(c, ox, oy):
    photo_frame(c, ox, oy)
    c.rect(ox + 6, oy + 130, 268, 54, SEPIA_LIGHT)
    # the desk, and the bell board standing behind it
    outlined_rect(c, ox + 90, oy + 110, 110, 40, SEPIA_DARK, INK)
    outlined_rect(c, ox + 110, oy + 30, 70, 78, (90, 66, 44, 255), INK)
    for r in range(3):
        for k in range(4):
            c.rect(ox + 116 + k * 16, oy + 38 + r * 22, 10, 12, SEPIA_LIGHT)
    # the fireplace and a figure at the desk
    outlined_rect(c, ox + 16, oy + 60, 54, 70, (150, 130, 100, 255), INK)
    c.rect(ox + 30, oy + 90, 26, 40, INK)
    c.ellipse(ox + 230, oy + 80, 10, 10, SEPIA_DARK)
    c.rect(ox + 222, oy + 90, 16, 40, SEPIA_DARK)


def old_north(c, ox, oy):
    photo_frame(c, ox, oy)
    c.rect(ox + 3, oy + 3, 274, 60, SEPIA_LIGHT)
    c.poly([(ox + 3, oy + 120), (ox + 140, oy + 60), (ox + 277, oy + 110), (ox + 277, oy + 187), (ox + 3, oy + 187)],
           (150, 126, 92, 255))
    # the hotel's north face, its outer stair and three chimneys with red marks
    outlined_rect(c, ox + 70, oy + 70, 150, 100, (130, 106, 78, 255), INK)
    c.poly([(ox + 60, oy + 72), (ox + 145, oy + 36), (ox + 230, oy + 72)], SEPIA_DARK)
    for i, kind in enumerate(("bar", "hook-right", "double")):
        cx = ox + 95 + i * 45
        c.rect(cx, oy + 30 - i * 4, 16, 26, (90, 70, 50, 255))
        c.rect(cx + 2, oy + 32 - i * 4, 12, 12, WHITE)
        mark(c, kind, cx + 2, oy + 32 - i * 4, MARK, 12)
    for i in range(6):
        c.line(ox + 222, oy + 165 - i * 16, ox + 236, oy + 155 - i * 16, INK, 2)
    c.line(ox + 222, oy + 165, ox + 222, oy + 70, INK, 2)
    c.line(ox + 236, oy + 155, ox + 236, oy + 62, INK, 2)
    for r in range(2):
        for k in range(5):
            c.rect(ox + 82 + k * 28, oy + 90 + r * 36, 14, 18, SEPIA_LIGHT)


def old_dining(c, ox, oy):
    photo_frame(c, ox, oy)
    c.rect(ox + 3, oy + 120, 274, 67, SEPIA_LIGHT)
    for k in range(3):
        outlined_rect(c, ox + 160 + k * 38, oy + 24, 26, 80, (226, 214, 186, 255), SEPIA_DARK)
    # the serving hatch in the inner wall
    outlined_rect(c, ox + 40, oy + 50, 60, 44, (70, 50, 34, 255), INK)
    c.rect(ox + 46, oy + 56, 48, 32, (40, 30, 22, 255))
    for k in range(3):
        c.ellipse(ox + 60 + k * 70, oy + 150, 28, 9, (240, 232, 210, 255))


def old_smoking(c, ox, oy):
    photo_frame(c, ox, oy)
    c.rect(ox + 3, oy + 130, 274, 57, (150, 126, 92, 255))
    for k in range(5):
        c.rect(ox + 160 + k * 22, oy + 20, 16, 90, (120 - k * 6, 92, 64, 255))
    # the card table and the speaking tube mouthpiece beside it
    c.ellipse(ox + 110, oy + 140, 60, 16, (80, 96, 70, 255))
    c.rect(ox + 104, oy + 150, 12, 30, INK)
    c.rect(ox + 40, oy + 70, 6, 50, BRASS_DARK)
    c.ellipse(ox + 43, oy + 70, 10, 8, BRASS)
    c.ellipse(ox + 43, oy + 70, 5, 4, INK)
    c.ellipse(ox + 70, oy + 112, 12, 16, SEPIA_DARK)


def linen_1926(c, ox, oy):
    """10 January 1926, 06:10: the linen room's window seat, its lid board raised a finger's width."""
    photo_frame(c, ox, oy)
    c.rect(ox + 3, oy + 130, 274, 57, (150, 126, 92, 255))
    outlined_rect(c, ox + 100, oy + 20, 110, 80, SEPIA_LIGHT, SEPIA_DARK)
    c.line(ox + 155, oy + 20, ox + 155, oy + 100, SEPIA_DARK, 2)
    outlined_rect(c, ox + 80, oy + 112, 150, 50, (120, 96, 66, 255), INK)
    # the board, raised and askew
    c.poly([(ox + 78, oy + 108), (ox + 232, oy + 100), (ox + 232, oy + 108), (ox + 78, oy + 114)], (90, 70, 46, 255))
    for k in range(4):
        outlined_rect(c, ox + 12, oy + 30 + k * 22, 50, 18, (226, 214, 186, 255), SEPIA_DARK)


OLD_PHOTOS = (("old_lobby", old_lobby), ("old_north", old_north), ("old_dining", old_dining),
              ("old_smoking", old_smoking), ("linen_1926", linen_1926))


# ── 1. the lobby ────────────────────────────────────────────────────────────────
def lobby(path):
    c = Canvas(1280, 720, (120, 96, 74))
    c.rect(0, 0, 1280, 500, (150, 120, 92))
    for x in range(0, 1280, 80):
        c.rect(x, 0, 3, 500, (138, 110, 84))
    c.rect(0, 500, 1280, 220, PINE)
    for y in range(520, 720, 40):
        c.rect(0, y, 1280, 3, shade(PINE, 0.8))
    c.rect(0, 496, 1280, 8, DARKWOOD)
    # tall windows on the storm, top right
    outlined_rect(c, 900, 40, 260, 230, FROST, DARKWOOD, 6)
    c.rect(1027, 40, 6, 230, DARKWOOD)
    c.rect(900, 150, 260, 6, DARKWOOD)
    snow_streaks(c, 906, 46, 248, 218, 60, 3)
    # the fireplace with a pool of lamplight, the wing chair
    c.ellipse(140, 560, 200, 60, (200, 160, 90, 120))
    for r in range(6):
        for k in range(4):
            outlined_rect(c, 20 + k * 55 + (r % 2) * 20, 210 + r * 46, 55, 46, STONE if (r + k) % 2 else STONE_DARK, (70, 70, 70, 255))
    c.rect(20, 196, 240, 16, STONE_DARK)
    c.rect(70, 360, 120, 130, (30, 24, 20, 255))
    c.poly([(90, 490), (110, 420), (130, 455), (150, 400), (170, 490)], (230, 120, 40, 255))
    c.poly([(110, 490), (128, 440), (150, 490)], LAMP)
    c.poly([(80, 600), (90, 420), (150, 400), (240, 420), (260, 600)], MAHOGANY)
    c.rect(70, 500, 200, 60, shade(MAHOGANY, 1.3))
    c.frame(70, 500, 200, 60, INK, 2)
    # doors with brass plates: bar, dining, library; the lodge behind the desk; the office; the terrace
    for x, name in ((250, "BAR"), (316, "DINING"), (382, "LIBRARY"), (826, "OFFICE")):
        outlined_rect(c, x, 280, 56, 220, DARKWOOD, INK, 3)
        c.frame(x + 8, 296, 40, 80, shade(DARKWOOD, 1.4), 2)
        c.frame(x + 8, 390, 40, 90, shade(DARKWOOD, 1.4), 2)
        c.rect(x + 4, 262, 48, 14, BRASS)
        text_center(c, x + 28, 265, name, INK, 1)
    outlined_rect(c, 740, 230, 56, 130, DARKWOOD, INK, 3)
    c.rect(744, 214, 48, 14, BRASS)
    text_center(c, 768, 217, "LODGE", INK, 1)
    outlined_rect(c, 1170, 170, 100, 330, FROST, DARKWOOD, 6)
    c.rect(1217, 170, 6, 330, DARKWOOD)
    snow_streaks(c, 1176, 176, 88, 318, 30, 7)
    c.rect(1180, 152, 80, 14, BRASS)
    text_center(c, 1220, 155, "TERRACE", INK, 1)
    # the founder's portrait
    outlined_rect(c, 552, 82, 176, 226, BRASS, BRASS_DARK, 4)
    c.rect(560, 90, 160, 210, (150, 176, 200, 255))
    c.poly([(560, 220), (610, 150), (650, 190), (690, 140), (720, 200), (720, 300), (560, 300)], (96, 120, 150, 255))
    c.poly([(560, 250), (600, 210), (660, 240), (720, 230), (720, 300), (560, 300)], (70, 90, 120, 255))
    c.poly([(588, 300), (600, 228), (680, 228), (692, 300)], (40, 40, 48, 255))
    c.ellipse(640, 190, 26, 32, (226, 196, 168, 255))
    c.poly([(614, 182), (622, 156), (658, 156), (666, 182), (660, 170), (620, 170)], (90, 64, 40, 255))
    c.rect(628, 190, 6, 3, INK)
    c.rect(646, 190, 6, 3, INK)
    c.rect(632, 206, 16, 2, INK)
    for i in range(5):
        c.ellipse(606 + i * 6, 236 + i * 10, 10, 6, (170, 140, 90, 255))
    # the front desk and its bell
    outlined_rect(c, 470, 360, 340, 140, DARKWOOD, INK, 3)
    c.rect(462, 352, 356, 14, PINE)
    c.frame(462, 352, 356, 14, INK, 2)
    for k in range(4):
        c.frame(490 + k * 80, 380, 60, 100, shade(DARKWOOD, 1.4), 2)
    c.ellipse(760, 344, 14, 8, BRASS)
    c.ellipse(760, 340, 4, 4, BRASS_DARK)
    # the glass display case on legs
    c.rect(910, 530, 10, 60, DARKWOOD)
    c.rect(1140, 530, 10, 60, DARKWOOD)
    outlined_rect(c, 900, 330, 260, 200, (60, 40, 28, 255), INK, 3)
    c.rect(910, 340, 240, 180, (190, 210, 226, 255))
    for k in range(4):
        c.rect(918 + k * 58, 352, 50, 36, SEPIA)
    c.rect(990, 420, 90, 60, (60, 110, 80, 255))
    c.line(940, 350, 1000, 510, (255, 255, 255, 140), 4)
    c.line(1060, 350, 1120, 510, (255, 255, 255, 140), 3)
    # the main stair, foreground left
    for i in range(6):
        outlined_rect(c, 0, 560 + i * 27, 300 - i * 30, 27, shade(PINE, 1.1 - i * 0.04), INK, 2)
    c.rect(286, 520, 12, 200, MAHOGANY)
    c.ellipse(292, 520, 12, 12, MAHOGANY)
    c.save(path)


# ── 2. the display case, seen from above ────────────────────────────────────────
def display(path):
    c = Canvas(1280, 720, (70, 46, 32))
    c.rect(20, 20, 1240, 680, (96, 66, 44))
    c.rect(30, 30, 1220, 660, (120, 30, 40))
    for i, (name, f) in enumerate(OLD_PHOTOS[:4]):
        ox = (40, 340, 640, 960)[i]
        outlined_rect(c, ox - 6, 34, 292, 202, BRASS, BRASS_DARK, 3)
        f(c, ox, 40)
        text_center(c, ox + 140, 246, "ABCD"[i], BRASS, 2)
    # the founder's notebook, open: her marks and "Up the Grat"
    c.rect(372, 292, 536, 356, (40, 80, 56, 255))
    outlined_rect(c, 380, 300, 258, 340, PAPER, (160, 150, 120, 255), 2)
    outlined_rect(c, 642, 300, 258, 340, PAPER, (160, 150, 120, 255), 2)
    c.rect(636, 300, 8, 340, (200, 190, 160, 255))
    text(c, 400, 314, "MY MARKS", INK, 2)
    for i, kind in enumerate(("bar", "hook-left", "hook-right", "double", "dot", "ring", "cross")):
        mark(c, kind, 404, 344 + i * 40, MARK, 32)
        for k in range(3):
            c.rect(450, 356 + i * 40 + k * 6, 120 - k * 30, 2, (90, 80, 70, 255))
    text(c, 660, 314, "UP THE GRAT", INK, 2)
    for i in range(6):
        for k in range(2):
            c.rect(662, 352 + i * 44 + k * 12, 210 - k * 70 - (i % 3) * 14, 2, (90, 80, 70, 255))
    text(c, 400, 616, "ROUTES M.H. 1924", (90, 80, 70, 255), 1)
    # the brass tag
    c.ellipse(1000, 560, 30, 18, BRASS)
    c.ellipse(976, 560, 6, 6, (120, 30, 40))
    text(c, 988, 556, "LODGE", INK, 1)
    # the glass: a pale frost over it all, two white glare streaks
    c.rect(20, 20, 1240, 680, (210, 226, 240, 40))
    c.poly([(200, 20), (260, 20), (80, 700), (20, 700)], (255, 255, 255, 50))
    c.poly([(1000, 20), (1030, 20), (880, 700), (850, 700)], (255, 255, 255, 40))
    c.save(path)


# ── 3. the trail map over the bar ───────────────────────────────────────────────
TRAIL = (("church", 140, 560, "bar", "CHURCH"), ("sennalp", 320, 470, "hook-left", "SENNALP"),
         ("boulder", 500, 400, "hook-right", "SPLIT BOULDER"), ("steps", 680, 300, "double", "THE STEPS"),
         ("hut", 860, 220, "dot", "HUT"), ("ridge", 1060, 130, "bar", "RIDGE"))


def trailmap(path):
    c = Canvas(1280, 720, (196, 186, 150))
    c.frame(0, 0, 1280, 720, DARKWOOD, 14)
    c.poly([(14, 706), (14, 520), (300, 420), (560, 300), (820, 170), (1100, 60), (1266, 120), (1266, 706)], (150, 160, 130, 255))
    c.poly([(400, 706), (700, 380), (980, 200), (1100, 60), (1266, 200), (1266, 706)], (128, 140, 150, 255))
    c.poly([(1000, 160), (1100, 60), (1200, 150), (1140, 130), (1100, 100), (1050, 150)], (240, 244, 248, 255))
    # the village and its onion-spired church
    for k in range(5):
        outlined_rect(c, 40 + k * 40, 620 - (k % 2) * 10, 30, 30, (220, 210, 190, 255), INK, 1)
        c.poly([(36 + k * 40, 620 - (k % 2) * 10), (55 + k * 40, 604 - (k % 2) * 10), (74 + k * 40, 620 - (k % 2) * 10)], (150, 60, 50, 255))
    outlined_rect(c, 100, 560, 30, 60, WHITE, INK, 1)
    c.ellipse(115, 548, 12, 14, (90, 110, 80, 255))
    c.rect(114, 524, 2, 14, INK)
    # the red dotted route, the spring at Sennalp, the hut
    pts = [(p[1] + 24, p[2] + 24) for p in TRAIL] + [(1110, 70)]
    for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
        n = int(math.hypot(x2 - x1, y2 - y1) / 14)
        for i in range(n):
            c.ellipse(x1 + (x2 - x1) * i / n, y1 + (y2 - y1) * i / n, 3, 3, MARK)
    c.ellipse(400, 520, 22, 8, (90, 140, 190, 255))
    outlined_rect(c, 930, 230, 40, 30, PINE, INK, 1)
    c.poly([(924, 232), (950, 212), (976, 232)], DARKWOOD)
    for _, x, y, kind, name in TRAIL:
        mark_on_white(c, kind, x, y)
        text(c, x - 10, y + 62, name, INK, 2)
    text(c, 1060, 660, "J.H. 1925", INK, 2)
    # crazed paint: thin crack lines over everything
    s = 11
    for _ in range(260):
        s = (s * 1103515245 + 12345) & 0x7FFFFFFF
        x = 20 + s % 1240
        s = (s * 1103515245 + 12345) & 0x7FFFFFFF
        y = 20 + s % 680
        dx = (s >> 8) % 40 - 20
        dy = (s >> 4) % 30 - 15
        c.line(x, y, x + dx, y + dy, (90, 80, 60, 90), 1)
    c.save(path)


# ── 4. the bell board ───────────────────────────────────────────────────────────
BELLS = ("11", "12", "13", "14", "15", "21", "22", "23", "SMOKING ROOM", "DINING", "LIBRARY", "FLOOR 3", "KITCHEN",
         "TERRACE", "LODGE", "OFFICE")


def bell_window(i):
    return 260 + (i % 4) * 150, 120 + (i // 4) * 130


def bellboard(path):
    c = Canvas(1280, 720, (60, 50, 44))
    outlined_rect(c, 180, 30, 1000, 660, MAHOGANY, INK, 4)
    c.frame(196, 46, 968, 628, shade(MAHOGANY, 1.4), 3)
    outlined_rect(c, 520, 56, 240, 40, BRASS, BRASS_DARK, 3)
    text_center(c, 640, 69, "ANNUNCIATOR", INK, 2)
    for i, name in enumerate(BELLS):
        x, y = bell_window(i)
        outlined_rect(c, x - 6, y - 6, 132, 92, BRASS, BRASS_DARK, 2)
        c.rect(x, y, 120, 80, (16, 14, 14, 255))
        c.rect(x + 6, y + 84, 108, 18, BRASS_DARK)
        label = name if text_width(name, 1) <= 104 else name.split()[0]
        text_center(c, x + 60, y + 89, label, PAPER, 1 if len(label) > 6 else 2)
        if name == "LIBRARY":
            c.rect(x + 6, y + 84, 108, 18, MAHOGANY)
    outlined_rect(c, 1080, 280, 60, 200, BRASS_DARK, INK, 2)
    c.rect(1100, 300, 20, 120, (60, 56, 50, 255))
    c.ellipse(1110, 300, 22, 22, BRASS)
    text_center(c, 1110, 490, "RESET", PAPER, 1)
    c.save(path)


def bell_card(path, red):
    c = Canvas(120, 80, (16, 14, 14, 255))
    if red:
        c.poly([(60, 10), (92, 44), (72, 44), (72, 72), (48, 72), (48, 44), (28, 44)], MARK)
    else:
        outlined_rect(c, 24, 14, 72, 52, PAPER, (160, 150, 120, 255), 2)
    c.save(path)


# ── 5. the sealed door ──────────────────────────────────────────────────────────
def landing3(path):
    c = Canvas(1280, 720, (52, 44, 40))
    for k in range(5):
        c.poly([(k * 300 - 60, 0), (k * 300, 0), (k * 300 + 120, 70), (k * 300 + 60, 70)], DARKWOOD)
    c.rect(0, 60, 1280, 16, DARKWOOD)
    c.rect(0, 640, 1280, 80, (70, 60, 52))
    c.ellipse(640, 40, 260, 160, (242, 200, 107, 50))
    c.ellipse(640, 40, 140, 90, (242, 200, 107, 60))
    c.line(640, 0, 640, 30, INK, 2)
    c.ellipse(640, 40, 10, 12, LAMP)
    # the heavy oak door with iron straps
    outlined_rect(c, 440, 80, 400, 600, (110, 76, 46, 255), INK, 4)
    for k in range(6):
        c.rect(440 + k * 66, 84, 3, 592, (90, 62, 38, 255))
    for y in (140, 560):
        c.rect(444, y, 392, 22, (50, 50, 54, 255))
        for k in range(6):
            c.ellipse(470 + k * 66, y + 11, 4, 4, (120, 120, 124, 255))
    # the brass panel with six tiles
    outlined_rect(c, 470, 300, 340, 120, BRASS, BRASS_DARK, 4)
    for i in range(6):
        x = 486 + i * 56
        outlined_rect(c, x, 336, 48, 48, (214, 182, 100, 255), BRASS_DARK, 2)
        mark(c, "bar", x, 336, BRASS_DARK, 48)
    # the handle, the keyhole and the wax seal with the hotel's crest
    c.ellipse(780, 470, 12, 20, (40, 34, 30, 255))
    c.rect(760, 412, 60, 16, (60, 60, 64, 255))
    c.ellipse(760, 420, 12, 12, (80, 80, 84, 255))
    c.ellipse(800, 520, 26, 26, (120, 20, 24, 255))
    crest_bell_keys(c, 800, 512, (80, 10, 14, 255), 10)
    text(c, 200, 600, "STAIR", (140, 130, 110, 255), 2)
    c.poly([(60, 720), (160, 600), (360, 600), (300, 720)], (80, 70, 62, 255))
    c.save(path)


def landing3_scratches(path):
    c = Canvas(90, 90)
    s = 5
    for _ in range(28):
        s = (s * 1103515245 + 12345) & 0x7FFFFFFF
        a = (s % 628) / 100.0
        r = 20 + (s >> 9) % 20
        x, y = 45 + r * math.cos(a), 45 + r * math.sin(a)
        c.line(x, y, x + 6 * math.cos(a + 1.2), y + 6 * math.sin(a + 1.2), (240, 230, 200, 230), 1)
    c.save(path)


# ── 6. the founder's sitting room ───────────────────────────────────────────────
def f3_sitting(path, moved):
    c = Canvas(1280, 720, (176, 150, 112))
    c.poly([(0, 0), (1280, 0), (1280, 90), (0, 150)], (130, 104, 74, 255))
    c.rect(0, 600, 1280, 120, (120, 86, 56))
    c.ellipse(700, 660, 300, 40, (150, 60, 50, 255))
    c.ellipse(700, 660, 260, 30, (170, 90, 70, 255))
    # the window and the summit beyond, frosted
    outlined_rect(c, 860, 120, 300, 240, FROST, DARKWOOD, 8)
    c.poly([(868, 352), (980, 200), (1040, 240), (1100, 170), (1152, 230), (1152, 352)], (226, 236, 246, 255))
    c.rect(1006, 120, 8, 240, DARKWOOD)
    c.rect(860, 236, 300, 8, DARKWOOD)
    c.rect(868, 128, 284, 224, (255, 255, 255, 70))
    outlined_rect(c, 960, 350, 100, 20, BRASS, BRASS_DARK, 2)
    # the window seat, its worn cushions and the tiny keyhole in the lid
    outlined_rect(c, 820, 380, 380, 140, PINE, INK, 3)
    c.rect(820, 380, 380, 16, shade(PINE, 1.2))
    c.frame(820, 380, 380, 16, INK, 2)
    outlined_rect(c, 834, 400, 170, 40, STOVE, INK, 2)
    outlined_rect(c, 1016, 400, 170, 40, shade(STOVE, 1.1), INK, 2)
    c.ellipse(920, 418, 50, 10, shade(STOVE, 0.8))
    c.rect(1005, 470, 10, 14, BRASS)
    c.rect(1008, 474, 4, 6, INK)
    # the green tile stove and its bench, the damper rod
    outlined_rect(c, 80, 200, 220, 420, STOVE, INK, 3)
    for r in range(8):
        for k in range(4):
            c.frame(84 + k * 54, 204 + r * 52, 54, 52, shade(STOVE, 0.8), 2)
    outlined_rect(c, 140, 440, 100, 80, (40, 40, 40, 255), INK, 3)
    c.rect(300, 256, 40, 8, (70, 70, 74, 255))
    c.ellipse(340, 260, 7, 7, (70, 70, 74, 255))
    outlined_rect(c, 60, 560, 260, 40, PINE, INK, 2)
    # the plastered hatch behind the cupboard; the cupboard painted with gentians
    cx = 240 if moved else 360
    if moved:
        outlined_rect(c, 470, 260, 140, 140, (236, 232, 220, 255), (170, 160, 140, 255), 3)
        c.line(480, 270, 600, 390, (200, 196, 186, 255), 1)
    outlined_rect(c, cx, 160, 200, 440, (60, 90, 140, 255), INK, 3)
    c.frame(cx + 14, 176, 172, 190, shade((60, 90, 140, 255), 1.4), 2)
    c.frame(cx + 14, 380, 172, 200, shade((60, 90, 140, 255), 1.4), 2)
    for k in range(6):
        gx, gy = cx + 50 + (k % 2) * 100, 230 + (k // 2) * 130
        c.poly([(gx, gy), (gx - 14, gy - 30), (gx, gy - 20), (gx + 14, gy - 30)], (70, 110, 220, 255))
        c.rect(gx - 1, gy, 2, 24, (60, 120, 60, 255))
    # three speaking tube mouthpieces by the door
    for y in (330, 390, 450):
        c.rect(0, y - 4, 30, 8, BRASS_DARK)
        c.ellipse(30, y, 15, 13, BRASS)
        c.ellipse(30, y, 7, 6, INK)
    c.rect(0, 140, 12, 460, DARKWOOD)
    c.save(path)


def sitting_overlays():
    out = {}
    # the evening: a pool of lamplight and the stove's door glowing
    c = Canvas(1280, 720)
    c.ellipse(640, 560, 520, 220, (242, 200, 107, 50))
    c.rect(146, 446, 88, 68, (230, 120, 40, 255))
    c.poly([(160, 514), (176, 470), (190, 490), (204, 460), (220, 514)], LAMP)
    out["sit_evening"] = c
    # the window open on the storm
    c = Canvas(300, 240)
    c.rect(8, 8, 284, 224, NIGHT)
    snow_streaks(c, 8, 8, 284, 224, 90, 21, (255, 255, 255, 220))
    c.rect(0, 0, 300, 8, DARKWOOD)
    c.rect(0, 0, 8, 240, DARKWOOD)
    c.rect(292, 0, 8, 240, DARKWOOD)
    out["sit_window_open"] = c
    # smoke, thickening from the top
    for n, alpha in ((1, 90), (2, 150), (3, 205)):
        c = Canvas(1280, 720)
        top = int(720 * (0.45 + 0.18 * n))
        for y in range(0, top, 4):
            a = int(alpha * (1 - y / top) + 30)
            c.rect(0, y, 1280, 4, (110, 110, 116, min(255, a)))
        out["smoke%d" % n] = c
    return out


# ── 7. the timeline wall ────────────────────────────────────────────────────────
TIMES = ("21:00", "22:00", "23:00", "00:00", "01:00", "02:00", "03:00", "04:00", "05:00", "06:00")


def time_x(i):
    return 40 + i * 100


def timeline(path):
    c = Canvas(1280, 720, (176, 138, 90))
    s = 3
    for _ in range(1600):
        s = (s * 1103515245 + 12345) & 0x7FFFFFFF
        c.rect(s % 1280, (s >> 11) % 720, 3, 2, (150, 112, 70, 255))
    c.rect(20, 20, 1000, 40, PAPER)
    c.frame(20, 20, 1000, 40, INK, 2)
    for i, t in enumerate(TIMES):
        text(c, time_x(i), 32, t, INK, 2)
    # cards joined by red thread to small sepia photos
    cards = []
    s = 17
    for i in range(10):
        for row in range(2):
            s = (s * 1103515245 + 12345) & 0x7FFFFFFF
            x = time_x(i) - 4 + (s % 14)
            y = 90 + row * 230 + (s >> 7) % 60
            cards.append((x, y, i))
    for x, y, i in cards:
        if i == 2:
            continue
        c.line(x + 40, y + 30, x + 50, y + 170, THREAD, 2)
    for x, y, i in cards:
        if i == 2:
            continue
        outlined_rect(c, x, y, 84, 58, PAPER, (150, 140, 110, 255), 1)
        for k in range(3):
            c.rect(x + 8, y + 12 + k * 12, 60 - k * 12, 2, INK)
        c.ellipse(x + 42, y + 4, 4, 4, BRASS)
        outlined_rect(c, x + 20, y + 140, 60, 44, SEPIA, SEPIA_DARK, 2)
    # the 23:00 cards (torn away after the night: see timeline_gap)
    for row in range(2):
        outlined_rect(c, time_x(2), 100 + row * 230, 84, 58, PAPER, (150, 140, 110, 255), 1)
        for k in range(3):
            c.rect(time_x(2) + 8, 112 + row * 230 + k * 12, 60 - k * 12, 2, INK)
        c.ellipse(time_x(2) + 42, 104 + row * 230, 4, 4, BRASS)
    # the AFTER column
    c.rect(1060, 20, 200, 680, (160, 124, 80, 255))
    text_center(c, 1160, 40, "AFTER", INK, 3)
    for k, d in enumerate(("21 JAN", "FEB", "APR", "SEP")):
        outlined_rect(c, 1080, 90 + k * 150, 160, 110, PAPER, (150, 140, 110, 255), 1)
        text(c, 1092, 102 + k * 150, d, MARK, 2)
        for j in range(4):
            c.rect(1092, 130 + k * 150 + j * 14, 130 - j * 20, 2, INK)
        c.ellipse(1160, 94 + k * 150, 4, 4, BRASS)
    c.save(path)


def timeline_gap(path):
    c = Canvas(100, 420, (176, 138, 90, 255))
    s = 9
    for _ in range(80):
        s = (s * 1103515245 + 12345) & 0x7FFFFFFF
        c.rect(s % 100, (s >> 9) % 420, 3, 2, (150, 112, 70, 255))
    for row in range(2):
        c.poly([(34, 6 + row * 230), (52, 4 + row * 230), (48, 18 + row * 230), (38, 14 + row * 230)], PAPER)
        c.ellipse(42, 6 + row * 230, 4, 4, BRASS)
    c.save(path)


# ── 8. the roof route ───────────────────────────────────────────────────────────
ROOF_NODES = {"A": (160, 600), "B": (360, 520), "C": (560, 420), "D": (760, 300), "E": (960, 220), "H": (1100, 140)}


def roof(path):
    c = Canvas(1280, 720, (40, 48, 70))
    c.poly([(0, 0), (1280, 0), (1280, 380), (0, 720)], (56, 66, 92, 255))
    c.poly([(0, 720), (1280, 380), (1280, 720)], (46, 54, 78, 255))
    for k in range(14):
        c.line(0, 60 + k * 60, 1280, -280 + k * 60, (66, 76, 104, 255), 2)
    # the gully at the left, where a fall ends; the gutter along the bottom
    c.poly([(0, 300), (120, 330), (340, 700), (0, 700)], (220, 230, 240, 255))
    c.poly([(30, 360), (110, 380), (280, 690), (20, 690)], (240, 246, 252, 255))
    c.rect(0, 700, 1280, 20, (30, 30, 36, 255))
    for x, y, rx, ry in ((420, 600, 70, 20), (700, 520, 90, 24), (1000, 400, 80, 20), (300, 300, 60, 16), (1180, 600, 70, 20)):
        c.ellipse(x, y, rx, ry, SNOW)
    # the way: dashes between the nodes
    order = ["A", "B", "C", "D", "E", "H"]
    for a, b in zip(order, order[1:]):
        (x1, y1), (x2, y2) = ROOF_NODES[a], ROOF_NODES[b]
        n = int(math.hypot(x2 - x1, y2 - y1) / 20)
        for i in range(0, n, 2):
            c.line(x1 + (x2 - x1) * i / n, y1 + (y2 - y1) * i / n, x1 + (x2 - x1) * (i + 1) / n, y1 + (y2 - y1) * (i + 1) / n,
                   (160, 170, 190, 255), 3)
    # the iron stair at A
    for i in range(6):
        c.line(100 + i * 10, 720 - i * 22, 130 + i * 10, 720 - i * 22, (30, 30, 34, 255), 4)
    c.line(96, 720, 150, 600, (30, 30, 34, 255), 3)
    c.line(136, 720, 190, 600, (30, 30, 34, 255), 3)
    # chimneys with the founder's marks
    chimneys = (("A", 190, 500, "bar"), ("B", 400, 410, "hook-right"), ("C-left", 470, 300, "cross"),
                ("C", 600, 300, "double"), ("E", 1000, 100, "hook-left"))
    for _, x, y, kind in chimneys:
        outlined_rect(c, x, y, 60, 80, (60, 40, 36, 255), INK, 3)
        c.rect(x - 4, y - 8, 68, 12, (40, 30, 28, 255))
        c.rect(x + 6, y + 14, 48, 48, WHITE)
        mark(c, kind, x + 6, y + 14, MARK, 48)
    for k in range(5):
        c.rect(612, 384 - k * 16, 36, 4, (140, 140, 146, 255))
    # the weather box at D, and the hatch's iron wheel
    c.rect(796, 220, 6, 60, DARKWOOD)
    outlined_rect(c, 776, 180, 46, 44, PINE, INK, 2)
    c.ellipse(799, 202, 9, 9, MARK)
    outlined_rect(c, 1060, 100, 80, 80, (60, 60, 64, 255), INK, 3)
    c.ellipse(1100, 140, 26, 26, (30, 30, 34, 255))
    c.ellipse(1100, 140, 20, 20, (60, 60, 64, 255))
    c.line(1080, 140, 1120, 140, (30, 30, 34, 255), 4)
    c.line(1100, 120, 1100, 160, (30, 30, 34, 255), 4)
    for name, (x, y) in ROOF_NODES.items():
        if name == "H":
            continue
        c.ellipse(x, y, 32, 32, WHITE)
        c.ellipse(x, y, 28, 28, STORM)
        text_center(c, x, y - 7, name, WHITE, 2)
    snow_streaks(c, 0, 0, 1280, 700, 160, 31, (255, 255, 255, 120))
    c.save(path)


def roof_gust(path):
    c = Canvas(1280, 720)
    c.rect(0, 0, 1280, 720, (220, 230, 240, 50))
    snow_streaks(c, 0, 0, 1280, 720, 420, 77, (255, 255, 255, 200))
    c.save(path)


# ── 9. the drive gear ───────────────────────────────────────────────────────────
GEARS = (("pinion", 260, 380, 60, 8, 5), ("idler", 450, 380, 90, 12, 9), ("wheel", 780, 380, 180, 24, 21))
STEEL = (70, 74, 82, 255)
STEEL_TIP = (130, 136, 146, 255)


def gear(c, cx, cy, r, teeth, before, gap=None, blue=None):
    for t in range(teeth):
        a = t / teeth * 2 * math.pi
        if gap and t in gap:
            continue
        col = (60, 110, 190, 255) if blue and t in blue else STEEL_TIP
        x, y = cx + (r + 8) * math.sin(a), cy - (r + 8) * math.cos(a)
        c.line(cx + (r - 6) * math.sin(a), cy - (r - 6) * math.cos(a), x, y, col, max(8, int(r * 2 * math.pi / teeth / 2.2)))
    c.ellipse(cx, cy, r, r, STEEL)
    if blue:
        for t in blue:
            a = t / teeth * 2 * math.pi
            c.line(cx + (r - 30) * math.sin(a), cy - (r - 30) * math.cos(a), cx + (r - 4) * math.sin(a), cy - (r - 4) * math.cos(a),
                   (60, 110, 190, 255), 10)
    if gap:
        for t in gap:
            a = t / teeth * 2 * math.pi
            c.ellipse(cx + (r - 8) * math.sin(a), cy - (r - 8) * math.cos(a), 12, 12, (30, 30, 34, 255))
    c.ellipse(cx, cy, r * 0.25 + 6, r * 0.25 + 6, (50, 52, 58, 255))
    c.ellipse(cx, cy, 8, 8, STEEL_TIP)
    a = -before / teeth * 2 * math.pi
    c.ellipse(cx + (r - 14) * math.sin(a), cy - (r - 14) * math.cos(a), 8, 8, WHITE)
    c.rect(cx - 2, cy - r - 34, 4, 16, WHITE)


def gear_wall(c):
    c.rect(0, 0, 1280, 720, (150, 150, 146, 255))
    for y in range(0, 720, 90):
        c.rect(0, y, 1280, 2, (130, 130, 126, 255))
    c.rect(0, 640, 1280, 80, (110, 110, 106, 255))
    # the crank with its two halves, the turn counter, the run lever and the governor lamp
    outlined_rect(c, 1040, 520, 160, 80, (90, 90, 96, 255), INK, 2)
    c.rect(1118, 520, 4, 80, INK)
    text_center(c, 1080, 590, "BACK", WHITE, 1)
    text_center(c, 1160, 590, "FWD", WHITE, 1)
    c.poly([(1060, 560), (1090, 540), (1090, 580)], WHITE)
    c.poly([(1180, 560), (1150, 540), (1150, 580)], WHITE)
    c.ellipse(1120, 560, 18, 18, (190, 40, 30, 255))
    outlined_rect(c, 1070, 460, 100, 40, (20, 20, 22, 255), BRASS, 2)
    outlined_rect(c, 1166, 300, 28, 150, (60, 60, 64, 255), INK, 2)
    c.ellipse(1180, 300, 18, 18, (190, 40, 30, 255))
    c.ellipse(1180, 200, 28, 28, (90, 90, 90, 255))
    c.frame(1150, 170, 60, 60, INK, 2)
    text_center(c, 1180, 240, "GOVERNOR SET", INK, 1)
    text_center(c, 1180, 460 - 14, "RUN", INK, 1)


def gear_scene(path, fixed):
    c = Canvas(1280, 720)
    gear_wall(c)
    for name, cx, cy, r, teeth, before in GEARS:
        if name == "wheel":
            if fixed:
                gear(c, cx, cy, r, teeth, before, blue=set(range(13, 21)))
            else:
                gear(c, cx, cy, r, teeth, before, gap=set(range(14, 20)))
        else:
            gear(c, cx, cy, r, teeth, before)
    if not fixed:
        # the poker jammed between the teeth, its silver handle with the hotel's crest
        c.line(560, 560, 700, 430, (160, 160, 168, 255), 8)
        c.line(700, 430, 760, 380, (90, 90, 96, 255), 6)
        c.ellipse(552, 568, 16, 16, (200, 200, 208, 255))
        crest_bell_keys(c, 552, 562, (90, 90, 96, 255), 7)
    c.save(path)


def gear_backdrop(path):
    c = Canvas(1280, 720)
    gear_wall(c)
    c.save(path)


# ── items (icons) ───────────────────────────────────────────────────────────────
def item_camera(path):
    c = Canvas(96, 96)
    outlined_rect(c, 10, 30, 76, 50, (40, 42, 48, 255), INK, 2)
    c.rect(20, 22, 22, 10, (40, 42, 48, 255))
    c.ellipse(52, 55, 18, 18, (90, 94, 104, 255))
    c.ellipse(52, 55, 11, 11, (30, 60, 90, 255))
    c.ellipse(48, 51, 3, 3, WHITE)
    c.rect(72, 36, 8, 5, (220, 60, 50, 255))
    c.save(path)


def item_necklace(path):
    c = Canvas(96, 96)
    c.poly([(18, 70), (30, 40), (66, 40), (78, 70), (70, 88), (26, 88)], (196, 160, 110, 255))
    c.line(30, 40, 22, 26, (150, 110, 70, 255), 2)
    c.line(66, 40, 74, 26, (150, 110, 70, 255), 2)
    for i in range(11):
        a = math.pi * (0.1 + 0.8 * i / 10)
        x, y = 48 - 34 * math.cos(a), 30 + 26 * math.sin(a)
        c.ellipse(x, y, 5, 5, (90, 140, 220, 255))
        c.ellipse(x - 1, y - 2, 1.5, 1.5, WHITE)
        if i < 10:
            a2 = math.pi * (0.1 + 0.8 * (i + 0.5) / 10)
            c.ellipse(48 - 34 * math.cos(a2), 30 + 26 * math.sin(a2), 2.5, 2.5, WHITE)
    c.save(path)


def item_button(path):
    c = Canvas(96, 96)
    c.ellipse(48, 48, 34, 34, BRASS_DARK)
    c.ellipse(48, 48, 30, 30, BRASS)
    crest_bell_keys(c, 48, 40, BRASS_DARK, 14)
    c.save(path)


def item_earring(path):
    c = Canvas(96, 96)
    c.line(48, 14, 58, 24, (214, 172, 64, 255), 3)
    c.line(58, 24, 52, 46, (214, 172, 64, 255), 3)
    c.ellipse(50, 60, 16, 16, (236, 232, 222, 255))
    c.ellipse(45, 54, 4, 4, WHITE)
    c.save(path)


def item_segment(path):
    c = Canvas(96, 96)
    for t in range(8):
        a = math.pi * (1.15 + 0.7 * t / 7)
        c.line(48 + 34 * math.cos(a), 92 + 34 * math.sin(a) + 30, 48 + 46 * math.cos(a), 92 + 46 * math.sin(a) + 30,
               (60, 110, 190, 255), 8)
    c.poly([(8, 70), (20, 44), (48, 34), (76, 44), (88, 70), (70, 76), (48, 68), (26, 76)], (60, 110, 190, 255))
    for x in (26, 48, 70):
        c.ellipse(x, 58 - (6 if x == 48 else 0), 4, 4, (30, 30, 34, 255))
    c.save(path)


def item_salt(path):
    c = Canvas(96, 96)
    c.poly([(22, 88), (16, 36), (28, 20), (68, 20), (80, 36), (74, 88)], (176, 150, 100, 255))
    c.rect(36, 12, 24, 10, (150, 124, 80, 255))
    text_center(c, 48, 50, "SALT", INK, 2)
    c.save(path)


def icon(path, k=8):
    """The launcher's and the stores' icon, drawn on a plan of 128 points at 128 * k pixels (1024)."""
    c = Canvas(128 * k, 128 * k, NIGHT)
    c.poly([(0, 128 * k), (64 * k, 30 * k), (128 * k, 128 * k)], (200, 210, 224, 255))
    c.poly([(x * k, y * k) for x, y in ((40, 66), (64, 30), (88, 66), (76, 60), (64, 70), (52, 60))], SNOW)
    outlined_rect(c, 34 * k, 74 * k, 60 * k, 54 * k, (110, 76, 46, 255), INK, 2 * k)
    outlined_rect(c, 44 * k, 92 * k, 40 * k, 16 * k, BRASS, BRASS_DARK, k)
    mark(c, "bar", 46 * k, 94 * k, BRASS_DARK, 12 * k)
    mark(c, "ring", 58 * k, 94 * k, BRASS_DARK, 12 * k)
    mark(c, "dot", 70 * k, 94 * k, BRASS_DARK, 12 * k)
    c.ellipse(94 * k, 112 * k, 8 * k, 8 * k, (120, 20, 24, 255))
    c.save(path)


def main():
    for folder in ("pictures", "photos", "items"):
        os.makedirs(os.path.join(HERE, folder), exist_ok=True)
    P = lambda *p: os.path.join(HERE, *p)  # noqa: E731
    jobs = [
        ("pictures/lobby.png", lambda p: lobby(p)),
        ("pictures/display.png", lambda p: display(p)),
        ("pictures/trailmap.png", lambda p: trailmap(p)),
        ("pictures/bellboard.png", lambda p: bellboard(p)),
        ("pictures/bell_white.png", lambda p: bell_card(p, False)),
        ("pictures/bell_red.png", lambda p: bell_card(p, True)),
        ("pictures/landing3.png", lambda p: landing3(p)),
        ("pictures/landing3_scratches.png", lambda p: landing3_scratches(p)),
        ("pictures/f3_sitting.png", lambda p: f3_sitting(p, False)),
        ("pictures/f3_sitting_moved.png", lambda p: f3_sitting(p, True)),
        ("pictures/timeline.png", lambda p: timeline(p)),
        ("pictures/timeline_gap.png", lambda p: timeline_gap(p)),
        ("pictures/roof.png", lambda p: roof(p)),
        ("pictures/roof_gust.png", lambda p: roof_gust(p)),
        ("pictures/gear.png", lambda p: gear_scene(p, False)),
        ("pictures/gear_fixed.png", lambda p: gear_scene(p, True)),
        ("pictures/gear_backdrop.png", lambda p: gear_backdrop(p)),
        ("items/camera.png", item_camera),
        ("items/necklace.png", item_necklace),
        ("items/button.png", item_button),
        ("items/earring.png", item_earring),
        ("items/segment.png", item_segment),
        ("items/salt.png", item_salt),
        ("icon.png", icon),
    ]
    for name, f in jobs:
        f(P(name))
        print("drawn: " + name)
    for name, c in sitting_overlays().items():
        c.save(P("pictures", name + ".png"))
        print("drawn: pictures/%s.png" % name)
    for name, f in OLD_PHOTOS:
        c = Canvas(280, 190)
        f(c, 0, 0)
        c.save(P("photos", name + ".png"))
        print("drawn: photos/%s.png" % name)


if __name__ == "__main__":
    main()
