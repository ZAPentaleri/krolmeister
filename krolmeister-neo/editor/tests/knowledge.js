// Part of the Krolmeister Project (2019-2026).
// Knowledge, documents and the clue board in the editor, checked without a browser: the sample samples/case-file
// compiled (facts, a deduction, the notebook, a document with a spot, Read and Learn steps, Fact known conditions,
// an item that reads a document) and checked clean; each check of knowledge, documents and the board caught on a
// broken copy; the progression chart's boxes for documents, deductions and the board's clues; the writer's view;
// the board left out of packages; a play-through's order read. With KROLNEO and FONTS, the sample is written out as
// a game folder and played to its win in krolneo, then its board checked against that play-through
// (tests/clue-board.js).
//
//   node tests/knowledge.js [KROLNEO FONTS OUT [--runtime DIR]]
"use strict";
const fs = require("fs");
const path = require("path");
const { spawnSync } = require("child_process");
const F = require("../js/format.js");
const NeoLua = require("../js/lua.js");
const K = globalThis.NeoKnowledge, B = globalThis.NeoBoard;
const Progress = require("../js/progress.js");

const args = process.argv.slice(2);
const ri = args.indexOf("--runtime");
const runtime = ri >= 0 ? args.splice(ri, 2)[1] : null;
const [krolneo, fonts, out] = args;

let failed = 0;
const ok = (cond, what, detail) => {
    console.log((cond ? "ok   " : "FAIL ") + what + (cond || !detail ? "" : ": " + detail));
    if (!cond) failed++;
};
const clone = (x) => JSON.parse(JSON.stringify(x));

const dir = path.join(__dirname, "..", "samples", "case-file");
const raw = JSON.parse(fs.readFileSync(path.join(dir, "neo-project.json"), "utf8"));
const p = F.normalize(raw);
const boardBytes = fs.readFileSync(path.join(dir, B.FILE));
const files = { [B.FILE]: boardBytes };

// ── the sample compiled and checked ─────────────────────────────────────────
const lua = F.compileLua(p);
for (const s of ['neo.notebook(', 'neo.fact("moved_noon"', 'neo.deduction("cabinet"', 'from = { "moved_noon", "hale_key" }', 'neo.wrong_link({ "hale_lua", "penn_audit" }'.replace("hale_lua", "hale_lunch"),
    'neo.document("memo"', 'neo.read("memo")', 'neo.learn("hale_key")', 'neo.knows("ledger_cabinet")', 'read = "memo"', 'learn = { "moved_noon" }', 'neo.tasks.done("ledger")']) {
    ok(lua.includes(s), "the compiled script holds " + s);
}
const slips = NeoLua.check(lua);
ok(slips.length === 0, "the compiled script reads as Lua", slips.map((x) => x.line + ": " + x.text).join("; "));
const clean = F.validate(p, files).filter((x) => x.level !== "note");
ok(clean.length === 0, "the sample checks clean", clean.map((x) => x.level + ": " + x.text).join(" | "));
ok(F.STEPS.learn && F.STEPS.read && F.STEPS.deduce && F.STEPS.give_document && F.TERMS.knows && F.TERMS.document, "the steps and conditions are offered");
const members = F.packageMembers(p, files).map(([n]) => n);
ok(!members.includes(B.FILE) && F.leftOut(B.FILE), "the clue board is left out of the package");

// ── each check caught on a broken copy ──────────────────────────────────────
const caught = (what, change, needle, withBoard) => {
    const q = F.normalize(clone(raw));
    let bfiles = files;
    if (withBoard) { const b = B.read(files); withBoard(b, q); bfiles = { [B.FILE]: Buffer.from(B.text(b)) }; }
    if (change) change(q);
    const found = F.validate(q, bfiles).filter((x) => x.text.includes(needle));
    ok(found.length > 0, "caught: " + what, "no problem saying '" + needle + "'");
};
caught("a step learning an unknown fact", (q) => q.scenes[0].places[0].click.push({ kind: "learn", fact: "nonesuch" }), "Unknown fact 'nonesuch'");
caught("a condition on an unknown fact", (q) => q.scenes[0].places[3].when.terms.push({ kind: "knows", fact: "nonesuch2", is: true }), "Unknown fact 'nonesuch2'");
caught("a Read step for an unknown document", (q) => q.scenes[0].places[0].click.push({ kind: "read", document: "nodoc" }), "Unknown document 'nodoc'");
caught("a deduction of one fact", (q) => { q.knowledge.deductions[0].from = ["moved_noon"]; }, "needs two facts or more");
caught("two deductions of the same facts", (q) => q.knowledge.deductions.push(Object.assign(K.newDeduction("again"), { from: ["hale_key", "moved_noon"], text: "Again." })), "link the same facts");
caught("a spot teaching an unknown fact", (q) => { q.documents[0].pages[0].spots[0].learn = ["nofact"]; }, "teaches an unknown fact 'nofact'");
caught("a spot with no area", (q) => { q.documents[0].pages[0].spots[0].rect = [0, 0, 0, 10]; }, "has no area");
caught("a fact never learned", (q) => q.knowledge.facts.push(Object.assign(K.newFact("orphan"), { text: "Never learned." })), "The fact orphan is never learned");
caught("a document never opened", (q) => q.documents.push(Object.assign(K.newDocument("unread"), { title: "Unread" })), "The document unread is never opened");
caught("deductions with no notebook", (q) => { q.knowledge.notebook = false; }, "no notebook");
caught("a page that shows nothing", (q) => q.documents[0].pages.push(K.newPage()), "shows nothing");
caught("an item reading an unknown document", (q) => { q.items[1].read = "nodoc2"; }, "reads an unknown document 'nodoc2'");
caught("a truth with no culprit", null, "names no culprit", (b) => { b.links = b.links.filter((l) => l.label !== "culprit"); });
caught("a needed clue found nowhere", null, "finds it nowhere", (b) => { b.cards.find((c) => c.id === "c_noon").found = []; });
caught("a suspect with neither a red herring nor an alibi", null, "neither a red herring nor an alibi", (b) => { b.links = b.links.filter((l) => l.to !== "rh_penn"); });
caught("a card found where the game has nothing", null, "which the game does not have", (b) => { b.cards.find((c) => c.id === "c_key").found = [{ kind: "reply", ref: "hale/hello/9" }]; });
caught("a clue only found after it is needed", null, "only found after it is needed", (b) => { b.cards.find((c) => c.id === "truth").needed_at = { kind: "scene", ref: "office" }; });
caught("a culprit with no motive", null, "has no motive", (b) => { b.links = b.links.filter((l) => l.to !== "m_hale"); });
caught("a link to a card not on the board", null, "not on the board", (b) => { b.links.push({ from: "hale", to: "ghost", label: "" }); });

