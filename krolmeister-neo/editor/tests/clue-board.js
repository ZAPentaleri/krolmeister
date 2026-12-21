// Part of the Krolmeister Project (2019-2026).
// The clue board checked against a play-through: the game's walkthrough is played in krolneo with the trace on, and
// the order in which the player reached each scene, place, conversation, reply, document, puzzle, item, fact and
// deduction is the order the board's checks use (js/clue-board.js): every clue the solution needs is found, and found
// before it is needed; each suspect has a red herring or an alibi; every place a card names is one the game has.
//
//   node tests/clue-board.js KROLNEO FONTS GAME [--script FILE] [--runtime DIR] [--out DIR]
//
// GAME is a game folder with a clue-board.json (a NEO demo, or a project folder the editor saved); the script is
// GAME/tests/walkthrough.txt unless given. OUT (default: a folder in the system's temporary folder) gets the log and
// the board's writer's view (writers-view.html). Ends "all held", or with the problems and a failing exit.
"use strict";
const fs = require("fs");
const path = require("path");
const os = require("os");
const { spawnSync } = require("child_process");
const F = require("../js/format.js");
const B = globalThis.NeoBoard;

const args = process.argv.slice(2);
const opt = (name) => { const i = args.indexOf(name); if (i < 0) return null; const v = args[i + 1]; args.splice(i, 2); return v; };
const script = opt("--script"), runtime = opt("--runtime"), outArg = opt("--out");
const [krolneo, fonts, game] = args;
if (!krolneo || !fonts || !game) {
    console.error("usage: node tests/clue-board.js KROLNEO FONTS GAME [--script FILE] [--runtime DIR] [--out DIR]");
    process.exit(2);
}
const out = outArg || fs.mkdtempSync(path.join(os.tmpdir(), "clue-board-"));
fs.mkdirSync(out, { recursive: true });

const boardFile = path.join(game, B.FILE);
if (!fs.existsSync(boardFile)) { console.error("no " + B.FILE + " in " + game); process.exit(2); }
const board = B.read({ [B.FILE]: fs.readFileSync(boardFile) });

// The play-through: the trace on, the names the game defines, then the walkthrough.
const walk = script || path.join(game, "tests", "walkthrough.txt");
const traced = path.join(out, "traced.txt");
fs.writeFileSync(traced, "test trace 1\ntest names\n" + fs.readFileSync(walk, "utf8"));
const run = spawnSync(krolneo, [game, "--script", traced, "--fonts", fonts, "--shots", out, "--saves", path.join(out, "saves")].concat(runtime ? ["--runtime", runtime] : []),
    { encoding: "utf8", maxBuffer: 1 << 28 });
const log = (run.stdout || "") + (run.stderr || "");
fs.writeFileSync(path.join(out, "play.log"), log);
if (run.status !== 0) { console.error("the walkthrough did not play through (exit " + run.status + "): see " + path.join(out, "play.log")); process.exit(1); }

const { names, rank, exists } = B.readPlayThrough(log);
const ctx = { order: "play-through", rank: (key) => rank(key), exists, reached: () => null };
const problems = B.check(board, ctx);
fs.writeFileSync(path.join(out, "writers-view.html"), B.writersView(board, null, problems));

const m = B.model(board);
console.log(path.basename(path.resolve(game)) + ": " + board.cards.length + " cards, " + board.links.length + " links, " + m.suspects.length + " suspects, " +
    m.needed.length + " clues the solution needs; " + names.size + " names in the game; writer's view in " + path.join(out, "writers-view.html"));
for (const c of m.needed) {
    const found = c.found.map((f) => rank(B.key(f))).filter((x) => x != null);
    console.log("     " + (c.title || c.id) + ": found at line " + (found.length ? Math.min(...found) : "-"));
}
for (const x of problems) console.log((x.level === "error" ? "FAIL " : x.level === "warning" ? "warn " : "note ") + x.text);
const errors = problems.filter((x) => x.level === "error").length;
const warnings = problems.filter((x) => x.level === "warning").length;
if (errors || warnings) { console.log(errors + " errors, " + warnings + " warnings"); process.exit(1); }
console.log("all held");
