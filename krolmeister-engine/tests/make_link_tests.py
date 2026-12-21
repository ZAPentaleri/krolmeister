# Part of the Krolmeister Project (2019-2026).

"""Makes the list of link tests for a game from the engine's facts report.

    python make_link_tests.py FACTS OUT_FOLDER [--seed N] [--render PERCENT] [--only-scene N]

FACTS is facts.txt as krolrun's script line "facts" writes it: for every record of every
scene, the conditions it waits for and what it can bring about. A link is one thing a record
brings about, with the conditions it has of its own. For each link this writes tests that set
those conditions one way and another, do the link's action, and say what should follow:

- a link with up to four conditions that can be set: every combination of met and not met;
- a link with more: all met, then each one not met in turn.

The list is shuffled (the seed is printed and kept, and gives the same list again), and the
share given by --render (default 1 per cent) is marked to be run with the screen drawn and
three pictures kept.

Written to OUT_FOLDER: link-tests.txt (the list krolrun runs, see its "links" line) and
link-tests.json (for each test, in words, what was set and what is expected).

A test's name says what it is: s<scene>-r<record>[.<link>]-c<conditions>, where the
conditions are a row with one place for each condition in the order listed: 1 met, 0 not
met, x one that cannot be set from outside (it is waited for, or left to chance). A picture
of the test adds -t<milliseconds of game time since the scene was entered>.
"""

import itertools
import json
import os
import random
import sys

DAY = 24 * 60
LOCAL_FLAGS = range(1000, 1031)   # cleared at every change of scene
STANDARD_CURSOR = 254             # "nothing in hand" in an item-in-hand condition
MOST_FOR_EVERY_COMBINATION = 4
LIMIT_WHEN_EXPECTED_MS = 120000   # how long an outcome that should come is waited for
LIMIT_OTHERWISE_MS = 20000
VALUE_TESTS = {"79"}             # kinds of record whose outcome depends on stored values
# Kinds of record that are clicked: the engine, as the original, takes an item-in-hand condition of
# theirs as met until the click, so such a record runs (shows its place) whatever is in hand.
CLICKED = {"11", "12", "22", "23", "24", "27", "98"}
CONVERSATIONS = {"62", "63"}
# Kinds of record that play a sound and change scene when it ends. As the original does, a record's
# conditions are judged afresh on every frame while it runs; so one that sets a flag as it starts, and
# waits for that same flag to be otherwise, stops itself and never reaches its change of scene.
SOUNDS_THEN_SCENE = {"151", "159", "161"}
# (The numbers above are the earlier engines'. Given the package's own map of record kinds to mechanics (--records),
# the kinds are told by their mechanics instead, which hold for every engine.)
MECHANICS = {}
ENGINE = 0  # the package's engine version, where given (--engine)
SCENES = set()  # the scenes the game has (those the facts give records for); empty: not known


def is_kind(kind, numbers, test):
    """Whether a kind of record is of a set: by its mechanic where the package's map is known, else by its number."""
    plain = kind.rstrip("h")
    if MECHANICS:
        return test(MECHANICS.get(plain, ""))
    return plain in numbers


def value_test(kind):
    return is_kind(kind, VALUE_TESTS, lambda m: m.startswith("value-test") or m.startswith("collection-check"))


def watches_stream(kind):
    # (A watch on the main stream: what it sets comes only when the main stream changes scene, which a test that
    # enters the scene and stays never brings about.)
    return is_kind(kind, set(), lambda m: m.startswith("watch-stream"))


def clicked(kind):
    return is_kind(kind, CLICKED, lambda m: "hotspot" in m or "spots" in m)


def hand_condition_has_direction():
    """Whether an item-in-hand condition's value says which way it holds (0: the item is not to be in hand), as it
    does from engine 16; before, any value asks for the item in hand."""
    return ENGINE >= 16


def tests_hold_item_from_first_frame():
    """Whether a test holds its item in hand from the scene's first frame (engines from 17), so that a condition
    that the item not be in hand is judged at once rather than counted as met until the click."""
    return ENGINE >= 17


def conversation(kind):
    return is_kind(kind, CONVERSATIONS, lambda m: m.startswith("conversation"))


def sound_then_scene(kind):
    return is_kind(kind, SOUNDS_THEN_SCENE, lambda m: m.startswith("play-sound"))


# ── conditions ──────────────────────────────────────────────────────────

