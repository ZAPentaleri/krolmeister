# Part of the Krolmeister Project (2019-2026).

"""Write krolrun test scripts for a game's puzzles, worked out from the game's own data.

    python make_puzzle_scripts.py <package> <output folder> [--only=MECHANIC ...]

<package> is a package's path, or its name in the packages folder (tools/workspace.py).

--only writes scripts for just the mechanics whose names contain the text.

For every puzzle record of a mechanic this script understands, it reads the
answer and the button positions from the record and writes scripts that
solve the puzzle, leave it by its exit, and (where the record says what
happens) enter something wrong. Each script ends with "expect" lines taken
from the same record.

The scripts contain the games' solutions, so they are generated when needed
and never kept in the repository. Uses the extractor (krolmeister-extract, beside the engine's folder).
"""

import json
import os
import struct
import sys
import zipfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))),
                                "krolmeister-extract", "src"))
from krolmeister_extract import ciftree, lzss  # noqa: E402

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tools"))
import workspace  # noqa: E402

NO_SCENE = 9999
SETTLE_MS = 20000  # long enough for a solve sound and what follows it


# ---------------------------------------------------------------- reading the game's data

class Fields:
    def __init__(self, data, pos=0):
        self.d, self.p = data, pos

    def u8(self):
        self.p += 1
        return self.d[self.p - 1]

    def u16(self):
        self.p += 2
        return struct.unpack_from("<H", self.d, self.p - 2)[0]

    def s16(self):
        self.p += 2
        return struct.unpack_from("<h", self.d, self.p - 2)[0]

    def s32(self):
        self.p += 4
        return struct.unpack_from("<i", self.d, self.p - 4)[0]

    def rect(self):
        """left, top, right, bottom with exclusive right and bottom, as the engine reads them."""
        l, t, r, b = struct.unpack_from("<4i", self.d, self.p)
        self.p += 16
        return (l, t, r + 1, b + 1) if r > l and b > t else (l, t, r, b)

    def rects(self, used, stored):
        out = [self.rect() for _ in range(stored)]
        return out[:used]

    def skip(self, n):
        self.p += n

    def left(self):
        return len(self.d) - self.p

    def outcome(self):
        scene = self.u16()
        self.skip(6 + 12 + 2)
        return scene, (self.s16(), self.u8())


def chunks(data):
    pos = 0
    while pos + 8 <= len(data):
        tag = data[pos:pos + 4]
        size = struct.unpack(">I", data[pos + 4:pos + 8])[0]
        if tag in (b"DATA", b"FORM"):
            pos += 12
            continue
        yield tag.rstrip(b"\0 ").decode("latin-1"), data[pos + 8:pos + 8 + size]
        pos += 8 + size + (size & 1)


def archive_entries(data):
    """name (lower case) -> unpacked bytes, for the scripts in an archive (every layout the extractor reads)."""
    for entry in ciftree.CifTree.parse(data).entries:
        if entry.info.get("type") == 3:
            yield entry.name.lower(), entry.data


def loose_entry(data):
    if data[:8] != b"CIF FILE" or len(data) < 0x1C + 53 or data[0x1C + 52] != 3:
        return None
    size = struct.unpack_from("<I", data, 0x1C + 40)[0]
    stored = struct.unpack_from("<I", data, 0x1C + 48)[0]
    return lzss.decompress(data[0x1C + 53:0x1C + 53 + stored], size)


def center(rect, origin):
    return (rect[0] + rect[2]) // 2 + origin[0], (rect[1] + rect[3]) // 2 + origin[1]


def setup_lines(deps, scene=None):
    """Script lines that make a record's dependencies hold, or None if this script cannot arrange them."""
    lines = []
    skip_alternative = False
    for kind, label, condition, or_next, hours, minutes, _seconds, ms in deps:
        if skip_alternative:  # a later alternative in an "or" run; the first one is arranged
            skip_alternative = bool(or_next)
            continue
        skip_alternative = bool(or_next)
        if kind == 2:
            lines.append("flag %d %d" % (label, condition))
        elif kind == 1:
            if condition:
                lines.append("item %d" % label)
        elif kind == 9:
            if ms == 2:  # the scene must have been entered more than `minutes` times
                lines += ["scene %d" % hours, "wait 200"] * (minutes + 1)
            elif ms == 3 and minutes == 0:
                pass  # never entered: true in a fresh game
            elif ms == 1 and minutes > (1 if hours == scene else 0):
                pass  # entered fewer than `minutes` times: true in a fresh game
            else:
                return None
        elif kind == 15:
            lines.append("difficulty %d" % condition)
        elif kind in (0, 16):
            pass
        else:
            return None
    return lines


def read_deps(body, start):
    rest = body[start:]
    if len(rest) % 16:
        raise ValueError("record length does not fit its layout")
    return [struct.unpack_from("<4H4h", rest, i) for i in range(0, len(rest), 16)]


# ── one function per mechanic: record body -> list of (case name, lines, dependencies) ──

# ---------------------------------------------------------------- the scripts of each mechanic

def turning(body, scene, origin, flag_and_exit_pointer=False):
    f = Fields(body, 33)
    count, faces, _frames = f.u16(), f.u16(), f.u16()
    start = [f.u16() for _ in range(16)][:count]
    f.skip(256)
    spots = f.rects(count, 16)
    f.skip(1 + 8 + 4)
    links = [[f.u16() for _ in range(4)] for _ in range(16)][:count]
    seconds = f.u16()
    f.skip(3 + 49 + (3 if flag_and_exit_pointer else 0))  # (a flag and its value, set once a piece is turned)
    correct = [f.u16() for _ in range(16)][:count]
    solve_scene, solve_flag = f.outcome()
    f.skip(2 + 49)
    exit_scene, _exit_flag = f.outcome()
    exit_spot = f.rect()
    if flag_and_exit_pointer:
        f.skip(2)  # the pointer over the way out
    deps = read_deps(body, f.p)
    cases = []
    if not any(any(row) for row in links):
        lines = []
        for i in range(count):
            for _ in range((correct[i] - start[i]) % faces):
                lines += ["tap %d %d" % center(spots[i], origin), "wait %d" % (seconds * 1000 + 700)]
        cases.append(("solve", lines + ["wait %d" % SETTLE_MS] + expect(scene, solve_scene, solve_flag), deps))
    cases.append(("exit", ["tap %d %d" % center(exit_spot, origin), "wait 1500"] + expect(scene, exit_scene, None), deps))
    return cases