// ── the progression chart ───────────────────────────────────────────────────
const g = Progress.graph(p, files);
Progress.layout(g);
const box = (id) => g.boxes.find((b) => b.id === id);
ok(box("document:memo") && box("document:memo").reached, "the document is a box, reached from the memo's place");
ok(box("deduction:cabinet") && box("deduction:cabinet").reached, "the deduction is a box, reached once its facts can be known");
ok(g.edges.some((e) => e.from === "deduction:cabinet" && e.kind === "unlocks" && e.fact === "ledger_cabinet"), "the deduction unlocks what reads its conclusion");
ok(g.edges.some((e) => e.from === "document:memo" && e.kind === "unlocks" && e.fact === "moved_noon"), "the document's spot teaches a fact a deduction reads");
ok(["clue:c_noon", "clue:c_key", "clue:c_cabinet"].every((id) => box(id) && box(id).reached), "the board's clues are boxes in the chart, each reached");
ok(g.edges.some((e) => e.from === "clue:c_cabinet" && e.kind === "unlocks"), "a clue the solution needs points on to where it is needed");
ok(!g.problems.some((x) => /never reached/.test(x.text)), "nothing in the chart is unreached", g.problems.map((x) => x.text).join("; "));

// ── the writer's view, and a play-through's order ───────────────────────────
const board = B.read(files);
const html = B.writersView(board, p, B.check(board, B.projectContext(p, files)));
for (const s of ["<h2>The truth</h2>", "Mr. Hale hid the ledger", "<h2>Suspects</h2>", "Red herrings", "<h2>Knowledge</h2>", "<h3>Deductions</h3>", "<h2>Documents</h2>", "The ledger was moved to safekeeping", "The board's checks found nothing."]) {
    ok(html.includes(s), "the writer's view holds " + s.replace(/<[^>]+>/g, ""));
}
const log = ["> test names", "scene office", "place office/cabinet", "reply hale/hello/2", "fact moved_noon", "> click place:memo",
    "  | scene: office", "  | learned: moved_noon (document:memo/1)", "  | replied: hale/hello/2", "  | learned: hale_key (reply:hale/hello/2)",
    "  | click: office/cabinet", "  | deduced: cabinet", "  | won: The ledger is found."].join("\n");
const play = B.readPlayThrough(log);
ok(play.rank("document:memo") === 2 && play.rank("reply:hale/hello/2") === 3 && play.rank("place:office/cabinet") === 5 && play.rank("win") === 7, "a play-through's log read as an order");
const late = clone(board);
late.cards.find((c) => c.id === "truth").needed_at = { kind: "reply", ref: "hale/hello/2" };
const lateCheck = B.check(B.normalize(late), { order: "play-through", rank: play.rank, exists: play.exists });
ok(lateCheck.some((x) => x.level === "error" && /only found after it is needed/.test(x.text)), "a clue found after it is needed, in a play-through's order");

// ── played in krolneo ───────────────────────────────────────────────────────
if (krolneo && fonts && out) {
    const game = path.join(out, "case-file");
    fs.mkdirSync(path.join(game, "tests"), { recursive: true });
    const gen = F.generated(p);
    for (const [name, text] of Object.entries(gen)) fs.writeFileSync(path.join(game, name), text);
    fs.writeFileSync(path.join(game, B.FILE), boardBytes);
    fs.copyFileSync(path.join(dir, "tests", "walkthrough.txt"), path.join(game, "tests", "walkthrough.txt"));
    const run = spawnSync(krolneo, [game, "--script", path.join(game, "tests", "walkthrough.txt"), "--fonts", fonts, "--shots", out, "--saves", path.join(out, "saves")]
        .concat(runtime ? ["--runtime", runtime] : []), { encoding: "utf8", maxBuffer: 1 << 26 });
    fs.writeFileSync(path.join(out, "case-file.log"), (run.stdout || "") + (run.stderr || ""));
    ok(run.status === 0, "the sample plays to its win in krolneo", "see " + path.join(out, "case-file.log"));
    const cb = spawnSync(process.execPath, [path.join(__dirname, "clue-board.js"), krolneo, fonts, game, "--out", path.join(out, "board")].concat(runtime ? ["--runtime", runtime] : []), { encoding: "utf8" });
    ok(cb.status === 0, "the sample's clue board holds against its play-through", (cb.stdout || "") + (cb.stderr || ""));
}
console.log(failed ? failed + " failed" : "all held");
process.exit(failed ? 1 : 0);
