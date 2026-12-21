"""Part of the Krolmeister Project (2019-2026).

Measures a sound file written by the test tool (krollua with KROL_SOUND=FILE[,FROM,TO]), so that sound can be
checked without anyone listening: how long it is, how loud each second is, whether anything is clipped, and how
much of it is silence. With a second file, says how alike the two are second by second (a piece of music
captured in the game against the same piece captured alone, say).

    python tests/check_sound.py FILE.wav [OTHER.wav]

This does not replace listening: it cannot tell a wrong sound from a right one of the same loudness.
"""
import math
import struct
import sys
import wave


def read(path):
    """The samples of a 16-bit sound file as one list of whole numbers per channel, and its rate."""
    with wave.open(path, "rb") as w:
        channels, width, rate, frames = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        if width != 2:
            raise SystemExit("%s: only 16-bit sound is measured" % path)
        raw = w.readframes(frames)
    values = struct.unpack("<%dh" % (len(raw) // 2), raw)
    return [values[c::channels] for c in range(channels)], rate


def loudness(samples):
    """Root mean square of some samples, as a share of full scale."""
    if not samples:
        return 0.0
    return math.sqrt(sum(v * v for v in samples) / len(samples)) / 32768.0


def decibels(share):
    return -120.0 if share <= 1e-6 else 20 * math.log10(share)


def measure(path):
    channels, rate = read(path)
    mono = [sum(pair) / len(pair) for pair in zip(*channels)]
    seconds = len(mono) / rate
    each = [loudness(mono[i:i + rate]) for i in range(0, len(mono), rate)]
    clipped = sum(1 for c in channels for v in c if abs(v) >= 32767)
    silent = sum(1 for v in each if v < 0.001)
    return {"path": path, "rate": rate, "seconds": seconds, "each": each, "all": loudness(mono),
            "peak": max((abs(v) for c in channels for v in c), default=0) / 32768.0, "clipped": clipped,
            "silent": silent, "mono": mono}


def alike(a, b, rate):
    """How alike two sounds are in each second: the best match of their shapes, from -1 to 1 (1 is the same)."""
    out = []
    for i in range(0, min(len(a), len(b)) - rate + 1, rate):
        x, y = a[i:i + rate:4], b[i:i + rate:4]
        mx, my = sum(x) / len(x), sum(y) / len(y)
        top = sum((p - mx) * (q - my) for p, q in zip(x, y))
        under = math.sqrt(sum((p - mx) ** 2 for p in x) * sum((q - my) ** 2 for q in y))
        out.append(top / under if under > 0 else 0.0)
    return out


def main(argv):
    if len(argv) < 2:
        raise SystemExit(__doc__)
    first = measure(argv[1])
    print("%s: %.1f seconds at %d a second" % (first["path"], first["seconds"], first["rate"]))
    print("  loudness over all %.1f dB, peak %.1f dB, clipped samples %d, silent seconds %d of %d"
          % (decibels(first["all"]), decibels(first["peak"]), first["clipped"], first["silent"], len(first["each"])))
    print("  each second (dB): " + " ".join("%.0f" % decibels(v) for v in first["each"]))
    if len(argv) > 2:
        second = measure(argv[2])
        if second["rate"] != first["rate"]:
            raise SystemExit("the two files are not at the same rate")
        scores = alike(first["mono"], second["mono"], first["rate"])
        print("  against %s, likeness each second: %s" % (second["path"], " ".join("%.2f" % v for v in scores)))
        if scores:
            print("  likeness over all %.2f" % (sum(scores) / len(scores)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
