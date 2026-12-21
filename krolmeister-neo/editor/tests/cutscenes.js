// Part of the Krolmeister Project (2019-2026).
// Cutscenes and schedules in the editor, checked without a browser, over every game that has them: the editor's
// samples, the demos and the engine's test game (a hand-written game's manifest read in as the editor opens it). Each
// is compiled and checked; each check is caught on a broken copy; the easings and paths keep their ends; and, with
// KROLNEO and FONTS, what every cutscene shows at times across it (the camera, each element, each place, each fade)
// and where everyone with a schedule is, every few minutes of every day, are asked of the real runtime and compared
// with the editor's own answers (js/cutscenes.js, js/schedules.js), so the preview and the grid show what the
// player will see.
//
//   node tests/cutscenes.js [KROLNEO FONTS [--runtime DIR]]
"use strict";
const fs = require("fs");
const path = require("path");
const { execFileSync } = require("child_process");
globalThis.NeoLua = require("../js/lua.js");
globalThis.NeoKit = require("../js/kit.js");
require("../js/kit-schema.js");
globalThis.NeoKitPanel = require("../js/kitpanel.js");
const F = require("../js/format.js");
globalThis.NeoTheme = require("../js/theme.js");
require("../js/look.js");
const C = globalThis.NeoCutscenes, S = globalThis.NeoSchedules;

const args = process.argv.slice(2);
const ri = args.indexOf("--runtime");
const runtime = ri >= 0 ? args.splice(ri, 2)[1] : null;
const [krolneo, fonts] = args;
let failed = 0;
const ok = (cond, what, detail) => { console.log((cond ? "ok   " : "FAIL ") + what + (cond || !detail ? "" : ": " + detail)); if (!cond) failed++; };
const clone = (x) => JSON.parse(JSON.stringify(x));
const repo = path.join(__dirname, "..", "..", "..");

function readTree(dir, base) {
    const out = {};
    for (const name of fs.readdirSync(dir)) {
        if (name === "__pycache__" || name === "tests") continue;
        const full = path.join(dir, name);
        const rel = base ? base + "/" + name : name;
        if (fs.statSync(full).isDirectory()) Object.assign(out, readTree(full, rel));
        else out[rel] = new Uint8Array(fs.readFileSync(full));
    }
    return out;
}
// A PNG's size from its header.
const pngSize = (bytes) => (bytes && bytes.length > 24 ? [(bytes[16] << 24 | bytes[17] << 16 | bytes[18] << 8 | bytes[19]) >>> 0, (bytes[20] << 24 | bytes[21] << 16 | bytes[22] << 8 | bytes[23]) >>> 0] : null);

// Every game with cutscenes or schedules: { name, dir (a game folder krolneo plays), project, files }.
const games = [];
function adopt(dir, name) {
    const files = readTree(dir, "");
    const m = JSON.parse(F.text(files["manifest.json"]));
    if (!m.cutscenes && !m.schedules) return;
    const p = F.newProject(m.title);
    p.scenes = [];
    if (m.clock) p.game.clock = Object.assign(p.game.clock, m.clock, { on: true });
    if (Array.isArray(m.scene)) p.game.scene = m.scene;
    if (m.sprites) for (const [n, sp] of Object.entries(m.sprites)) p.game.sprites.push(Object.assign(NeoKit.newSprite(n), sp));
    for (const x of F.extensions) if (x.adopt) x.adopt(m, p);
    games.push({ name, dir, project: F.normalize(clone(p)), files, manifest: m, adopted: true });
}
const samples = path.join(__dirname, "..", "samples");
const out = path.join(require("os").tmpdir(), "neo-cutscenes-test-" + process.pid);
for (const name of fs.readdirSync(samples).sort()) {
    const dir = path.join(samples, name);
    if (!fs.existsSync(path.join(dir, F.PROJECT_FILE))) continue;
    const files = readTree(dir, "");
    const project = F.normalize(JSON.parse(F.text(files[F.PROJECT_FILE])));
    if (!project.cutscenes.length && !project.schedules.length) continue;
    // (Written out as a game folder for krolneo.)
    const folder = path.join(out, name);
    for (const [rel, data] of F.packageMembers(project, files)) {
        fs.mkdirSync(path.dirname(path.join(folder, rel)), { recursive: true });
        fs.writeFileSync(path.join(folder, rel), data);
    }
    games.push({ name, dir: folder, project, files, manifest: F.compileManifest(project) });
}
for (const d of ["larkmoor", "edelgrat", "northbound"]) adopt(path.join(repo, "krolmeister-neo", "demos", d), d);
adopt(path.join(repo, "krolmeister-engine", "tests", "neo-cutscenes"), "neo-cutscenes");
ok(games.some((g) => g.project.cutscenes.length) && games.some((g) => g.project.schedules.length), "games with cutscenes and schedules: " + games.map((g) => g.name).join(", "));

