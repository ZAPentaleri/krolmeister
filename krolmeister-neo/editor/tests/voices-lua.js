// Part of the Krolmeister Project (2019-2026).
// Voices, renames into the Lua, and scripts changed outside the editor, without a browser:
//   - custom timbres: every stock preset's settings, a voice's settings as heard, the custom timbre compiled into the
//     script (a character's) and the manifest (the player's), a voice without one compiled as before, the checks of
//     settings out of range, the engine's request;
//   - renames into the Lua, for every kind (scene, item, flag, variable, character, puzzle, conversation, file): each
//     known form changed, in scripts, Run Lua steps and Lua conditions, by file and line; comments, other strings,
//     names that only look alike and other kinds' names left as they are; the data's own rename of a flag, a
//     variable and a file;
//   - outside edits: a folder whose script changed on disk is read in again; with unsaved edits the maker is asked,
//     and either answer is kept; a file touched with the same bytes, or not touched, is left.
// With KROLNEO, the engine's voices through the authoring link (krolneo --serve plays the sample): each stock timbre
// heard through the link is the engine's own babble to the last sample (the test aid's digest), the editor's
// presets spelled out as a custom timbre over another preset sound exactly as the stock one, a character's voice as
// the game holds it, and a voice that is off refused.
//
//     node tests/voices-lua.js [KROLNEO FONTS OUT [--runtime DIR]]
// check.js runs the part without KROLNEO too.
"use strict";
const fs = require("fs");
const path = require("path");
const { spawn } = require("child_process");
globalThis.NeoLua = require("../js/lua.js");
globalThis.NeoKit = globalThis.NeoKit || require("../js/kit.js");
const F = globalThis.NeoFormat = require("../js/format.js");
const V = require("../js/voice.js");
const RN = require("../js/rename.js");
const OE = require("../js/outside-edits.js");
const Z = require("../js/zip.js");
const enc = new TextEncoder();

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
const sample = () => {
    const files = readTree(path.join(__dirname, "..", "samples", "three-rooms"), "");
    const project = F.normalize(JSON.parse(F.text(files[F.PROJECT_FILE])));
    delete files[F.PROJECT_FILE];
    return { project, files };
};

