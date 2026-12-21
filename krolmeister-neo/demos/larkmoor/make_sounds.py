"""Part of the Krolmeister Project (2019-2026). MIT license.

Makes The Escape Room at Larkmoor's sound effects in code: short WAVE files (16-bit, mono, 22050 Hz) built from
sine tones, plucks, noise and thumps. Nothing recorded, nothing downloaded. Speech is the engine's babble voice.

    python make_sounds.py
"""
import math
import os
import struct
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
RATE = 22050

# The music lock's eight keys and the music box's comb: C major from C5, lowest at the left.
SCALE = [523.25, 587.33, 659.26, 698.46, 783.99, 880.0, 987.77, 1046.5]
HER_SONG = [5, 3, 1, 3, 5, 8]


class Noise:
    """A fixed sequence of chance values, so the same file is made every time."""

    def __init__(self, seed=1891):
        self.x = seed

    def next(self):
        self.x = (self.x * 1103515245 + 12345) & 0x7FFFFFFF
        return self.x / 0x3FFFFFFF - 1.0


def blank(seconds):
    return [0.0] * int(RATE * seconds)


def mix(into, sound, at=0.0, gain=1.0):
    start = int(RATE * at)
    need = start + len(sound)
    if need > len(into):
        into.extend([0.0] * (need - len(into)))
    for i, v in enumerate(sound):
        into[start + i] += v * gain
    return into


def tone(freq, seconds, decay=4.0, shape="sine", glide=0.0, attack=0.005):
    out = []
    phase = 0.0
    n = int(RATE * seconds)
    for i in range(n):
        t = i / RATE
        f = freq * (1 + glide * t / seconds)
        phase += 2 * math.pi * f / RATE
        if shape == "sine":
            v = math.sin(phase)
        elif shape == "bell":
            v = math.sin(phase) + 0.4 * math.sin(2 * phase) + 0.2 * math.sin(3.01 * phase)
            v /= 1.6
        elif shape == "square":
            v = 1.0 if math.sin(phase) >= 0 else -1.0
        else:
            v = 2 * ((phase / (2 * math.pi)) % 1.0) - 1
        env = min(1.0, t / attack) * math.exp(-decay * t)
        out.append(v * env)
    return out


def noise(seconds, decay=6.0, smooth=0.0, seed=7):
    rnd = Noise(seed)
    out, last = [], 0.0
    for i in range(int(RATE * seconds)):
        t = i / RATE
        v = rnd.next()
        last = last * smooth + v * (1 - smooth)
        out.append(last * math.exp(-decay * t))
    return out


def thump(seconds=0.25, freq=70, seed=3):
    s = tone(freq, seconds, decay=18, glide=-0.5)
    return mix(s, noise(seconds * 0.5, decay=30, smooth=0.6, seed=seed), 0, 0.5)


def write(name, samples, volume=0.6):
    peak = max(1e-6, max(abs(v) for v in samples))
    k = volume * 32000 / peak
    path = os.path.join(HERE, "sounds", name)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(struct.pack("<%dh" % len(samples), *[int(max(-32767, min(32767, v * k))) for v in samples]))


def tune(step=0.34, decay=3.0):
    s = blank(0.1)
    for i, key in enumerate(HER_SONG):
        mix(s, tone(SCALE[key - 1], 0.9, decay=decay, shape="bell"), 0.05 + i * step)
    return s