// ── each compiled and checked ───────────────────────────────────────────────
for (const g of games) {
    const p = g.project;
    const m = F.compileManifest(p);
    const lua = F.compileLua(p);
    const slips = NeoLua.check(lua);
    ok(slips.length === 0, g.name + ": the compiled script reads as Lua", slips.map((x) => x.line + ": " + x.text).join("; "));
    for (const cut of p.cutscenes) {
        const back = m.cutscenes && m.cutscenes[cut.id];
        ok(!!back && back.tracks.length === cut.tracks.length, g.name + ": cutscene " + cut.id + " is in the manifest with its " + cut.tracks.length + " tracks");
        if (g.adopted) ok(JSON.stringify(stripped(back)) === JSON.stringify(stripped(g.manifest.cutscenes[cut.id])), g.name + ": cutscene " + cut.id + " read in and written out unchanged");
    }
    for (const sc of p.schedules) ok(!!(m.schedules && m.schedules[sc.who]) && m.schedules[sc.who].slots.length === sc.slots.length, g.name + ": " + sc.who + "'s schedule is in the manifest");
    if (!g.adopted) {
        const bad = F.validate(p, g.files).filter((x) => x.level === "error" || (x.level === "warning" && /[Cc]utscene|[Ss]chedul|clash/.test(x.text)));
        ok(bad.length === 0, g.name + ": checks clean", bad.map((x) => x.text).join(" | "));
    } else {
        const own = [];
        for (const cut of p.cutscenes) for (const pr of C.problems(cut, { project: Object.assign({}, p, { scenes: [] }), files: g.files, lineIds: null, mentioned: new Set() })) if (pr.level === "error" && !/unknown (click place|layer|scene)/.test(pr.text)) own.push(pr.text);
        ok(own.length === 0, g.name + ": its cutscenes check clean", own.join(" | "));
    }
}
// (The manifest's cutscene without what the editor leaves out by default, its keys in order, its fields sorted.)
function stripped(d) {
    const sortKeys = (v) => (Array.isArray(v) ? v.map(sortKeys) : v && typeof v === "object" ? Object.fromEntries(Object.keys(v).sort().map((k) => [k, sortKeys(v[k])])) : v);
    const x = clone(d);
    for (const tr of x.tracks || []) {
        for (const k of Object.keys(tr)) if (C.runtimeSame(tr.kind, k, tr[k])) delete tr[k];
        for (const k of tr.keys || []) { if (k.ease === "linear") delete k.ease; }
        tr.keys = (tr.keys || []).slice().sort((a, b) => a.at - b.at);
    }
    return sortKeys(x);
}

