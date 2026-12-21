// Part of the Krolmeister Project (2019-2026).
// Lines, languages and voices in the editor (js/lines.js), checked without a browser, over the sample
// samples/three-rooms with a second language added in memory: every line given an id, kept through a rename and an
// edit, a copied record given its own; the ids compiled into the Lua (neo.lines, say steps, conversation lines,
// replies) and the languages and recordings into the manifest; a translation's state (translated, missing, out of
// date once its source changes); the checks (lines not translated, out of date, recordings missing or of the wrong
// length, a bad table, a swapped picture missing); CSV and XLIFF written and read back; recordings named by line id
// imported; a recording's length read from WAVE and Ogg files; the voice actors' script. With KROLNEO and FONTS, the
// interface's words are compared with the runtime's (--write keeps them as js/interface-texts.js), and the sample is
// written out with its German table and a synthetic recording and played in German in krolneo: the line translated,
// heard from its recording and timed by it, a reply and the interface's words translated.
//
//   node tests/languages.js [KROLNEO FONTS OUT [--runtime DIR] [--write]]
"use strict";
const fs = require("fs");
const path = require("path");
const { spawnSync } = require("child_process");
const F = require("../js/format.js");
const NL = globalThis.NeoLines;
const NeoLua = require("../js/lua.js");

const args = process.argv.slice(2);
const ri = args.indexOf("--runtime");
const runtime = ri >= 0 ? args.splice(ri, 2)[1] : null;
const write = args.includes("--write");
const [krolneo, fonts, out] = args.filter((a) => a !== "--write");

let failed = 0;
const ok = (cond, what, detail) => {
    console.log((cond ? "ok   " : "FAIL ") + what + (cond || !detail ? "" : ": " + detail));
    if (!cond) failed++;
};
const clone = (x) => JSON.parse(JSON.stringify(x));
const dir = path.join(__dirname, "..", "samples", "three-rooms");
const raw = JSON.parse(fs.readFileSync(path.join(dir, "neo-project.json"), "utf8"));

// A WAVE file of a test tone, ms long (a synthetic recording).
function tone(ms, rate) {
    rate = rate || 22050;
    const n = Math.round(rate * ms / 1000), s = new Float32Array(n);
    for (let i = 0; i < n; i++) s[i] = 0.3 * Math.sin(2 * Math.PI * 220 * i / rate) * Math.sin(Math.PI * (i % 4000) / 4000);
    return NL.wav(s, rate);
}

// ── ids: given, kept, compiled ──────────────────────────────────────────────
const p = F.normalize(clone(raw));
const lines = NL.lines(p, false);
ok(lines.length > 40 && lines.every((l) => /^l\d+$/.test(l.lid)), "every line of the sample has an id of its own", lines.filter((l) => !/^l\d+$/.test(l.lid)).map((l) => l.text).join(" | "));
ok(new Set(lines.map((l) => l.lid)).size === lines.length, "no two lines share an id");
const kinds = new Set(lines.map((l) => l.kind));
for (const k of ["title", "label", "look", "say", "line", "reply", "name", "puzzle", "win", "journal", "task", "description"]) ok(kinds.has(k), "lines of the kind " + k + " are found");
const locked = lines.find((l) => l.text === "Locked.");
const reply = lines.find((l) => l.kind === "reply");
const pellLine = lines.find((l) => l.kind === "line" && l.speaker === "pell");
ok(locked && locked.speaker === "player" && locked.scene === "hall" && /place/.test(locked.context), "a line says its speaker, scene and context");
{
    const q = F.normalize(clone(p));
    q.scenes.find((s) => s.id === "hall").id = "great_hall";
    const sayStep = NL.lines(q, false).find((l) => l.text === "Locked.");
    ok(sayStep.lid === locked.lid, "an id is kept when its scene is renamed");
    sayStep.owner[sayStep.field] = "Locked tight.";
    ok(NL.lines(q, false).find((l) => l.text === "Locked tight.").lid === locked.lid, "an id is kept when its text is edited");
    const hall = q.scenes.find((s) => s.id === "great_hall");
    hall.facings[0].places.push(clone(hall.facings[0].places[0]));
    const after = NL.lines(q, true);
    ok(new Set(after.map((l) => l.lid)).size === after.length, "a copied record's lines are given ids of their own");
    ok(NL.lines(q, false).find((l) => l.text === "Locked tight.").lid === locked.lid, "the record copied keeps its ids");
}
const lua = F.compileLua(p);
ok(lua.includes("neo.lines({") && lua.includes("    " + locked.lid + " = \"Locked.\","), "the lines are compiled with their ids (neo.lines)");
ok(lua.includes("neo.say(\"player\", \"Locked.\", { id = \"" + locked.lid + "\" })"), "a say step carries its id");
ok(lua.includes("id = \"" + reply.lid + "\""), "a reply carries its id");
ok(lua.includes("id = \"" + pellLine.lid + "\""), "a conversation line carries its id");
const slips = NeoLua.check(lua);
ok(slips.length === 0, "the compiled script reads as Lua", slips.map((x) => x.line + ": " + x.text).join("; "));
ok(!F.compileManifest(p).languages, "a game of one language has no languages in its manifest");