def main():
    os.makedirs(os.path.join(HERE, "sounds"), exist_ok=True)
    write("take.wav", mix(tone(880, 0.2, 10, "bell"), tone(1320, 0.3, 8, "bell"), 0.08), 0.4)
    write("musicbox-tune.wav", tune(), 0.55)
    faint = tune(decay=4.0)
    write("musicbox-faint.wav", [v * 0.5 for v in faint], 0.25)
    write("ring.wav", mix(mix(tone(440, 0.4, 3, "square"), tone(480, 0.4, 3, "square")), mix(tone(440, 0.4, 3, "square"), tone(480, 0.4, 3, "square")), 0.6), 0.25)
    write("paper.wav", noise(0.3, decay=8, smooth=0.3), 0.3)
    write("lock.wav", mix(thump(0.3, 90), tone(300, 0.1, 30, "square"), 0.05), 0.6)
    rattle = blank(0.5)
    for k in range(6):
        mix(rattle, tone(600 + k * 40, 0.06, 40, "square"), k * 0.07)
    write("rattle.wav", rattle, 0.4)
    write("click.wav", mix(tone(2400, 0.04, 80, "square"), noise(0.03, 80), 0), 0.4)
    write("camera.wav", mix(noise(0.05, 60), tone(3000, 0.06, 60), 0.08), 0.4)
    write("spring.wav", tone(300, 0.5, 5, "sine", glide=3.0), 0.5)
    for k in range(5):
        write("bird%d.wav" % (k + 1), tone(1300 + k * 320, 0.32, 6, "sine", glide=0.25), 0.5)
    write("button.wav", tone(900, 0.06, 40, "square"), 0.3)
    write("buzz.wav", tone(110, 0.5, 2, "saw"), 0.4)
    write("clink.wav", tone(2800, 0.2, 18, "bell"), 0.4)
    write("boing.wav", tone(220, 0.6, 4, "sine", glide=-0.6), 0.5)
    write("pop.wav", mix(mix(tone(150, 0.3, 10, "saw", glide=2.0), noise(0.05, 50), 0), tone(1800, 0.25, 12, "sine", glide=0.6), 0.12), 0.6)
    write("creak.wav", [v * (0.6 + 0.4 * math.sin(i / 300)) for i, v in enumerate(tone(160, 0.9, 1.5, "saw", glide=0.4))], 0.4)
    chisel = blank(0.9)
    for k in range(3):
        mix(chisel, mix(tone(2200, 0.12, 30, "bell"), noise(0.08, 40, seed=k + 11), 0), k * 0.28)
    write("chisel.wav", chisel, 0.4)
    write("door-far.wav", thump(0.4, 60), 0.3)
    for k in range(8):
        write("key%d.wav" % (k + 1), tone(SCALE[k], 0.7, 4, "bell"), 0.5)
    write("clunk.wav", mix(thump(0.3, 80), tone(200, 0.15, 20, "square"), 0.02), 0.6)
    write("rumble.wav", [v * min(1, i / 4000) for i, v in enumerate(noise(2.2, decay=1.2, smooth=0.97))], 0.6)
    write("scrape.wav", noise(1.0, decay=1.5, smooth=0.85), 0.5)
    write("lid.wav", mix(tone(SCALE[7], 0.4, 6, "bell"), thump(0.15, 120), 0.3), 0.5)
    steps = blank(2.4)
    for k in range(6):
        mix(steps, thump(0.2, 60 + (k % 2) * 8, seed=k + 20), k * 0.36)
    write("footsteps.wav", steps, 0.5)
    write("strike.wav", tone(392, 2.0, 1.2, "bell"), 0.6)
    shout = mix(tone(190, 0.5, 2, "saw", glide=0.3), noise(0.4, 4, smooth=0.5), 0, 0.2)
    write("shout.wav", shout, 0.4)
    write("brick.wav", mix(thump(0.4, 55), noise(0.3, 10, smooth=0.4, seed=31), 0.02, 0.6), 0.6)
    crash = noise(1.2, decay=3, smooth=0.5, seed=41)
    for k in range(4):
        mix(crash, thump(0.3, 50 + k * 10, seed=50 + k), k * 0.18)
    write("crash.wav", crash, 0.7)
    whir = [v * (0.6 + 0.4 * math.sin(i / 120.0)) for i, v in enumerate(tone(140, 1.2, 0.8, "saw", glide=0.5))]
    write("whir.wav", whir, 0.35)
    write("crank.wav", mix(whir[:RATE // 2], tone(500, 0.1, 30, "square"), 0.4), 0.4)
    write("glass.wav", mix(tone(2400, 0.6, 5, "bell"), tone(3100, 0.5, 6, "bell"), 0.05), 0.4)
    flight = [v * 0.5 for v in tone(220, 3.0, 0.4, "saw", glide=0.3)]
    for k in range(22):
        mix(flight, noise(0.06, 40, smooth=0.6, seed=60 + k), 0.1 + k * 0.13, 0.8)
    write("flight.wav", flight, 0.4)
    print("made: sounds/")


if __name__ == "__main__":
    main()
