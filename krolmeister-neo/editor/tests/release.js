// Part of the Krolmeister Project (2019-2026).
// The release side of the editor under Node: credits, achievements and the Award achievement step as the manifest
// and the Lua have them, their checks, versions released with the renames and removals since (the upgrade table),
// and the exports made without a browser (a game's own web site, the Windows program's icon and version, the store
// text and the achievements table).
//     node tests/release.js [KROLNEO FONTS OUT [--runtime DIR] [--exe WINDOWS_PLAYER]]
// With KROLNEO, the sample game is played across versions: version 1.0.0 saved partway (an achievement earned), then
// 1.1.0 (a flag and an item renamed in the editor, so the upgrade carries them over) loads that save and goes on, and
// 1.0.0 refuses a save of 1.1.0. With --exe, the Windows program is made from that player and read back.
"use strict";
const fs = require("fs");
const path = require("path");
const { spawnSync } = require("child_process");
globalThis.NeoLua = require("../js/lua.js");
globalThis.NeoKit = require("../js/kit.js");
require("../js/kit-schema.js");
globalThis.NeoKitPanel = require("../js/kitpanel.js");
const F = globalThis.NeoFormat = require("../js/format.js");
const Z = globalThis.NeoZip = require("../js/zip.js");
const E = globalThis.NeoExport = require("../js/export.js");
const R = require("../js/release.js");

const args = process.argv.slice(2);
const opt = (name) => { const i = args.indexOf(name); return i >= 0 ? args[i + 1] : null; };
const [KROLNEO, FONTS, OUT] = args.filter((a, i) => !a.startsWith("--") && !(i > 0 && args[i - 1].startsWith("--")));
const RUNTIME = opt("--runtime"), EXE = opt("--exe");
let failed = 0;
function ok(cond, what) { console.log((cond ? "ok   " : "FAIL ") + what); if (!cond) failed++; }

function readTree(dir, base) {
    const out = {};
    for (const name of fs.readdirSync(dir)) {
        const full = path.join(dir, name);
        const rel = base ? base + "/" + name : name;
        if (fs.statSync(full).isDirectory()) Object.assign(out, readTree(full, rel));
        else out[rel] = new Uint8Array(fs.readFileSync(full));
    }
    return out;
}
const sample = path.join(__dirname, "..", "samples", "three-rooms");
const files = readTree(sample, "");
const fresh = () => F.normalize(JSON.parse(F.text(files[F.PROJECT_FILE])));

// ── the model, the manifest and the Lua ─────────────────────────────────────
let p = fresh();
ok(p.credits && Array.isArray(p.credits.sections) && Array.isArray(p.achievements) && p.release, "a project has credits, achievements and a release once read");
ok(p.flags.every((f) => f.key) && p.items.every((x) => x.key) && p.scenes.every((x) => x.key), "every tracked record has a key of its own");
const keys = [].concat(...R.TRACKED.map(([list]) => p[list].map((x) => x.key)));
ok(new Set(keys).size === keys.length, "the keys are all different");
const again = F.normalize(JSON.parse(JSON.stringify(p)));
ok(JSON.stringify(again.flags.map((f) => f.key)) === JSON.stringify(p.flags.map((f) => f.key)), "the keys stay as they are when the project is read again");

p.credits.on = true;
p.credits.sections = [{ title: "Story", kind: "", picture: "", lines: [{ role: "Writer", names: "A. Writer\nB. Writer", note: "" }, { role: "", names: "With thanks to all", note: "" }] },
    { title: "Music", kind: "music", picture: "", lines: [{ role: "Hall theme", names: "C. Composer", note: "CC BY 4.0" }] }];