// ── a second language and its table ─────────────────────────────────────────
const q = F.normalize(clone(p));
q.languages.list.push(Object.assign(NL.newLanguage("de"), { name: "Deutsch" }));
q.languages.recordings.on = true;
const qlines = NL.lines(q, false);
const by = (text) => qlines.find((l) => l.text === text);
const t = { language: "de", lines: {}, texts: { menu: "Menü", journal: "Tagebuch" }, pictures: {} };
NL.translate(t, by("Locked."), "Verschlossen.");
NL.translate(t, reply, "Wo könnte der Schlüssel sein?");
NL.translate(t, by("Hall"), "Halle");
NL.translate(t, pellLine, "Ah, ein Besucher. Das Arbeitszimmer ist leider abgeschlossen.");
const files = { [NL.tablePath("de")]: Buffer.from(NL.tableText(t)) };
ok(NL.status(by("Locked."), NL.table(files, "de")) === "done", "a line translated is done");
ok(NL.status(by("Study door"), NL.table(files, "de")) === "missing", "a line not translated is missing");
const m = F.compileManifest(q);
ok(m.languages && m.languages.list.length === 2 && m.languages.list[1].name === "Deutsch", "the languages are compiled into the manifest");
ok(m.recordings && m.recordings.duck && m.recordings.duck.to === 40, "the recordings are compiled into the manifest");
NL.playIn = "de";
ok(F.compileManifest(q).languages.start === "de" && (NL.playIn = null, !F.compileManifest(q).languages.start), "Play in a language starts the game in it, and only then");
{
    const r = F.normalize(clone(q));
    NL.lines(r, false).find((l) => l.text === "Locked.").owner.text = "Locked, of course.";
    ok(NL.status(NL.lines(r, false).find((l) => l.text === "Locked, of course."), NL.table(files, "de")) === "stale", "a translation is out of date once its source changes");
    const found = F.validate(r, files);
    ok(found.some((x) => /Deutsch: 1 translations are out of date/.test(x.text)), "the checks say a translation is out of date");
}
let found = F.validate(q, files);
ok(found.some((x) => x.level === "warning" && /^Deutsch: \d+ of \d+ lines have no translation/.test(x.text)), "the checks say how many lines are not translated", found.map((x) => x.text).join(" | "));
ok(found.some((x) => x.level === "warning" && /^English: \d+ of \d+ spoken lines have no recording/.test(x.text)), "the checks say how many lines have no recording");
// (Recordings: one that fits its line, one far too long.)
files["voices/en/" + locked.lid + ".wav"] = tone(1100);
files["voices/en/" + pellLine.lid + ".wav"] = tone(40000);
ok(Math.abs(NL.soundMs(files["voices/en/" + locked.lid + ".wav"]) - 1100) <= 1, "a WAVE recording's length is read");
ok(NL.recording(q, files, "en", locked).status === "present", "a recording that fits its line is present");
ok(NL.recording(q, files, "en", pellLine).status === "wrong", "a recording far longer than its line is of the wrong length");
found = F.validate(q, files);
ok(found.some((x) => /^English: 1 recordings are far longer or shorter/.test(x.text)), "the checks say a recording is of the wrong length");
{
    // (An Ogg Vorbis file's length: its identification header's rate and its last page's position.)
    const ogg = Buffer.alloc(120);
    ogg.write("OggS", 0); ogg[28] = 1; ogg.write("vorbis", 29); ogg.writeUInt32LE(44100, 40);
    ogg.write("OggS", 60); ogg.writeUInt32LE(88200, 66);
    ok(NL.soundMs(ogg) === 2000, "an Ogg recording's length is read");
}
{
    const bad = Object.assign({}, files, { [NL.tablePath("de")]: Buffer.from("{ not json") });
    ok(F.validate(q, bad).some((x) => x.level === "error" && /languages\/de\.json cannot be read/.test(x.text)), "a table that is not JSON is an error");
    const pics = clone(t);
    pics.pictures = { "pictures/hall.png": "pictures/hall-de.png" };
    const pf = Object.assign({}, files, { [NL.tablePath("de")]: Buffer.from(NL.tableText(pics)) });
    ok(F.validate(q, pf).some((x) => x.level === "error" && /hall-de\.png, which is not in the project/.test(x.text)), "a picture swapped for one not in the project is an error");
    const dup = F.normalize(clone(q));
    dup.languages.list.push(NL.newLanguage("de"));
    ok(F.validate(dup, files).some((x) => /listed twice/.test(x.text)), "a language listed twice is an error");
}

