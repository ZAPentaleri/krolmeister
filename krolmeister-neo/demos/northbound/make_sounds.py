"""Part of the Krolmeister Project (2019-2026).

Makes The Northbound Mail's few sound effects in code (16-bit mono WAVE, Python's own wave module): the ship's bell,
the ship's whistle, the dinner gong, the cabin telephone, the camera's shutter, a Morse key, a soft chime for items
given, and the radio room receiver's static and a coast station's voice under it (both looped). All speech is NEO's
babble voice; there is no music.

    python krolmeister-neo/demos/northbound/make_sounds.py
"""
import math
import os
import random
import struct
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
RATE = 22050


def write(name, samples):
    os.makedirs(os.path.join(HERE, "sounds"), exist_ok=True)
    peak = max(1.0, max(abs(s) for s in samples))
    k = min(1.0, 0.9 / peak)
    data = struct.pack("<%dh" % len(samples), *(int(32767 * s * k) for s in samples))
    with wave.open(os.path.join(HERE, "sounds", name), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(data)
    print("made: sounds/" + name)


def tone(seconds, f):
    return [f(i / RATE) for i in range(int(seconds * RATE))]


def bell(t):
    # (A struck bell: a fundamental and inharmonic partials, each dying away at its own rate.)
    parts = ((660, 1.0, 2.2), (1320 * 1.01, 0.5, 3.5), (1716, 0.35, 5.0), (2310, 0.2, 7.0))
    return sum(a * math.exp(-d * t) * math.sin(2 * math.pi * f * t) for f, a, d in parts) * min(1.0, t * 400) * 0.5


def whistle(t):
    env = min(1.0, t * 8) * min(1.0, (1.4 - t) * 6)
    return env * 0.4 * sum(math.sin(2 * math.pi * 138 * n * t) / n for n in (1, 2, 3, 4)) if t < 1.4 else 0.0


def gong(t):
    parts = ((180, 1.0, 1.0), (243, 0.6, 1.4), (391, 0.4, 2.0), (520, 0.25, 2.6))
    return sum(a * math.exp(-d * t) * math.sin(2 * math.pi * f * t + 3 * math.sin(2 * math.pi * 3 * t)) for f, a, d in parts) * min(1.0, t * 200) * 0.45


def ring(t):
    on = (t % 0.5) < 0.4
    trill = 1 if math.sin(2 * math.pi * 20 * t) > 0 else 0
    return (0.3 * math.sin(2 * math.pi * (480 if trill else 440) * t)) if on else 0.0


def band(samples, low, high):
    """A rough band-pass: the difference of two one-pole low-passes."""
    out, a, b = [], 0.0, 0.0
    ka, kb = 1 - math.exp(-2 * math.pi * high / RATE), 1 - math.exp(-2 * math.pi * low / RATE)
    for s in samples:
        a += ka * (s - a)
        b += kb * (s - b)
        out.append(a - b)
    return out


def radio_static(seconds, rng):
    """Hiss in a radio's narrow band, with crackles."""
    noise = [rng.random() * 2 - 1 for _ in range(int(seconds * RATE))]
    hiss = band(noise, 300, 3200)
    for _ in range(int(seconds * 9)):
        at = rng.randrange(len(hiss) - 200)
        k = rng.uniform(0.6, 1.4)
        for j in range(200):
            hiss[at + j] += k * math.exp(-j / 30) * (rng.random() * 2 - 1)
    return [0.6 * s for s in hiss]


def radio_voice(seconds, rng):
    """A voice heard over the air: a pitch that wanders, syllables rising and falling, squeezed into a radio's band.
    It begins and ends quiet, so that it loops."""
    n = int(seconds * RATE)
    syll, at = [], 0.0
    while at < seconds:
        length = rng.uniform(0.12, 0.26)
        syll.append((at, length, rng.uniform(0.5, 1.0), rng.uniform(150, 210)))
        at += length + rng.uniform(0.02, 0.1) + (0.35 if rng.random() < 0.15 else 0)
    raw, phase = [], 0.0
    for i in range(n):
        t = i / RATE
        env, pitch = 0.0, 170.0
        for s0, length, loud, f in syll:
            if s0 <= t < s0 + length:
                env = loud * math.sin(math.pi * (t - s0) / length)
                pitch = f * (1 + 0.08 * math.sin(2 * math.pi * 3 * t))
                break
        phase += 2 * math.pi * pitch / RATE
        voiced = sum(math.sin(k * phase) / k for k in range(1, 9))
        raw.append(env * (voiced + 0.3 * (rng.random() * 2 - 1)))
    edge = int(0.05 * RATE)
    voice = band(raw, 400, 2600)
    for i in range(edge):
        voice[i] *= i / edge
        voice[-1 - i] *= i / edge
    return voice


def main():
    write("bell.wav", tone(1.2, bell))
    write("whistle.wav", tone(1.6, whistle))
    write("gong.wav", tone(2.5, gong))
    write("ring.wav", tone(0.9, ring))
    rng = random.Random(7)
    write("shutter.wav", [(rng.random() * 2 - 1) * math.exp(-40 * (i / RATE % 0.06)) * 0.5 for i in range(int(0.12 * RATE))])
    # (Dit-dah on a Morse key.)
    morse = []
    for length in (0.08, 0.08, 0.24):
        morse += [0.35 * math.sin(2 * math.pi * 700 * i / RATE) for i in range(int(length * RATE))]
        morse += [0.0] * int(0.08 * RATE)
    write("morse.wav", morse)
    write("radio_static.wav", radio_static(2.0, random.Random(22)))
    write("radio_voice.wav", radio_voice(3.2, random.Random(235)))
    write("take.wav", tone(0.5, lambda t: math.exp(-6 * t) * 0.3 * (math.sin(2 * math.pi * 988 * t) + 0.5 * math.sin(2 * math.pi * 1480 * t))))


if __name__ == "__main__":
    main()
