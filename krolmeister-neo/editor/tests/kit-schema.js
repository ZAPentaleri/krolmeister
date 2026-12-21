// Part of the Krolmeister Project (2019-2026).
// Checks the editor's options panel (js/kitpanel.js) against the kit's schema as krolneo writes it
// (`krolneo GAME --kit-schema FILE`), and with --write keeps that schema as js/kit-schema.js for the page.
//     node tests/kit-schema.js KROLNEO FONTS OUT_FOLDER [--runtime DIR] [--write]
// DIR is the runtime's Lua folder (--runtime of krolneo); it is needed for the probe below.
//  1. The schema of the runtime as it is: every preset's options grouped, each default read back as itself and
//     fitting its option, and a puzzle of each preset at its defaults compiled well formed.
//  2. A probe preset with an option of every type the schema names (added to a copy of the runtime's last part, in
//     OUT_FOLDER): values typed into the panel's fields read as their types, bad ones refused; a puzzle with values,
//     values by level and for Easier compiled and played in krolneo, where the probe says what it was given.
"use strict";
const fs = require("fs");
const path = require("path");
const { execFileSync } = require("child_process");
globalThis.NeoLua = require("../js/lua.js");
globalThis.NeoKit = require("../js/kit.js");
const KP = globalThis.NeoKitPanel = require("../js/kitpanel.js");
const F = require("../js/format.js");

const [krolneo, fonts, outArg] = process.argv.slice(2);
const rest = process.argv.slice(5);
const runtime = rest.includes("--runtime") ? path.resolve(rest[rest.indexOf("--runtime") + 1]) : null;
const write = rest.includes("--write");
if (!krolneo || !fonts || !outArg) { console.error("node tests/kit-schema.js KROLNEO FONTS OUT_FOLDER [--runtime DIR] [--write]"); process.exit(2); }
const out = path.resolve(outArg);
fs.mkdirSync(out, { recursive: true });
let failed = 0;
const ok = (cond, what) => { console.log((cond ? "ok   " : "FAIL ") + what); if (!cond) failed++; };

function writeGame(p, name) {
    const game = path.join(out, name);
    for (const [file, data] of F.packageMembers(p, {})) {
        fs.mkdirSync(path.dirname(path.join(game, file)), { recursive: true });
        fs.writeFileSync(path.join(game, file), data);
    }
    return game;
}
function run(args) {
    try { return { code: 0, text: execFileSync(krolneo, args, { encoding: "utf8" }) }; }
    catch (e) { return { code: e.status || 1, text: String(e.stdout || "") + String(e.stderr || "") }; }
}
function schemaOf(game, rt, file) {
    const r = run([game, "--kit-schema", file, "--fonts", fonts].concat(rt ? ["--runtime", rt] : []));
    if (r.code !== 0) { ok(false, "krolneo writes the kit schema:\n" + r.text.split("\n").slice(-8).join("\n")); return null; }
    return JSON.parse(fs.readFileSync(file, "utf8"));
}

// A plain game: one scene and a puzzle per preset, opened from a place each.
function project(puzzles, title) {
    const p = F.newProject(title);
    p.scripts = [];
    puzzles.forEach((z, i) => {
        p.scenes[0].places.push(Object.assign(F.newPlace("open_" + z.id, [20 + (i % 10) * 60, 20 + Math.floor(i / 10) * 60, 50, 50]), { label: z.id, click: [{ kind: "puzzle", puzzle: z.id }] }));
        p.puzzles.push(z);
    });
    return p;
}