// ── each check caught on a broken copy ──────────────────────────────────────
const base = games.find((g) => !g.adopted && g.project.cutscenes.length) || games[0];
const caught = (what, change, needle) => {
    const q = F.normalize(clone(base.project));
    change(q);
    const found = F.validate(q, base.files).filter((x) => x.text.includes(needle));
    ok(found.length > 0, "caught: " + what, "no problem saying '" + needle + "'");
};
const firstCut = (q) => q.cutscenes[0];
caught("a missing picture", (q) => { const t = C.newTrack("picture", "ghost"); t.picture = "pictures/ghost.png"; t.keys.push(C.newKey(0)); firstCut(q).tracks.push(t); }, "ghost.png is missing");
caught("a missing sound", (q) => { const t = C.newTrack("sound", "boom"); t.keys.push(Object.assign(C.newKey(0), { sound: "sounds/boom.ogg" })); firstCut(q).tracks.push(t); }, "boom.ogg is missing");
caught("a caption with no words", (q) => { const t = C.newTrack("caption", "mute"); t.keys.push(C.newKey(0)); firstCut(q).tracks.push(t); }, "neither words nor a line");
caught("two keys at once", (q) => { const tr = firstCut(q).tracks.find((t) => C.isMoving(t.kind) && t.keys.length); const k = tr.keys[0]; tr.keys.push(Object.assign(clone(k), { at: k.at })); }, "are both at");
caught("a caption lasting past the next", (q) => { const t = C.newTrack("caption", "talky"); t.keys.push(Object.assign(C.newKey(0), { text: "A long line that takes its time to read through." }), Object.assign(C.newKey(500), { text: "Next." })); firstCut(q).tracks.push(t); }, "past the next key");
caught("an unknown click place", (q) => { const t = C.newTrack("place", "nowhere"); t.place = "hall/nowhere"; t.keys.push(C.newKey(0)); firstCut(q).tracks.push(t); }, "unknown click place");
caught("an unknown layer", (q) => { const t = C.newTrack("layer", "lamp"); t.layer = "no_such_layer"; t.keys.push(Object.assign(C.newKey(0), { does: "show" })); firstCut(q).tracks.push(t); }, "unknown layer");
caught("a Play cutscene step naming none", (q) => { q.game.on_start.push({ kind: "cutscene", cutscene: "nope" }); }, "Unknown cutscene 'nope'");
caught("a cutscene never played", (q) => { q.cutscenes.push(Object.assign(C.newCutscene("orphan"), { tracks: [] })); }, "orphan is never played");
{
    F.extend({ lineIds: () => ["known_line"] });
    caught("an unknown line id", (q) => { const t = C.newTrack("caption", "voiced"); t.keys.push(Object.assign(C.newKey(0), { line: "lost_line" })); firstCut(q).tracks.push(t); }, "unknown line 'lost_line'");
    F.extensions.pop();
}
const sbase = games.find((g) => !g.adopted && g.project.schedules.length);
if (sbase) {
    const sc = (what, change, needle) => {
        const q = F.normalize(clone(sbase.project));
        change(q);
        const found = F.validate(q, sbase.files).filter((x) => x.text.includes(needle));
        ok(found.length > 0, "caught: " + what, "no problem saying '" + needle + "'");
    };
    sc("two slots of one person at once", (q) => q.schedules[0].slots.push(Object.assign(S.newSlot(), clone(q.schedules[0].slots[q.schedules[0].slots.length - 1]), { when: F.newCondition() })), "Schedule clash");
    sc("two people in one place", (q) => { const a = q.schedules[0].slots.find((s) => s.spot); const o = S.newSchedule("twin"); o.slots.push(Object.assign(clone(a), { when: F.newCondition() })); q.schedules.push(o); }, "are both at");
    sc("an unknown scene", (q) => { q.schedules[0].slots[0].scene = "moon"; }, "unknown scene 'moon'");
    sc("a click place that is not theirs", (q) => { const s = q.schedules[0].slots.find((x) => x.spot); const sd = q.scenes.find((x) => x.id === s.scene); sd.places.concat(...sd.facings.map((f) => f.places)).find((x) => x.id === s.spot).who = "someone_else"; }, "is not theirs");
    sc("bad times", (q) => { q.schedules[0].slots[0].from = "9 o'clock"; q.schedules[0].slots[0].period = ""; }, "times are HH:MM");
    sc("an unknown part of the day", (q) => { q.schedules[0].slots[0].period = "teatime"; }, "unknown part of the day");
    sc("a waiting choice to no time", (q) => { q.waiting.choices.push({ label: "x", minutes: "", until: "" }); }, "waits no time");
}

// ── the numbers ─────────────────────────────────────────────────────────────
for (const e of C.EASINGS) ok(Math.abs(C.ease(e, 0)) < 1e-9 && Math.abs(C.ease(e, 1) - 1) < 1e-9, "the easing " + e + " runs from 0 to 1");
ok(Math.abs(C.ease([0.4, 0, 0.2, 1], 0.5) - 0.8) < 0.05, "a curve of one's own eases");
{
    const a = C.pathPoint(0, 0, [50, 80, 120, 10], 200, 0, 0), b = C.pathPoint(0, 0, [50, 80, 120, 10], 200, 0, 1), m = C.pathPoint(0, 0, [50, 80], 100, 0, 0.5, false);
    ok(a[0] === 0 && a[1] === 0 && b[0] === 200 && b[1] === 0 && Math.abs(m[0] - 50) < 1e-6 && Math.abs(m[1] - 80) < 1e-6, "paths begin and end at their keys and pass through their points");
}
{
    const p = F.newProject("rounds");
    const sc = S.newSchedule("guard");
    sc.slots.push(Object.assign(S.newSlot(), { from: "22:30", to: "22:00", every: 30, lasts: 4, offset: 4, scene: "aft" }), Object.assign(S.newSlot(), { from: "", to: "", scene: "stool" }));
    p.schedules.push(sc);
    ok(S.where(p, "guard", 1, "23:05") === "aft" && S.where(p, "guard", 1, "23:03") === "stool" && S.where(p, "guard", 1, "22:10") === "stool", "rounds hold only their minutes of each round");
}