// ── for translators: CSV and XLIFF there and back ───────────────────────────
const rows = NL.rows(q, files, "de");
ok(rows.length > qlines.length && rows.some((r) => r.id === "text:menu" && r.target === "Menü"), "the rows hold every line and the interface's words");
const csv = NL.toCsv(rows);
ok(/^id,kind,speaker,scene,context,note,source,target,status\r\n/.test(csv) && csv.includes("Verschlossen."), "the CSV has its columns and the translations");
const back = NL.parseCsv(csv);
ok(back.length === rows.length && back.every((r, i) => r.id === rows[i].id && r.target === rows[i].target && r.source === rows[i].source), "the CSV reads back as it was written");
const xlf = NL.toXliff(q, rows, "de");
ok(/<file original="three-rooms" source-language="en" target-language="de"/.test(xlf) && /state="translated">Verschlossen\.<\/target>/.test(xlf), "the XLIFF names its languages and states");
const xback = NL.parseXliff(xlf);
ok(xback.length === rows.length && xback.every((r, i) => r.id === rows[i].id && r.target === rows[i].target && r.source === rows[i].source), "the XLIFF reads back as it was written");
{
    const doorRow = back.find((r) => r.source === "Study door");
    doorRow.target = "Tür zum Arbeitszimmer";
    const old = back.find((r) => r.id === by("Writing desk").lid);
    old.target = "Schreibtisch";
    old.source = "Desk";
    back.push({ id: "l9999", source: "x", target: "y" });
    const res = NL.take(q, files, "de", back);
    ok(res.result.unknown.includes("l9999"), "a row naming no line of the game is told apart");
    ok(res.table.lines[doorRow.id].text === "Tür zum Arbeitszimmer" && NL.status(by("Study door"), res.table) === "done", "a translation imported is taken");
    ok(res.result.stale === 1 && NL.status(by("Writing desk"), res.table) === "stale", "a translation made for an older source is taken out of date");
}

// ── recordings by name, the voice actors' script ────────────────────────────
const targets = NL.recordingTargets(q, "de", [locked.lid + ".ogg", "notes.wav", pellLine.lid + ".WAV"]);
ok(targets[0][1] === "voices/de/" + locked.lid + ".ogg" && targets[1][1] === null && targets[2][1] === "voices/de/" + pellLine.lid + ".wav", "recordings are imported by their line's id");
const script = NL.actorScript(q, files, "de", "pell");
ok(script.includes("<h2>Mr. Pell") && script.includes("Ah, ein Besucher.") && script.includes("(not translated)") && !script.includes("Verschlossen."), "the voice actors' script holds one character's lines, translated");

