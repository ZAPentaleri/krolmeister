// Part of the Krolmeister Project (2019-2026).
// The editor's exports from the command line (Node 18 or later), as the Export page makes them: the same code
// (js/export.js), so a game's own site and Windows program are the same made either way.
// krolmeister-engine/tools/neo_export.py calls it, with the icons it has made from the game's icon.
//
//     node tools/export.js site PACKAGE PLAYER_FOLDER OUT_FOLDER [ICONS_FOLDER]
//         a game's own web site: OUT_FOLDER/NAME-web/ (its files) and OUT_FOLDER/NAME-web.zip
//     node tools/export.js windows PACKAGE PLAYER_EXE OUT_FOLDER [ICONS_FOLDER]
//         a game's own Windows program: OUT_FOLDER/NAME/ (NAME.exe and NAME.krolpkg) and OUT_FOLDER/NAME-windows.zip
//     node tools/export.js meta PACKAGE OUT_FOLDER
//         the metadata text and the achievements table: metadata.txt, achievements.json, achievements.csv
//     node tools/export.js info PACKAGE
//         the app's name, file name, id, version and version code, as JSON
// ICONS_FOLDER holds the icon at each size the export takes: icon-SIZE.png (16, 24, 32, 48, 64, 128, 180, 192, 256, 512).
"use strict";
const fs = require("fs");
const path = require("path");
const Z = globalThis.NeoZip = require("../js/zip.js");
const E = require("../js/export.js");

async function manifestOf(pkg) {
    const members = await Z.read(new Uint8Array(fs.readFileSync(pkg)));
    const entry = members.find(([name]) => name.toLowerCase() === "manifest.json");
    if (!entry) throw new Error(pkg + " has no manifest.json");
    return JSON.parse(new TextDecoder().decode(entry[1]));
}
function icon(dir, size) {
    const file = dir && path.join(dir, "icon-" + size + ".png");
    return file && fs.existsSync(file) ? new Uint8Array(fs.readFileSync(file)) : null;
}
function readFolder(dir, base) {
    const out = {};
    for (const name of fs.readdirSync(dir)) {
        const full = path.join(dir, name);
        const rel = base ? base + "/" + name : name;
        if (fs.statSync(full).isDirectory()) Object.assign(out, readFolder(full, rel));
        else out[rel] = new Uint8Array(fs.readFileSync(full));
    }
    return out;
}
function writeMembers(members, dir) {
    for (const [name, bytes] of members) {
        const to = path.join(dir, ...name.split("/"));
        fs.mkdirSync(path.dirname(to), { recursive: true });
        fs.writeFileSync(to, bytes);
    }
}

(async () => {
    const [what, pkg, a, b, c] = process.argv.slice(2);
    if (!what || !pkg) { console.log(fs.readFileSync(__filename, "utf8").split("\n").filter((l) => l.startsWith("//")).join("\n")); process.exit(2); }
    const m = await manifestOf(pkg);
    const info = E.appInfo(m);
    if (what === "info") { console.log(JSON.stringify(info)); return; }
    if (what === "site") {
        const player = readFolder(a, "");
        if (!player["player-files.json"]) throw new Error(a + " is not the NEO browser client (it has no player-files.json)");
        const icons = {};
        for (const [file, size] of E.SITE_ICONS) { const bytes = icon(c, size); if (bytes) icons[file] = bytes; }
        const members = E.siteMembers(player, new Uint8Array(fs.readFileSync(pkg)), m, icons);
        const dir = path.join(b, info.file + "-web");
        writeMembers(members, dir);
        fs.writeFileSync(path.join(b, info.file + "-web.zip"), Z.write(members));
        console.log("site: " + dir + " (" + members.length + " files) and " + path.join(b, info.file + "-web.zip"));
    } else if (what === "windows") {
        const icons = E.WINDOWS_ICON_SIZES.map((size) => ({ size, png: icon(c, size) })).filter((x) => x.png);
        const members = E.windowsMembers(new Uint8Array(fs.readFileSync(a)), new Uint8Array(fs.readFileSync(pkg)), m, icons);
        writeMembers(members, b);
        fs.writeFileSync(path.join(b, info.file + "-windows.zip"), Z.write(members));
        console.log("windows: " + path.join(b, info.file) + " and " + path.join(b, info.file + "-windows.zip") + (icons.length ? "" : " (no icon)"));
    } else if (what === "meta") {
        fs.mkdirSync(a, { recursive: true });
        fs.writeFileSync(path.join(a, "metadata.txt"), E.metadataText(m));
        const t = E.achievementsTable(m);
        if (t.rows.length) {
            fs.writeFileSync(path.join(a, "achievements.json"), t.json);
            fs.writeFileSync(path.join(a, "achievements.csv"), t.csv);
        }
        console.log("meta: " + path.join(a, "metadata.txt") + (t.rows.length ? ", achievements.json, achievements.csv" : ""));
    } else {
        throw new Error("unknown export: " + what);
    }
})().catch((e) => { console.error("not exported: " + (e && e.message ? e.message : e)); process.exit(1); });