// ── without the engine ─────────────────────────────────────────────────────────
async function offline(ok) {
    // Custom timbres.
    for (const t of F.TIMBRES) {
        const s = V.preset(t);
        ok(Array.isArray(s.harmonics) && s.harmonics[0] === 1 && V.FIELDS.every((f) => typeof s[f.key] === "number" && s[f.key] >= f.min && s[f.key] <= f.max),
            "the preset " + t + " has every setting, within its range");
    }
    ok(JSON.stringify(V.preset("nothing")) === JSON.stringify(V.preset("soft")), "a timbre that is none is soft");
    const heard = V.settings({ timbre: "reed", custom: { breath: 0.2, vowel_ms: 90 } });
    ok(heard.breath === 0.2 && heard.vowel_ms === 90 && heard.tone === 0.8 && heard.harmonics.length === 7, "a voice's settings: its preset with its custom settings over it");
    const { project } = sample();
    const before = F.compileLua(project);
    const beforeManifest = JSON.stringify(F.compileManifest(project));
    ok(!/custom/.test(before) && !/custom/.test(beforeManifest), "a game with no custom timbre compiles with none");
    const char = project.characters[0];
    char.voice.custom = Object.assign(V.preset("hollow"), { breath: 0.1, vowel_ms: 120 });
    project.game.player.voice.custom = { harmonics: [1, 0.5], consonant_level: 0.5 };
    const lua = F.compileLua(project);
    ok(new RegExp("neo\\.character\\(\"" + char.id + "\"[\\s\\S]*custom = \\{ harmonics = \\{ 1, 0, 0\\.4 \\}, tone = 0\\.8, breath = 0\\.1,[^}]*vowel_ms = 120").test(lua), "a character's custom timbre reaches the script");
    const m = F.compileManifest(project);
    ok(JSON.stringify(m.player.voice.custom) === JSON.stringify({ harmonics: [1, 0.5], consonant_level: 0.5 }), "the player's custom timbre reaches the manifest");
    ok(NeoLua.check(lua).length === 0, "the script with custom timbres is well formed");
    char.voice.custom = { breath: 3, harmonics: [1, 9], attack_ms: -1 };
    const warned = F.validate(project, {}).filter((x) => /custom timbre/.test(x.text));
    ok(warned.length === 3 && warned.every((x) => x.level === "warning"), "settings out of range are warned of (" + warned.map((x) => x.text).join(" | ") + ")");
    const ask = V.ask({ on: true, pitch: "150", speed: 1, timbre: "buzz", variation: "", volume: 80, custom: { breath: 0.2, junk: "x" } }, "clerk", "phone", "  ");
    ok(ask.text === V.SAMPLE && ask.who === "clerk" && ask.filter === "phone" && ask.voice.pitch === 150 && ask.voice.variation === 0.3 && JSON.stringify(ask.voice.custom) === JSON.stringify({ breath: 0.2 }),
        "the engine's request: a sample line for none, numbers as numbers, the game's default for a setting left empty, the custom settings that are numbers");

    // Renames into the Lua: every kind's forms, and what is left.
    const cases = [
        ["scene", "hall", "lobby",
            'neo.go("hall") neo.push \'hall\' neo.visited("hall") neo.scene "hall" { } neo.go("hall", "north")\nif neo.scene_now() == "hall" or "hall" ~= neo.scene_now() then end',
            'neo.go("lobby") neo.push \'lobby\' neo.visited("lobby") neo.scene "lobby" { } neo.go("lobby", "north")\nif neo.scene_now() == "lobby" or "lobby" ~= neo.scene_now() then end'],
        ["scene", "hall", "lobby",
            '-- neo.go("hall")\nlocal s = "hall" neo.say("hall") neo.go("hallway") x.neo.go("hall") neo.give("hall") neo.goes("hall") print([[hall]])',
            null],
        ["item", "key", "brass_key",
            'if neo.has("key") then neo.take("key") end neo.give [[key]] neo.hand("key") neo.item("key", {}) if neo.hand() == "key" then end',
            'if neo.has("brass_key") then neo.take("brass_key") end neo.give [[brass_key]] neo.hand("brass_key") neo.item("brass_key", {}) if neo.hand() == "brass_key" then end'],
        ["character", "clerk", "porter",
            'neo.say("clerk", "Hello, clerk.") neo.say("clerk") neo.character("clerk", { name = "clerk" })',
            'neo.say("porter", "Hello, clerk.") neo.say("clerk") neo.character("porter", { name = "clerk" })'],
        ["conversation", "chat", "talk2",
            'neo.talk("chat") neo.conversation("chat", {}) if neo.talking() ~= "chat" then neo.talk("chatter") end',
            'neo.talk("talk2") neo.conversation("talk2", {}) if neo.talking() ~= "talk2" then neo.talk("chatter") end'],
        ["puzzle", "safe", "vault",
            'PUZZLES["safe"]() if neo.flag["solved.safe"] then end if neo.puzzle.open_now() == "safe" then end neo.flag.safe = true',
            'PUZZLES["vault"]() if neo.flag["solved.vault"] then end if neo.puzzle.open_now() == "vault" then end neo.flag.safe = true'],
        ["flag", "door_open", "gate_open",
            'neo.flag.door_open = true if neo.flag["door_open"] and not neo.flag.door_opened then neo.var.door_open = 1 end -- neo.flag.door_open',
            'neo.flag.gate_open = true if neo.flag["gate_open"] and not neo.flag.door_opened then neo.var.door_open = 1 end -- neo.flag.door_open'],
        ["flag", "lamp", "lamp lit",
            'neo.flag.lamp = not neo.flag.lamp',
            'neo.flag["lamp lit"] = not neo.flag["lamp lit"]'],
        ["var", "coins", "money",
            'neo.var.coins = (neo.var["coins"] or 0) + 1 neo.flag.coins = true local coins = 3',
            'neo.var.money = (neo.var["money"] or 0) + 1 neo.flag.coins = true local coins = 3'],
        ["file", "sounds/door.ogg", "sounds/creak.ogg",
            'neo.sound("sounds/door.ogg") neo.sound("sounds/door.ogg.bak") local t = { picture = \'sounds/door.ogg\' } -- sounds/door.ogg',
            'neo.sound("sounds/creak.ogg") neo.sound("sounds/door.ogg.bak") local t = { picture = \'sounds/creak.ogg\' } -- sounds/door.ogg'],
        ["item", "it\"em", "ite'm",
            'neo.give("it\\"em") neo.give(\'it"em\')',
            'neo.give("ite\'m") neo.give(\'ite\\\'m\')'],
    ];
    for (const [kind, from, to, src, want] of cases) {
        const got = RN.apply(src, RN.edits(src, kind, from, to));
        const expected = want == null ? src : want;
        ok(got === expected, "rename " + kind + " " + from + " → " + to + (want == null ? " leaves lookalikes, comments and other strings" : "") +
            (got === expected ? "" : ":\n       got  " + got + "\n       want " + expected));
    }
    // ... across a project: scripts, Run Lua steps and Lua conditions, by file and line.
    {
        const p = F.normalize(F.newProject("Renames"));
        const files = {};
        const scene = p.scenes[0].id;
        files["scripts/extra.lua"] = enc.encode("-- " + scene + "\nlocal a = 1\nneo.go(\"" + scene + "\")\nif neo.scene_now() == \"" + scene + "\" then neo.go(\"" + scene + "\") end\n");
        files["game.lua"] = enc.encode("neo.go(\"" + scene + "\")\n");   // (the generated script: never changed)
        const place = F.newPlace("x", [0, 0, 10, 10]);
        p.scenes[0].places.push(place);
        place.click.push({ kind: "lua", code: "local n = 1\nneo.go(\"" + scene + "\")" });
        place.when.terms.push({ kind: "lua", code: "neo.visited(\"" + scene + "\") > 0" });
        const changes = RN.changes(p, files, "scene", scene, "renamed_scene");
        const script = changes.find((c) => c.where.type === "script");
        const step = changes.find((c) => c.where.type === "step");
        const cond = changes.find((c) => c.where.type === "condition");
        ok(changes.length === 3 && script && script.label === "scripts/extra.lua" && JSON.stringify(script.lines.map((l) => l.line)) === "[3,4]" && step && step.lines[0].line === 2 && cond && cond.lines[0].line === 1,
            "a project's changes: its script (lines 3 and 4), a Run Lua step (line 2), a Lua condition, not the generated script");
        RN.make(changes, files);
        ok(F.text(files["scripts/extra.lua"]) === "-- " + scene + "\nlocal a = 1\nneo.go(\"renamed_scene\")\nif neo.scene_now() == \"renamed_scene\" then neo.go(\"renamed_scene\") end\n" &&
            place.click[place.click.length - 1].code === "local n = 1\nneo.go(\"renamed_scene\")" && place.when.terms[place.when.terms.length - 1].code === "neo.visited(\"renamed_scene\") > 0" &&
            F.text(files["game.lua"]) === "neo.go(\"" + scene + "\")\n", "the changes made: the lines shown, and nothing else");
        ok(RN.changes(p, files, "scene", "renamed_scene", "renamed_scene").length === 0 && RN.changes(p, files, "item", "nothing_here", "x").length === 0, "no change for the same name, or a name the Lua does not use");
    }
    // ... and the data's own rename of a flag, a variable and a file.
    {
        const p = F.normalize(F.newProject("Renames"));
        p.flags.push({ name: "lit", initial: false, note: "" });
        p.vars.push({ name: "coins", initial: 0, note: "" });
        const pl = F.newPlace("lamp", [0, 0, 10, 10]);
        pl.picture = "pictures/lamp.png";
        pl.click.push({ kind: "flag", name: "lit", value: true }, { kind: "var", name: "coins", value: 2 }, { kind: "flag", name: "lit2", value: true });
        pl.when.terms.push({ kind: "flag", name: "lit", is: false }, { kind: "var", name: "coins", op: ">", value: 1 });
        p.scenes[0].places.push(pl);
        p.conversations.push(Object.assign(F.newConversation("c"), { nodes: [Object.assign(F.newNode("hello"), { replies: [Object.assign(F.newReply(), { text: "Hi", set: { lit: true, other: true } })] })] }));
        const files = { "pictures/lamp.png": new Uint8Array([1, 2, 3]) };
        RN.renameData(p, files, "flag", "lit", "glowing");
        RN.renameData(p, files, "var", "coins", "money");
        RN.renameData(p, files, "file", "pictures/lamp.png", "pictures/lantern.png");
        const reply = p.conversations[0].nodes[0].replies[0];
        ok(p.flags[0].name === "glowing" && pl.click[0].name === "glowing" && pl.click[2].name === "lit2" && pl.when.terms[0].name === "glowing" && JSON.stringify(Object.keys(reply.set)) === '["glowing","other"]',
            "a flag renamed in its list, steps, conditions and a reply's flags, a lookalike left");
        ok(p.vars[0].name === "money" && pl.click[1].name === "money" && pl.when.terms[1].name === "money", "a variable renamed in its list, steps and conditions");
        ok(pl.picture === "pictures/lantern.png" && files["pictures/lantern.png"] && !files["pictures/lamp.png"], "a file renamed where the project names it, and itself");
    }

    // Outside edits, over a folder standing in for the browser's.
    {
        const disk = new Map();
        const put = (p, text, modified) => disk.set(p, { bytes: enc.encode(text), modified });
        const handle = (prefix) => ({
            getDirectoryHandle: async (name) => handle(prefix + name + "/"),
            getFileHandle: async (name) => {
                const f = disk.get(prefix + name);
                if (!f) throw new Error("NotFound");
                return { getFile: async () => ({ lastModified: f.modified, size: f.bytes.length, arrayBuffer: async () => f.bytes.slice().buffer }) };
            },
        });
        put("scripts/a.lua", "a = 1\n", 1);
        put("scripts/b.lua", "b = 1\n", 1);
        put("game.lua", "-- generated\n", 1);
        const app = { folder: handle(""), files: { "scripts/a.lua": enc.encode("a = 1\n"), "scripts/b.lua": enc.encode("b = 1\n"), "game.lua": enc.encode("-- generated\n") }, changedFiles: new Set() };
        let asked = [];
        const answer = (yes) => async (p) => { asked.push(p); return yes; };
        await OE.remember(app);
        ok((await OE.check(app, answer(true))).length === 0, "nothing changed on disk: nothing done");
        put("scripts/a.lua", "a = 2\n", 2);
        put("game.lua", "-- changed by hand\n", 2);
        let done = await OE.check(app, answer(true));
        ok(done.length === 1 && done[0].did === "reloaded" && F.text(app.files["scripts/a.lua"]) === "a = 2\n" && asked.length === 0, "a script changed on disk with no edits here is read in again (the generated script is not watched)");
        put("scripts/a.lua", "a = 2\n", 3);
        ok((await OE.check(app, answer(true))).length === 0, "a file touched with the same bytes is left");
        app.files["scripts/b.lua"] = enc.encode("b = 'mine'\n");
        app.changedFiles.add("scripts/b.lua");
        put("scripts/b.lua", "b = 'theirs'\n", 4);
        done = await OE.check(app, answer(false));
        ok(done.length === 1 && done[0].did === "kept" && asked[0] === "scripts/b.lua" && F.text(app.files["scripts/b.lua"]) === "b = 'mine'\n" && app.changedFiles.has("scripts/b.lua"),
            "with edits not yet saved the maker is asked; keeping them leaves the editor's copy");
        ok((await OE.check(app, answer(true))).length === 0, "a file already asked about is not asked about again until it changes again");
        put("scripts/b.lua", "b = 'theirs again'\n", 5);
        asked = [];
        done = await OE.check(app, answer(true));
        ok(done.length === 1 && done[0].did === "taken" && F.text(app.files["scripts/b.lua"]) === "b = 'theirs again'\n" && !app.changedFiles.has("scripts/b.lua"), "taking the file on disk drops the editor's edits");
    }
}

