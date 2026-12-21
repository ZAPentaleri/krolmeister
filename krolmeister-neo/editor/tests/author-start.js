// Part of the Krolmeister Project (2019-2026).
// The authoring link's commands for a test that begins at a story point, for krolneo --author FILE: "hello", then a
// jump to a scene with its route's state (as the inspector's Jump), a start point of the project's
// authoring/starts.json, or a snapshot of its authoring/snapshots/ put back.
//
//     node tests/author-start.js PROJECT --scene ID [--facing ID] [--over "flag NAME = true; item ID; clock 2 14:30"]
//     node tests/author-start.js PROJECT --start "NAME"
//     node tests/author-start.js PROJECT --snapshot "NAME"
//
// The commands go to the standard output, one a line; then, for example:
//     node tests/author-start.js samples/three-rooms --start "the study, with the key used" > start.jsonl
//     krolneo OUT/three-rooms.krolpkg --author start.jsonl --script my-test.txt --fonts FONTS
"use strict";
const fs = require("fs");
const path = require("path");
globalThis.NeoLua = require("../js/lua.js");
globalThis.NeoKit = require("../js/kit.js");
require("../js/kit-schema.js");
globalThis.NeoKitPanel = require("../js/kitpanel.js");
const F = globalThis.NeoFormat = require("../js/format.js");
globalThis.NeoProgress = require("../js/progress.js");
const AU = require("../js/authoring.js");

const args = process.argv.slice(2);
const opt = (name) => { const i = args.indexOf(name); return i >= 0 ? args[i + 1] : null; };
const folder = args[0];
if (!folder || !(opt("--scene") || opt("--start") || opt("--snapshot"))) {
    console.error("node tests/author-start.js PROJECT (--scene ID [--facing ID] [--over TEXT] | --start NAME | --snapshot NAME)");
    process.exit(2);
}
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
const files = readTree(path.resolve(folder), "");
const project = F.normalize(JSON.parse(F.text(files[F.PROJECT_FILE])));
// (The inspector's lines over a route, ";" or new lines between them: flag, value, item, without, clock, level.)
function over(text) {
    const o = { flags: {}, vars: {}, items: [], without: [] };
    const typed = (v) => (v === "true" ? true : v === "false" ? false : v !== "" && isFinite(Number(v)) ? Number(v) : v);
    for (const line of String(text || "").split(/[;\n]/).map((x) => x.trim()).filter(Boolean)) {
        let m;
        if ((m = line.match(/^flag\s+(\S+)\s*(?:=\s*(\S+))?$/))) o.flags[m[1]] = m[2] === undefined ? true : typed(m[2]);
        else if ((m = line.match(/^value\s+(\S+)\s*=\s*(.*)$/))) o.vars[m[1]] = typed(m[2]);
        else if ((m = line.match(/^item\s+(\S+)$/))) o.items.push(m[1]);
        else if ((m = line.match(/^without\s+(\S+)$/))) o.without.push(m[1]);
        else if ((m = line.match(/^clock\s+(\d+)(?:\s+(\d{1,2}:\d\d))?$/))) o.clock = { day: Number(m[1]), time: m[2] };
        else if ((m = line.match(/^level\s+(\S+)$/))) o.difficulty = m[1];
        else { console.error("not understood: " + line); process.exit(2); }
    }
    return o;
}
let command;
if (opt("--scene")) {
    const route = AU.routeTo(project, files, opt("--scene"), opt("--facing"));
    for (const n of route.notes) console.error("note: " + n);
    command = AU.startCommand(route, over(opt("--over")));
} else if (opt("--start")) {
    const sp = AU.readStarts(files).find((s) => s.name === opt("--start"));
    if (!sp) { console.error("no start point named " + opt("--start") + " in " + AU.STARTS); process.exit(2); }
    command = AU.startCommand(AU.routeTo(project, files, sp.scene, sp.facing), sp.over);
} else {
    const snap = AU.readSnapshots(files).find((s) => s.name === opt("--snapshot"));
    if (!snap) { console.error("no snapshot named " + opt("--snapshot") + " in " + AU.SNAPSHOTS); process.exit(2); }
    for (const n of AU.snapshotNotes(snap, project)) console.error("note: " + n);
    command = { cmd: "restore", state: snap.state };
}
process.stdout.write(JSON.stringify({ cmd: "hello" }) + "\n" + JSON.stringify(command) + "\n");
