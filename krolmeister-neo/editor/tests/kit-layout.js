// Part of the Krolmeister Project (2019-2026).
// Checks the editor's copy of the kit's default layout (js/kit.js, K.layout) against the engine: a game with one
// puzzle of each kind is written, krolneo (a test build) opens each and says where each clickable part's middle is,
// and each is compared with the middle of the editor's box for it.
//     node tests/kit-layout.js KROLNEO FONTS OUT_FOLDER [keys] [--runtime DIR]
// With "keys", keypads and the dials' and order's other forms are checked too, for an engine that has them; with
// --runtime, krolneo runs the NEO runtime's Lua files from that folder.
"use strict";
const fs = require("fs");
const path = require("path");
const { execFileSync } = require("child_process");
globalThis.NeoLua = require("../js/lua.js");
const K = require("../js/kit.js");
globalThis.NeoKit = K;
const F = require("../js/format.js");

const [krolneo, fonts, outArg] = process.argv.slice(2);
const rest = process.argv.slice(5);
const withKeys = rest.includes("keys");
const runtime = rest.includes("--runtime") ? rest[rest.indexOf("--runtime") + 1] : null;
if (!krolneo || !fonts || !outArg) { console.error("node tests/kit-layout.js KROLNEO FONTS OUT_FOLDER [keys]"); process.exit(2); }
const out = path.resolve(outArg);
let failed = 0;
const ok = (cond, what) => { console.log((cond ? "ok   " : "FAIL ") + what); if (!cond) failed++; };

const p = F.newProject("Kit Layout");
const start = p.scenes[0];
const add = (z) => {
    z.title = "A " + z.kind;
    z.prompt = "Its prompt.";
    p.puzzles.push(z);
    start.places.push(Object.assign(F.newPlace("open_" + z.id, [20 + 60 * start.places.length, 20, 50, 50]), { click: [{ kind: "puzzle", puzzle: z.id }] }));
};
add(Object.assign(F.newPuzzle("dials", "code"), { answer: "1234" }));
add(Object.assign(F.newPuzzle("five", "code"), { answer: "12", length: 5 }));
add(Object.assign(F.newPuzzle("order", "order"), { pieces: [{ id: "a", label: "A" }, { id: "b", label: "B" }, { id: "c", label: "C" }], order_answer: ["a", "b", "c"], shuffle: false }));
add(Object.assign(F.newPuzzle("match", "match"), { left: [{ id: "x", label: "X" }, { id: "y", label: "Y" }, { id: "w", label: "W" }], right: [{ id: "u", label: "U" }, { id: "v", label: "V" }], pairs: [{ left: "x", right: "u" }] }));
add(Object.assign(F.newPuzzle("seq", "sequence"), { buttons: [{ id: "red", label: "Red" }, { id: "blue", label: "Blue" }, { id: "green", label: "Green" }], sequence: ["red", "blue"], show_ms: 100, time_ms: 60000 }));
if (withKeys) {
    add(Object.assign(F.newPuzzle("pad", "code"), { answer: "42", input: "keys" }));
    add(Object.assign(F.newPuzzle("pad2", "code"), { answer: "ab", input: "keys", enter: false, display: false, columns: 4, key_w: 50, gap: 8, keys: [{ id: "a" }, { id: "b" }, { id: "c" }, { id: "d" }, { id: "e" }] }));
    add(Object.assign(F.newPuzzle("faces", "code"), { answer: "123", turn: "face", dial_check: "auto" }));
    add(Object.assign(F.newPuzzle("ordertry", "order"), { pieces: [{ id: "a" }, { id: "b" }], order_answer: ["a", "b"], shuffle: false, order_check: "try" }));
}
const W = p.game.scene[0], H = p.game.scene[1];

const script = ["wait 300"];
const asked = [];
for (const z of p.puzzles) {
    script.push("click place:open_" + z.id);
    if (z.kind === "sequence") script.push("wait 1500");
    for (const part of K.layout(z, W, H)) {
        if (!part.target || part.id === "skip") continue;
        script.push("test target puzzle:" + part.target);
        asked.push({ z: z.id, part });
    }
    script.push("test go start");
}
fs.mkdirSync(out, { recursive: true });
const game = path.join(out, "kit-layout");
for (const [name, data] of F.packageMembers(p, {})) {
    fs.mkdirSync(path.dirname(path.join(game, name)), { recursive: true });
    fs.writeFileSync(path.join(game, name), data);
}
const scriptFile = path.join(out, "kit-layout.txt");
fs.writeFileSync(scriptFile, script.join("\n") + "\n");
let text = "";
try { text = execFileSync(krolneo, [game, "--script", scriptFile, "--fonts", fonts].concat(runtime ? ["--runtime", runtime] : []), { encoding: "utf8" }); }
catch (e) { text = String(e.stdout || ""); console.log(String(e.stderr || e.message)); }
const answers = text.split(/\r?\n/).filter((l) => /^(-?\d+ -?\d+|)$/.test(l.trim()) && l.trim() !== "");
ok(answers.length === asked.length, "krolneo answered for every part (" + answers.length + " of " + asked.length + ")");
asked.forEach((a, i) => {
    const want = Math.floor(a.part.x + a.part.w / 2) + " " + Math.floor(a.part.y + a.part.h / 2);
    ok(answers[i] && answers[i].trim() === want, a.z + " " + a.part.id + ": the editor's middle " + want + ", the engine's " + (answers[i] || "none").trim());
});
console.log(failed ? failed + " failed" : "all held");
process.exit(failed ? 1 : 0);