// ── with the engine ────────────────────────────────────────────────────────────
class Game {
    constructor(KROLNEO, pkg, FONTS, RUNTIME) {
        const a = [pkg, "--fonts", FONTS, "--serve"];
        if (RUNTIME) a.push("--runtime", RUNTIME);
        this.proc = spawn(KROLNEO, a, { stdio: ["pipe", "pipe", "pipe"] });
        this.buffer = "";
        this.lines = [];
        this.waiting = null;
        this.proc.stdout.on("data", (d) => this.data(d.toString("utf8")));
        this.proc.stderr.on("data", (d) => process.stdout.write("  krolneo: " + d));
        this.ready = new Promise((r) => { this.waiting = r; });
    }
    data(chunk) {
        this.buffer += chunk;
        let at;
        while ((at = this.buffer.indexOf("\n")) >= 0) {
            const line = this.buffer.slice(0, at).replace(/\r$/, "");
            this.buffer = this.buffer.slice(at + 1);
            if (line === "<<ready>>") { const w = this.waiting; this.waiting = null; const got = this.lines; this.lines = []; if (w) w(got); } else this.lines.push(line);
        }
    }
    async run(line) {
        await this.ready;
        return new Promise((r) => { this.waiting = r; this.proc.stdin.write(line + "\n"); });
    }
    async author(cmd) {
        const out = await this.run("author " + JSON.stringify(cmd));
        const l = out.find((x) => x.startsWith("author: "));
        return l ? JSON.parse(l.slice(8)) : null;
    }
    close() { this.proc.stdin.end(); }
}
// The test aid's digest of a WAVE file's samples (as host.babble_digest sums them).
function digest(b64) {
    const bytes = Buffer.from(b64, "base64");
    const at = bytes.indexOf("data") + 8;
    let s = 0n;
    for (let i = at; i + 1 < bytes.length; i += 2) s = (s * 31n + BigInt(bytes.readUInt16LE(i))) & 0xFFFFFFFFFFFFFFFFn;
    return Number(s % 1000000007n);
}

