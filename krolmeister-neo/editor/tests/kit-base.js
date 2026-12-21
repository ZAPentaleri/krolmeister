// Part of the Krolmeister Project (2019-2026).
// Checks the base view (js/kitbase.js): make puzzles written and checked, and preset puzzles detached that play the
// same, with krolneo.
//     node tests/kit-base.js KROLNEO FONTS OUT_FOLDER --runtime DIR [--all] [--family NAME] [--fallback]
//  1. The model: a make puzzle's base written as Lua ("#N" keys as numbers), the helper written once, the checks.
//  2. A preset puzzle made in the editor, detached by the detaching package in krolneo, then the whole project
//     compiled and played: solved by a script as the preset is.
//  3. One preset of each family: the family's own test game played with its own scripts, every preset puzzle it opens
//     detached by the editor (the detaching package, then the base view's data written by the editor) and opened as a
//     make puzzle in its place. The scripts must pass as they do for the preset. A runtime copy in OUT_FOLDER adds the
//     wrapper that opens them so (in a copy of the runtime's last part). Where the runtime has no neo.puzzle.detach,
//     the copy adds it too, as R.kit.detach. --all plays every script of each family; --family plays one family;
//     --fallback leaves neo.puzzle.detach out, so each preset is detached by opening it (as by a runtime without it).
"use strict";
const fs = require("fs");
const path = require("path");
const { execFileSync } = require("child_process");
require("../js/kit-schema.js");
globalThis.NeoLua = require("../js/lua.js");
globalThis.NeoKit = require("../js/kit.js");
const KP = globalThis.NeoKitPanel = require("../js/kitpanel.js");
const KB = globalThis.NeoKitBase = require("../js/kitbase.js");
const F = require("../js/format.js");

const [krolneo, fonts, outArg] = process.argv.slice(2);
const rest = process.argv.slice(5);
const runtime = rest.includes("--runtime") ? path.resolve(rest[rest.indexOf("--runtime") + 1]) : null;
const all = rest.includes("--all");
const only = rest.includes("--family") ? rest[rest.indexOf("--family") + 1] : null;
if (!krolneo || !fonts || !outArg || !runtime) { console.error("node tests/kit-base.js KROLNEO FONTS OUT_FOLDER --runtime DIR [--all] [--family NAME]"); process.exit(2); }
const out = path.resolve(outArg);
fs.mkdirSync(out, { recursive: true });
let failed = 0;
const ok = (cond, what) => { console.log((cond ? "ok   " : "FAIL ") + what); if (!cond) failed++; };
const TESTS = path.resolve(__dirname, "..", "..", "..", "krolmeister-engine", "tests");

function writeMembers(members, dir) {
    for (const [file, data] of members) {
        fs.mkdirSync(path.dirname(path.join(dir, file)), { recursive: true });
        fs.writeFileSync(path.join(dir, file), data);
    }
    return dir;
}
function run(args) {
    try { return { code: 0, text: execFileSync(krolneo, args, { encoding: "utf8", timeout: 120000, maxBuffer: 64 << 20 }) }; }
    catch (e) { return { code: e.status || 1, text: String(e.stdout || "") + String(e.stderr || "") }; }
}

// The runtime copy: the last part with neo.puzzle.detach (where the runtime lacks it) and, optionally, more Lua.
const lastPart = fs.readdirSync(runtime).filter((f) => /^\d+_.*\.lua$/.test(f)).sort().pop();
const fallback = rest.includes("--fallback");
const hasDetach = fallback || fs.readdirSync(runtime).some((f) => /\.lua$/.test(f) && /neo\.puzzle\.detach\s*=/.test(fs.readFileSync(path.join(runtime, f), "utf8")));
function runtimeWith(name, more) {
    const rt = path.join(out, name);
    fs.mkdirSync(rt, { recursive: true });
    const add = (hasDetach ? "" : "neo.puzzle.detach = function(name, def) return R.kit.detach(name, def) end\n") + (more ? more + "\n" : "");
    fs.writeFileSync(path.join(rt, lastPart), fs.readFileSync(path.join(runtime, lastPart), "utf8").replace(/\s*$/, "\n") + "do\n" + add + "end\n");
    return rt + ";" + runtime;
}
if (fallback) console.log("     (--fallback: detached by opening each preset, as with a runtime without neo.puzzle.detach)");
else if (!hasDetach) console.log("     (the runtime has no neo.puzzle.detach: the copy adds it as R.kit.detach)");
const RT = runtimeWith("rt-detach");