// ── 1. the runtime as it is ────────────────────────────────────────────────────
const plain = writeGame(project([], "Kit Schema"), "kit-schema");
const data = schemaOf(plain, runtime, path.join(out, "kit-schema.json"));
if (data) {
    const s = KP.load(data);
    ok(Array.isArray(s.option_types) && s.option_types.length > 0 && Array.isArray(s.events), "the schema names the option types and the events (" + s.option_types.join(", ") + ")");
    const names = KP.presetNames();
    console.log("     presets: " + (names.length ? names.join(", ") : "none yet"));
    const kinds = Object.entries(s.kinds).map(([r, k]) => r + " " + Object.keys(k).length).join(", ");
    console.log("     registries: " + kinds);
    let options = 0;
    const bad = [];
    for (const name of names) {
        const groups = KP.groups(name);
        if (groups.reduce((n, g) => n + g.options.length, 0) !== KP.options(name).length) bad.push(name + ": groups lose options");
        for (const o of KP.options(name)) {
            options++;
            if (!s.option_types.includes(o.type)) bad.push(name + "." + o.id + ": type " + o.type + " (shown as JSON or words)");
            if (o.default === undefined) continue;
            const back = KP.read(o, KP.show(o, o.default));
            if (back === undefined ? KP.show(o, o.default) !== "" : !KP.same(back, o.default)) bad.push(name + "." + o.id + ": the default " + JSON.stringify(o.default) + " reads back as " + JSON.stringify(back));
            const why = KP.problem(o, o.default);
            if (why) bad.push(name + "." + o.id + ": the default " + why);
        }
    }
    ok(bad.length === 0, "every preset's options are grouped, and every default reads back as itself and fits (" + names.length + " presets, " + options + " options)" + (bad.length ? ":\n     " + bad.join("\n     ") : ""));
    const all = names.filter((n) => F.isPresetKind(n)).map((n) => Object.assign(F.newPuzzle("p_" + n.replace(/[^A-Za-z0-9_]/g, "_"), n), { kit: Object.fromEntries(KP.options(n).filter((o) => o.default !== undefined).map((o) => [o.id, o.default])) }));
    const lua = F.compileLua(project(all, "Kit Presets"));
    ok(NeoLua.check(lua).length === 0, "a puzzle of each preset compiles well formed");
    ok(all.every((z) => KP.values(z).length === 0), "options at their defaults are not written");
    if (write) {
        const file = path.join(__dirname, "..", "js", "kit-schema.js");
        fs.writeFileSync(file, "// Part of the Krolmeister Project (2019-2026).\n// The kit's schema, as `krolneo GAME --kit-schema FILE` writes it (tests/kit-schema.js --write keeps it here).\n"
            + "(function (root) {\n    root.NeoKitSchemaData = " + JSON.stringify(data) + ";\n})(typeof self !== \"undefined\" ? self : globalThis);\n");
        console.log("     written: " + file);
    }
}

