"""Part of the Krolmeister Project (2019-2026).

Draws the NEO sample game's pictures and its one sound, in code (flat shapes; tools/neo_art.py):

    python tests/neo-sample/make_art.py
"""
import math
import os
import struct
import sys
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
from neo_art import Canvas  # noqa: E402


def hall_north(path):
    c = Canvas(640, 400, (96, 84, 110))
    c.gradient(0, 0, 640, 272, (110, 96, 124), (84, 72, 98))
    c.rect(0, 272, 640, 128, (92, 66, 48))
    for x in range(0, 640, 64):
        c.line(x, 272, x - 40, 400, (78, 56, 40), 2)
    c.rect(0, 268, 640, 6, (60, 44, 34))
    # the study door
    c.rect(250, 70, 140, 250, (120, 80, 50))
    c.frame(250, 70, 140, 250, (70, 46, 30), 6)
    c.frame(272, 92, 96, 90, (96, 62, 40), 3)
    c.frame(272, 200, 96, 100, (96, 62, 40), 3)
    c.ellipse(372, 200, 7, 7, (214, 172, 64))
    # a window
    c.rect(460, 50, 120, 130, (150, 196, 226))
    c.frame(460, 50, 120, 130, (236, 226, 200), 6)
    c.rect(517, 50, 6, 130, (236, 226, 200))
    c.rect(460, 112, 120, 6, (236, 226, 200))
    # the writing desk
    c.rect(440, 220, 170, 24, (150, 104, 66))
    c.rect(452, 244, 16, 86, (100, 70, 44))
    c.rect(582, 244, 16, 86, (100, 70, 44))
    c.rect(470, 244, 110, 46, (128, 88, 56))
    c.rect(510, 262, 30, 6, (214, 172, 64))
    # Mr. Pell
    c.poly([(80, 330), (92, 200), (138, 200), (150, 330)], (110, 90, 60))
    c.ellipse(115, 170, 26, 30, (232, 200, 170))
    c.rect(89, 140, 52, 14, (80, 80, 84))
    c.ellipse(105, 168, 3, 3, (40, 30, 30))
    c.ellipse(125, 168, 3, 3, (40, 30, 30))
    c.save(path)


def key(path):
    c = Canvas(64, 64)
    gold = (214, 172, 64)
    c.ellipse(18, 32, 12, 12, gold)
    c.ellipse(18, 32, 5, 5, (0, 0, 0, 0))
    c.rect(28, 29, 30, 6, gold)
    c.rect(48, 35, 5, 9, gold)
    c.rect(54, 35, 4, 7, gold)
    # (The hole: cleared again, as a canvas only lays color over color.)
    for y in range(27, 38):
        for x in range(13, 24):
            if (x + 0.5 - 18) ** 2 + (y + 0.5 - 32) ** 2 <= 25:
                c.px[y * 64 + x] = [0, 0, 0, 0]
    c.save(path)


def icon(path):
    c = Canvas(128, 128, (34, 40, 62))
    c.rect(34, 20, 60, 96, (120, 80, 50))
    c.frame(34, 20, 60, 96, (70, 46, 30), 5)
    c.ellipse(82, 70, 5, 5, (214, 172, 64))
    c.save(path)


def chime(path):
    rate = 22050
    samples = []
    for i in range(int(rate * 0.45)):
        t = i / rate
        tone = 880 if t < 0.15 else 1320
        env = math.exp(-6 * (t if t < 0.15 else t - 0.15))
        samples.append(int(9000 * env * math.sin(2 * math.pi * tone * t)))
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(struct.pack("<%dh" % len(samples), *samples))


def main():
    for folder in ("pictures", "items", "sounds"):
        os.makedirs(os.path.join(HERE, folder), exist_ok=True)
    hall_north(os.path.join(HERE, "pictures", "hall-north.png"))
    key(os.path.join(HERE, "items", "key.png"))
    icon(os.path.join(HERE, "icon.png"))
    chime(os.path.join(HERE, "sounds", "chime.wav"))
    print("drawn: pictures/hall-north.png, items/key.png, icon.png, sounds/chime.wav")


if __name__ == "__main__":
    main()