def ordering(form):
    def build(body, scene, origin):
        f = Fields(body, 33)
        count = f.u16()
        keypad = form in ("keypad", "grid-keypad")
        most = 16 if form == "" else 15
        enter = None
        spots = []
        stays = True
        if keypad:
            stays = f.u8() != 0
            f.skip(1 + 16)
            enter = f.rect()
            most = 30
        else:
            f.skip(16 * most)
            dest = f.rects(count, most)
            spots = f.rects(count, most) if form == "piano" else dest
            if form == "piano":
                f.skip(36)
        length = f.u16()
        if keypad:
            f.skip(1)
        width = 2 if form == "piano" else 1
        sequence = [(f.u16() if width == 2 else f.u8()) for _ in range(most)][:length]
        if form == "piano":
            f.skip(most * 66)
        f.skip(49)
        solve_scene, solve_flag = f.outcome()
        f.skip(2 + 49)
        exit_scene, _ = f.outcome()
        exit_spot = f.rect()
        wrong_scene = NO_SCENE
        stage_keys = []
        if form == "keypad":
            # In stages: the first stage's keys are the sequence above; each later stage has its own.
            stages = f.u16()
            f.skip(4 * 5 * 16 + 1)
            later = []
            for _ in range(4):
                n = min(f.u16(), 30)
                f.skip(1)
                later.append([f.u8() for _ in range(30)][:n])
            f.skip(5 * 5)
            f.outcome()  # where a dangerous mixture leads
            f.skip(16 * most)
            spots = f.rects(count, most)
            stage_keys = [sequence] + later[:max(stages - 1, 0)]
        if form == "grid-keypad":
            if (f.left() - 24) % 16 == 2:
                wrong_scene = f.u16()
            columns, rows, w, h = max(f.u16(), 1), f.u16(), f.u16(), f.u16()
            f.skip(8)
            dx, dy, ddx, ddy = f.u16(), f.u16(), f.u16(), f.u16()
            for i in range(min(columns * rows, 30)):
                x, y = i % columns, i // columns
                left, top = dx + x * ddx + w * x, dy + y * ddy + h * y
                spots.append((left, top, left + w + 1, top + h + 1))
        deps = read_deps(body, f.p)
        pause = 2500 if form == "piano" else 1200

        def presses(keys):
            lines = []
            for key in keys:
                lines += ["tap %d %d" % center(spots[key], origin), "wait %d" % pause]
            if enter:
                lines += ["tap %d %d" % center(enter, origin)]
            return lines + ["wait %d" % SETTLE_MS]

        cases = []
        if len(stage_keys) > 1:
            lines = []
            for keys in stage_keys:
                lines += presses(keys) + ["wait 4000"]
            return [("solve", lines + expect(scene, solve_scene, solve_flag), deps),
                    ("exit", ["tap %d %d" % center(exit_spot, origin), "wait 1500"] + expect(scene, exit_scene, None), deps)]
        if sequence:
            cases.append(("solve", presses(sequence) + expect(scene, solve_scene, solve_flag), deps))
            if wrong_scene != NO_SCENE and len(spots) > 1:
                wrong = list(sequence)
                wrong[-1] = next(k for k in range(len(spots)) if k not in sequence)
                # Enter with nothing entered leads to the record's scene for an entry that is not
                # right, with the outcome's flag set. So does a wrong entry where the keys spring
                # back; where they stay down, Enter only brings them up, and a second Enter leaves.
                again = ["tap %d %d" % center(enter, origin), "wait %d" % SETTLE_MS] if enter and stays else []
                cases.append(("wrong", presses(wrong) + again + expect(scene, wrong_scene, solve_flag), deps))
                if enter:
                    cases.append(("empty-entry", presses([]) + expect(scene, wrong_scene, solve_flag), deps))
        elif spots and enter and wrong_scene != NO_SCENE:
            # No answer at all: nothing is ever right, and Enter with nothing entered leaves.
            cases.append(("empty-entry", presses([]) + expect(scene, wrong_scene, solve_flag), deps))
        cases.append(("exit", ["tap %d %d" % center(exit_spot, origin), "wait 1500"] + expect(scene, exit_scene, None), deps))
        return cases
    return build


def password(body, scene, origin):
    f = Fields(body)
    f.skip(4 + 48)

    def answers():
        count = f.u16()
        out = [f.d[f.p + i * 33:f.p + (i + 1) * 33].split(b"\0")[0].decode("latin-1") for i in range(5)][:count]
        f.skip(5 * 33)
        return out

    names, passwords = answers(), answers()
    solve_scene, solve_flag = f.outcome()
    f.skip(49)
    fail_scene, fail_flag = f.outcome()
    f.skip(49)
    exit_scene, _ = f.outcome()
    exit_spot = f.rect()
    deps = read_deps(body, f.p)
    cases = []

    def entry(name, secret):
        lines = ["type " + name, "key 13"] if name else ["key 13"]
        if passwords:
            lines += ["type " + secret, "key 13"] if secret else ["key 13"]
        return lines + ["wait %d" % SETTLE_MS]

    if names and all(names) and all(passwords):
        secret = passwords[0] if passwords else ""
        cases.append(("solve", entry(names[0], secret) + expect(scene, solve_scene, solve_flag), deps))
        # The answer is accepted in any case and with other text around it.
        cases.append(("solve-other-case", entry(names[0].swapcase(), secret) + expect(scene, solve_scene, solve_flag), deps))
        if len(names[0]) < 28:
            cases.append(("solve-within-text", entry("a " + names[0], secret) + expect(scene, solve_scene, solve_flag), deps))
        # A correction with backspace still solves it.
        corrected = ["type " + names[0] + "q", "key 8", "key 13"]
        if passwords:
            corrected += ["type " + secret, "key 13"]
        cases.append(("solve-corrected", corrected + ["wait %d" % SETTLE_MS] + expect(scene, solve_scene, solve_flag), deps))
        wrong = names[0][:-1]
        if not any(n.lower() in wrong.lower() for n in names):
            cases.append(("wrong", ["type " + wrong, "key 13", "wait %d" % SETTLE_MS] + expect(scene, fail_scene, fail_flag), deps))
    cases.append(("exit", ["type a", "tap %d %d" % center(exit_spot, origin), "wait 1500"] + expect(scene, exit_scene, None), deps))
    return cases


def set_clock(body, scene, origin):
    f = Fields(body, 33)
    f.skip(3 * 16)
    time_b, alarm_b, set_b, cancel_b, up_b, down_b = (f.rect() for _ in range(6))
    f.skip(16 + 16 * 16 + 10 * 16 + 4 + 49)
    solve_scene, solve_flag = f.outcome()
    delay = f.u16()
    f.skip(49)
    exit_scene, _ = f.outcome()
    deps = read_deps(body, f.p)

    def tap(rect):
        return ["tap %d %d" % center(rect, origin), "wait 300"]

    def case(name, minutes, presses, hour):
        """Open the clock at a known time, press hour buttons, set, and check the hour the clock was moved to."""
        lines = tap(alarm_b)
        for button in presses:
            lines += tap(button)
        lines += tap(set_b) + ["wait %d" % (delay * 1000 + 3000)] + expect(scene, solve_scene, solve_flag) + ["expect hour %d" % hour]
        return name, lines, deps, ["clock %d" % minutes]

    return [
        case("set-same-hour", 10 * 60, [], 10),                       # on the hour: the alarm starts at that hour
        case("set-next-hour", 10 * 60 + 20, [], 11),                  # past the first quarter: it starts at the next
        case("set-up-over-noon", 10 * 60, [up_b] * 3, 13),            # 10, 11, 12 (afternoon), 1
        case("set-down-over-noon", 11 * 60 + 40, [down_b], 11),       # starts at 12 noon; one down is 11 in the morning
        case("set-up-over-midnight", 22 * 60, [up_b] * 2, 0),         # 10 at night, 11, 12 (morning)
        case("set-after-mode-change", 9 * 60, [up_b, time_b, alarm_b, up_b], 11),
        ("cancel", tap(cancel_b) + ["wait 1500"] + expect(scene, exit_scene, None), deps, []),
        ("cancel-from-alarm-mode", tap(alarm_b) + tap(up_b) + tap(cancel_b) + ["wait 1500"] + expect(scene, exit_scene, None), deps, []),
    ]


def memory(body, scene, origin, byte_flag_value=False):
    delay, _faces, needed_percent, needed_count, most = struct.unpack_from("<I4i", body, 817)
    pages, wide, tall = struct.unpack_from("<3i", body, 839)
    half = pages * wide * tall // 2
    needed = needed_count if needed_percent == -1 else int(needed_percent / 100.0 * half)
    needed = min(max(needed, 2), half)

    def outcome(at):
        return struct.unpack_from("<H", body, at)[0], struct.unpack_from("<hB" if byte_flag_value else "<hH", body, at + 22)

    (won_scene, won_flag), (lost_scene, lost_flag) = outcome(5774), outcome(5799 if byte_flag_value else 5800)
    deps = read_deps(body, 5824 if byte_flag_value else 5826)
    match = ["tap @pair0a", "wait 250", "tap @pair0b", "wait 250"]  # pair 0 is always the next pair not yet found
    miss = ["tap @oddA", "wait 250", "tap @oddB", "wait %d" % (delay + 400)]
    won = ["wait 3000"] + expect(scene, won_scene, won_flag)
    lost = ["wait 3000"] + expect(scene, lost_scene, lost_flag)
    if lost_flag[0] == won_flag[0] and lost_flag != won_flag:
        lost.append("expect notset %d %d" % won_flag)
    cases = [("solve-seed-%d" % seed, match * needed + won, deps, ["seed %d" % seed]) for seed in (1, 2, 3)]
    if most > needed and needed > 2:
        spare = most - needed
        cases.append(("solve-after-two-misses", miss * min(2, spare) + match * needed + won, deps, ["seed 4"]))
        cases.append(("solve-on-the-last-try", miss * spare + match * needed + won, deps, ["seed 5"]))
        # All but one pair found, but only on the very last try allowed.
        cases.append(("lose-one-short", miss * (most - needed + 1) + match * (needed - 1) + lost, deps, ["seed 6"]))
    if most > 0:
        cases.append(("lose", miss * most + lost, deps, ["seed 7"]))
    return cases


