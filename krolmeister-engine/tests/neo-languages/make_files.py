"""Part of the Krolmeister Project (2019-2026).

Makes the files of the NEO languages test game: its synthetic test recordings (voices/, WAVE files of tones shaped
like syllables, each as long as its line's test needs), the music, and the sign's pictures for each language (each a
size of its own, so that a test can tell which was read). Nothing recorded, nothing downloaded.

    python make_files.py
"""
import math
import os
import struct
import wave
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
RATE = 22050


def speech(ms, pitch, seed):
    """Tones shaped like syllables, ms long: a test recording, not a voice."""
    n = int(RATE * ms / 1000)
    out = []
    x = seed
    syllable = int(RATE * 0.18)
    phase = 0.0
    for i in range(n):
        k = i // syllable
        x = (x * 1103515245 + 12345 + k) & 0x7FFFFFFF
        f = pitch * (1 + 0.25 * math.sin(k * 1.7 + seed))
        phase += 2 * math.pi * f / RATE
        t = (i % syllable) / syllable
        env = math.sin(math.pi * t) ** 2
        v = math.sin(phase) + 0.45 * math.sin(2 * phase) + 0.25 * math.sin(3 * phase)
        out.append(0.4 * env * v / 1.7)
    return out


def tune(ms):
    n = int(RATE * ms / 1000)
    notes = [523.25, 659.26, 783.99, 659.26]
    out = []
    for i in range(n):
        f = notes[(i * 4 // n) % 4]
        out.append(0.25 * math.sin(2 * math.pi * f * i / RATE))
    return out


def write_wav(rel, samples):
    path = os.path.join(HERE, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, v)) * 32767)) for v in samples))


def write_png(rel, w, h, rgb):
    path = os.path.join(HERE, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    raw = b"".join(b"\x00" + bytes(rgb) * w for _ in range(h))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    data = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")
    open(path, "wb").write(data)


def main():
    write_wav("voices/en/l_hello.wav", speech(1000, 180, 1))
    write_wav("voices/de/l_hello.wav", speech(1500, 180, 2))
    write_wav("voices/en/radio/l_radio.wav", speech(800, 150, 3))
    write_wav("voices/en/l_two.wav", speech(2000, 200, 4))
    write_wav("voices/de/l_two.wav", speech(2400, 200, 5))
    write_wav("sounds/tune.wav", tune(3000))
    write_png("pictures/sign.png", 10, 10, (200, 60, 60))
    write_png("languages/de/pictures/sign.png", 20, 10, (60, 200, 60))
    write_png("pictures/sign-el.png", 30, 10, (60, 60, 200))


if __name__ == "__main__":
    main()