// The engine's results for a list of [z, levelIds]: one package, each puzzle's variants keyed "N/VARIANT" (seed: the
// game's, which a preset's random start is drawn from).
function detachAll(list, rt, seed) {
    const requests = [];
    list.forEach(([z, levelIds], i) => { for (const r of KB.requests(z, levelIds)) requests.push(Object.assign({}, r, { key: i + "/" + r.key })); });
    const p = F.newProject("Kit detach");
    p.game.id = "kit-detach";
    if (seed !== undefined) p.game.seed = seed;
    p.scripts = ["scripts/kit-detach.lua"];
    const game = writeMembers(F.packageMembers(p, { "scripts/kit-detach.lua": new TextEncoder().encode(KB.detachLua(requests)) }), path.join(out, "detach-game"));
    const r = run([game, "--fonts", fonts, "--runtime", rt || RT]);
    const log = KB.readLog(r.text);
    return list.map((_, i) => {
        const mine = {};
        for (const [k, v] of Object.entries(log.results)) if (k.startsWith(i + "/")) mine[k.slice(String(i).length + 1)] = v;
        return mine;
    });
}

// ── 1. the model ───────────────────────────────────────────────────────────────
{
    ok(KB.lua({ a: [1, "x"], "#0": true, "#2": { b: null }, "two words": "q\"" }) === '{ a = { 1, "x" }, [0] = true, [2] = { b = nil }, ["two words"] = "q\\"" }', "the base written as Lua, a #N key as the number N");
    const p = F.newProject("Kit Base");
    p.scripts = [];
    const z = Object.assign(F.newPuzzle("grid", "make"), { title: "Lights", base: JSON.parse(JSON.stringify(KB.START)) });
    p.puzzles.push(z);
    p.scenes[0].places.push(Object.assign(F.newPlace("open_grid", [20, 20, 60, 60]), { label: "Grid", click: [{ kind: "puzzle", puzzle: "grid" }] }));
    const lua = F.compileLua(p);
    ok(NeoLua.check(lua).length === 0 && (lua.match(/local function KIT_BASE/g) || []).length === 1 && /neo\.puzzle\.make\(KIT_BASE\(\{ structures = \{ \{ kind = "grid"/.test(lua), "a make puzzle is written over its base, the helper once");
    ok(F.puzzleKinds().slice(-1)[0] === "make" && !F.isPresetKind("make"), "make is the last of the puzzle kinds, not a preset");
    const errs = F.validate(p, {}).filter((x) => x.level === "error");
    ok(errs.length === 0, "a make puzzle checks clean" + (errs.length ? ": " + errs.map((x) => x.text).join(" | ") : ""));
    const bad = JSON.parse(JSON.stringify(z));
    bad.base.structures.push({ kind: "no_such_kind" });
    bad.base.structures[0].rows = "two";
    const found = KB.check(bad).map((x) => x.join(": "));
    ok(found.some((t) => /^warning: Structures 2: the kind 'no_such_kind'/.test(t)) && found.some((t) => /^error: Structures 1 \(grid\)/.test(t)), "caught: an unknown kind, a value of the wrong type (" + found.join(" | ") + ")");
    // Played: the two cells pressed light the row.
    const game = writeMembers(F.packageMembers(p, {}), path.join(out, "make-game"));
    const sf = path.join(out, "make.txt");
    fs.writeFileSync(sf, ["wait 300", "click place:open_grid", "wait 100", "click puzzle:cell:1:1", "expect value cell:1:1 1", "click puzzle:cell:1:2", "wait 50", "expect solved grid"].join("\n") + "\n");
    const r = run([game, "--script", sf, "--fonts", fonts, "--runtime", runtime]);
    ok(r.code === 0 && /all checks held/.test(r.text), "a make puzzle written by the editor plays" + (r.code ? ":\n" + r.text.split("\n").slice(-12).join("\n") : ""));
}

// ── 2. a preset puzzle of the editor, detached ────────────────────────────────
{
    const p = F.newProject("Kit Detach Two");
    p.scripts = [];
    p.game.levels = "easy | Easy\nhard | Hard";
    p.game.level_default = "easy";
    const z = Object.assign(F.newPuzzle("dials", "code"), { title: "Two dials", kit: { answer: "42" }, wrong_text: "Not yet.", levels: { hard: { given: 1 } }, layout: { "try": { x: 600, y: 600 } } });
    p.puzzles.push(z);
    p.scenes[0].places.push(Object.assign(F.newPlace("open_dials", [20, 20, 60, 60]), { label: "Dials", click: [{ kind: "puzzle", puzzle: "dials" }] }));
    const levels = F.levelsOf(p.game).map((l) => l.id);
    const before = F.compileLua(p);
    const [results] = detachAll([[z, levels]]);
    let why = "";
    try { KB.apply(z, results, levels); } catch (e) { why = e.message; }
    ok(!why && z.kind === "make" && z.base && z.detached.preset === "code" && Object.keys(z.kit).length === 0, "a code puzzle detached into a make puzzle" + (why ? ": " + why : ""));
    ok(!why && z.base_by["hard|"] && !("given" in (z.levels.hard || {})), "the hard level's option is in the base by level, not among the puzzle's settings (" + JSON.stringify(Object.keys(z.base_by || {})) + ")");
    ok(before !== F.compileLua(p) && F.validate(p, {}).filter((x) => x.level === "error").length === 0, "the detached project checks clean");
    const game = writeMembers(F.packageMembers(p, {}), path.join(out, "detach-two"));
    const plays = [
        ["solved", ["wait 300", "click difficulty:easy", "click place:open_dials", "wait 100", "expect value dial:1 0", "click puzzle:up:1", "click puzzle:up:1", "click puzzle:up:1", "click puzzle:up:1", "click puzzle:up:2", "click puzzle:up:2", "wait 50", "click 660 617", "expect solved dials"]],
        ["wrong", ["wait 300", "click difficulty:easy", "click place:open_dials", "wait 100", "click puzzle:up:1", "click puzzle:try", "expect said Not yet.", "skip", "expect target puzzle:try", "expect flag solved.dials nil"]],
        ["hard", ["wait 300", "click difficulty:hard", "click place:open_dials", "wait 100", "expect value dial:1 4"]],
    ];
    for (const [name, lines] of plays) {
        const sf = path.join(out, "detach-two-" + name + ".txt");
        fs.writeFileSync(sf, lines.join("\n") + "\n");
        const r = run([game, "--script", sf, "--fonts", fonts, "--runtime", runtime]);
        ok(r.code === 0 && /all checks held/.test(r.text), "the detached code puzzle plays (" + name + ")" + (r.code ? ":\n" + r.text.split("\n").slice(-12).join("\n") : ""));
    }
}

// ── 3. one preset of each family ──────────────────────────────────────────────
// [family test folder, scripts played (the first few unless --all)].
const FAMILIES = [
    ["neo-kit-classic", ["dials", "dials_wrong", "dials_level", "order", "match"]],
    ["neo-kit-locks", ["lever", "lever_time", "lever_random"]],
    ["neo-kit-sequence", ["rhythm", "rhythm_miss", "dance_hard"]],
    ["neo-kit-arrange", ["balance", "balance_odd_hard", "zones_sort_moved"]],
    ["neo-kit-pieces", ["edges", "edges_wrong", "layers"]],
    ["neo-kit-sliding", ["tiles", "tiles_moved", "push_lose"]],
    ["neo-kit-networks", ["lights", "lights_hard", "lights_lose"]],
    ["neo-kit-logic", ["anagram", "anagram_try", "nonogram_try"]],
    ["neo-kit-text", ["typed", "typed_lose", "typed_moved"]],
    ["neo-kit-match", ["memory", "memory_lose", "memory_moved"]],
    ["neo-kit-dexterity", ["whack", "whack_lose", "typing"]],
    ["neo-kit-mazes", ["program", "program_fall", "chase"]],
    ["neo-kit-tables-presets", ["color", "color_lose", "color_moved"]],
    ["neo-kit-ball", ["golf", "golf_lose", "golf_moved"]],
    ["neo-kit-hacking", ["term", "dump", "race", "signal", "chain"]],
];
// Families none of whose presets the editor can detach yet, and why (noted, not failed).
const NOT_YET = {};
const RECORD = "krol-kit-record ";
const jsonLua = KB.JSON_LUA;
// Logs each preset puzzle opened: its preset, and its options, levels and Easier as JSON (the key the replay finds).
const keyOfLua = [
    "local function key_of(name, def)",
    "    local o = {}",
    "    for _, opt in ipairs(R.kit.presets[name].schema or {}) do o[opt.id] = def[opt.id] end",
    "    for k in pairs(R.kit.MAKE_KEYS) do if k ~= \"parts\" and o[k] == nil then o[k] = def[k] end end",
    "    local out, fns = {}, {}",
    "    json({ options = o, levels = def.levels, easier = def.easier, layout = def.layout }, out, \"\", fns)",
    "    return name .. \" \" .. table.concat(out), fns",
    "end"].join("\n");
const recordLua = [jsonLua, keyOfLua,
    "for name in pairs(R.kit.presets) do",
    "    local open = neo.puzzle[name]",
    "    neo.puzzle[name] = function(def)",
    "        local key, fns = key_of(name, def or {})",
    "        host.log(\"" + RECORD + "\" .. (#fns > 0 and \"fn \" or \"ok \") .. key)",
    "        return open(def)",
    "    end",
    "end"].join("\n");
const familyOnly = only ? FAMILIES.filter(([d]) => d === only || d === "neo-kit-" + only) : FAMILIES;
const summary = [];
for (const [dir, picked] of familyOnly) {
    const game = path.join(TESTS, dir);
    if (!fs.existsSync(path.join(game, "tests"))) { ok(false, dir + ": no such test game"); continue; }
    const scripts = (all ? fs.readdirSync(path.join(game, "tests")).filter((f) => /\.txt$/.test(f)).map((f) => f.replace(/\.txt$/, "")) : picked)
        .filter((s) => fs.existsSync(path.join(game, "tests", s + ".txt")));
    const manifest = JSON.parse(fs.readFileSync(path.join(game, "manifest.json"), "utf8"));
    const levelIds = ((manifest.difficulty && manifest.difficulty.levels) || []).map((l) => l.id);
    // Record: the puzzles each script opens.
    const rtRec = runtimeWith("rt-record", recordLua);
    const opened = new Map();
    const perScript = {};
    for (const s of scripts) {
        const r = run([game, "--script", path.join(game, "tests", s + ".txt"), "--fonts", fonts, "--runtime", rtRec, "--saves", path.join(out, "saves", dir, s)]);
        perScript[s] = { base: r.code === 0, keys: [] };
        for (const line of r.text.split(/\r?\n/)) {
            const at = line.indexOf(RECORD);
            if (at < 0) continue;
            const rest = line.slice(at + RECORD.length);
            const fn = rest.startsWith("fn ");
            const key = rest.slice(3);
            perScript[s].keys.push(key);
            if (!opened.has(key)) opened.set(key, { fn, key });
        }
    }
    // Detach each one as the editor does.
    const list = [...opened.values()].filter((o) => !o.fn).map((o) => {
        const sp = o.key.indexOf(" ");
        const preset = o.key.slice(0, sp);
        const data = JSON.parse(o.key.slice(sp + 1));
        return [Object.assign(F.newPuzzle("p", preset), { kit: data.options || {}, layout: JSON.parse(JSON.stringify(data.layout || {})), levels: JSON.parse(JSON.stringify(data.levels || {})), easier: JSON.parse(JSON.stringify(data.easier || {})) }), levelIds, o];
    });
    const results = list.length ? detachAll(list.map(([z, l]) => [z, l]), undefined, manifest.seed) : [];
    const bases = {};
    const refused = [];
    list.forEach(([z, l, o], i) => {
        try { KB.apply(z, results[i], l); bases[o.key] = z; } catch (e) { refused.push(z.detached ? z.detached.preset : o.key.split(" ")[0]); o.refused = e.message; }
    });
    for (const o of opened.values()) if (o.fn) { o.refused = "an option is a Lua function"; refused.push(o.key.split(" ")[0]); }
    // Replay: each detached puzzle opened as a make puzzle, written as the editor writes it.
    const entries = Object.entries(bases).map(([key, z]) => "    [" + JSON.stringify(key).replace(/\\u/g, "\\\\u") + "] = { base = " + KB.lua(z.base) + ", by = " + (Object.keys(z.base_by).length ? KB.lua(z.base_by) : "nil") + ", own = " + KB.lua(KP.options(z.detached.preset).map((o) => o.id)) + " },");
    const replayLua = [jsonLua, KB.HELPER_LUA, keyOfLua,
        "local BASES = {", ...entries, "}",
        "local MAKE = R.kit.MAKE_KEYS",
        "for name in pairs(R.kit.presets) do",
        "    local open = neo.puzzle[name]",
        "    neo.puzzle[name] = function(def)",
        "        local b = def and BASES[key_of(name, def)]",
        "        if not b then return open(def) end",
        "        local own = {}",
        "        for _, id in ipairs(b.own) do own[id] = true end",
        "        local d = {}",
        "        for k, v in pairs(def) do if not own[k] and (MAKE[k] == nil or k == \"parts\") then d[k] = v end end",
        "        for _, which in ipairs({ \"levels\", \"easier\" }) do",
        "            if type(def[which]) == \"table\" then",
        "                local t = {}",
        "                local function strip(s) local c = {} for k, v in pairs(s) do if not own[k] then c[k] = v end end return c end",
        "                if which == \"easier\" then t = strip(def.easier) else for id, s in pairs(def.levels) do t[id] = strip(s) end end",
        "                d[which] = t",
        "            end",
        "        end",
        "        host.log(\"krol-kit-replayed \" .. name)",
        "        return neo.puzzle.make(KIT_BASE(b.base, b.by, d))",
        "    end",
        "end"].join("\n");
    const rtRep = runtimeWith("rt-replay", replayLua);
    const lines = [];
    let passed = 0, played = 0;
    for (const s of scripts) {
        const keys = perScript[s].keys;
        if (!perScript[s].base) { lines.push(s + ": fails as a preset already"); continue; }
        if (!keys.length) { lines.push(s + ": opens no preset"); continue; }
        if (keys.some((k) => !bases[k])) { lines.push(s + ": not detachable (" + [...new Set(keys.filter((k) => !bases[k]).map((k) => k.split(" ")[0] + ": " + (opened.get(k).refused || "?")))].join("; ").slice(0, 300) + ")"); continue; }
        played++;
        const r = run([game, "--script", path.join(game, "tests", s + ".txt"), "--fonts", fonts, "--runtime", rtRep, "--saves", path.join(out, "saves-replay", dir, s)]);
        const replayed = (r.text.match(/krol-kit-replayed /g) || []).length;
        const good = r.code === 0 && /all checks held/.test(r.text) && replayed > 0;
        if (good) passed++;
        lines.push(s + ": " + (good ? "plays the same (" + [...new Set(keys.map((k) => k.split(" ")[0]))].join(", ") + " detached, " + replayed + " opened)" : "FAILS detached:\n" + r.text.split("\n").filter((l) => /FAILED|error|expect/.test(l)).slice(-6).join("\n")));
    }
    if (played === 0 && NOT_YET[dir]) { console.log("note " + dir + ": not detachable yet: " + NOT_YET[dir] + "\n       " + lines.join("\n       ")); continue; }
    ok(played > 0 && passed === played, dir + ": " + passed + " of " + played + " scripts play the same detached" + (refused.length ? " (not detachable: " + [...new Set(refused)].join(", ") + ")" : "") + "\n       " + lines.join("\n       "));
    summary.push([dir, passed, played]);
}
console.log(failed ? failed + " failed" : "all held");
process.exit(failed ? 1 : 0);