p.credits.style = "pages";
p.achievements = [
    Object.assign(R.newAchievement("first_door"), { name: "Through the door", how: "condition", when: { any: false, terms: [{ kind: "flag", name: "study_open", is: true }] } }),
    Object.assign(R.newAchievement("safe_cracker"), { name: "Safe cracker", description: "Open the safe.", how: "step", hidden: true }),
    Object.assign(R.newAchievement("winner"), { name: "The end", how: "win" }),
];
const safe = p.puzzles.find((z) => z.id === "safe");
safe.on_solve.push({ kind: "award", achievement: "safe_cracker" });
let m = F.compileManifest(p);
ok(m.credits && m.credits.style === "pages" && m.credits.sections.length === 2, "the credits are in the manifest");
ok(JSON.stringify(m.credits.sections[0].lines[0]) === JSON.stringify({ role: "Writer", names: ["A. Writer", "B. Writer"] }), "a role's names, one a line, become its list of names");
ok(m.credits.sections[0].lines[1] === "With thanks to all", "a row of one name and no role is a plain line");
ok(m.credits.sections[1].kind === "music" && m.credits.sections[1].lines[0].note === "CC BY 4.0", "a music row keeps its piece, its maker and its note");
ok(m.achievements.length === 3 && m.achievements[1].hidden === true && m.achievements[2].win === true, "the achievements are in the manifest, hidden and won ones marked");
let lua = F.compileLua(p);
ok(/neo\.achievement\("first_door", \{ when = function\(\) return \(neo\.flag\["study_open"\]/.test(lua), "a condition achievement's condition is in the Lua");
ok(lua.includes('neo.award("safe_cracker")'), "the Award achievement step is in the Lua");
ok(!NeoLua.check(lua).length, "the Lua reads cleanly");
let problems = F.validate(p, files);
ok(!problems.some((x) => x.level === "error"), "the changed sample has no errors");
const trialManifest = F.compileManifest(p, { puzzle: "safe" });
ok(!trialManifest.credits && !trialManifest.achievements, "a trial package leaves the credits and achievements out");

// Checks.
const broken = JSON.parse(JSON.stringify(p));
broken.achievements.push(Object.assign(R.newAchievement("first_door"), { name: "again" }));
broken.achievements.push(Object.assign(R.newAchievement("never"), { name: "Never", how: "step" }));
broken.achievements.push(Object.assign(R.newAchievement("count"), { name: "Count", how: "count", count_var: "" }));
broken.puzzles[0].on_solve.push({ kind: "award", achievement: "missing" });
broken.credits.music = "sounds/none.ogg";
broken.release.app.id = "not an id";
const bp = F.validate(F.normalize(broken), files).map((x) => x.level + ": " + x.text);
for (const [want, what] of [[/error: Two achievements have the id 'first_door'/, "a duplicate achievement id"], [/warning: Achievement never is never awarded/, "an achievement never awarded"],
    [/error: Achievement count counts no variable/, "a counted achievement with no variable"], [/error: An Award achievement step names 'missing'/, "a step awarding a missing achievement"],
    [/error: The credits' music sounds\/none.ogg is missing/, "missing credits music"], [/error: The app id 'not an id'/, "a bad app id"]]) {
    ok(bp.some((t) => want.test(t)), "the checks catch " + what);
}

// ── versions: released, renamed, removed ─────────────────────────────────────
ok(R.pendingStep(p) === null && R.changesSince(p).length === 0, "nothing to carry over before a release");
p.journal.push({ id: "old_note", text: "A note that a later version leaves out." });
R.giveKeys(p);
R.markReleased(p, "2026-11-27");
ok(p.release.released.length === 1 && p.release.released[0].version === "1.0.0", "1.0.0 is marked as released");
let threw = false;
try { R.markReleased(p); } catch (e) { threw = /not after/.test(e.message); }
ok(threw, "the same version cannot be released twice");
// (In the editor: the flag renamed on the Flags page and its uses changed, an item renamed by its id field, a
// variable added and removed again, a journal entry removed.)
function renameFlag(proj, from, to) {
    proj.flags.find((f) => f.name === from).name = to;
    F.walk(proj, (st) => { for (const s of st || []) if (s.kind === "flag" && s.name === from) s.name = to; },
        (c) => { for (const t of c.terms) if (t.kind === "flag" && t.name === from) t.name = to; });
}
function renameItem(proj, from, to) {
    proj.items.find((x) => x.id === from).id = to;
    const visit = (o) => {
        if (Array.isArray(o)) { o.forEach(visit); return; }
        if (!o || typeof o !== "object") return;
        for (const k of Object.keys(o)) { if ((k === "item" || k === "with") && o[k] === from) o[k] = to; else if (o[k] && typeof o[k] === "object") visit(o[k]); }
    };
    visit(proj);
}
const v2 = F.normalize(JSON.parse(JSON.stringify(p)));
renameFlag(v2, "study_open", "study_unlocked");
renameItem(v2, "key", "brass_key");
const gone = v2.journal.splice(v2.journal.findIndex((j) => j.id === "old_note"), 1)[0].id;
ok(R.pendingStep(v2) === null, "no upgrade until the version is raised");
v2.game.version = "1.1.0";
const changes = R.changesSince(v2);
ok(changes.some((c) => c.list === "flags" && c.from === "study_open" && c.to === "study_unlocked"), "the flag's rename is tracked");
ok(changes.some((c) => c.list === "items" && c.from === "key" && c.to === "brass_key"), "the item's rename is tracked");
if (gone) ok(changes.some((c) => c.list === "journal" && c.from === gone && c.to === null), "the journal entry's removal is tracked");
v2.release.pending.set.push({ kind: "vars", name: "visits", value: "0" });
let step = R.pendingStep(v2);
ok(step && step.to === "1.1.0" && step.rename.flags.study_open === "study_unlocked" && step.rename.items.key === "brass_key", "the upgrade renames them for saves before 1.1.0");
ok(step.set.vars.visits === 0, "a value an older save does not have is set, typed");
const m2 = F.compileManifest(v2);
ok(Array.isArray(m2.upgrades) && m2.upgrades.length === 1 && m2.upgrades[0].to === "1.1.0", "the manifest carries the upgrade table");
const v2problems = F.validate(v2, files);
ok(!v2problems.some((x) => x.level === "error"), "version 1.1.0 has no errors" + v2problems.filter((x) => x.level === "error").map((x) => " [" + x.text + "]").join(""));

// ── exports without a browser ───────────────────────────────────────────────
const info = E.appInfo(m2);
ok(info.id === "net.krolmeister.game.three_rooms" && info.code === 1001000 && info.file === "Three Rooms", "the app's id, version code and file name come from the game");
ok(E.goodAppId("com.maker.game") && !E.goodAppId("game") && !E.goodAppId("com.1maker.game"), "app ids are checked");
const shell = path.join(__dirname, "..", "..", "..", "krolmeister-emu", "platforms", "web", "shell");
const player = { "index.html": new Uint8Array(fs.readFileSync(path.join(shell, "index.html"))), "page.js": new Uint8Array([1]), "krolweb.wasm": new Uint8Array([2]), "player-files.json": new Uint8Array([3]) };
const site = E.siteMembers(player, new Uint8Array([9]), m2, { "favicon.png": new Uint8Array([4]) });
const page = new TextDecoder().decode(site[0][1]);
ok(site[0][0] === "index.html" && page.includes("<title>Three Rooms</title>") && page.includes('<meta name="krol-game" content="three-rooms.krolpkg">'), "the site's page is the game's own, naming its package");
ok(site.some(([n]) => n === "three-rooms.krolpkg") && site.some(([n]) => n === "manifest.webmanifest") && !site.some(([n]) => n === "player-files.json"), "the site holds the package and its web manifest, not the player's list");
const listOf = (o) => new TextEncoder().encode(JSON.stringify(o));
const sitePlayer = { "index.html": new Uint8Array([1]), "krolweb.wasm": new Uint8Array([2]), "player-files.json": listOf({ flavor: "mono", neo: "neo/" }),
    "neo/index.html": new Uint8Array([5]), "neo/krolweb.wasm": new Uint8Array([6]), "neo/player-files.json": listOf({ flavor: "neo" }) };
const taken = E.neoPlayer(sitePlayer);
ok(taken["krolweb.wasm"][0] === 6 && taken["index.html"][0] === 5 && !taken["neo/index.html"], "the web site's player gives its NEO player for a game's own site");
let refused = false;
try { E.neoPlayer({ "player-files.json": listOf({ flavor: "mono" }) }); } catch (e) { refused = true; }
ok(refused, "a player with no NEO player in it is refused for a game's own site");
const meta = E.metadataText(m2);
ok(/Title: Three Rooms/.test(meta) && /Version: 1\.1\.0 \(version code 1001000\)/.test(meta), "the metadata text");
const table = E.achievementsTable(m2);
ok(table.rows.length === 3 && table.csv.split("\n")[0].startsWith("order,id,name") && table.csv.includes("safe_cracker"), "the achievements table, as JSON and CSV");
ok(/neo_export\.py android "?build\/three-rooms\.krolpkg"? --out build\/android --signing my\.properties/.test(E.toolCommand("android", "build/three-rooms.krolpkg", { out: "build/android", keystore: "my.properties" })), "the Android command names the developer's signing file");
// (The tool's table of store icons is the same as the editor's.)
const tool = fs.readFileSync(path.join(__dirname, "..", "..", "..", "krolmeister-engine", "tools", "neo_export.py"), "utf8");
const toolSizes = [...tool.matchAll(/\("([a-z\-]+\/[a-z0-9\-x]+\.png)", (\d+), (\d+)/g)].map((x) => x[1] + " " + x[2] + "x" + x[3]);
ok(JSON.stringify(toolSizes) === JSON.stringify(E.STORE_ICONS.map((x) => x.file + " " + x.w + "x" + x.h)), "neo_export.py makes the same store icons as the editor");

if (EXE) {
    const exe = new Uint8Array(fs.readFileSync(EXE));
    const png = new Uint8Array(fs.readFileSync(path.join(sample, "icon.png")));
    const made = E.windowsMembers(exe, new Uint8Array([9]), m2, E.WINDOWS_ICON_SIZES.map((size) => ({ size, png })));
    ok(made[0][0] === "Three Rooms/Three Rooms.exe" && made[1][0] === "Three Rooms/Three Rooms.krolpkg", "the Windows program and its package, named for the game");
    const tree = E.peResources(made[0][1]);
    const types = tree.map((t) => t.key);
    ok(types.includes(3) && types.includes(14) && types.includes(16), "the program has icons, an icon group and a version");
    const before = E.peResources(exe).filter((t) => t.key !== 3 && t.key !== 14 && t.key !== 16);
    ok(before.every((t) => JSON.stringify(tree.find((x) => x.key === t.key).items.map((i) => i.key)) === JSON.stringify(t.items.map((i) => i.key))), "every resource it had is still there");
    if (OUT) { fs.mkdirSync(OUT, { recursive: true }); fs.writeFileSync(path.join(OUT, "Three Rooms.exe"), made[0][1]); }
}

// ── across versions in krolneo ──────────────────────────────────────────────
function writeGame(proj, dir) {
    fs.mkdirSync(dir, { recursive: true });
    const bytes = Z.write(F.packageMembers(proj, files));
    const pkg = path.join(dir, proj.game.id + "-" + proj.game.version + ".krolpkg");
    fs.writeFileSync(pkg, bytes);
    return pkg;
}
function play(pkg, script, saves, name) {
    const file = path.join(OUT, name + ".txt");
    fs.writeFileSync(file, script.join("\n") + "\n");
    const a = [pkg, "--script", file, "--fonts", FONTS, "--saves", saves, "--shots", OUT];
    if (RUNTIME) a.push("--runtime", RUNTIME);
    const r = spawnSync(KROLNEO, a, { encoding: "utf8", maxBuffer: 1 << 26 });
    fs.writeFileSync(path.join(OUT, name + ".log"), (r.stdout || "") + (r.stderr || ""));
    return { code: r.status, log: (r.stdout || "") + (r.stderr || "") };
}
if (KROLNEO) {
    fs.mkdirSync(OUT, { recursive: true });
    const saves = path.join(OUT, "saves");
    const pkg1 = writeGame(p, OUT), pkg2 = writeGame(v2, OUT);
    const toStudy = fs.readFileSync(path.join(sample, "tests", "walkthrough.txt"), "utf8").split(/\r?\n/);
    const upTo = toStudy.findIndex((l) => /expect flag study_open true/.test(l));
    const first = play(pkg1, toStudy.slice(0, upTo + 1).concat(["skip", "click button:menu", "click menu:save", "click slot:1", "skip"]), saves, "v1-save");
    ok(first.code === 0, "1.0.0 plays to the study door and saves");
    ok(/achievement: first_door/.test(first.log), "an achievement is earned as its condition holds");
    const second = play(pkg2, ["wait 300", "click button:menu", "click menu:load", "click slot:1", "skip", "expect flag study_unlocked true", "expect flag study_open nil",
        "expect item brass_key", "expect noitem key", "expect var visits 0", "click button:menu", "click menu:save", "click slot:2", "skip", "click button:menu", "click menu:achievements",
        "expect target achievement:first_door", "click achievements:close", "click menu:resume"], saves, "v2-load");
    ok(second.code === 0, "1.1.0 loads the save of 1.0.0, its flag and item renamed by the upgrade");
    ok(/save upgraded: 1\.0\.0 -> 1\.1\.0/.test(second.log), "the save is said to be upgraded");
    ok(!/achievement: first_door/.test(second.log), "an achievement earned before is kept: not earned again");
    const third = play(pkg1, ["wait 300", "click button:menu", "click menu:load", "click slot:2", "expect target notice:ok", "click notice:ok", "expect flag study_open nil"], saves, "v1-refuses");
    ok(third.code === 0 && /could not load: slot 2: This game was saved with version 1\.1\.0, which is newer than this one \(1\.0\.0\)/.test(third.log), "1.0.0 refuses a save of 1.1.0, and says so");
    const rest = toStudy.slice(upTo + 1).map((l) => l.replace("study_open", "study_unlocked").replace("item:key", "item:brass_key").replace("expect item key", "expect item brass_key"));
    const win = play(pkg2, ["wait 300", "click button:menu", "click menu:load", "click slot:1", "skip"].concat(rest.filter((l) => !/^state$/.test(l)),
        ["expect target credits:next", "click credits:next", "expect target credits:close", "click credits:close", "expect target ending:play_again", "click ending:credits", "expect target credits:next", "key 27", "expect target ending:play_again"]), saves, "v2-win");
    ok(win.code === 0, "1.1.0 goes on from the carried-over save to the win, its credits paged after the ending and again from the ending box");
    ok(/achievement: safe_cracker/.test(win.log) && /achievement: winner/.test(win.log), "the step and the win award theirs");
}

console.log(failed ? failed + " FAILED" : "all held");
process.exit(failed ? 1 : 0);
