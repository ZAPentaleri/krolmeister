# Part of the Krolmeister Project (2019-2026).
"""The smoke floor's shared part (see smoke_floor.py): its constants, the engine's source and the build,
pictures, results."""

import datetime
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import start_check  # noqa: E402
import workspace  # noqa: E402
from load_check import CLIENTS, EMU, ROOT, packages_by_title  # noqa: E402

DATA = workspace.DATA
KEEP = os.path.join(DATA, "keep", "smoke")
WORK = os.path.join(DATA, "temp", "smoke")
DEFAULT_TOOLS = os.path.join(DATA, "temp", "smoke-tools")
ITEMS = ["boot", "pointer", "menu-text", "captions", "conversation", "animation", "sound", "save-load", "typing"]
SEED = 1
NO_WORDS = "no words said were reported"
LUA_TALK_POLL = 15  # (seconds a Lua scene entered is watched for a conversation's replies)
RUN = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")  # (this run's folders for saved games, see check_lua)
TALK_TRIES, JUMP_TRIES, TALK_MEASURED = 10, 48, 8  # (the nearest talk scenes tried by clicks, by a jump, and measured)
# (A talk left by its last reply, as a goodbye usually is: the highest of the replies on offer taken.)
LEAVE_TALK = ["choose %d" % n for n in range(5, -1, -1)]
# (A scene entered watched for a talk: replies may follow a long first line.)
TALK_WATCH = ["wait 3000", "marks", "wait 3000", "marks", "wait 4000", "marks", "wait 5000", "marks", "wait 5000", "marks", "wait 5000", "marks"]
PLAY_ROUNDS = 12  # (ten seconds each, then "settle": past a film the way in leaves running)
DOSSIER_TYPING = {"D01": "Tester", "D02": "Tester"}


# ── the engine's source, and the build ───────────────────────────────────────

def engine_hash():
    """A hash of the engine's source (core/src, line ends made alike): a result made on other code is stale."""
    h = hashlib.sha256()
    base = os.path.join(EMU, "core", "src")
    for folder, dirs, files in os.walk(base):
        dirs.sort()
        for name in sorted(files):
            if not name.endswith((".cpp", ".h", ".c", ".lua", ".in")):
                continue
            path = os.path.join(folder, name)
            h.update(os.path.relpath(path, base).replace("\\", "/").encode("utf-8") + b"\0")
            with open(path, "rb") as f:
                h.update(f.read().replace(b"\r\n", b"\n"))
    return h.hexdigest()[:16]


def build_version():
    values = {}
    for line in open(os.path.join(CLIENTS, "version.properties"), encoding="utf-8"):
        k, _, v = line.strip().partition("=")
        if v and not k.startswith("#"):
            values[k.strip()] = v.strip()
    return "%s.%s.%s" % (values.get("major", "0"), values.get("minor", "0"), values.get("patch", "0"))


def build_tools():
    """The build for tests (build.cmd --test-tools, KROL_TEST_TOOLS) into the data folder's temp/smoke-tools, through
    the run wrapper if one is configured (tools/workspace.py: KROL_RUN_WRAPPER or "run_wrapper"); the engine source
    hash they were built from is kept beside them (engine-hash.txt), taken as the build begins."""
    source = engine_hash()
    env = dict(os.environ, KROL_BUILD_DIR=os.path.join(DATA, "temp", "smoke-build"), KROL_DIST_DIR=DEFAULT_TOOLS)
    command = ["cmd", "/c", os.path.join(CLIENTS, "platforms", "windows", "build.cmd"), "--test-tools", build_version()]
    if workspace.RUN_WRAPPER:
        command = [sys.executable, workspace.RUN_WRAPPER, "smoke-build", "Smoke floor tools (KROL_TEST_TOOLS)", "build",
                   "--"] + command
    code = subprocess.run(command, env=env).returncode
    if code == 0:
        with open(os.path.join(DEFAULT_TOOLS, "engine-hash.txt"), "w", encoding="utf-8", newline="\n") as f:
            f.write(source + "\n")
    return code


def tools_hash(tools):
    """The engine source hash the tools were built from (engine-hash.txt beside them), or "unknown": a result made
    with tools of unknown source counts as made on other code."""
    try:
        return open(os.path.join(tools, "engine-hash.txt"), encoding="utf-8").read().strip() or "unknown"
    except OSError:
        return "unknown"


# ── pictures ──────────────────────────────────────────────────────────────

class Picture:
    def __init__(self, path):
        self.path = path
        self.width, self.height, self.step, self.rows = start_check.png_pixels(path)

    def px(self, x, y):
        i = x * self.step
        r = self.rows[y]
        return r[i], r[i + 1], r[i + 2]


def differ_share(a, b, box=None, every=2):
    """The share of sampled points of box (left, top, right, bottom; the whole picture if None) that differ."""
    if a.width != b.width or a.height != b.height:
        return 1.0
    l, t, r, btm = box or (0, 0, a.width, a.height)
    n = d = 0
    for y in range(max(t, 0), min(btm, a.height), every):
        for x in range(max(l, 0), min(r, a.width), every):
            n += 1
            d += a.px(x, y) != b.px(x, y)
    return d / n if n else 0.0


def colors_in(p, box=None, every=3, most=64):
    l, t, r, b = box or (0, 0, p.width, p.height)
    seen = set()
    for y in range(max(t, 0), min(b, p.height), every):
        for x in range(max(l, 0), min(r, p.width), every):
            seen.add(p.px(x, y))
            if len(seen) >= most:
                return len(seen)
    return len(seen)


# ── results ───────────────────────────────────────────────────────────────

class Result:
    def __init__(self, title, work, tools):
        self.title, self.work, self.tools = title, work, tools
        self.tools_path = tools
        self.items = {}

    def set(self, item, status, why, pictures=(), notes=None):
        self.items[item] = {"status": status, "why": why, "pictures": [p for p in pictures if p and os.path.exists(p)]}
        if notes:
            self.items[item]["notes"] = notes

    def write(self):
        os.makedirs(KEEP, exist_ok=True)
        keep_pics = os.path.join(KEEP, self.title)
        for item, r in self.items.items():
            kept = []
            for p in r["pictures"]:
                if r["status"] == "fail":
                    os.makedirs(keep_pics, exist_ok=True)
                    to = os.path.join(keep_pics, item + "-" + os.path.basename(p))
                    shutil.copyfile(p, to)
                    kept.append(os.path.relpath(to, DATA).replace("\\", "/"))
                else:
                    kept.append(os.path.relpath(p, DATA).replace("\\", "/"))
            r["pictures"] = kept
        for item in ITEMS:
            self.items.setdefault(item, {"status": "todo", "why": "not reached (an earlier step stopped)", "pictures": []})
        out = {"title": self.title, "build": build_version(), "engine_hash": tools_hash(self.tools_path), "tree_hash_at_run": engine_hash(),
               "tools": self.tools, "seed": SEED, "made": datetime.datetime.now().strftime("%Y-%m-%d %H:%M"),
               "items": {k: self.items[k] for k in ITEMS + [k for k in self.items if k not in ITEMS]}}
        with open(os.path.join(KEEP, self.title + ".json"), "w", encoding="utf-8", newline="\n") as f:
            json.dump(out, f, indent=1)
            f.write("\n")
        return out