def parse(text):
    """A condition text into a tree: ("all", [("any", [leaf or tree, ...]), ...])."""
    pos = 0

    def sequence():
        nonlocal pos
        runs, run = [], []
        while pos < len(text):
            ch = text[pos]
            if ch == ")":
                break
            if ch == "(":
                pos += 1
                item = sequence()
                pos += 1  # the closing bracket
            else:
                end = pos
                while end < len(text) and text[end] not in "&|()":
                    end += 1
                item = ("leaf", text[pos:end])
                pos = end
            run.append(item)
            if pos < len(text) and text[pos] in "&|":
                if text[pos] == "&":
                    runs.append(("any", run))
                    run = []
                pos += 1
        if run:
            runs.append(("any", run))
        return ("all", runs)

    return sequence()


def leaves(tree, out=None):
    out = [] if out is None else out
    if tree[0] == "leaf":
        if tree[1] and tree[1] not in out:
            out.append(tree[1])
    else:
        for child in tree[1]:
            leaves(child, out)
    return out


def judge(tree, truth):
    """True, False or None (cannot be said) for a tree, given each leaf's truth."""
    if tree[0] == "leaf":
        return truth.get(tree[1], True) if tree[1] else True
    values = [judge(child, truth) for child in tree[1]]
    if tree[0] == "all":
        if any(v is False for v in values):
            return False
        return None if any(v is None for v in values) else True
    if any(v is True for v in values):
        return True
    return None if any(v is None for v in values) else False


