// Part of the Krolmeister Project (2019-2026).
// The authoring link, driven headless: the editor's own session code (js/authoring.js) talks the protocol to a game
// that krolneo (a build for tests, which has the authoring aids) plays, with krolneo's --serve standing in for the
// browser client's window. Over the sample project (or another), it checks:
//   - hello: the state as the game starts;
//   - the inspector's edits: a flag, a value, an item given and taken, the clock set, each in the history as the
//     editor's;
//   - jumps: every scene the progression reaches, started with its route's state (flags, items, tasks, visited), and
//     a start point kept in the project's authoring/ folder; and the same jump from the command line (krolneo
//     --author FILE);
//   - the history: the walkthrough played with the link on, every change with its cause, a flag set by a step named
//     with that step;
//   - breakpoints: on a flag set, a scene entered, a puzzle opened and solved, and a step (a Lua line breakpoint,
//     with the line's values); while paused no time passes and no click acts; stepping a frame and to the next
//     change; resuming;
//   - snapshots: taken, the game changed, put back to the same state; kept as files the package leaves out; put back
//     after the game changed, with what no longer fits said;
//   - hot reload: a changed line of text and a new place picked up without a restart, a removed scene that the game
//     is in asking for one, and a restart from the current state (a new game process, the snapshot put back);
//   - a watch of Lua, and the log and errors with the line and the step;
//   - with --demo PACKAGE (any NEO game, made by hand): hello, a jump to each of its scenes, a snapshot round trip,
//     pausing and stepping.
//
//     node tests/author-link.js KROLNEO FONTS OUT [--runtime DIR] [--project FOLDER] [--demo PACKAGE]...
"use strict";
const fs = require("fs");
const path = require("path");
const { spawn, spawnSync } = require("child_process");
globalThis.NeoLua = require("../js/lua.js");
globalThis.NeoKit = require("../js/kit.js");
require("../js/kit-schema.js");
globalThis.NeoKitPanel = require("../js/kitpanel.js");
const F = globalThis.NeoFormat = require("../js/format.js");
globalThis.NeoProgress = require("../js/progress.js");
const Z = require("../js/zip.js");
const AU = require("../js/authoring.js");

const args = process.argv.slice(2);
const opt = (name) => { const i = args.indexOf(name); return i >= 0 ? args[i + 1] : null; };
const all = (name) => args.flatMap((a, i) => (a === name ? [args[i + 1]] : []));
const [KROLNEO, FONTS, OUT] = args;
if (!KROLNEO || !FONTS || !OUT) { console.log("node tests/author-link.js KROLNEO FONTS OUT [--runtime DIR] [--project FOLDER] [--demo PACKAGE]..."); process.exit(2); }
const RUNTIME = opt("--runtime");
const PROJECT = path.resolve(opt("--project") || path.join(__dirname, "..", "samples", "three-rooms"));
fs.mkdirSync(OUT, { recursive: true });

let failed = 0;
function ok(cond, what) { console.log((cond ? "ok   " : "FAIL ") + what); if (!cond) failed++; return !!cond; }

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

// A game played by krolneo --serve: script lines and the link's commands, each answered before the next is sent.
class Game {
    constructor(pkg) {
        const a = [pkg, "--fonts", FONTS, "--serve"];
        if (RUNTIME) a.push("--runtime", RUNTIME);
        this.proc = spawn(KROLNEO, a, { stdio: ["pipe", "pipe", "pipe"] });
        this.buffer = "";
        this.lines = [];
        this.said = [];
        this.waiting = null;
        this.proc.stdout.on("data", (d) => this.data(d.toString("utf8")));
        this.proc.stderr.on("data", (d) => process.stdout.write("  krolneo: " + d));
        this.session = new AU.Session({ send: (m) => this.raw("author " + JSON.stringify(m)) });
        this.ready = new Promise((r) => { this.waiting = r; });
    }
    data(chunk) {
        this.buffer += chunk;
        let at;
        while ((at = this.buffer.indexOf("\n")) >= 0) {
            const line = this.buffer.slice(0, at).replace(/\r$/, "");
            this.buffer = this.buffer.slice(at + 1);
            if (line === "<<ready>>") {
                const w = this.waiting;
                this.waiting = null;
                const got = this.lines;
                this.lines = [];
                if (w) w(got);
            } else if (line.startsWith("author: ")) {
                this.session.receive({ type: "reply", reply: JSON.parse(line.slice(8)) });
            } else {
                if (line.startsWith("  | ")) this.said.push(line.slice(4));
                this.lines.push(line);
            }
        }
    }
    // One line to krolneo; its output lines once it is ready for the next.
    raw(line) {
        const done = new Promise((r) => { this.waiting = r; });
        this.proc.stdin.write(line + "\n");
        return done;
    }
    async run(line) {
        await this.ready;
        const out = await this.raw(line);
        if (out.some((l) => l.startsWith("FAILED"))) console.log(out.join("\n"));
        return out;
    }
    ask(cmd) { return this.ready.then(() => this.session.request(cmd)); }
    async poll() { return this.ask({ cmd: "poll", state: true }); }
    close() { this.proc.stdin.end(); }
}

