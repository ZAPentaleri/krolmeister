# Part of the Krolmeister Project (2019-2026).
"""The shared script format, and the runner that carries a script out through one client's driver.

One step a line (or steps apart by ";" on the command line); blank lines and lines from "#" are skipped.
Positions are the game's own points (its screen, as the engine draws it), whatever the client's scale.

  package NAME            the package to open, unless --package says otherwise (a path, or "nd18" for the newest
                          packages/nd18-*.krolpkg)
  size W H                the game's screen in its own points (Android needs it to place points; the others check it)
  wait MS                 let the game run
  click X Y [right]       press and let go there (a move there first)
  press X Y [right]       press there and hold;  release X Y [right]  let go there
  tap X Y                 (Android) a finger's tap at the device screen's own pixel X, Y, as a "screen" picture
                          shows it: the app's own keyboard and buttons
  appkey NAME [NAME...]   (Android) a tap on each key named of the app's own keyboard, in turn: a letter or mark as
                          typed at its plain level, or shift, symbols, hide, space, backspace, enter; keyboard is the
                          button that calls it up (pad on the left, as by default)
  move X Y                the pointer there, no button down
  leave                   the pointer off the window (the browser: off the canvas)
  wheel N                 N notches, more than zero turned away from the player
  key NAME                a key down and up;  keydown NAME / keyup NAME;  NAME as in common.Key ("left", "a", "f5")
  repeat NAME N [MS]      N repeats of a key held down (keydown first), MS apart (33)
  combo ctrl+shift+tab    the keys before the last held, the last tapped, then all let go
  text TEXT               typed, a key for each character
  shot NAME               the game's picture as NAME.png in the run's folder
  expect TEXT [within MS] fail unless a log line since the last mark holds TEXT, waiting up to MS (5000)
  reject TEXT             fail if a log line since the last mark holds TEXT
  mark                    later expects and rejects look only at what is logged from here on
  same A B / differ A B   fail unless shots A and B are the same (differ: unless they differ); "in L T R B" (game
                          points) compares a part only; "below SHARE" lets that share of the points differ and still
                          be the same (snow, a flicker), "above SHARE" asks more than that share to differ
  activate / deactivate   the client's window given the focus, or the focus taken from it
  away MS                 the app off the screen for MS and back (Android: Home, then its task brought back)
  reopen                  the app closed without a word to it and the same game opened again (Android)
  link TEXT [within MS]   fail unless the game asked for a web link holding TEXT (the engine's log line, and on the
                          browser the page's window.open), waiting up to MS (5000)
  note TEXT               written into the run's record
"""
import json
import os
import shlex
import time

from . import common
from .common import Key, StepFailed

RAW_TEXT_STEPS = ("text", "note", "expect", "reject", "link")
INPUT_STEPS = {"appkey", "tap", "click", "press", "release", "move", "leave", "wheel", "key", "keydown", "keyup", "repeat", "combo", "text"}
SETTLE_S = 0.06  # (after an input step: two of the client's frames, so that steps reach the game in order)


class Step:
    def __init__(self, line_no, text):
        self.line_no = line_no
        self.text = text
        word, _, rest = text.partition(" ")
        rest = rest.strip()
        if word in RAW_TEXT_STEPS:
            # (The rest of the line is the text, as written; expect and link may end with milliseconds to wait,
            # and quotes around the text keep its spaces at the ends.)
            wait = None
            words = rest.split()
            if word in ("expect", "link") and len(words) >= 3 and words[-2] == "within" and words[-1].isdigit():
                rest, wait = rest[:rest.rfind(" within ")].strip(), words[-1]
            if len(rest) >= 2 and rest[0] == rest[-1] and rest[0] in "\"'":
                rest = rest[1:-1]
            self.word, self.args = word, [rest] + ([wait] if wait else [])
        else:
            self.word, self.args = word, shlex.split(rest)

    def __repr__(self):
        return "line %d: %s" % (self.line_no, self.text)


