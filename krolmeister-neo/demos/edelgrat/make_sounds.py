"""Part of the Krolmeister Project (2019-2026). MIT license.

The Sealed Floor (Hotel Edelgrat), a NEO demo: makes the game's few sound effects in code.

Short WAVE files (16-bit, mono, 22050 per second) built from tones and seeded noise; no recordings and no other
libraries. Speech is the engine's babble voice, so nothing here is speech. Run from anywhere:

    python make_sounds.py
"""
import math
import os
import struct
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
RATE = 22050


class Noise:
    def __init__(self, seed):
        self.s = seed

    def __call__(self):
        self.s = (self.s * 1103515245 + 12345) & 0x7FFFFFFF
        return (self.s / 0x3FFFFFFF) - 1.0


def write(name, samples):
    path = os.path.join(HERE, "sounds", name + ".wav")
    data = [max(-32767, min(32767, int(v * 30000))) for v in samples]
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(struct.pack("<%dh" % len(data), *data))
    print("made: sounds/%s.wav" % name)


def seconds(s):
    return range(int(RATE * s))


def lowpass(samples, k):
    out, y = [], 0.0
    for v in samples:
        y += k * (v - y)
        out.append(y)
    return out


def crash():
    n = Noise(1)
    raw = [n() for _ in seconds(1.6)]
    out = []
    for i, v in enumerate(lowpass(raw, 0.4)):
        t = i / RATE
        squeal = 0.35 * math.sin(2 * math.pi * (900 - 300 * t) * t) * max(0, 1 - t / 1.4)
        out.append((v * math.exp(-3 * t) + squeal) * 0.9)
    return out


def bell_far():
    return [0.4 * math.exp(-5 * i / RATE) * (math.sin(2 * math.pi * 1760 * i / RATE) + 0.5 * math.sin(2 * math.pi * 2640 * i / RATE))
            for i in seconds(0.9)]


def rumble():
    n = Noise(2)
    raw = lowpass([n() for _ in seconds(2.2)], 0.03)
    return [v * 3.0 * math.sin(math.pi * i / len(raw)) for i, v in enumerate(raw)]


def whistle():
    return [0.4 * math.sin(2 * math.pi * (1500 + 60 * math.sin(30 * i / RATE)) * i / RATE) * min(1, i / 800, (len(range(int(RATE * 0.5))) - i) / 800)
            for i in seconds(0.5)]


def click(seed=3, length=0.05):
    n = Noise(seed)
    return [n() * math.exp(-80 * i / RATE) for i in seconds(length)]


def tiles():
    out = []
    for k in range(3):
        out += click(4 + k, 0.08)
    return out


def bolt():
    n = Noise(9)
    raw = lowpass([n() for _ in seconds(0.5)], 0.2)
    return [v * (0.6 if i < RATE * 0.35 else 1.5 * math.exp(-30 * (i / RATE - 0.35))) for i, v in enumerate(raw)]


def gust():
    n = Noise(5)
    raw = lowpass([n() for _ in seconds(4.0)], 0.05)
    return [v * 2.5 * math.sin(math.pi * i / len(raw)) for i, v in enumerate(raw)]


def wind_loop():
    n = Noise(6)
    raw = lowpass([n() for _ in seconds(6.0)], 0.03)
    length = len(raw)
    # (Swells, and an end that meets its beginning, so the loop does not knock.)
    return [v * 1.6 * (0.6 + 0.4 * math.sin(2 * math.pi * i / length)) * min(1, i / 2000, (length - i) / 2000) for i, v in enumerate(raw)]


def slide():
    n = Noise(7)
    raw = lowpass([n() for _ in seconds(1.4)], 0.12)
    return [v * 1.8 * min(1, i / 1500) * math.exp(-1.8 * i / RATE) for i, v in enumerate(raw)]


def clunk():
    return [0.9 * math.exp(-18 * i / RATE) * math.sin(2 * math.pi * 90 * i / RATE) for i in seconds(0.4)]


def motor():
    return [0.35 * (math.sin(2 * math.pi * 110 * i / RATE) + 0.4 * math.sin(2 * math.pi * 220 * i / RATE)) * min(1, i / 6000, (RATE * 2.5 - i) / 3000)
            for i in seconds(2.5)]


def fire():
    n = Noise(8)
    raw = lowpass([n() for _ in seconds(3.0)], 0.25)
    out = []
    pops = Noise(13)
    for i, v in enumerate(raw):
        p = 1.0 if pops() > 0.9993 else 0.0
        out.append(v * 0.7 * min(1, i / 4000) + p)
    return lowpass(out, 0.6)


def knock():
    out = []
    for _ in range(3):
        out += [0.9 * math.exp(-40 * i / RATE) * math.sin(2 * math.pi * 140 * i / RATE) for i in seconds(0.25)]
    return out


def car():
    return [0.8 * math.exp(-6 * i / RATE) * math.sin(2 * math.pi * 70 * i / RATE) for i in seconds(0.8)] + \
        [0.5 * math.exp(-10 * i / RATE) * math.sin(2 * math.pi * 900 * i / RATE) for i in seconds(0.4)]


def main():
    os.makedirs(os.path.join(HERE, "sounds"), exist_ok=True)
    for name, f in (("crash", crash), ("bell_far", bell_far), ("rumble", rumble), ("whistle", whistle),
                    ("tiles", tiles), ("door", bolt), ("gust", gust), ("wind", wind_loop), ("slide", slide),
                    ("crank", lambda: click(11, 0.06)), ("clunk", clunk), ("motor", motor), ("fire", fire),
                    ("knock", knock), ("car", car)):
        write(name, f())


if __name__ == "__main__":
    main()