def typing_quiz(body, scene, origin):
    message_ms = struct.unpack_from("<I", body, 0x42d)[0]
    limit, divisor, _nearly, target = struct.unpack_from("<4H", body, 0x45a)
    passed_scene, passed_flag = struct.unpack_from("<H", body, 0x4f9)[0], struct.unpack_from("<h", body, 0x50f)[0]
    other_scene = struct.unpack_from("<H", body, 0x542)[0]
    exit_spot = Fields(body, 0x55e).rect()
    deps = read_deps(body, 0x56e)
    after = ["wait %d" % (message_ms + 3000)]
    passed = expect(scene, passed_scene, (passed_flag, 1))
    not_passed = expect(scene, other_scene, None) + (["expect notset %d 1" % passed_flag] if passed_flag != -1 else [])
    # A pop every 450 ms for the whole test is far above any target in the games looked at.
    pops = ["type @balloon", "wait 380"] * (limit * 1000 // 446 + 2)
    # Too slow: half the pops the target needs, spread over the time.
    needed = target * divisor * limit // 60
    few = max(needed // 2, 1)
    slow = ["type @balloon", "wait %d" % (limit * 1000 // few - 66)] * few + ["wait 2000"]
    cases = [
        ("pass", pops + after + passed, deps, ["seed 1"]),
        ("too-slow", slow + after + not_passed, deps, ["seed 2"]),
        ("nothing-typed", ["wait %d" % (limit * 1000 + 1500)] + after + not_passed, deps, ["seed 3"]),
        ("exit", ["type @balloon", "wait 500", "tap %d %d" % center(exit_spot, origin), "wait 1500"] + not_passed, deps, ["seed 4"]),
    ]
    return cases


def bul(body, scene, origin):
    finished_scene = struct.unpack_from("<H", body, 0xb49)[0]
    won_flag = struct.unpack_from("<hB", body, 0xb5f)
    given_up_scene = struct.unpack_from("<H", body, 0xb65)[0]
    deps = read_deps(body, 0xb8e)
    # Keep throwing whenever the player can, until the game is over one way or the other.
    play = ["wait 8000", "while scene %d" % scene, "tap @roll", "wait 1500", "end", "wait 3000"]
    # The same, passing the second throw when allowed.
    cautious = ["wait 8000", "while scene %d" % scene, "tap @roll", "wait 2500", "tap @pass", "wait 1500", "end", "wait 3000"]
    ended = expect(scene, finished_scene, None)
    if won_flag[0] != -1:
        # The flag for winning is set exactly when the player won.
        ended.append("expect iff-log %d %d bul: player won" % won_flag)
    cases = [("play-seed-%d" % seed, play + ended, deps, ["seed %d" % seed]) for seed in (1, 2, 3, 4)]
    cases.append(("play-passing", cautious + ended + ["expect log bul: pass"], deps, ["seed 5"]))
    cases.append(("give-up", ["wait 8000", "tap @exit", "wait 9000"] + expect(scene, given_up_scene, None) +
                  (["expect notset %d %d" % won_flag] if won_flag[0] != -1 else []), deps, ["seed 6"]))
    cases.append(("reset-then-give-up", ["wait 8000", "tap @roll", "wait 4000", "tap @reset", "wait 3000", "tap @exit", "wait 9000"] +
                  expect(scene, given_up_scene, None), deps, ["seed 7"]))
    return cases


class CollisionBoard:
    """The collision puzzle's rules, written again here so the tests do not lean on the engine's own."""
    LEFT, UP, DOWN, RIGHT, BLOCK = 16, 17, 18, 19, 20
    STEP = {16: (0, -1, 19, "left"), 19: (0, 1, 16, "right"), 17: (-1, 0, 18, "up"), 18: (1, 0, 17, "down")}

    def __init__(self, body, side=8):
        self.height, self.width, self.count = struct.unpack_from("<3H", body, 0x22)
        self.grid = [[struct.unpack_from("<H", body, 0x28 + (r * side + c) * 2)[0] for c in range(side)] for r in range(side)]
        after = 0x28 + side * side * 2
        self.start = tuple((y, x) for x, y in (struct.unpack_from("<2H", body, after + i * 4) for i in range(self.count)))
        self.home = {}
        for r in range(self.height):
            for c in range(self.width):
                if 1 <= self.grid[r][c] <= self.count:
                    self.home[self.grid[r][c] - 1] = (r, c)
        self.distance = self._distances()

    def _open(self, r, c, direction):
        dr, dc, facing, _ = self.STEP[direction]
        nr, nc = r + dr, c + dc
        if not (0 <= nr < self.height and 0 <= nc < self.width) or self.grid[r][c] == direction:
            return None
        return None if self.grid[nr][nc] in (facing, self.BLOCK) else (nr, nc)

    def _distances(self):
        out = {}
        cells = [(r, c) for r in range(self.height) for c in range(self.width) if self.grid[r][c] != self.BLOCK]
        for source in cells:
            seen, queue = {source: 0}, [source]
            for cell in queue:
                for direction in self.STEP:
                    n = self._open(cell[0], cell[1], direction)
                    if n is not None and n not in seen:
                        seen[n] = seen[cell] + 1
                        queue.append(n)
            out[source] = seen
        return out

    def slide(self, state, piece, direction):
        r, c = state[piece]
        taken = set(state)
        moved = 0
        while True:
            n = self._open(r, c, direction)
            if n is None or n in taken:
                break
            r, c = n
            moved += 1
        return ((r, c), moved) if moved else (None, 0)

    def moves(self, state):
        for piece in range(self.count):
            for direction in self.STEP:
                to, cells = self.slide(state, piece, direction)
                if to is not None:
                    yield piece, direction, cells, state[:piece] + (to,) + state[piece + 1:]

    def solved(self, state):
        return all(state[p] == self.home.get(p) for p in range(self.count))

    def solve(self, seconds):
        """A list of (piece, direction, cells moved) that solves the board, or None if none is found in time."""
        # A search steered toward states whose pieces are nearer their homes. It finds a solution, not a short one.
        import heapq
        import itertools
        import time
        if len(self.home) != self.count:
            return None
        estimate = lambda s: sum(self.distance[s[p]].get(self.home[p], 99) for p in range(self.count))
        best, came, order = {self.start: 0}, {self.start: None}, itertools.count()
        heap = [(8 * estimate(self.start), next(order), self.start)]
        began = time.time()
        while heap and time.time() - began < seconds and len(best) < 2500000:
            _, _, state = heapq.heappop(heap)
            if self.solved(state):
                path = []
                while came[state]:
                    state, piece, direction, cells = came[state]
                    path.append((piece, direction, cells))
                return path[::-1]
            cost = best[state] + 1
            for piece, direction, cells, after in self.moves(state):
                if after not in best or cost < best[after]:
                    best[after] = cost
                    came[after] = (state, piece, direction, cells)
                    heapq.heappush(heap, (cost + 8 * estimate(after), next(order), after))
        return None


def cached_solution(body, board):
    """The board's solution, searched for once and then kept beside the generated scripts.

    The search takes a minute or two, so its result is kept in the output folder (which is
    never put in the repository) under a name made from the record's own bytes.
    """
    import hashlib
    name = os.path.join(CACHE_DIR, "collision-%s.json" % hashlib.sha1(body[:0x357]).hexdigest()[:16]) if CACHE_DIR else None
    if name and os.path.isfile(name):
        with open(name) as f:
            return [tuple(step) for step in json.load(f)] or None
    path = board.solve(float(os.environ.get("KROL_SOLVE_SECONDS", "300")))
    if name and path is not None:
        os.makedirs(CACHE_DIR, exist_ok=True)
        with open(name, "w") as f:
            json.dump(path, f)
    return path


def collision(body, scene, origin, side=8):
    board = CollisionBoard(body, side)
    more = (side * side - 64) * 2  # how much longer the record's table is
    steps = max(struct.unpack_from("<H", body, 0x24a + more)[0], 1)
    solve_scene, solve_flag = struct.unpack_from("<H", body, 0x2e2 + more)[0], struct.unpack_from("<hB", body, 0x2f8 + more)
    delay = struct.unpack_from("<H", body, 0x2fb + more)[0]
    exit_scene = struct.unpack_from("<H", body, 0x32e + more)[0]
    exit_spot = Fields(body, 0x347 + more).rect()
    deps = read_deps(body, 0x357 + more)

    def shown(state):
        return " ".join("%d,%d" % place for place in state)

    def push(piece, direction, cells):
        return ["tap @piece%d%s" % (piece + 1, board.STEP[direction][3]), "wait %d" % (cells * steps * 33 + 500)]

    cases = []
    # A few single pushes, each checked against where the rules say the piece stops.
    lines, state = ["expect text board " + shown(board.start)], board.start
    for _ in range(4):
        options = list(board.moves(state))
        if not options:
            break
        piece, direction, cells, state = max(options, key=lambda m: m[2])  # the longest slide on offer
        if len(lines) == 1:
            # Over a side that can be pushed the pointer is the arrow for that way (the original's shapes 23 to 26).
            way = board.STEP[direction][3]
            lines += ["pointer on", "move @piece%d%s" % (piece + 1, way), "wait 100",
                      "expect pointer kind %d lit" % {"up": 23, "down": 24, "left": 25, "right": 26}[way]]
        lines += push(piece, direction, cells) + ["expect text board " + shown(state)]
    cases.append(("pushes", lines, deps))
    # A push the rules do not allow leaves everything where it was.
    grid_x, grid_y = struct.unpack_from("<2i", body, 0x240)
    line = struct.unpack_from("<H", body, 0x248)[0]
    first = struct.unpack_from("<4i", body, 0xd0)
    cell_w, cell_h = first[2] - first[0], first[3] - first[1]

    def clear_of_exit(piece):
        """Whether the whole piece lies outside the exit area, so a push that does nothing is not taken for leaving."""
        row, col = board.start[piece]
        left, top = grid_x + col * (cell_w + line), grid_y + row * (cell_h + line)
        return left > exit_spot[2] or left + cell_w < exit_spot[0] or top > exit_spot[3] or top + cell_h < exit_spot[1]

    for piece in range(board.count):
        blocked = [d for d in board.STEP if board.slide(board.start, piece, d)[0] is None]
        if blocked and clear_of_exit(piece):
            cases.append(("blocked-push", ["tap @piece%d%s" % (piece + 1, board.STEP[blocked[0]][3]), "wait 800",
                                           "expect text board " + shown(board.start)], deps))
            break
    path = cached_solution(body, board)
    if path is None:
        print("scene %d collision: no solution found in the time allowed; set KROL_SOLVE_SECONDS higher to try longer" % scene)
    else:
        lines = []
        for piece, direction, cells in path:
            lines += push(piece, direction, cells)
        cases.append(("solve", lines + ["wait %d" % (delay * 1000 + 6000)] + expect(scene, solve_scene, solve_flag), deps))
    cases.append(("exit", ["tap %d %d" % center(exit_spot, origin), "wait 1500"] + expect(scene, exit_scene, None), deps))
    return cases


def one_build(body, scene, origin):
    """The jigsaw: pieces picked up with a click and put down with another, turned with the right button."""
    count = struct.unpack_from("<H", body, 0x21)[0]
    solve_scene, solve_flag = struct.unpack_from("<H", body, 0xdab)[0], struct.unpack_from("<hB", body, 0xdc1)
    exit_scene = struct.unpack_from("<H", body, 0xede)[0]
    deps = read_deps(body, 0xf07)
    pieces = []
    for i in range(count):
        at = 0x7f + i * 0x42
        home = struct.unpack_from("<4i", body, at + 0x20)
        if (home[1], home[3]) == (0, 0) or body[at + 0x41]:
            continue  # it has no place, or starts in it
        pieces.append((i + 1, (4 - body[at + 0x40] % 4) % 4))

    def place(number, turns):
        if turns:  # the first right click also picks the piece up
            return ["rclick @piece%d" % number] * turns + ["tap @home%d" % number, "wait 400"]
        return ["tap @piece%d" % number, "wait 400", "tap @home%d" % number, "wait 400"]

    solve = [line for number, turns in pieces for line in place(number, turns)]
    short = [line for number, turns in pieces[:-1] for line in place(number, turns)]
    cases = [
        ("solve", solve + ["wait 8000"] + expect(scene, solve_scene, solve_flag), deps),
        ("exit", ["tap @exit", "wait 1500"] + expect(scene, exit_scene, None), deps),
        ("one-short", short + ["wait 3000", "expect visits %d 1" % scene, "tap @exit", "wait 1500"] + expect(scene, exit_scene, None), deps),
    ]
    if pieces:
        number, turns = pieces[0]
        # Put down away from its place, a piece stays loose and can be picked up again.
        cases.append(("put-down-elsewhere", place(number, turns)[:-2] + ["tap @home%d" % pieces[-1][0], "wait 400"] +
                      place(number, 0) + ["wait 1000", "expect visits %d 1" % scene], deps))
    return cases


def pack(sizes, cols, rows, can_turn, seconds=20.0):
    """Places rectangles (width, height in cells) on a grid without overlap. Returns [(index, column, row,
    turned)] or None. Cells may be left empty only as far as the pieces do not fill the grid."""
    import time
    spare = cols * rows - sum(w * h for w, h in sizes)
    if spare < 0:
        return None
    grid = [[False] * cols for _ in range(rows)]
    placed, stop = [], time.time() + seconds

    def search(left, spare_left):
        if not left:
            return True
        if time.time() > stop:
            return False
        spot = next(((c, r) for r in range(rows) for c in range(cols) if not grid[r][c]), None)
        if spot is None:
            return False
        c, r = spot
        for i in sorted(left, key=lambda n: -sizes[n][0] * sizes[n][1]):
            for turned in ((False, True) if can_turn and sizes[i][0] != sizes[i][1] else (False,)):
                w, h = (sizes[i][1], sizes[i][0]) if turned else sizes[i]
                if c + w > cols or r + h > rows or any(grid[y][x] for y in range(r, r + h) for x in range(c, c + w)):
                    continue
                for y in range(r, r + h):
                    for x in range(c, c + w):
                        grid[y][x] = True
                placed.append((i, c, r, turned))
                if search(left - {i}, spare_left):
                    return True
                placed.pop()
                for y in range(r, r + h):
                    for x in range(c, c + w):
                        grid[y][x] = False
        if spare_left > 0:  # leave this cell empty
            grid[r][c] = True
            if search(left, spare_left - 1):
                return True
            grid[r][c] = False
        return False

    return list(placed) if search(frozenset(range(len(sizes))), spare) else None


def multi_build(body, scene, origin):
    """Things of several kinds put into one area: arranged without overlap, or picked from sources and judged."""
    from math import gcd
    kinds = struct.unpack_from("<H", body, 0x43)[0]
    can_turn = body[0x48] != 0 and body[0x49] == 0
    target = struct.unpack_from("<4i", body, 0x4e)
    close_ups = body[0x21:0x42].split(b"\0")[0] not in (b"", b"NO_FILE")
    solve_scene, solve_flag = struct.unpack_from("<H", body, 0x8c8)[0], struct.unpack_from("<hB", body, 0x8de)
    exit_scene, exit_flag = struct.unpack_from("<H", body, 0x9fb)[0], struct.unpack_from("<hB", body, 0xa11)
    deps = read_deps(body, 0xa34)
    entries = []
    for k in range(kinds):
        at = 0x99 + k * 0x53
        held = struct.unpack_from("<4i", body, at + 0x20)
        shown = held if held[2] > held[0] and held[3] > held[1] else struct.unpack_from("<4i", body, at)
        entries.append({"size": (shown[2] - shown[0] + 1, shown[3] - shown[1] + 1), "source": body[at + 0x50] != 0,
                        "wanted": body[at + 0x51], "unwanted": body[at + 0x52] != 0})
    finish = ["tap @finish", "wait 1500"]

    def flags(right, enough=True):
        lines = []
        if exit_flag[0] != -1:
            lines.append(("expect set %d %d" if enough else "expect notset %d %d") % exit_flag)
        if solve_flag[0] != -1 and not right:
            lines.append("expect notset %d %d" % solve_flag)
        return lines

    if any(e["source"] for e in entries):
        def add(k):  # the first click may only show the close-up
            return ["tap @kind%d" % (k + 1)] + (["tap @held"] if close_ups else []) + ["wait 400", "tap @target", "wait 500"]
        good = [k for k, e in enumerate(entries) if not e["unwanted"]]
        bad = [k for k, e in enumerate(entries) if e["unwanted"]]
        cases = [("nothing-in", finish + expect(scene, exit_scene, None) + flags(False, enough=False), deps)]
        if good and all(e["wanted"] == 0 for e in entries):
            cases.append(("solve", add(good[0]) + finish + expect(scene, solve_scene, solve_flag) + flags(True), deps))
            if len(good) > 1:
                cases.append(("solve-with-two", add(good[0]) + add(good[-1]) + finish + expect(scene, solve_scene, solve_flag) + flags(True), deps))
        if bad:
            # Only the unwanted thing: a wanted one put in first would rightly set the solved flag for a while.
            cases.append(("unwanted-thing", add(bad[0]) + finish +
                          expect(scene, exit_scene, None) + flags(False), deps))
        return cases

    # Things to be arranged in the area without overlapping: find an arrangement on the grid their sizes share.
    cell = 0
    for e in entries:
        cell = gcd(cell, gcd(*e["size"]))
    cases = [("exit", finish + expect(scene, exit_scene, None), deps)]
    cols, rows = (target[2] - target[0] - 4) // cell, (target[3] - target[1] - 4) // cell
    found = pack([(e["size"][0] // cell, e["size"][1] // cell) for e in entries], cols, rows, can_turn)
    if found is None:
        print("scene %d multi-build: no arrangement found in the time allowed" % scene)
        return cases
    left = target[0] + 2 + (target[2] - target[0] - 4 - cols * cell) // 2
    top = target[1] + 2 + (target[3] - target[1] - 4 - rows * cell) // 2
    steps = []
    for k, c, r, turned in found:
        w, h = entries[k]["size"][::-1] if turned else entries[k]["size"]
        take = ["rclick @kind%d" % (k + 1), "wait 450"] if turned else ["tap @kind%d" % (k + 1), "wait 400"]
        steps.append(take + ["tap %d %d" % (origin[0] + left + c * cell + w // 2, origin[1] + top + r * cell + h // 2), "wait 500"])
    every = [line for step in steps for line in step]
    cases.append(("solve", every + ["wait 8000"] + expect(scene, solve_scene, solve_flag), deps))
    cases.append(("one-short", [line for step in steps[:-1] for line in step] + ["wait 2000", "expect visits %d 1" % scene] + finish +
                  expect(scene, exit_scene, None), deps))
    return cases


def match(body, scene, origin):
    limit, target = struct.unpack_from("<hi", body, 0x63e)
    screen_seconds = struct.unpack_from("<h", body, 0x6e8)[0]
    before_seconds = struct.unpack_from("<h", body, 0x796)[0]
    won_scene, won_flag = struct.unpack_from("<H", body, 0x77d)[0], struct.unpack_from("<hB", body, 0x77d + 22)
    exit_scene, exit_flag = struct.unpack_from("<H", body, 0x7c9)[0], struct.unpack_from("<hB", body, 0x7c9 + 22)
    deps = read_deps(body, 0x7f2)
    after_end = (before_seconds + screen_seconds) * 1000 + 4000
    swaps = ["while scene %d" % scene, "tap @swapA", "wait 150", "tap @swapB", "wait 1300", "end"]
    cases = [("win-seed-%d" % seed, swaps + ["wait %d" % after_end] + expect(scene, won_scene, won_flag) + ["expect log match: won"],
              deps, ["seed %d" % seed]) for seed in (1, 2)]
    if limit > 0:
        # Doing nothing: the time runs out, the scores show, and a second round starts. Then leave.
        cases.append(("time-up-then-exit",
                      ["expect text rounds 1", "wait %d" % (limit * 1000 + after_end), "expect log match: time up", "expect text rounds 2",
                       "expect text score 0", "tap @exit", "wait 1500"] + expect(scene, exit_scene, exit_flag), deps, ["seed 3"]))
    cases.append(("one-swap-scores", ["expect text score 0", "tap @swapA", "wait 150", "tap @swapB", "wait 400",
                                      "expect log match: run found", "wait 2500", "tap @exit", "wait 1500"] +
                  expect(scene, exit_scene, exit_flag), deps, ["seed 4"]))
    cases.append(("shuffle", ["tap @shuffle", "wait 1200", "expect log match: shuffled", "tap @exit", "wait 1500"] +
                  expect(scene, exit_scene, exit_flag), deps, ["seed 5"]))
    return cases


def card_game(body, scene, origin):
    end_scene, tie_scene = struct.unpack_from("<2H", body, 0x1304)
    won_flag, tie_flag = struct.unpack_from("<2h", body, 0x131c)
    exit_scene = struct.unpack_from("<H", body, 0x1320)[0]
    deps = read_deps(body, 0x1346)
    # Ask whenever it is the player's turn, until the cards run out.
    play = ["wait 3000", "while scene %d" % scene, "tap @ask", "wait 1500", "end", "wait 6000", "expect log card game:"]
    checks = []
    if won_flag != -1:
        checks.append("expect iff-log %d 1 card game: player won" % won_flag)
    if tie_flag != -1:
        checks.append("expect iff-log %d 1 card game: tie" % tie_flag)
    cases = [("play-seed-%d" % seed, play + checks, deps, ["seed %d" % seed]) for seed in (1, 2, 3, 4)]
    cases.append(("exit", ["wait 3000", "tap @exit", "wait 1500"] + expect(scene, exit_scene, None) +
                  (["expect notset %d 1" % won_flag] if won_flag != -1 else []), deps, ["seed 5"]))
    return cases


def expect(scene, target, flag):
    lines = []
    if target != NO_SCENE:
        lines.append("expect visits %d %d" % (target, 2 if target == scene else 1))
    if flag and flag[0] != -1:
        lines.append("expect set %d %d" % flag)  # a later scene may change it again
    return lines


def unbuilt(info):
    """Tests for a puzzle the engine cannot run: the dialog's "skip" and "leave" reach the record's outcomes."""
    def build(body, scene, origin):
        def outcome(at):
            if at is None or at + 25 > len(body):
                return None
            return struct.unpack_from("<H", body, at)[0], struct.unpack_from("<hB", body, at + 22)

        # Dependencies: 16-byte entries at the end, recognized as the engine recognizes them.
        end = len(body)
        while end >= 16:
            kind, _label, condition, or_next, *times = struct.unpack_from("<4H4h", body, end - 16)
            uses_time = kind in (4, 5, 6, 9, 10, 13, 14, 22, 23, 24, 25)
            if not any(body[end - 16:end]) or kind == 0 or kind > 26 or or_next > 1 or condition > 100:
                break
            if not uses_time and any(t not in (0, -1) for t in times):
                break
            end -= 16
        deps = [struct.unpack_from("<4H4h", body, i) for i in range(end, len(body), 16)]
        solved, left = outcome(info.get("solved_at")), outcome(info.get("exit_at"))
        cases = []
        if solved:
            cases.append(("skip", ["choose 0", "wait 1500"] + expect(scene, solved[0], solved[1]), deps))
        if left:
            cases.append(("leave", ["choose %d" % (1 if solved else 0), "wait 1500"] + expect(scene, left[0], None), deps))
        return cases
    return build


def keypad_raycast_maze(body, scene, origin):
    """The keypad record of the version after Curse of Blackmoor Manor, read as a keypad of one stage."""
    count = struct.unpack_from("<H", body, 33)[0]
    needs_enter = body[36] != 0
    enter = struct.unpack_from("<4i", body, 53)
    length = struct.unpack_from("<H", body, 69)[0]
    correct = list(body[72:72 + length])
    f = Fields(body, 151)
    solve_scene, solve_flag = f.outcome()
    delay = f.u16()
    f.skip(49)
    exit_scene, _exit_flag = f.outcome()
    exit_spot = f.rect()
    spots = [struct.unpack_from("<4i", body, 1737 + 16 * i) for i in range(30)][:count]
    deps = read_deps(body, 2217)
    lines = []
    for key in correct:
        lines += ["tap %d %d" % center(spots[key], origin), "wait 700"]
    if needs_enter:
        lines += ["tap %d %d" % center(enter, origin), "wait 700"]
    cases = [("solve", lines + ["wait %d" % (delay * 1000 + SETTLE_MS)] + expect(scene, solve_scene, solve_flag), deps)]
    if exit_spot[2] > exit_spot[0]:
        cases.append(("exit", ["tap %d %d" % center(exit_spot, origin), "wait 1500"] + expect(scene, exit_scene, None), deps))
    return cases


# ---------------------------------------------------------------- which mechanics get scripts

MECHANICS = {
    "card-game": card_game,
    "match": match,
    "collision": collision,
    "one-build": one_build,
    "multi-build": multi_build,
    "bul": bul,
    "typing-quiz": typing_quiz,
    "memory": memory,
    "set-clock": set_clock,
    "password": password,
    "turning": turning,
    "ordering": ordering(""),
    "ordering:piano": ordering("piano"),
    "ordering:keypad": ordering("keypad"),
    "ordering:grid-keypad": ordering("grid-keypad"),
    # The forms of the version after game 11.
    "turning/raycast-maze": lambda body, scene, origin: turning(body, scene, origin, True),
    "memory/raycast-maze": lambda body, scene, origin: memory(body, scene, origin, True),
    "collision/raycast-maze": lambda body, scene, origin: collision(body, scene, origin, 12),
    "ordering:keypad/raycast-maze": keypad_raycast_maze,
}


# Puzzles the engine runs whose tests are written by hand (tests/old-clock/), each solved through the puzzle's own
# "where to click next": nothing is generated for them.
TESTED_BY_HAND = {"quiz", "ripped-letter", "safe-dial", "two-dial", "sort", "collision:tile-move", "board-game", "mind",
                  "one-build/raycast-maze", "mirror-light", "mini-golf", "sewing", "driving", "driving:chase"}


# ---------------------------------------------------------------- pointer tests

def pointer_cases(records, origin):
    """Hover tests for a scene made only of unconditional exits: which pointer shows over each, with
    empty hands and with an item held. records: (mechanic, body) of every record in the scene."""
    exits = []
    for mechanic, body in records:
        if mechanic != "scene-change:hotspot":
            if mechanic is None or mechanic.startswith(("scene-change", "event-flags:", "turning", "ordering")) or mechanic in MECHANICS:
                return None  # something else in the scene can be pointed at
            continue
        if len(body) != 24:
            return None  # the exit has conditions
        kind, _, frame, _ = struct.unpack_from("<4H", body, 0)
        rect = struct.unpack_from("<4i", body, 8)
        if frame != 0:
            return None
        exits.append((kind, rect))
    if len(exits) < 2:
        return None
    lines = ["pointer on"]
    for n, (kind, rect) in enumerate(exits):
        x, y = center(rect, (0, 0))
        if any(r[0] <= x < r[2] and r[1] <= y < r[3] for _, r in exits[:n]):
            continue  # an earlier exit lies over this one's middle and would answer first
        lines += ["move %d %d" % (x + origin[0], y + origin[1]), "expect pointer kind %d lit" % kind]
    x, y = center(exits[0][1], origin)
    # With an item in hand: over a place whose shape is one of the arrows (4 to 26) the arrow still shows, as the
    # original has it; over any other place the item is the pointer.
    arrow = 3 < exits[0][0] < 27
    lines += ["take 0", "move %d %d" % (x, y), "expect pointer kind %d lit" % exits[0][0] if arrow else "expect pointer item 0 lit"]
    return lines


# ---------------------------------------------------------------- writing the scripts

CACHE_DIR = None  # set by main(): where slow-to-find solutions are kept between runs


def read_package(package):
    """The package's manifest and its scripts by name (a standalone file wins over the tree's entry)."""
    with zipfile.ZipFile(package) as zf:
        manifest = json.loads(zf.read("manifest.json"))
        names = {n.lower(): n for n in zf.namelist()}
        scripts = dict(archive_entries(zf.read(names["ciftree/ciftree.dat"])))
        for low, name in names.items():
            if low.startswith("ciftree/") and low.endswith(".cif"):
                data = loose_entry(zf.read(name))
                if data is not None:
                    scripts[os.path.splitext(os.path.basename(low))[0]] = data  # a standalone file wins
    return manifest, scripts


def write_record_scripts(scripts, mechanics, puzzles, origin, only, out):
    """The scripts of the puzzle records and pointer cases, scene by scene; returns how many were written, how
    many skipped, and the scenes of each ending record."""
    written = skipped = pointer_scenes = 0
    endings = {}
    for name in sorted(scripts):
        if not (name.startswith("s") and name[1:].isdigit()):
            continue
        scene = int(name[1:])
        ordinal = 0
        if (not only or "pointer" in only) and pointer_scenes < 3:
            lines = pointer_cases([(mechanics.get(d[0x30]), d[0x32:]) for t, d in chunks(scripts[name]) if t == "ACT"], origin)
            if lines:
                pointer_scenes += 1
                with open(os.path.join(out, "%04d-pointer.txt" % scene), "w", newline="\n") as f:
                    f.write("\n".join(["# generated from the game data; do not keep", "wait 100", "scene %d" % scene,
                                       "wait 800"] + lines) + "\n")
                written += 1
        for tag, data in chunks(scripts[name]):
            if tag != "ACT":
                continue
            mechanic = mechanics.get(data[0x30])
            if mechanic in ("save-continue", "lose-game", "win-game"):
                endings.setdefault(mechanic, []).append((len(data) - 0x32, scene))  # fewest conditions first
            if only and not any(text in (mechanic or "") for text in only):
                continue
            if mechanic in MECHANICS:
                build = MECHANICS[mechanic]
            elif mechanic in TESTED_BY_HAND:
                continue
            elif mechanic in puzzles:
                build = unbuilt(puzzles[mechanic])  # the engine offers to skip it
            else:
                continue
            ordinal += 1
            try:
                cases = build(data[0x32:], scene, origin)
            except (ValueError, struct.error, IndexError) as ex:
                print("scene %d %s: could not be read (%s)" % (scene, mechanic, ex))
                skipped += 1
                continue
            for case, lines, deps, *more in cases:
                setup = setup_lines(deps, scene)
                if setup is not None and more:
                    setup = setup + more[0]  # further set-up the case asks for
                label = "%04d-%s-%d-%s" % (scene, mechanic.replace(":", "-").replace("/", "-"), ordinal, case)
                if setup is None:
                    print("%s: skipped, its conditions are of a kind this script cannot arrange" % label)
                    skipped += 1
                    continue
                with open(os.path.join(out, label + ".txt"), "w", newline="\n") as f:
                    f.write("\n".join(["# generated from the game data; do not keep", "wait 100"] + setup +
                                      ["scene %d" % scene, "wait 800"] + lines) + "\n")
                written += 1
    return written, skipped, endings


# Timers: a scene that starts a timer and gives it a time a few seconds off; when the time comes the
# timer's flag is set.
def write_timer_scripts(scripts, mechanics, out):
    written = 0
    for name in sorted(scripts):
        if not (name.startswith("s") and name[1:].isdigit()):
            continue
        try:
            found = [(mechanics.get(d[0x30]), d[0x32:]) for t, d in chunks(scripts[name]) if t == "ACT"]
        except (ValueError, struct.error, IndexError):
            continue
        started = {body[0] for mechanic, body in found if mechanic == "timer:start" and len(body) == 1}
        for mechanic, body in found:
            if mechanic != "timer-control" or len(body) < 196:
                continue
            index, command, hours, minutes, seconds = struct.unpack_from("<2H3h", body, 0)
            count = struct.unpack_from("<H", body, 194)[0]
            if command not in (5, 6) or index not in started or not count or hours or minutes or not 0 < seconds <= 10:
                continue
            setup = setup_lines(read_deps(body, 196 + 4 * count), int(name[1:]))
            if setup is None:
                continue
            flag, value = struct.unpack_from("<2h", body, 196)
            lines = setup + ["scene %s" % name[1:], "wait 500", "expect text timer:%d %d" % (index, command),
                             "wait %d" % (seconds * 1000 + 300), "expect set %d %d" % (flag, value),
                             "expect log timer %d reached its time" % index]
            with open(os.path.join(out, "%04d-timer.txt" % int(name[1:])), "w", newline="\n") as f:
                f.write("\n".join(["# generated from the game data; do not keep", "wait 100"] + lines) + "\n")
            written += 1
            break
    return written


# Screen effects: a scene with a fade that has no conditions; the fade begins and, after its times, is over.
# One scene for each kind of fade the game uses.
def write_effect_scripts(scripts, mechanics, out):
    written = 0
    kinds_done = set()
    for name in sorted(scripts):
        if not (name.startswith("s") and name[1:].isdigit()):
            continue
        try:
            found = [(mechanics.get(d[0x30]), d[0x32:]) for t, d in chunks(scripts[name]) if t == "ACT"]
        except (ValueError, struct.error, IndexError):
            continue
        for mechanic, body in found:
            if mechanic != "special-effect" or len(body) != 21 or body[0] in kinds_done:
                continue
            kind, fade, hold = struct.unpack_from("<B2H", body, 0)
            kinds_done.add(kind)
            total = {1: fade + hold, 2: fade, 3: 2 * fade + hold}.get(kind, fade)
            # (The fade is asked for in its scene and begins when that scene is left: here, for the scene again.)
            lines = ["scene %s" % name[1:], "wait 300", "expect log effect: kind %d asked for" % kind,
                     "expect text effect none", "scene %s" % name[1:], "wait 100",
                     "expect log effect: kind %d begun" % kind,
                     "wait %d" % (total + 1500), "expect log effect: done", "expect text effect none"]
            with open(os.path.join(out, "%04d-effect.txt" % int(name[1:])), "w", newline="\n") as f:
                f.write("\n".join(["# generated from the game data; do not keep", "wait 100"] + lines) + "\n")
            written += 1
            break
    return written


# Random movies: a scene that has one starts a clip; where the scene also has a control record that stops
# it on a condition, arranging the condition stops it and leads to the record's scene.
def write_random_movie_scripts(scripts, mechanics, out):
    written = 0
    for name in sorted(scripts):
        if not (name.startswith("s") and name[1:].isdigit()):
            continue
        try:
            found = [(mechanics.get(d[0x30]), d[0x32:]) for t, d in chunks(scripts[name]) if t == "ACT"]
        except (ValueError, struct.error, IndexError):
            continue
        if not any(mechanic == "movie:random" for mechanic, body in found):
            continue
        lines = ["scene %s" % name[1:], "wait 1500", "expect log random movie: "]
        for mechanic, body in found:
            if mechanic == "movie-random-control" and len(body) > 15 and body[0] == 0:
                arrange = setup_lines(read_deps(body, 15), int(name[1:]))
                target = struct.unpack_from("<H", body, 1)[0]
                if arrange:
                    lines += arrange + ["wait 400", "expect log random movie: stopped"]
                    if target != 9999:
                        lines.append("expect visits %d 1" % target)
                break
        with open(os.path.join(out, "%04d-random-movie.txt" % int(name[1:])), "w", newline="\n") as f:
            f.write("\n".join(["# generated from the game data; do not keep", "wait 100"] + lines) + "\n")
        written += 1
    return written


# Interactive videos: when the clip reaches the first frame that has a place to click, clicking the place
# sets the flag the record gives for it.
def write_interactive_video_scripts(package, scripts, mechanics, out):
    written = 0
    with zipfile.ZipFile(package) as zf:
        files = {n.lower(): n for n in zf.namelist()}
        for name in sorted(scripts):
            if not (name.startswith("s") and name[1:].isdigit()):
                continue
            try:
                found = [(mechanics.get(d[0x30]), d[0x32:]) for t, d in chunks(scripts[name]) if t == "ACT"]
            except (ValueError, struct.error, IndexError):
                continue
            for mechanic, body in found:
                if mechanic != "interactive-video" or len(body) < 105:
                    continue
                listed = files.get("ciftree/%s.iv" % body[:33].split(b"\0")[0].decode("latin-1").lower())
                setup = setup_lines(read_deps(body, 105), int(name[1:]))
                if listed is None or setup is None:
                    continue
                iv = zf.read(listed)
                clip = files.get("video/%s.bik" % iv[:33].split(b"\0")[0].decode("latin-1").lower())
                if clip is None or struct.unpack_from("<I", iv, 33)[0] == 0:
                    continue
                with zf.open(clip) as video:
                    rate, scale = struct.unpack_from("<2I", video.read(36), 28)  # frames a second, as a fraction
                first, places, has_whole, _whole_flag, _whole_cursor = struct.unpack_from("<2HB2h", iv, 37)
                which = struct.unpack_from("<h", iv, 37 + 9 + 20)[0] if places else -1
                if which < 0:
                    continue
                flag, value = struct.unpack_from("<2h", body, 35 + 4 * which)
                lines = setup + ["scene %s" % name[1:], "wait %d" % (first * 1000 * scale // max(rate, 1) + 250),
                                 "expect text interactive-video %s" % ("place and miss" if has_whole else "place"),
                                 "tap @iv:place", "wait 200"]
                if has_whole:
                    # The place moves with every frame, so by the time the tap lands it may count as a miss.
                    lines.append("expect log interactive video: ")
                else:
                    lines += ["expect log interactive video: a place was clicked", "expect set %d %d" % (flag, value)]
                with open(os.path.join(out, "%04d-interactive-video.txt" % int(name[1:])), "w", newline="\n") as f:
                    f.write("\n".join(["# generated from the game data; do not keep", "wait 100"] + lines) + "\n")
                written += 1
    return written


# Idle characters: the clip loops; with the pointer over the character it plays its second part; with the
# pointer away it runs back; a click leads to the record's scene.
def write_idle_character_scripts(scripts, mechanics, out):
    written = 0
    for name in sorted(scripts):
        if not (name.startswith("s") and name[1:].isdigit()):
            continue
        try:
            found = [(mechanics.get(d[0x30]), d[0x32:]) for t, d in chunks(scripts[name]) if t == "ACT"]
        except (ValueError, struct.error, IndexError):
            continue
        for mechanic, body in found:
            if mechanic != "secondary-video" or len(body) < 113:
                continue
            starts_at_end = struct.unpack_from("<H", body, 72)[0] == 2
            target = struct.unpack_from("<H", body, 88)[0]
            events, places = struct.unpack_from("<2H", body, 109)
            at = 113 + 6 * events
            frames = [struct.unpack_from("<H", body, at + 66 * i)[0] for i in range(places)]
            setup = setup_lines(read_deps(body, at + 66 * places), int(name[1:]))
            if starts_at_end or 0 not in frames or setup is None:
                continue
            lines = setup + ["scene %s" % name[1:], "pointer on", "wait 800", "expect text idle-clip loop",
                             "move @idle-clip", "wait 600", "expect text idle-clip hover",
                             "move 2 2", "wait 300", "expect text idle-clip back",
                             "tap @idle-clip", "wait 400", "expect visits %d 1" % target]
            with open(os.path.join(out, "%04d-secondary-video.txt" % int(name[1:])), "w", newline="\n") as f:
                f.write("\n".join(["# generated from the game data; do not keep", "wait 100"] + lines) + "\n")
            written += 1
    return written


# The phone: dialing a number that the game's first scene puts in the directory leads to that person's
# scene; a number that is not in it gets the "dial again" voice and the phone stays up.
def write_phone_call_scripts(scripts, mechanics, out):
    written = 0
    first_scene = min((int(n[1:]) for n in scripts if n.startswith("s") and n[1:].isdigit()), default=None)
    entry = None
    for tag, data in (chunks(scripts["s%d" % first_scene]) if first_scene is not None else []):
        body = data[0x32:]
        if tag == "ACT" and mechanics.get(data[0x30]) == "phone-info" and len(body) == 41 and entry is None:
            digits = [d for d in body[2:13] if d != 10]
            entry = (digits, struct.unpack_from("<H", body, 33)[0])
    if entry is not None:
        digits, scene = entry

        def dial(numbers):
            return [line for d in numbers for line in ("tap @phone:key:%d" % d, "wait 150")]
        wrong = digits[:-1] + [(digits[-1] + 1) % 10]
        cases = {
            "call": ["phone", "expect screen phone"] + dial(digits) + ["wait 9000", "expect screen game", "expect visits %d 1" % scene],
            "wrong-number": ["phone"] + dial(wrong) + ["wait 7000", "expect screen phone", "expect log phone: no such number",
                                                      "wait 9000", "expect text phone:typed", "tap @phone:close", "wait 200",
                                                      "expect screen game"],
        }
        for case, lines in cases.items():
            with open(os.path.join(out, "0000-phone-%s.txt" % case), "w", newline="\n") as f:
                f.write("\n".join(["# generated from the game data; do not keep", "wait 500"] + lines) + "\n")
            written += 1
    return written


# The phone's web side: a scene that gives it a link and one that gives it mail, then the menu, the
# browser, the search list and its page, and a message.
def write_phone_web_scripts(scripts, mechanics, out):
    written = 0
    gives = {}
    for name in sorted(scripts):
        if not (name.startswith("s") and name[1:].isdigit()):
            continue
        try:
            found = list(chunks(scripts[name]))
        except (ValueError, struct.error, IndexError):
            continue
        for tag, data in found:
            body = data[0x32:]
            if tag == "ACT" and mechanics.get(data[0x30]) == "search-link" and len(body) == 74:
                kind = "mail" if struct.unpack_from("<H", body, 0)[0] == 0 else "link"
                if kind not in gives:
                    gives[kind] = int(name[1:])
                    gives[kind + "-flag"] = struct.unpack_from("<h", body, 0x48)[0]
    if "link" in gives and "mail" in gives:
        lines = ["scene %d" % gives["link"], "wait 500", "scene %d" % gives["mail"], "wait 800", "phone", "expect screen phone",
                 "tap @phone:web", "wait 200", "expect text phone:mode online",
                 "tap @phone:browser", "wait 200", "expect text phone:mode browser",
                 "tap @phone:search", "wait 200", "expect text phone:mode search",
                 "tap @phone:first", "wait 200", "expect text phone:mode page",
                 # opening a link sets the event flag its record names
                 *(["expect set %d 1" % gives["link-flag"]] if gives.get("link-flag", -1) != -1 else []),
                 "tap @phone:back", "wait 200", "tap @phone:home", "wait 200", "tap @phone:back", "wait 200",
                 "expect text phone:mode online", "tap @phone:mail", "wait 200", "expect text phone:mode mail",
                 "tap @phone:first", "wait 200", "expect text phone:mode mail",  # its envelope shows opened first
                 "wait 800", "expect text phone:mode message",
                 "tap @phone:back", "wait 200", "tap @phone:back", "wait 200", "tap @phone:back", "wait 200",
                 "expect text phone:mode home", "tap @phone:close", "wait 200", "expect screen game"]
        with open(os.path.join(out, "0000-phone-web.txt"), "w", newline="\n") as f:
            f.write("\n".join(["# generated from the game data; do not keep", "wait 300"] + lines) + "\n")
        written += 1
    return written


# The notebook: a task whose flag says it is done can be ticked and stays ticked; one that is not cannot.
def write_notebook_scripts(scripts, mechanics, out):
    written = 0
    first = None
    for tag, data in chunks(scripts["boot"]):
        if tag == "UINB":
            first = struct.unpack_from("<H", data, 37)[0]
    tasks, scene, names_by_type = [], first, {v: k for k, v in mechanics.items()}
    for _ in range(16):
        if scene is None or ("s%d" % scene) not in scripts:
            break
        following = None
        for tag, data in chunks(scripts["s%d" % scene]):
            if tag != "ACT":
                continue
            mechanic, body = mechanics.get(data[0x30]), data[0x32:]
            if mechanic == "list-entry:add" and struct.unpack_from("<H", body, 0)[0] == 3:
                key = body[2:35].split(b"\0")[0].decode("latin-1")
                tasks.append((key, struct.unpack_from("<h", body, 37)[0], read_deps(body, 39)))
            elif mechanic == "scene-change" and len(body) == 20:
                following = struct.unpack_from("<H", body, 0)[0]
        scene = following
    for key, done_flag, deps in tasks:
        setup = setup_lines(deps)
        if done_flag == -1 or setup is None or any(("flag %d " % done_flag) in line for line in setup):
            continue
        opened = ["notebook", "expect screen notebook", "tap @notebook:tasks", "wait 200", "tap @notebook:task:" + key, "wait 400"]
        cases = {
            "tick": setup + ["flag %d 1" % done_flag] + opened + ["expect text notebook:ticked 1", "tap @notebook:close", "wait 200",
                                                                 "expect screen game", "notebook", "expect text notebook:ticked 1"],
            "not-yet": setup + opened + ["expect text notebook:ticked 0", "tap @notebook:close", "wait 200", "expect screen game"],
        }
        for case, lines in cases.items():
            with open(os.path.join(out, "0000-notebook-%s.txt" % case), "w", newline="\n") as f:
                f.write("\n".join(["# generated from the game data; do not keep", "wait 300"] + lines) + "\n")
            written += 1
        break
    return written


# The game's endings: a save point then the losing scene, to try Second Chance; and the winning scene.
def write_ending_scripts(endings, out):
    written = 0
    first = {m: min(found)[1] for m, found in endings.items()}
    cases = {}
    if "save-continue" in first and "lose-game" in first:
        cases["second-chance"] = ["scene %d" % first["save-continue"], "wait 500", "scene %d" % first["lose-game"], "wait 4000",
                                  "expect screen menu", "tap @menu:continue", "wait 200", "expect screen menu",
                                  "tap @menu:second-chance", "wait 500", "expect screen game",
                                  "expect log second chance: taken"]  # visit counts go back with the game
    if "win-game" in first:
        cases["win"] = ["scene %d" % first["win-game"], "wait 4000", "expect screen credits", "tap 320 240", "wait 300",
                        "expect screen menu", "tap @menu:continue", "wait 200", "expect screen menu"]
    for case, lines in cases.items():
        with open(os.path.join(out, "0000-ending-%s.txt" % case), "w", newline="\n") as f:
            f.write("\n".join(["# generated from the game data; do not keep", "wait 100"] + lines) + "\n")
        written += 1
    return written


def main():
    global CACHE_DIR
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    package, out = workspace.package_path(sys.argv[1]), sys.argv[2]
    only = [a[len("--only="):] for a in sys.argv[3:] if a.startswith("--only=")]
    os.makedirs(out, exist_ok=True)
    CACHE_DIR = os.path.join(out, ".cache")
    manifest, scripts = read_package(package)
    mechanics = {int(k): v for k, v in manifest.get("records", {}).items()}
    puzzles = manifest.get("puzzles", {})
    if not mechanics:
        sys.exit("this package does not name its record types; make it again with the current packager")
    origin = (0, 0)
    for tag, data in chunks(scripts["boot"]):
        if tag == "VIEW":
            origin = struct.unpack_from("<2i", data, 0)
    written, skipped, endings = write_record_scripts(scripts, mechanics, puzzles, origin, only, out)
    if not only or "timer" in only:
        written += write_timer_scripts(scripts, mechanics, out)
    if not only or "effect" in only:
        written += write_effect_scripts(scripts, mechanics, out)
    if not only or "random" in only:
        written += write_random_movie_scripts(scripts, mechanics, out)
    if not only or "interactive" in only:
        written += write_interactive_video_scripts(package, scripts, mechanics, out)
    if not only or "secondary" in only:
        written += write_idle_character_scripts(scripts, mechanics, out)
    if not only or "phone" in only:
        written += write_phone_call_scripts(scripts, mechanics, out)
    if not only or "phone" in only:
        written += write_phone_web_scripts(scripts, mechanics, out)
    if not only or "notebook" in only:
        written += write_notebook_scripts(scripts, mechanics, out)
    if not only or "ending" in only:
        written += write_ending_scripts(endings, out)
    print("wrote %d scripts to %s; %d skipped" % (written, out, skipped))


if __name__ == "__main__":
    main()