// ── with krolneo: the interface's words, and the sample played in German ────
if (krolneo && fonts && out) {
    fs.mkdirSync(out, { recursive: true });
    const run = (game, script, extra) => {
        const sp = path.join(out, "script.txt");
        fs.writeFileSync(sp, script);
        const a = [game, "--script", sp, "--fonts", fonts].concat(runtime ? ["--runtime", runtime] : [], extra || []);
        const r = spawnSync(krolneo, a, { encoding: "utf8" });
        return { code: r.status, text: (r.stdout || "") + (r.stderr || "") };
    };
    const game = path.join(out, "three-rooms-de");
    const own = {};
    const walk = (d, rel) => {
        for (const n of fs.readdirSync(d)) {
            const full = path.join(d, n), r = rel ? rel + "/" + n : n;
            if (fs.statSync(full).isDirectory()) { if (n !== "tests" && n !== "build" && n !== "authoring") walk(full, r); }
            else if (r !== F.PROJECT_FILE) own[r] = fs.readFileSync(full);
        }
    };
    walk(dir, "");
    const all = Object.assign(own, files, { [NL.tablePath("de")]: Buffer.from(NL.tableText(t)), ["voices/de/" + locked.lid + ".wav"]: tone(1100) });
    for (const [file, data] of F.packageMembers(q, all)) {
        fs.mkdirSync(path.dirname(path.join(game, file)), { recursive: true });
        fs.writeFileSync(path.join(game, file), data);
    }
    const words = run(game, "wait 100\ntest language texts\n");
    const json = (words.text.split("\n").find((l) => l.startsWith("{")) || "{}");
    const engine = JSON.parse(json);
    if (write) {
        const body = "// Part of the Krolmeister Project (2019-2026).\n// The words of NEO's own interface and their defaults, as the runtime has them (`krolneo` test aid \"language texts\";\n" +
            "// tests/languages.js --write keeps them here): the keys a language's table translates under \"texts\".\n(function (root) {\n    root.NeoInterfaceTexts = " +
            JSON.stringify(engine, Object.keys(engine).sort()).replace(/":"/g, "\": \"").replace(/","/g, "\", \"") + ";\n    if (typeof module !== \"undefined\") module.exports = root.NeoInterfaceTexts;\n})(typeof self !== \"undefined\" ? self : globalThis);\n";
        fs.writeFileSync(path.join(__dirname, "..", "js", "interface-texts.js"), body);
        console.log("kept js/interface-texts.js (" + Object.keys(engine).length + " words)");
    } else {
        const mine = globalThis.NeoInterfaceTexts;
        const diff = Object.keys(engine).filter((k) => mine[k] !== engine[k]).concat(Object.keys(mine).filter((k) => !(k in engine)));
        ok(Object.keys(engine).length > 50 && diff.length === 0, "the editor's interface words are the runtime's", diff.slice(0, 8).join(", "));
    }
    const play = run(game, [
        "wait 500", "expect test language is de",
        "click place:study_door_locked", "wait 100",
        "expect said caption: You: Verschlossen.", "expect said caption source: You: Locked.", "expect said caption voice: " + locked.lid + " 1100 ms",
        "expect test language caption recorded is yes", "wait 1250", "expect test language caption is Verschlossen.", "wait 300", "expect test language caption is none",
        "click place:pell", "wait 100", "expect said caption: Mr. Pell: Ah, ein Besucher. Das Arbeitszimmer ist leider abgeschlossen.", "skip",
        "expect test language drawn Wo könnte der Schlüssel sein? is yes",
        "click reply:1", "wait 100", "expect said caption: You: Wo könnte der Schlüssel sein?", "skip",
        "expect test language drawn Tagebuch is yes", "expect test language drawn Menü is yes",
    ].join("\n") + "\n", ["--language", "de"]);
    {
        // (Play in this language: the package begins in German though the system's language is English.)
        const g2 = path.join(out, "three-rooms-start");
        NL.playIn = "de";
        const members = F.packageMembers(q, all);
        NL.playIn = null;
        for (const [file, data] of members) {
            fs.mkdirSync(path.dirname(path.join(g2, file)), { recursive: true });
            fs.writeFileSync(path.join(g2, file), data);
        }
        const st = run(g2, "wait 300\nexpect test language is de\nexpect scene hall\n", ["--language", "ask", "--system-language", "en-US"]);
        ok(st.code === 0, "a game played in a language begins in it, with no choice asked", st.text.split("\n").filter((l) => /FAIL/.test(l)).join(" | "));
    }
    ok(play.code === 0, "the sample plays in German: a line translated and timed by its recording, a line and a reply translated, the interface's words", play.text.split("\n").filter((l) => /FAIL|error/.test(l)).join(" | "));
}

console.log(failed ? "LANGUAGES FAIL (" + failed + ")" : "LANGUAGES PASS");
process.exit(failed ? 1 : 0);