// ── 2. a probe preset with every type ─────────────────────────────────────────
if (!runtime) { console.log("     (no --runtime: the probe is left out)"); }
else {
    const probe = [
        "do",
        "    local function enc(v)",
        "        if type(v) ~= \"table\" then return tostring(v) end",
        "        local keys = {}",
        "        for k in pairs(v) do keys[#keys + 1] = k end",
        "        table.sort(keys, function(a, b) return tostring(a) < tostring(b) end)",
        "        local out = {}",
        "        for _, k in ipairs(keys) do out[#out + 1] = (type(k) == \"number\" and \"\" or (k .. \"=\")) .. enc(v[k]) end",
        "        return \"{\" .. table.concat(out, \"/\") .. \"}\"",
        "    end",
        "    local schema = {",
        "        { id = \"count\", type = \"int\", default = 3, min = 1, max = 9, by_level = true, group = \"Board\", label = \"Pieces\" },",
        "        { id = \"speed\", type = \"number\", default = 1.5, by_level = true, group = \"Board\" },",
        "        { id = \"wrap\", type = \"bool\", default = false, group = \"Board\" },",
        "        { id = \"word\", type = \"text\", default = \"word\" },",
        "        { id = \"mode\", type = \"choice\", default = \"swap\", choices = { \"swap\", \"slide\", \"push\" }, by_level = true },",
        "        { id = \"order\", type = \"list\", default = { \"a\", \"b\" } },",
        "        { id = \"target\", type = \"part\", default = \"try\", group = \"Parts\" },",
        "        { id = \"art\", type = \"picture\", group = \"Parts\" },",
        "        { id = \"ding\", type = \"sound\", group = \"Parts\" },",
        "        { id = \"board\", type = \"grid\", default = { \"#.\", \".#\" }, group = \"Shapes\" },",
        "        { id = \"links\", type = \"graph\", group = \"Shapes\" },",
        "        { id = \"answer\", type = \"answer\", default = \"42\" },",
        "        { id = \"score\", type = \"function\", form = \"number\", default = 0 },",
        "        { id = \"pick\", type = \"selector\", default = \"piece:*\" },",
        "    }",
        "    R.kit.preset(\"kitpanel_probe\", {",
        "        schema = schema,",
        "        expand = function(o) return {} end,",
        "        enter = function(p)",
        "            local o = R.kit.with_defaults(schema, p.def)",
        "            for _, opt in ipairs(schema) do neo.var[\"probe_\" .. opt.id] = enc(o[opt.id]) end",
        "        end,",
        "    })",
        "end",
    ].join("\n");
    const rt = path.join(out, "runtime");
    fs.mkdirSync(rt, { recursive: true });
    const last = fs.readdirSync(runtime).filter((f) => /^\d+_.*\.lua$/.test(f)).sort().pop();
    fs.writeFileSync(path.join(rt, last), fs.readFileSync(path.join(runtime, last), "utf8").replace(/\s*$/, "\n") + probe + "\n");
    const pdata = schemaOf(plain, rt + ";" + runtime, path.join(out, "kit-schema-probe.json"));
    if (pdata) {
        KP.load(pdata);
        ok(KP.isPreset("kitpanel_probe") && F.isPresetKind("kitpanel_probe") && F.puzzleKinds().includes("kitpanel_probe"), "the probe preset is in the schema and among the puzzle kinds");
        const types = new Set(KP.options("kitpanel_probe").map((o) => o.type));
        ok(KP.schema.option_types.every((t) => types.has(t)), "the probe has an option of every type the schema names");
        ok(KP.groups("kitpanel_probe").map((g) => g.name).join("|") === "Board|Options|Parts|Shapes", "groups in the order the schema first names them (" + KP.groups("kitpanel_probe").map((g) => g.name).join("|") + ")");
        const o = (id) => KP.option("kitpanel_probe", id);
        ok(KP.labelOf(o("count")) === "Pieces" && KP.labelOf(o("target")) === "Target", "labels: the schema's, else the id's words");
        ok(JSON.stringify(o("mode").choices) === JSON.stringify(["swap", "slide", "push"]) && o("count").by_level && !o("wrap").by_level, "choices and by_level as the schema gives them");
        const cases = [
            ["count", "7", 7], ["count", "7.5", null], ["count", "", undefined], ["speed", "2.25", 2.25], ["speed", "fast", null],
            ["wrap", "yes", true], ["wrap", "0", false], ["wrap", "maybe", null], ["word", " two words ", " two words "],
            ["mode", "slide", "slide"], ["mode", "spin", null], ["order", "c, d, 3", ["c", "d", 3]], ["order", "[\"x\", 1]", ["x", 1]], ["order", "[bad", null],
            ["target", " key:2 ", "key:2"], ["board", "#..\n.#.", "#..\n.#."], ["board", "[\"##\", \"..\"]", ["##", ".."]], ["links", "{\"a\": [\"b\"]}", { a: ["b"] }],
            ["answer", "0042", "0042"], ["answer", "{\"from\": \"var:code\"}", { from: "var:code" }], ["score", "12", 12], ["score", "twelve", null], ["pick", "group:red", "group:red"], ["pick", "[\"a:*\", \"b\"]", ["a:*", "b"]],
        ];
        const wrong = cases.filter(([id, t, want]) => !KP.same(KP.read(o(id), t), want));
        ok(wrong.length === 0, "fields read as their option's type, bad text refused" + (wrong.length ? ": " + wrong.map(([id, t]) => id + " <- " + JSON.stringify(t) + " = " + JSON.stringify(KP.read(o(id), t))).join("; ") : ""));
        ok(KP.problem(o("count"), 12) !== "" && KP.problem(o("count"), 0) !== "" && KP.problem(o("count"), 5) === "", "a number outside min and max is caught");
        const shown = [["order", ["c", "d", 3]], ["board", ["##", ".."]], ["links", { a: ["b"] }], ["answer", "0042"], ["wrap", false], ["mode", "push"]];
        ok(shown.every(([id, v]) => KP.same(KP.read(o(id), KP.show(o(id), v)), v)), "values shown in a field read back as themselves");

        // A puzzle of the probe with values, by level and for Easier.
        const z = F.newPuzzle("probe", "kitpanel_probe");
        z.kit = { count: 5, wrap: true, mode: "push", order: ["c", "d"], target: "key:2", board: ["XX", ".."], links: { a: ["b"] }, answer: "0042", art: "pictures/none.png", speed: 1.5 };
        z.levels = { hard: { count: 9, mode: "slide" } };
        z.easier = { count: 1 };
        const p = project([z], "Kit Probe");
        p.game.levels = "easy | Easy\nhard | Hard";
        p.game.level_default = "hard";
        p.game.access.easier_puzzles = true;
        const lua = F.compileLua(p);
        ok(NeoLua.check(lua).length === 0, "the probe puzzle compiles well formed");
        ok(/neo\.puzzle\.kitpanel_probe\(\{/.test(lua) && /count = 5,/.test(lua) && /order = \{ "c", "d" \},/.test(lua) && /links = \{ a = \{ "b" \} \},/.test(lua) && !/speed = /.test(lua),
            "the options set reach the script; one at its default is left out");
        ok(/levels = \{\s*hard = \{ count = 9, mode = "slide" \},\s*\}/.test(lua) && /easier = \{ count = 1 \}/.test(lua), "values by level and for Easier reach the script");
        const errs = F.validate(p, {}).filter((x) => x.level === "error").map((x) => x.text);
        ok(errs.length === 0, "the probe project has no errors" + (errs.length ? ": " + errs.join(" | ") : ""));
        const broken = F.normalize(JSON.parse(JSON.stringify(p)));
        Object.assign(broken.puzzles[0].kit, { count: 12, mode: "spin", gone: 1 });
        broken.puzzles[0].levels.hard.count = "many";
        const found = F.validate(broken, {}).map((x) => x.level + ": " + x.text);
        ok(found.some((t) => /^error: Puzzle probe: the option 'Pieces' must be from 1 to 9/.test(t)) && found.some((t) => /^error: Puzzle probe: the option 'Mode' must be one of/.test(t))
            && found.some((t) => /^warning: Puzzle probe: the option 'gone' is not an option/.test(t)) && found.some((t) => /^error: Puzzle probe: the option 'Pieces' \(level hard\) must be a whole number/.test(t)),
            "caught: a value out of range, not a choice, a stray option, a bad value by level");

        // Played: the probe says what it was given (the level's values over the puzzle's own).
        const game = writeGame(p, "kit-probe");
        const script = ["wait 300", "click difficulty:hard", "expect difficulty hard", "wait 300", "click place:open_probe", "wait 100",
            "expect var probe_count 9", "expect var probe_mode slide", "expect var probe_wrap true", "expect var probe_speed 1.5",
            "expect var probe_order {c/d}", "expect var probe_target key:2", "expect var probe_board {XX/..}", "expect var probe_links {a={b}}",
            "expect var probe_answer 0042", "expect var probe_word word", "expect var probe_score 0", "expect var probe_art pictures/none.png"];
        const sf = path.join(out, "kit-probe.txt");
        fs.writeFileSync(sf, script.join("\n") + "\n");
        const r = run([game, "--script", sf, "--fonts", fonts, "--runtime", rt + ";" + runtime]);
        ok(r.code === 0 && /all checks held/.test(r.text), "krolneo opens the probe with the panel's values, the level's over the puzzle's own" + (r.code ? ":\n" + r.text.split("\n").slice(-10).join("\n") : ""));
    }
}
console.log(failed ? failed + " failed" : "all held");
process.exit(failed ? 1 : 0);
