// Part of the Krolmeister Project (2019-2026).
// Plays what the editor writes for a changed puzzle and a layered scene in krolneo (a test build): a keypad with an
// extra key, moved and restyled keys with looks for their states, a hidden Clear, decor, a spot with steps, puzzle
// layers; a scene with a night layer holding a place, and the Change layer step.
//     node tests/kit-run.js KROLNEO FONTS OUT_FOLDER [--runtime DIR]
"use strict";
const fs = require("fs");
const path = require("path");
const { execFileSync } = require("child_process");
globalThis.NeoLua = require("../js/lua.js");
const K = globalThis.NeoKit = require("../js/kit.js");
const F = require("../js/format.js");

const [krolneo, fonts, outArg] = process.argv.slice(2);
const rest = process.argv.slice(5);
const runtime = rest.includes("--runtime") ? rest[rest.indexOf("--runtime") + 1] : null;
if (!krolneo || !fonts || !outArg) { console.error("node tests/kit-run.js KROLNEO FONTS OUT_FOLDER [--runtime DIR]"); process.exit(2); }
const out = path.resolve(outArg);
let failed = 0;
const ok = (cond, what) => { console.log((cond ? "ok   " : "FAIL ") + what); if (!cond) failed++; };

const p = F.newProject("Kit Run");
p.scripts = [];
p.flags.push({ name: "crack_seen", initial: false, note: "" }, { name: "dark", initial: true, note: "" });
const start = p.scenes[0];
start.layers = [K.newLayer("backdrop"), K.newLayer("places"), Object.assign(K.newLayer("night"), { color: "night", opacity: 0.5, blend: "multiply",
    when: { any: false, terms: [{ kind: "flag", name: "dark", is: true }] } })];
start.places.push(Object.assign(F.newPlace("pad_open", [40, 40, 80, 80]), { label: "Keypad", click: [{ kind: "puzzle", puzzle: "pad" }] }));
start.places.push(Object.assign(F.newPlace("lamp", [200, 40, 80, 80]), { label: "Lamp", layer: "night",
    click: [{ kind: "flag", name: "dark", value: false }, { kind: "layer", layer: "night", visible: "hide", opacity: "", ms: 0, move: false, offset: [0, 0] }] }));
const z = Object.assign(F.newPuzzle("pad", "code"), { answer: "42", input: "keys", press: "momentary", on_solve_parts: "lock", reset_after_ms: 200 });
z.keys = [{ id: "4", label: "4" }, { id: "2", label: "2" }, { id: "1", label: "1" }, { id: "*", label: "Star" }];
z.layout = {
    "key:1": { x: 100, y: 100, w: 90, h: 70, color: "brass", warp: { rotate: 10 }, looks: { pressed: { color: "gold", offset: [0, 2] } } },
    "key:4": { x: 300, y: 100, w: 90, h: 70, press: "sticky" },
    clear: { hidden: true },
    enter: { x: 1000, y: 600, layer: "top" },
};
z.decor = [Object.assign(F.newDecor("plaque"), { shape: "sign", label: "4 then 2", x: 500, y: 40 })];
z.spots = [Object.assign(F.newSpot("crack"), { x: 900, y: 450, w: 60, h: 60, steps: [{ kind: "flag", name: "crack_seen", value: true }] })];
z.layers = [K.newLayer("backdrop"), K.newLayer("parts"), K.newLayer("top")];
z.on_solve = [{ kind: "say", text: "Open." }];
p.puzzles.push(z);
const problems = F.validate(p, {}).filter((x) => x.level === "error");
ok(problems.length === 0, "the project has no errors" + (problems.length ? ": " + problems.map((x) => x.text).join(" | ") : ""));

const script = [
    "wait 300",
    "expect target place:lamp",
    "click place:lamp",
    "expect flag dark false",
    "click place:pad_open",
    "expect target puzzle:key:1",
    "expect notarget puzzle:clear",
    "click puzzle:crack",
    "expect flag crack_seen true",
    "click puzzle:key:1",
    "click puzzle:key:2",
    "click puzzle:enter",
    "skip",
    "expect flag solved.pad true",
    "state",
];
fs.mkdirSync(out, { recursive: true });
const game = path.join(out, "kit-run");
for (const [name, data] of F.packageMembers(p, {})) {
    fs.mkdirSync(path.dirname(path.join(game, name)), { recursive: true });
    fs.writeFileSync(path.join(game, name), data);
}
const scriptFile = path.join(out, "kit-run.txt");
fs.writeFileSync(scriptFile, script.join("\n") + "\n");
let text = "", code = 0;
try { text = execFileSync(krolneo, [game, "--script", scriptFile, "--fonts", fonts].concat(runtime ? ["--runtime", runtime] : []), { encoding: "utf8" }); }
catch (e) { text = String(e.stdout || "") + String(e.stderr || ""); code = e.status || 1; }
ok(code === 0 && /all checks held/.test(text), "krolneo plays the changed puzzle and the layered scene" + (code ? ":\n" + text.split("\n").slice(-12).join("\n") : ""));
console.log(failed ? failed + " failed" : "all held");
process.exit(failed ? 1 : 0);
