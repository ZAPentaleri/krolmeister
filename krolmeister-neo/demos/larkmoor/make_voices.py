"""Part of the Krolmeister Project (2019-2026). MIT license.

Makes The Escape Room at Larkmoor's test recordings in code, with the sound tools of make_sounds.py: a few lines in
English and in German, each a run of sung syllables as long as its words (no human voice, nothing recorded, nothing
downloaded). They show that a line with a recording is heard from it instead of its babble, that its caption lasts
as long as it does, that the speaker's filter is heard on it (Grandpa on the phone, Toby on the intercom), and that a
long line's cue marks turn its caption at the recording's cue times. Each file is named by its line's id (the id the
engine makes from the English words: tools/neo_lines.py catalog), in voices/LANGUAGE/; the cue times go into the
languages' tables.

    python make_voices.py
"""
import json
import os
import struct
import wave

from make_sounds import RATE, blank, mix, noise, tone

HERE = os.path.dirname(os.path.abspath(__file__))

# (line id, speaker's pitch, the English words, the German words); a "|" is a cue mark.
LINES = [
    ("x276813a6", 215, "Welcome, welcome! I'm Toby, your host. You're our very first players!",
     "Willkommen, willkommen! Ich bin Toby, euer Gastgeber. Ihr seid unsere allerersten Spieler!"),
    ("x25f88002", 150, "Margo! Are you at Larkmoor? Isn't it splendid?",
     "Margo! Bist du in Larkmoor? Ist es nicht herrlich?"),
    ("x77c0cc99", 215, "Your forty minutes start... now! Good luck, inventors!",
     "Eure vierzig Minuten beginnen... jetzt! Viel Glück, Erfinder!"),
    ("x032652a0", 215, "Here's the story. It's 1924.|A rival is coming to steal the inventor's patent.",
     "Also, die Geschichte: Wir schreiben das Jahr 1924.|Ein Rivale will das Patent des Erfinders stehlen."),
]
VOWELS = set("aeiouyäöüAEIOUYÄÖÜ")


def sung(text, pitch, seed):
    """A part of a line sung: a syllable a vowel, a pause at each space and a longer one at a stop."""
    out = blank(0.05)
    at = 0.05
    k = 0
    for i, ch in enumerate(text):
        if ch in VOWELS:
            f = pitch * (1.0 + 0.18 * (((k * 7 + seed) % 5) - 2) / 2)
            if i + 2 >= len(text) or text[i + 1] in ".!?":
                f *= 1.15 if text.rstrip().endswith("?") else 0.9
            mix(out, tone(f, 0.16, decay=5, shape="saw", attack=0.012), at, 0.5)
            mix(out, noise(0.03, decay=40, smooth=0.5, seed=seed + k), at, 0.15)
            at += 0.075
            k += 1
        elif ch == " ":
            at += 0.03
        elif ch in ",;:":
            at += 0.15
        elif ch in ".!?":
            at += 0.25
        elif ch.isalnum():
            at += 0.012
    return out + blank(max(0.0, at + 0.2 - len(out) / RATE))


def write(path, samples, volume=0.6):
    peak = max(1e-6, max(abs(v) for v in samples))
    k = volume * 32000 / peak
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(struct.pack("<%dh" % len(samples), *[int(max(-32767, min(32767, v * k))) for v in samples]))


def recording(text, pitch, seed):
    """The samples of a line and the cue time of each part after the first, in milliseconds."""
    samples, cues = [], []
    for n, part in enumerate(text.split("|")):
        if n:
            cues.append(round(len(samples) * 1000 / RATE))
        samples += sung(part.strip(), pitch, seed + n)
    return samples, cues


def main():
    for lang, column in (("en", 2), ("de", 3)):
        table_path = os.path.join(HERE, "languages", lang + ".json")
        table = json.load(open(table_path, encoding="utf-8")) if os.path.isfile(table_path) else {}
        lines = table.setdefault("lines", {})
        for i, row in enumerate(LINES):
            samples, cues = recording(row[column], row[1], i * 11)
            write(os.path.join(HERE, "voices", lang, row[0] + ".wav"), samples)
            if cues:
                entry = lines.get(row[0])
                if not isinstance(entry, dict):
                    entry = {} if entry is None else {"text": entry}
                entry["cues"] = cues
                lines[row[0]] = entry
        if lang == "en":
            table.setdefault("note", "The first language's own table: the cue times of its recordings.")
        with open(table_path, "w", encoding="utf-8", newline="\n") as f:
            json.dump(table, f, ensure_ascii=False, indent=1)
            f.write("\n")
    print("made: voices/")


if __name__ == "__main__":
    main()