// A test word's answer, "DIGEST MS", among krolneo's lines (its echo of the command left out).
const answer = (lines) => (lines.filter((l) => /^\d+ \d+$/.test(l.trim())).pop() || "").trim().split(" ");

async function online(ok, KROLNEO, FONTS, OUT, RUNTIME) {
    fs.mkdirSync(OUT, { recursive: true });
    const { project, files } = sample();
    const char = project.characters[0];
    char.voice.custom = Object.assign(V.preset("bright"), { breath: 0.15, vowel_ms: 100 });
    const pkg = path.join(OUT, "voices-" + project.game.id + ".krolpkg");
    fs.writeFileSync(pkg, Z.write(F.packageMembers(project, files)));
    const g = new Game(KROLNEO, pkg, FONTS, RUNTIME);
    const hello = await g.author({ cmd: "hello", protocol: 1 });
    ok(hello && hello.ok, "hello over the link");
    const line = "Is this the voice you wanted? Quick, the key!";
    for (const t of F.TIMBRES) {
        const stock = await g.author({ cmd: "voice", text: line, voice: { pitch: 170, speed: 1, timbre: t, variation: 0.3 }, filter: "" });
        const spelled = await g.author({ cmd: "voice", text: line, voice: { pitch: 170, speed: 1, timbre: t === "soft" ? "buzz" : "soft", variation: 0.3, custom: V.preset(t) }, filter: "" });
        const aid = answer(await g.run("test babble " + t + " 170 1 0.3 - " + line));
        ok(stock && stock.ok && digest(stock.wav) === Number(aid[0]) && Math.floor(stock.ms) === Number(aid[1]),
            "the link's " + t + " is the engine's own babble (" + (stock && digest(stock.wav)) + " = " + aid[0] + ")");
        ok(spelled && spelled.ok && spelled.wav === stock.wav, "the editor's " + t + " preset, spelled out over another, sounds exactly as " + t);
    }
    const own = await g.author({ cmd: "voice", who: char.id, text: line });
    const aidOwn = answer(await g.run("test voice " + char.id + " = " + line));
    ok(own && own.ok && digest(own.wav) === Number(aidOwn[0]), "a character's voice as the game holds it, custom timbre and filter included");
    const plain = await g.author({ cmd: "voice", who: char.id, text: line, voice: Object.assign({}, char.voice, { custom: undefined }) });
    ok(plain && plain.ok && plain.wav !== own.wav, "the custom timbre changes the sound");
    const off = await g.author({ cmd: "voice", text: line, voice: { on: false } });
    ok(off && !off.ok && /off/.test(off.error), "a voice that is off is refused");
    g.close();
}

async function main() {
    let failed = 0;
    const ok = (cond, what) => { console.log((cond ? "ok   " : "FAIL ") + what); if (!cond) failed++; return !!cond; };
    await offline(ok);
    const args = process.argv.slice(2);
    const [KROLNEO, FONTS, OUT] = args;
    const ri = args.indexOf("--runtime");
    if (KROLNEO && FONTS && OUT) await online(ok, KROLNEO, FONTS, OUT, ri >= 0 ? args[ri + 1] : null);
    console.log(failed ? failed + " failed" : "all held");
    return failed;
}

if (require.main === module) main().then((n) => process.exit(n ? 1 : 0)).catch((e) => { console.error(e); process.exit(1); });
module.exports = { offline };