// ── the runtime's answers ───────────────────────────────────────────────────
if (krolneo && fonts) {
    for (const g of games) {
        const p = g.project;
        const area = [Number(p.game.scene[0]) || 1280, Number(p.game.scene[1]) || 720];
        const sizeOf = (name) => {
            const sp = p.game.sprites.find((x) => x.name === name);
            if (sp) return [Number(sp.frame_w) || 1, Number(sp.frame_h) || 1];
            return pngSize(g.files[name]);
        };
        const asks = [];
        for (const cut of p.cutscenes) {
            const len = C.length(cut);
            const times = new Set([0, Math.round(len), Math.round(len) + 500]);
            for (let i = 1; i < 16; i++) times.add(Math.round(len * i / 16));
            for (const tr of cut.tracks) for (const k of tr.keys) { const at = Number(k.at) || 0; times.add(at); times.add(at + 1); if (at > 0) times.add(at - 1); }
            for (const t of [...times].sort((a, b) => a - b)) asks.push({ kind: "cut", cut, t, line: "test cutscene_state " + cut.id + " " + t });
        }
        for (const sc of p.schedules) {
            if (sc.slots.some((s) => S.conditional(s))) continue;
            for (const d of S.days(p)) for (let m = 0; m < 1440; m += 7) asks.push({ kind: "where", who: sc.who, d, m, line: "test where " + sc.who + " " + d + " " + S.time(m) });
        }
        if (!asks.length) continue;
        const script = path.join(out, g.name + "-asks.txt");
        fs.mkdirSync(out, { recursive: true });
        fs.writeFileSync(script, ["wait 100"].concat(asks.map((a) => a.line)).join("\n") + "\n");
        const argv = [g.dir, "--script", script, "--fonts", fonts, "--saves", path.join(out, g.name + "-saves")];
        if (runtime) argv.push("--runtime", runtime);
        let log = "";
        try { log = execFileSync(krolneo, argv, { encoding: "utf8", maxBuffer: 256 << 20 }); } catch (e) { log = String(e.stdout || ""); }
        // (Each answer: the lines after its command, up to the next.)
        const answers = new Map();
        let cur = null;
        for (const l of log.split(/\r?\n/)) {
            if (l.startsWith("> ")) { cur = l.slice(2); answers.set(cur, []); continue; }
            if (cur && !l.startsWith("  |")) answers.get(cur).push(l);
        }
        let cutBad = 0, cutAll = 0, whereBad = 0, whereAll = 0;
        const firstBad = [];
        for (const a of asks) {
            const got = (answers.get(a.line) || []).filter((l) => l.trim() !== "");
            if (a.kind === "cut") {
                cutAll++;
                const want = C.stateLines(C.state(a.cut, a.t, area, sizeOf, p.scenes.find((s) => s.id === p.game.start.scene)));
                const same = got.length >= want.length && want.every((w, i) => near(w, got[i]));
                if (!same) { cutBad++; if (firstBad.length < 3) firstBad.push(a.line + ": editor " + want.join(" / ") + " | runtime " + got.slice(0, want.length).join(" / ")); }
            } else {
                whereAll++;
                const want = S.where(p, a.who, a.d, S.time(a.m)) || "-";
                const runtimeScene = (got[0] || "").split(" ")[0];
                if (runtimeScene !== want) { whereBad++; if (firstBad.length < 3) firstBad.push(a.line + ": editor " + want + " | runtime " + got[0]); }
            }
        }
        if (cutAll) ok(cutBad === 0, g.name + ": every cutscene shows in the editor what the runtime shows (" + cutAll + " moments)", firstBad.join(" || "));
        if (whereAll) ok(whereBad === 0, g.name + ": the schedules view puts everyone where the runtime does (" + whereAll + " times)", firstBad.join(" || "));
    }
}
// (Two answer lines the same, numbers within a thousandth.)
function near(a, b) {
    if (a === b) return true;
    if (!b) return false;
    const x = a.split(" "), y = b.split(" ");
    if (x.length !== y.length) return false;
    return x.every((v, i) => v === y[i] || (Number.isFinite(Number(v)) && Number.isFinite(Number(y[i])) && Math.abs(Number(v) - Number(y[i])) <= 0.002));
}

console.log(failed ? failed + " failed" : "all held");
process.exit(failed ? 1 : 0);