def parse(text):
    """Steps from a script's text (lines, or steps apart by ";")."""
    lines = text.splitlines()
    if len(lines) == 1 and ";" in text:
        lines = [p for p in text.split(";")]
    steps = []
    for n, raw in enumerate(lines, 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        step = Step(n, line)
        check(step)
        steps.append(step)
    return steps


def check(step):
    w, a = step.word, step.args
    counts = {"package": (1, 1), "size": (2, 2), "wait": (1, 1), "click": (2, 3), "press": (2, 3), "release": (2, 3),
              "move": (2, 2), "tap": (2, 2), "appkey": (1, 20), "leave": (0, 0), "wheel": (1, 1), "key": (1, 1), "keydown": (1, 1), "keyup": (1, 1),
              "repeat": (2, 3), "combo": (1, 1), "text": (1, 1), "shot": (1, 1), "expect": (1, 2), "reject": (1, 1),
              "mark": (0, 0), "same": (2, 9), "differ": (2, 9), "activate": (0, 0), "deactivate": (0, 0),
              "away": (1, 1), "reopen": (0, 0), "link": (1, 2), "note": (1, 1), "screen": (1, 1)}
    if w not in counts:
        raise SystemExit("%r: unknown step %r" % (step, w))
    least, most = counts[w]
    if not least <= len(a) <= most:
        raise SystemExit("%r: %s takes %d to %d words" % (step, w, least, most))
    if w in ("key", "keydown", "keyup", "repeat"):
        Key(a[0])
    if w == "combo":
        for k in a[0].split("+"):
            Key(k)


def script_package(steps):
    for s in steps:
        if s.word == "package":
            return s.args[0]
    return None


def script_size(steps):
    for s in steps:
        if s.word == "size":
            return int(s.args[0]), int(s.args[1])
    return None


def hold_ms(steps, at, shot_ms=300):
    """For a keydown at steps[at]: about the milliseconds before its keyup (a client that cannot send a key's down
    and up apart, Android's, holds the key that long); shot_ms is what a shot takes on the client."""
    key = steps[at].args[0].lower()
    total = 0
    for s in steps[at + 1:]:
        if s.word == "keyup" and s.args[0].lower() == key:
            return total
        if s.word == "wait":
            total += int(s.args[0])
        elif s.word == "repeat":
            total += int(s.args[1]) * int(s.args[2] if len(s.args) > 2 else 33)
        elif s.word == "shot":
            total += shot_ms
        else:
            total += int(SETTLE_S * 1000)
    return total


class Runner:
    def __init__(self, driver, steps, out):
        self.driver = driver
        self.steps = steps
        self.out = out
        self.lines = []      # every log line seen so far
        self.marked = 0      # expects look from here
        self.shots = {}
        self.record = []
        self.failed = []
        self.began = time.monotonic()

    def say(self, text):
        line = "%7.2f  %s" % (time.monotonic() - self.began, text)
        print(line, flush=True)
        self.record.append(line)

    def pull_log(self):
        self.lines.extend(self.driver.read_log())

    def find(self, text, since):
        return [ln for ln in self.lines[since:] if text in ln]

    def run(self):
        for i, step in enumerate(self.steps):
            try:
                self.one(i, step)
            except StepFailed as ex:
                self.failed.append("%r: %s" % (step, ex))
                self.say("FAILED  %r: %s" % (step, ex))
                if step.word not in ("reject", "same", "differ"):
                    break  # (a step not done, or a state not reached: what follows would act on the wrong state)
            self.pull_log()
        self.pull_log()

    def point(self, args):
        return int(args[0]), int(args[1]), (len(args) > 2 and args[2] == "right")

    def one(self, i, step):
        w, a, d = step.word, step.args, self.driver
        self.say(step.text)
        if w in ("package", "size"):
            return
        if w == "wait":
            end = time.monotonic() + int(a[0]) / 1000
            while True:
                left = end - time.monotonic()
                if left <= 0:
                    break
                time.sleep(min(left, 0.25))
                self.pull_log()
            return
        if w == "note":
            return
        if w == "mark":
            self.pull_log()
            self.marked = len(self.lines)
            return
        if w == "click":
            d.click(*self.point(a))
        elif w in ("press", "release"):
            x, y, right = self.point(a)
            d.button(x, y, right, w == "press")
        elif w == "move":
            d.move(int(a[0]), int(a[1]))
        elif w == "tap":
            d.tap(int(a[0]), int(a[1]))
        elif w == "appkey":
            for name in a:
                d.app_key(name)
                time.sleep(SETTLE_S)
        elif w == "leave":
            d.leave()
        elif w == "wheel":
            d.wheel(int(a[0]))
        elif w == "key":
            k = Key(a[0])
            d.key(k, True, hold_ms=60)
            time.sleep(0.06)
            d.key(k, False)
        elif w == "keydown":
            d.key(Key(a[0]), True, hold_ms=hold_ms(self.steps, i, d.shot_ms))
        elif w == "keyup":
            d.key(Key(a[0]), False)
        elif w == "repeat":
            k, n, gap = Key(a[0]), int(a[1]), int(a[2]) if len(a) > 2 else 33
            for _ in range(n):
                time.sleep(gap / 1000)
                d.repeat(k)
        elif w == "combo":
            d.combo([Key(k) for k in a[0].split("+")])
        elif w == "text":
            d.text(a[0])
        elif w == "screen":
            # (The client as the player sees it, its own boxes and dialogs over the game too; never compared.)
            path = os.path.join(self.out, a[0] + ".png")
            d.screen(path)
            self.say("  picture %s" % path)
            return
        elif w == "shot":
            path = os.path.join(self.out, a[0] + ".png")
            began = time.monotonic()
            d.shot(path)
            d.shot_ms = int((time.monotonic() - began) * 1000)
            self.shots[a[0]] = path
            self.say("  picture %s" % path)
            return
        elif w in ("expect", "link"):
            text = a[0]
            wait = int(a[1]) if len(a) > 1 else 5000
            end = time.monotonic() + wait / 1000
            while True:
                self.pull_log()
                if w == "expect":
                    found = self.find(text, self.marked)
                else:
                    # (The engine's own line for the game's ShowLink, and the client's handing it on as it does.)
                    found = [ln for ln in self.lines[self.marked:] if "a link " in ln and text in ln]
                    if found and not d.link_seen(text, self.lines[self.marked:]):
                        found = []
                if found:
                    self.say("  seen: %s" % found[0].strip())
                    return
                if time.monotonic() >= end:
                    raise StepFailed(("no log line with %r in %d ms" if w == "expect" else "no web link holding %r asked for in %d ms") % (text, wait))
                time.sleep(0.1)
        elif w == "reject":
            self.pull_log()
            found = self.find(a[0], self.marked)
            if found:
                raise StepFailed("logged: %s" % found[0].strip())
            return
        elif w in ("same", "differ"):
            for name in a[:2]:
                if name not in self.shots:
                    raise StepFailed("no shot named %s yet" % name)
            box, limit, rest = None, 0.0, a[2:]
            if rest[:1] == ["in"] and len(rest) >= 5:
                box = d.picture_box(*(int(v) for v in rest[1:5]))
                rest = rest[5:]
            if len(rest) == 2 and rest[0] == ("below" if w == "same" else "above"):
                limit = float(rest[1])
            elif rest:
                raise StepFailed("same A B [in L T R B] [below SHARE] / differ A B [in L T R B] [above SHARE]")
            share = common.compare_pictures(self.shots[a[0]], self.shots[a[1]], box)
            self.say("  %.4f of the points differ" % share)
            ok = share <= limit if w == "same" else share > limit
            if not ok:
                raise StepFailed("the pictures %s" % ("differ" if w == "same" else "are the same"))
            return
        elif w == "activate":
            d.activate(True)
        elif w == "deactivate":
            d.activate(False)
        elif w == "away":
            d.away(int(a[0]))
        elif w == "reopen":
            d.reopen()
        if w in INPUT_STEPS or w in ("activate", "deactivate"):
            time.sleep(SETTLE_S)

    def write(self, extra):
        with open(os.path.join(self.out, "run.txt"), "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(self.record) + "\n")
        summary = dict(extra, failed=self.failed, seconds=round(time.monotonic() - self.began, 1),
                       shots=sorted(self.shots))
        with open(os.path.join(self.out, "summary.json"), "w", encoding="utf-8", newline="\n") as f:
            json.dump(summary, f, indent=1)
        return summary