function writePackage(project, files, name) {
    const pkg = path.join(OUT, name);
    fs.writeFileSync(pkg, Z.write(F.packageMembers(project, files)));
    return pkg;
}

(async () => {
    const files = readTree(PROJECT, "");
    const project = F.normalize(JSON.parse(F.text(files[F.PROJECT_FILE])));
    const pkg = writePackage(project, files, project.game.id + ".krolpkg");
    const map = AU.stepMap(project);
    ok(map.steps.length > 0 && map.steps.filter((s) => s.line).every((s) => s.lines.every((l) => map.at(l) === s)), "the map gives each compiled step's lines, and each line its step");
    const compiled = F.compileLua(project).split("\n");
    ok(map.lines === compiled.length, "the map's compile has the same lines as the game's own");
    ok(!F.packageMembers(project, Object.assign({}, files, { "authoring/snapshots/x.json": new Uint8Array([123, 125]) })).some(([p]) => p.startsWith("authoring/")), "the authoring folder is left out of the package");

    // ── the browser client's shell: its authoring parts, kept or left out ─────────
    const web = path.join(__dirname, "..", "..", "..", "krolmeister-emu", "platforms", "web");
    const shellOut = { player: path.join(OUT, "shell-player"), authoring: path.join(OUT, "shell-authoring") };
    const made = spawnSync("python", [path.join(web, "shell_files.py"), shellOut.player], { encoding: "utf8" }).status === 0 &&
        spawnSync("python", [path.join(web, "shell_files.py"), "--authoring", shellOut.authoring], { encoding: "utf8" }).status === 0;
    if (ok(made, "the shell's files written for players and for the authoring build (shell_files.py)")) {
        const marks = ["krol-author", "authorFrame", "krolweb_author", "authoring:begin"];
        const text = (dir) => fs.readdirSync(dir).map((n) => fs.readFileSync(path.join(dir, n), "utf8")).join("\n");
        const player = text(shellOut.player), authoring = text(shellOut.authoring);
        ok(!marks.some((m) => player.includes(m)) && !/author/i.test(player), "the players' shell holds nothing of the authoring link");
        ok(["krol-author", "authorFrame", "krolweb_author"].every((m) => authoring.includes(m)) && !authoring.includes("authoring:begin"), "the authoring shell holds the link, without its marks");
        // The worker of each, run with a stand-in engine: the authoring one passes the link's commands and reports on.
        const vm = require("vm");
        const runWorker = (dir) => {
            const posted = [], asked = [];
            const ctx = { postMessage: (m) => posted.push(m), performance: { now: () => Date.now() }, setInterval: () => 0, clearInterval: () => {}, console, atob };
            ctx.importScripts = () => {
                ctx.Module.cwrap = (name) => (name === "krolweb_author" ? (json) => { asked.push(JSON.parse(json)); return JSON.stringify({ ok: true, re: JSON.parse(json).id, events: JSON.parse(json).cmd === "poll" ? [{ ev: "log", text: "polled" }] : [] }); } : () => 0);
                ctx.Module.FS = { mkdir() {}, mount() {}, syncfs(_, cb) { cb(); } };
                ctx.Module.onRuntimeInitialized();
            };
            vm.createContext(ctx);
            vm.runInContext(fs.readFileSync(path.join(dir, "worker.js"), "utf8"), ctx);
            ctx.onmessage({ data: { type: "author", json: JSON.stringify({ cmd: "hello", id: 1 }) } });
            if (typeof ctx.authorFrame === "function") ctx.authorFrame();
            return { posted, asked, ctx };
        };
        const wa = runWorker(shellOut.authoring), wp = runWorker(shellOut.player);
        const replies = wa.posted.filter((m) => m.type === "author").map((m) => JSON.parse(m.reply));
        ok(wa.asked[0] && wa.asked[0].cmd === "hello" && replies[0] && replies[0].re === 1 && wa.asked.some((c) => c.cmd === "poll") && replies.some((r) => r.events.length),
            "the authoring worker hands the editor's command to the engine, and a frame's reports back");
        ok(wp.asked.length === 0 && !wp.posted.some((m) => m.type === "author") && typeof wp.ctx.authorFrame === "undefined", "the players' worker has no link: the command goes nowhere");
    }

    // ── hello and the inspector's edits ──────────────────────────────────────
    let g = new Game(pkg);
    const s = g.session;
    s.setProject(project);
    await g.run("wait 300");
    const hello = await s.start();
    const start = project.game.start;
    ok(hello.ok && hello.protocol === 1 && hello.state.scene === start.scene, "hello: the protocol and the state as the game starts (" + start.scene + ")");
    const flagName = "inspector_test", item = project.items[0] && project.items[0].id;
    await g.ask({ cmd: "set", what: "flag", name: flagName, value: true });
    await g.ask({ cmd: "set", what: "var", name: "count", value: 3 });
    if (item) await g.ask({ cmd: "give", item });
    await g.ask({ cmd: "clock", day: 2, time: "14:30" });
    let st = (await g.poll()).state;
    ok(st.flags[flagName] === true && st.vars.count === 3 && (!item || st.items.includes(item)) && st.clock.day === 2 && st.clock.time === "14:30", "the inspector's edits: a flag, a value, an item, the clock");
    const edits = s.history.filter((e) => e.cause === "the editor");
    ok(edits.some((e) => e.ev.key === "flag:" + flagName) && edits.some((e) => e.ev.key === "var:count") && edits.some((e) => e.ev.what === "clock"), "each edit is in the history, caused by the editor");
    if (item) { await g.ask({ cmd: "take", item }); st = (await g.poll()).state; ok(!st.items.includes(item), "an item taken back"); }
    const ev = await g.ask({ cmd: "eval", code: "neo.flag." + flagName + " and neo.var.count * 2" });
    ok(ev.ok && ev.value === 6, "a watch of Lua is worked out in the game (" + ev.value + ")");
    s.watch = [{ kind: "flag", name: flagName }, { kind: "var", name: "count" }, { kind: "lua", name: "neo.clock.time()" }];
    const wv = await s.watchValues();
    ok(wv[0].value === true && wv[1].value === 3 && wv[2].value === "14:30", "the watch list's values");

    // ── jumps: every scene the progression reaches, with its route's state ────
    const graph = NeoProgress.graph(project, files);
    const reached = project.scenes.filter((sc) => graph.boxes.find((b) => b.id === "scene:" + sc.id && b.reached));
    let jumpsHeld = 0;
    for (const sc of reached) {
        const route = AU.routeTo(project, files, sc.id);
        const r = await g.ask(AU.startCommand(route));
        const t = r.state || {};
        const flagsHold = Object.entries(route.set.flags).every(([k, v]) => t.flags[k] === v);
        const itemsHold = route.set.items.every((x) => t.items.includes(x));
        const tasksHold = route.set.tasks.every((x) => t.tasks.some((y) => y.id === x.id && y.done === x.done));
        if (ok(r.ok && t.scene === sc.id && flagsHold && itemsHold && tasksHold, "jump to " + sc.id + ": the scene, with its route's flags, items and tasks (" + route.boxes.length + " boxes on the way)")) jumpsHeld++;
    }
    ok(jumpsHeld === reached.length && reached.length > 0, "every scene the progression reaches can be jumped to");
    // (A jump's state lets the game go on as the route would: from the deepest scene, a place its route opened.)
    const deepest = reached.map((sc) => AU.routeTo(project, files, sc.id)).sort((a, b) => b.boxes.length - a.boxes.length)[0];
    await g.ask(AU.startCommand(deepest));
    await g.run("wait 200");
    st = (await g.poll()).state;
    ok(st.scene === deepest.scene && st.visited[deepest.scene] >= 1, "the jump enters its scene as a player would (" + deepest.scene + " entered)");

    // A start point kept in the project, with values set over the route's.
    const starts = [{ name: "study, key used, with the hint heard", scene: deepest.scene, over: { flags: { heard_code_hint: true }, clock: { day: 1, time: "10:15" } }, note: "the test's" }];
    const withStarts = Object.assign({}, files, { [AU.STARTS]: new TextEncoder().encode(AU.startsText(starts)) });
    const back = AU.readStarts(withStarts);
    ok(back.length === 1 && back[0].name === starts[0].name, "start points are kept in " + AU.STARTS);
    const sp = back[0];
    const r2 = await g.ask(AU.startCommand(AU.routeTo(project, files, sp.scene, sp.facing), sp.over));
    ok(r2.ok && r2.state.scene === sp.scene && r2.state.flags.heard_code_hint === true && r2.state.clock.time === "10:15", "a named start point: its scene, the route's state and its own values");
    // The same jump from the command line.
    const startFile = path.join(OUT, "start-point.jsonl");
    fs.writeFileSync(startFile, JSON.stringify({ cmd: "hello" }) + "\n" + JSON.stringify(AU.startCommand(AU.routeTo(project, files, sp.scene), sp.over)) + "\n");
    const scriptFile = path.join(OUT, "start-point.txt");
    fs.writeFileSync(scriptFile, "wait 200\nexpect scene " + sp.scene + "\nexpect flag heard_code_hint true\n");
    const cli = spawnSync(KROLNEO, [pkg, "--fonts", FONTS, "--author", startFile, "--script", scriptFile].concat(RUNTIME ? ["--runtime", RUNTIME] : []), { encoding: "utf8" });
    ok(cli.status === 0 && /all checks held/.test(cli.stdout), "the same jump from the command line: krolneo --author FILE");
    // The project's own start points and snapshots, by name, from the command line (tests/author-start.js).
    for (const [how, name] of AU.readStarts(files).map((x) => ["--start", x.name]).concat(AU.readSnapshots(files).map((x) => ["--snapshot", x.name]))) {
        const made = spawnSync(process.execPath, [path.join(__dirname, "author-start.js"), PROJECT, how, name], { encoding: "utf8" });
        const scene = how === "--start" ? AU.readStarts(files).find((x) => x.name === name).scene : AU.readSnapshots(files).find((x) => x.name === name).values.scene;
        fs.writeFileSync(startFile, made.stdout);
        fs.writeFileSync(scriptFile, ["wait 100", "expect scene " + scene, ""].join("\n"));
        const run = spawnSync(KROLNEO, [pkg, "--fonts", FONTS, "--author", startFile, "--script", scriptFile].concat(RUNTIME ? ["--runtime", RUNTIME] : []), { encoding: "utf8" });
        ok(made.status === 0 && run.status === 0 && /all checks held/.test(run.stdout), "the project's " + (how === "--start" ? "start point" : "snapshot") + " \"" + name + "\" from the command line (author-start.js, then krolneo --author)");
    }

    // ── the walkthrough with the link on: the history and breakpoints ─────────
    g.close();
    g = new Game(pkg);
    const w = g.session;
    w.setProject(project);
    await g.run("wait 300");
    await w.start();
    const walk = fs.existsSync(path.join(PROJECT, "tests", "walkthrough.txt")) ? fs.readFileSync(path.join(PROJECT, "tests", "walkthrough.txt"), "utf8").split(/\r?\n/) : [];
    const lines = walk.map((l) => l.replace(/#.*$/, "").trim()).filter(Boolean).filter((l) => !l.startsWith("expect") && l !== "state");
    // The first flag a step sets (in the walkthrough's order of play): a breakpoint on it, and on that step.
    const flagSteps = map.steps.filter((e) => e.kind === "flag" && e.line && e.step.name);
    const firstFlag = flagSteps.find((e) => e.where.kind === "scene") || flagSteps[0];
    const scenesLater = project.scenes.filter((sc) => sc.id !== start.scene).map((sc) => sc.id);
    const puzzle = project.puzzles[0] && project.puzzles[0].id;
    w.breaks = [
        { kind: "flag", name: firstFlag.step.name },
        { kind: "step", step: firstFlag.id },
        { kind: "scene", scene: scenesLater[0] },
        puzzle ? { kind: "puzzle_open", puzzle } : null,
        puzzle ? { kind: "puzzle_solved", puzzle } : null,
    ].filter(Boolean);
    await w.sendBreaks();
    const pauses = [];
    let hits = 0;
    w.on((what, data) => { if (what === "paused") pauses.push(data); if (what === "hit") hits++; });
    let checkedPause = false;
    for (const line of lines) {
        await g.run(line);
        await g.poll();
        while (w.paused) {
            const reason = w.paused;
            if (!checkedPause && reason.kind === "line") {
                // (Paused: no time passes, and a click acts on nothing.)
                checkedPause = true;
                const before = (await g.poll()).state;
                await g.run("wait 1000");
                await g.run("click 320 200");
                const after = (await g.poll()).state;
                ok(after.playtime === before.playtime && after.scene === before.scene && JSON.stringify(after.flags) === JSON.stringify(before.flags), "while paused no time passes and a click acts on nothing");
                await g.ask({ cmd: "step", frames: 1 });
                await g.run("wait 33");
                const stepped = (await g.poll()).state;
                ok(w.paused && w.paused.kind === "step" && stepped.playtime > after.playtime, "a step runs one frame and pauses again");
                await g.ask({ cmd: "step", to: "change" });
                for (let i = 0; i < 40 && !w.paused; i++) { await g.run("wait 100"); await g.poll(); }
                ok(w.paused && /stepped to|flag|scene/.test(w.paused.text), "a step to the next change pauses at it (" + (w.paused && w.paused.text) + ")");
            }
            await g.ask({ cmd: "resume" });
            await g.run("wait 33");
            await g.poll();
        }
    }
    const kinds = new Set(pauses.flatMap((p) => [p.kind].concat((p.also || []).map((x) => x.kind))));
    ok(kinds.has("line"), "a breakpoint on a step pauses at its line (" + firstFlag.label + ")");
    ok(kinds.has("flag") || pauses.some((p) => /stepped to: flag/.test(p.text)), "a breakpoint on a flag pauses as it is set (" + firstFlag.step.name + ")");
    ok(kinds.has("scene"), "a breakpoint on a scene pauses as it is entered (" + scenesLater[0] + ")");
    if (puzzle) ok(kinds.has("puzzle_open") && kinds.has("puzzle_solved"), "breakpoints on a puzzle opened and solved (" + puzzle + ")");
    const hit = w.hits.find((h) => h.line === firstFlag.line);
    ok(hits > 0 && hit && hit.source === "@game.lua" && hit.locals && Object.keys(hit.locals).length > 0, "the line's hit gives its values (" + (hit ? Object.keys(hit.locals).join(", ") : "") + ")");
    const changes = w.history.filter((e) => e.ev.ev === "change");
    ok(changes.length > 5 && changes.every((e) => e.cause), "every change in the history has a cause (" + changes.length + " changes)");
    const set = changes.find((e) => e.ev.key === "flag:" + firstFlag.step.name);
    ok(set && set.step === firstFlag.label && /click on|used with/.test(set.cause), "the flag's change names its step and the click that ran it (" + (set ? set.cause + "; " + set.step : "") + ")");
    ok(w.history.some((e) => e.kind === "scene") && w.history.some((e) => e.kind === "talk") && w.history.some((e) => e.kind === "reply") && w.history.some((e) => e.kind === "ending"), "the history holds scenes, conversations, replies and the ending");
    const won = (await g.poll()).state;
    ok(won.ending && won.ending.kind === "win", "the walkthrough still wins with the link on and its breakpoints");
    g.close();

    // ── snapshots ─────────────────────────────────────────────────────────────
    g = new Game(pkg);
    const n = g.session;
    n.setProject(project);
    await g.run("wait 300");
    await n.start();
    await g.ask(AU.startCommand(deepest));
    const before = (await g.poll()).state;
    const snapReply = await g.ask({ cmd: "snapshot" });
    const record = AU.snapshotRecord("at the deepest scene", snapReply, { scene: before.scene, facing: before.facing, flags: before.flags, vars: before.vars, items: before.items }, project, "2026-01-01T00:00:00Z");
    const snapPath = AU.snapshotPath(record.name);
    const projFiles = Object.assign({}, files, { [snapPath]: new TextEncoder().encode(JSON.stringify(record)) });
    ok(snapPath.startsWith(AU.SNAPSHOTS) && AU.readSnapshots(projFiles).some((x) => x.path === snapPath) && !F.packageMembers(project, projFiles).some(([p]) => p === snapPath), "a snapshot is kept in the project's " + AU.SNAPSHOTS + ", which the package leaves out");
    await g.ask({ cmd: "go", scene: start.scene });
    await g.ask({ cmd: "set", what: "flag", name: "after_snapshot", value: true });
    const restored = await g.ask({ cmd: "restore", state: AU.readSnapshots(projFiles).find((x) => x.path === snapPath).state });
    const now = (await g.poll()).state;
    ok(restored.ok && restored.restored && now.scene === before.scene && JSON.stringify(now.flags) === JSON.stringify(before.flags) && JSON.stringify(now.items) === JSON.stringify(before.items), "a snapshot put back: the same scene, flags and items");
    ok(AU.snapshotNotes(record, project).length === 0, "an unchanged game: nothing said about the snapshot");
    // The game changed: an item renamed and the snapshot's scene taken out.
    const changed = F.normalize(JSON.parse(JSON.stringify(project)));
    if (before.items.length) { const it = changed.items.find((x) => x.id === before.items[0]); if (it) it.id = it.id + "_renamed"; }
    const notes = AU.snapshotNotes(record, changed);
    ok(notes.some((t) => /has changed/.test(t)) && (!before.items.length || notes.some((t) => /item .* no longer/.test(t))), "a changed game: what no longer fits is said (" + notes.join("; ") + ")");

    // ── hot reload ────────────────────────────────────────────────────────────
    const edited = F.normalize(JSON.parse(JSON.stringify(project)));
    const sc = edited.scenes.find((x) => x.id === before.scene);
    const view = sc.facings.length ? sc.facings.find((f) => f.id === before.facing) || sc.facings[0] : sc;
    view.places.push(Object.assign(F.newPlace("hot_spot", [10, 10, 60, 60]), { label: "Hot spot", click: [{ kind: "say", text: "Picked up without a restart." }] }));
    const marks = AU.packageMarks(project, files);
    const rc = AU.reloadCommand(edited, files, null, marks);
    ok(Object.keys(rc.command.files).length === 1 && rc.command.files[F.MAIN_SCRIPT], "a reload sends only what changed (" + Object.keys(rc.command.files).join(", ") + ")");
    const rr = await g.ask(rc.command);
    ok(rr.ok && rr.picked_up === true && rr.restart.length === 0, "an added place: picked up without a restart");
    const targets = (await g.run("targets")).join(" ");
    await g.run("click place:hot_spot");
    ok(/place:hot_spot/.test(targets) && g.said.some((l) => /Picked up without a restart/.test(l)), "the new place is there and does what it says, in the same game");
    const still = (await g.poll()).state;
    ok(still.scene === before.scene && JSON.stringify(still.flags) === JSON.stringify(now.flags), "the game went on from where it was");
    // A scene the game is in, taken out: a restart is asked for, from the current state.
    const cut = F.normalize(JSON.parse(JSON.stringify(edited)));
    cut.scenes = cut.scenes.filter((x) => x.id !== before.scene);
    for (const x of cut.scenes) for (const v of [x].concat(x.facings)) for (const pl of v.places || []) pl.click = pl.click.filter((st2) => st2.scene !== before.scene);
    const rc2 = AU.reloadCommand(cut, files, null, rc.marks);
    const rr2 = await g.ask(rc2.command);
    ok(rr2.ok && rr2.picked_up === false && rr2.restart.some((t) => t.includes(before.scene)), "a removed scene the game is in: a restart is asked for (" + rr2.restart.join("; ") + ")");
    // Restart from the current state: the snapshot taken, a new game process with the new package, put back.
    const snap2 = await g.ask({ cmd: "snapshot" });
    g.close();
    const pkg2 = writePackage(edited, files, project.game.id + "-edited.krolpkg");
    g = new Game(pkg2);
    g.session.setProject(edited);
    await g.run("wait 300");
    await g.session.start();
    const re = await g.ask({ cmd: "restore", state: snap2.state });
    const after = (await g.poll()).state;
    ok(re.ok && re.restored && after.scene === still.scene && JSON.stringify(after.flags) === JSON.stringify(still.flags), "a restart from the current state: the new game, where the old one was");

    // ── errors: the line and the step ─────────────────────────────────────────
    const broken = F.normalize(JSON.parse(JSON.stringify(edited)));
    const bsc = broken.scenes.find((x) => x.id === before.scene);
    const bview = bsc.facings.length ? bsc.facings.find((f) => f.id === before.facing) || bsc.facings[0] : bsc;
    bview.places.find((x) => x.id === "hot_spot").click.push({ kind: "lua", code: "local nothing = nil\nnothing.field = 1" });
    g.session.setProject(broken);
    await g.ask(AU.reloadCommand(broken, files, null, AU.packageMarks(edited, files)).command);
    await g.run("click place:hot_spot");
    await g.poll();
    const err = g.session.log.find((e) => e.ev === "error");
    ok(err && err.line && /hot_spot: click, step 2 \(lua\)/.test(err.where) && /click on Hot spot/.test(err.causeText), "a script error: its line, its step and its cause (" + (err ? err.where + "; " + err.causeText : "none") + ")");
    g.close();

    // ── any NEO game: the demos ───────────────────────────────────────────────
    for (const demo of all("--demo")) {
        const name = path.basename(demo);
        const d = new Game(demo);
        await d.run("wait 300");
        const h = await d.session.start();
        if (!ok(h.ok && h.state && (h.state.scene || h.state.choosing), name + ": hello, the game at " + (h.state && (h.state.scene || "its level choice")))) { d.close(); continue; }
        // (A game that begins with a choice of level: a jump to its start, past the choice.)
        if (!h.state.scene) {
            const begun = await d.ask({ cmd: "start" });
            ok(begun.ok && begun.state.scene && !begun.state.choosing, name + ": a jump to its start, past the level choice (" + (begun.state && begun.state.scene) + ")");
        }
        const sc0 = (await d.poll()).state.scene;
        const snap = await d.ask({ cmd: "snapshot" });
        await d.run("wait 1000");
        await d.ask({ cmd: "set", what: "flag", name: "demo_probe", value: true });
        const back2 = await d.ask({ cmd: "restore", state: snap.state });
        const s2 = (await d.poll()).state;
        ok(back2.ok && back2.restored && s2.scene === sc0 && s2.flags.demo_probe === undefined, name + ": a snapshot round trip");
        await d.ask({ cmd: "pause" });
        const p1 = (await d.poll()).state;
        await d.run("wait 500");
        const p2 = (await d.poll()).state;
        await d.ask({ cmd: "step", frames: 1 });
        await d.run("wait 33");
        const p3 = (await d.poll()).state;
        ok(p1.playtime === p2.playtime && p3.playtime > p2.playtime && d.session.paused, name + ": paused, then a frame stepped");
        await d.ask({ cmd: "resume" });
        const j = await d.ask({ cmd: "start", scene: sc0, set: { flags: { demo_jump: true } } });
        ok(j.ok && j.state.scene === sc0 && j.state.flags.demo_jump === true, name + ": a jump with a state given");
        d.close();
    }

    console.log(failed ? failed + " FAILED" : "all held");
    process.exit(failed ? 1 : 0);
})().catch((e) => { console.error(e); process.exit(2); });