class Atom:
    """One condition: what kind it is, whether it can be set, and how."""

    def __init__(self, text):
        self.text = text
        self.kind = "chance"      # "set": can be set either way; "waited": comes true by itself; "chance": neither
        self.words = "condition " + text
        self.sound = False
        self.negated = False
        parts = text.split(":")
        if text == "program":
            self.words = "whatever else the game's program asks for this reply"
        # (A flag, item or hand condition is its letter and a number; a word that only begins with one of those
        # letters, such as the "failed" a puzzle labels its losing outcome with, is not one.)
        elif text[0] in "fih" and ":" not in text and text[1:2].isdigit():
            number, _, value = text[1:].partition("=")
            self.number, self.value = int(number), int(value or 1)
            self.what = {"f": "flag", "i": "item", "h": "hand"}[text[0]]
            self.kind = "set"
            self.words = {"flag": "flag %d is %d" % (self.number, self.value),
                          "item": "item %d is %s" % (self.number, "carried" if self.value else "not carried"),
                          "hand": "item %d is in hand" % self.number}[self.what]
        elif len(parts) >= 3 and all(p.lstrip("-").isdigit() for p in parts):
            kind, label, value = int(parts[0]), int(parts[1]), int(parts[2])
            rest = [int(p) for p in parts[3:]]
            self.number, self.value, self.rest = label, value, rest
            if kind == 2:
                self.what, self.kind, self.words = "flag", "set", "flag %d is %d" % (label, value)
                if label == -1:
                    # (No flag: the original reads it as 0, so the condition holds exactly when its value is
                    # 0, and nothing can set it.)
                    self.kind, self.fixed, self.words = "fixed", value == 0, "no flag is %d" % value
            elif kind == 1:
                self.what, self.kind = "item", "set"
                self.words = "item %d is %s" % (label, "carried" if value else "not carried")
            elif kind == 11:
                self.what, self.kind = "hand", "set"
                self.negated = hand_condition_has_direction() and value == 0
                if not self.negated:
                    self.words = "nothing is in hand" if label == STANDARD_CURSOR else "item %d is in hand" % label
                else:
                    self.words = "something is in hand" if label == STANDARD_CURSOR else "item %d is not in hand" % label
            elif kind == 15:
                self.what, self.kind, self.words = "difficulty", "set", "difficulty is %d" % value
            elif kind == 6 and len(rest) == 4:
                self.what, self.kind = "clock", "set"
                self.at, self.until = rest[0] * 60 + rest[1], rest[2] * 60 + rest[3]
                self.words = {0: "the clock is at or past %s", 1: "the clock is at or before %s", 2: "the clock is at %s",
                              3: "the clock is between %s and " + clock_words(self.until)}.get(value, "the clock (unknown test) %s") % clock_words(self.at)
                if value not in (0, 1, 2, 3):
                    self.kind = "chance"
            elif kind == 9 and len(rest) == 3:
                self.what, self.kind = "count", "set"
                self.scene, self.times, self.test = rest[0], rest[1], rest[2]
                self.words = "scene %d has been entered %s %d times" % (self.scene, {1: "fewer than", 2: "more than", 3: "exactly"}.get(self.test, "?"), self.times)
                if self.test not in (1, 2, 3):
                    self.kind = "chance"
            elif kind in (0, 10):
                self.kind, self.words = "waited", "always so"
            elif kind in (4, 5):
                self.kind, self.words = "waited", "some time has passed"
            elif kind == 17 and value == 0:
                self.kind, self.words = "waited", "no sound is playing on channel %d" % label
                self.sound = True
            elif kind == 17:
                self.words = "a sound is playing on channel %d" % label
            elif kind == 20:
                self.words = "by chance (%d in 100)" % value
            elif kind in (13, 14, 22, 23, 24, 25):
                self.words = "timer %d stands a certain way" % label
            elif kind == 21:
                self.words = "the record before it did not run"
            elif kind == 12:
                self.words = "it is %s" % ("day" if label == 0 else "night")
            elif kind == 16:
                self.words = "closed captioning is %s" % ("on" if value == 2 else "off")

    def holds(self, state, scene):
        """Whether the condition holds in a state the test would set up. None: cannot be said."""
        if self.kind == "waited":
            return True
        if self.kind == "fixed":
            return self.fixed
        if self.kind == "chance":
            return None
        if self.what == "flag":
            return state["flags"].get(self.number, 0) == self.value
        if self.what == "item":
            return (self.number in state["items"] or state["hand"] == self.number) == bool(self.value)
        if self.what == "hand":
            return (state["hand"] == (-1 if self.number == STANDARD_CURSOR else self.number)) != self.negated
        if self.what == "difficulty":
            return state["difficulty"] == self.value
        if self.what == "clock":
            now = state["clock"]
            if self.value == 0:
                return self.at <= now
            if self.value == 1:
                return self.at >= now
            if self.value == 2:
                return self.at == now
            return (self.at <= now <= self.until) if self.at <= self.until else (now >= self.at or now <= self.until)
        if self.what == "count":
            times = state["counts"].get(self.scene, 0) + (1 if self.scene == scene else 0)
            return {1: self.times > times, 2: self.times < times, 3: self.times == times}[self.test]
        return None

    def arrange(self, state, wanted, scene):
        """Changes the state toward the condition holding (wanted) or not."""
        if self.kind != "set":
            return
        if self.what == "flag":
            state["flags"][self.number] = self.value if wanted else (0 if self.value else 1)
        elif self.what == "item":
            (state["items"].add if bool(self.value) == wanted else state["items"].discard)(self.number)
        elif self.what == "hand":
            nothing = self.number == STANDARD_CURSOR
            if self.negated:
                wanted = not wanted
            if wanted:
                state["hand"] = -1 if nothing else self.number
            elif state["hand"] == (-1 if nothing else self.number) or state["hand"] is None:
                state["hand"] = 0 if nothing else -1
        elif self.what == "difficulty":
            state["difficulty"] = self.value if wanted else (0 if self.value else 1)
        elif self.what == "clock":
            # Well inside or well outside what is asked, so that the clock running on during the test does
            # not cross the line: an hour from it where the day allows, then nearer.
            if self.value == 3:
                length = (self.until - self.at) % DAY
                far = [(self.at + length // 2) % DAY, (self.until + (DAY - length) // 2) % DAY]
            else:
                far = [min(self.at + 60, DAY - 1), max(self.at - 60, 0), min(self.at + 10, DAY - 1), max(self.at - 10, 0)]
            for minute in far + [self.at, (self.at + 1) % DAY, (self.at - 1) % DAY, self.until, (self.until + 1) % DAY, (self.until - 1) % DAY]:
                state["clock"] = minute
                if self.holds(state, scene) == wanted:
                    return
        elif self.what == "count":
            here = 1 if self.scene == scene else 0
            for times in (self.times, self.times + 1, self.times - 1):
                if times - here < 0:
                    continue
                state["counts"][self.scene] = times - here
                if self.holds(state, scene) == wanted:
                    return


def clock_words(minutes):
    return "%d:%02d" % (minutes // 60, minutes % 60)


# ── the tests ───────────────────────────────────────────────────────────

def used_up_items(path):
    """The items that are gone once used (neither kept in hand nor put back), from the facts' own lines for items."""
    out = set()
    for line in open(path, encoding="latin-1"):
        parts = line.split()
        if len(parts) >= 4 and parts[0] == "item" and parts[2] == "after-use" and parts[3] == "0":
            out.add(int(parts[1]))
    return out


def links_of(path):
    """Every link in a facts file: (scene, record, kind of record, link number, record tree, own tree, outcomes)."""
    for line in open(path, encoding="latin-1"):
        parts = line.rstrip("\n").split(" |")
        head = parts[0].split()
        if len(parts) < 3 or len(head) < 3 or not head[0].isdigit():
            continue
        scene, record, kind = int(head[0]), int(head[1]), head[2]
        groups = {}
        for fact in parts[2].split():
            if "=" not in fact or fact[0] not in "sfiw":
                continue
            own = ""
            if "[" in fact and fact.endswith("]"):
                fact, own = fact[:fact.index("[")], fact[fact.index("[") + 1:-1]
            groups.setdefault(own, []).append(fact)
        # A scene that more than one link of the record leads to: reaching it does not say by which link.
        led = [f.partition("=")[0] for facts in groups.values() for f in set(facts) if f[0] == "s"]
        for number, (own, facts) in enumerate(groups.items(), 1):
            shared = any(f[0] == "s" and led.count(f.partition("=")[0]) > 1 for f in facts)
            yield scene, record, kind, (number if len(groups) > 1 else 0), parts[1].replace(" ", ""), own.replace(" ", ""), facts, shared


def outcome_for_runner(fact):
    what, _, value = fact.partition("=")
    if what[0] == "s":
        return what            # s<scene>
    if what[0] == "w":
        return "w"
    return what + "=" + value  # f<flag>=<value>, i<item>=<1|0>


def tests_for(scene, record, kind, number, record_text, own_text, facts, shared=False, used_up=frozenset()):
    record_tree, own_tree = parse(record_text), parse(own_text)
    stops_itself = False
    if sound_then_scene(kind):
        wanted = {}
        for name in leaves(record_tree):
            a = Atom(name)
            if a.kind == "set" and a.what == "flag":
                wanted[a.number] = a.value
        for fact in facts:
            if fact[0] == "f":
                flag, _, value = fact[1:].partition("=")
                stops_itself = stops_itself or (int(flag) in wanted and wanted[int(flag)] != int(value))
        if stops_itself:
            facts = [f for f in facts if f[0] != "s"] or facts
    names = leaves(record_tree) + [n for n in leaves(own_tree) if n not in leaves(record_tree)]
    atoms = [Atom(n) for n in names]
    settable = [i for i, a in enumerate(atoms) if a.kind == "set"]
    if len(settable) <= MOST_FOR_EVERY_COMBINATION:
        wishes = list(itertools.product([True, False], repeat=len(settable)))
    else:
        wishes = [tuple(True for _ in settable)] + [tuple(j != k for j in range(len(settable))) for k in range(len(settable))]
    seen, out = set(), []
    for wish in wishes:
        state = {"flags": {}, "items": set(), "hand": None, "difficulty": 0, "clock": 12 * 60, "counts": {}}
        clocked = False
        for i, wanted in zip(settable, wish):
            atoms[i].arrange(state, wanted, scene)
            clocked = clocked or atoms[i].what == "clock"
        truth = {a.text: a.holds(state, scene) for a in atoms}
        settings = ["f%d=%d" % kv for kv in sorted(state["flags"].items())] + ["i%d" % i for i in sorted(state["items"])]
        absent = sorted({a.number for a in atoms if a.kind == "set" and a.what == "item"} - state["items"] - {state["hand"]})
        settings += ["x%d" % i for i in absent]
        if state["hand"] is not None:
            settings.append("h%d" % state["hand"])
        if clocked:
            settings.append("c%d" % state["clock"])
        if any(atoms[i].what == "difficulty" for i in settable):
            settings.append("d%d" % state["difficulty"])
        settings += ["n%d=%d" % kv for kv in sorted(state["counts"].items())]
        # (A record that takes an item away is seen to do so only if the item is had first: it is given, unless the
        # test wants it not carried or in hand.)
        for fact in facts:
            if fact[0] == "i" and fact.endswith("=0"):
                item = int(fact[1:].partition("=")[0])
                if "i%d" % item not in settings and "x%d" % item not in settings and state["hand"] != item:
                    settings.append("i%d" % item)
        key = tuple(settings)
        if key in seen:
            continue
        seen.add(key)
        bits = "".join(("x" if a.kind != "set" else "1" if truth[a.text] else "0") for a in atoms) or "none"
        plain = kind.rstrip("h")
        # (For a clicked record, an item-in-hand condition counts as met for whether it runs; one that the item not be
        # in hand is judged at once where the tests hold the item from the scene's first frame.)
        before_click = {a.text: (True if a.kind == "set" and a.what == "hand" and clicked(kind)
                                 and not (tests_hold_item_from_first_frame() and a.negated)
                                 else truth[a.text]) for a in atoms}
        active = judge(record_tree, before_click)
        whole = judge(record_tree, truth)
        outcome = None if active is None or whole is None else (False if not (active and whole) else judge(own_tree, truth))
        # As the original does: the click takes an item that is used up out of the hand at once, and the
        # record's conditions are judged again on the next frame. A record that also asks for that item to
        # be carried then stops, and what it would have brought about does not come.
        loses = False
        if outcome and clicked(kind):
            in_hand = {a.number for a in atoms if a.kind == "set" and a.what == "hand" and truth[a.text]}
            carried = {a.number for a in atoms if a.kind == "set" and a.what == "item" and a.value == 1 and truth[a.text]}
            loses = bool(in_hand & carried & set(used_up))
            if loses:
                outcome = False
        # (A change to a scene the game does not have cannot come about: a dead link of the game's own data.)
        if outcome and SCENES and any(f[0] == "s" and f[1:].partition("=")[0].isdigit() and int(f[1:].partition("=")[0]) not in SCENES
                                      for f in facts):
            outcome = None
        if outcome and value_test(kind):
            outcome = None  # what it brings about hangs on stored values, which the facts do not tell
        if outcome and watches_stream(kind):
            outcome = None  # what it sets waits for the main stream's change of scene, which the test does not bring
        if outcome and conversation(kind) and not own_text:
            settings.append("a")  # its own next scene may come only after replies: answer on
        name = "s%04d-r%03d%s-c%s" % (scene, record, ".%d" % number if number else "", bits)
        out.append({
            "name": name, "scene": scene, "record": record, "kind": kind, "link": number,
            "outcomes": facts, "settings": settings,
            "conditions": [{"is": a.words, "how": a.kind, "set": truth[a.text]} for a in atoms],
            "waits_for_sound": any(a.sound for a in atoms), "partly_known": any(a.text == "program" for a in atoms),
            "stops_itself": stops_itself, "shared_scene": shared, "uses_up_its_item": loses,
            "expect_active": active, "expect_outcome": outcome,
            "limit": LIMIT_WHEN_EXPECTED_MS if outcome else LIMIT_OTHERWISE_MS,
        })
    return out


def main():
    args = sys.argv[1:]
    options = {"--seed": None, "--render": "1", "--only-scene": None, "--records": None, "--engine": None}
    for option in list(options):
        if option in args:
            at = args.index(option)
            options[option] = args[at + 1]
            del args[at:at + 2]
    if len(args) != 2:
        sys.exit(__doc__)
    facts, out = args
    if options["--engine"]:
        global ENGINE
        ENGINE = int(options["--engine"])
    if options["--records"]:
        with open(options["--records"], encoding="utf-8") as f:
            MECHANICS.update({str(k): v for k, v in json.load(f).items()})
    seed = int(options["--seed"]) if options["--seed"] else random.SystemRandom().randrange(1, 10 ** 6)
    tests, names = [], set()
    used_up = used_up_items(facts)
    for line in open(facts, encoding="latin-1"):
        head = line.split(" |")[0].split()
        if len(head) >= 3 and head[0].isdigit():
            SCENES.add(int(head[0]))
    for link in links_of(facts):
        if options["--only-scene"] and link[0] != int(options["--only-scene"]):
            continue
        for test in tests_for(*link, used_up=used_up):
            if test["name"] in names:   # two settings that give the same row of conditions: told apart by a letter
                for letter in "bcdefghijklmnopqrstuvwxyz":
                    if test["name"] + letter not in names:
                        test["name"] += letter
                        break
            names.add(test["name"])
            tests.append(test)
    dice = random.Random(seed)
    dice.shuffle(tests)
    rendered = max(1, round(len(tests) * float(options["--render"]) / 100)) if float(options["--render"]) > 0 else 0
    for i, test in enumerate(tests):
        test["render"] = i >= len(tests) - rendered
    dice.shuffle(tests)  # so that the rendered ones are spread through the run, not all at its end
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "link-tests.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write("# link tests; seed %d; %d tests, %d rendered\n" % (seed, len(tests), rendered))
        for t in tests:
            f.write(" ".join([t["name"], str(t["scene"]), str(t["record"]), ",".join(outcome_for_runner(o) for o in t["outcomes"]),
                              str(t["limit"]), "3" if t["render"] else "0"] + t["settings"]) + "\n")
    with open(os.path.join(out, "link-tests.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump({"seed": seed, "tests": tests}, f)
    judged = sum(1 for t in tests if t["expect_active"] is not None)
    print("seed %d: %d tests for %d links, %d rendered; %d can be judged, %d depend on something that cannot be set"
          % (seed, len(tests), len({(t["scene"], t["record"], t["link"]) for t in tests}), rendered, judged, len(tests) - judged))


if __name__ == "__main__":
    main()
