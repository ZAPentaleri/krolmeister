// Part of the Krolmeister Project (2019-2026).
// Scripts changed outside the editor: in folder mode (Chrome or Edge, a project folder on disk) the project's own
// Lua files (scripts/*.lua and its other .lua files, not the generated ones) are looked at every second and a half,
// and whenever the page comes back into view. A script whose file on disk now differs from the editor's copy is read
// in again; where the editor's copy has edits not yet saved, the maker is asked which to keep, and nothing is written
// over either way until then. A script read in again reaches a game playing in the authoring player as an edit made
// in the editor does (hot reload).
(function (root) {
    "use strict";
    const F = root.NeoFormat || (typeof require !== "undefined" ? require("./format.js") : null);

    const OE = {};
    OE.INTERVAL = 1500;
    // What was last seen on disk of each script: path → { modified, size }.
    OE.seen = new Map();

    const same = (a, b) => {
        if (!a || !b || a.length !== b.length) return false;
        for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) return false;
        return true;
    };
    OE.scripts = (files) => Object.keys(files || {}).filter((f) => /\.lua$/i.test(f) && !F.isGenerated(f)).sort();

    async function fileOf(dir, path) {
        const parts = path.split("/");
        let d = dir;
        for (const part of parts.slice(0, -1)) d = await d.getDirectoryHandle(part);
        return (await d.getFileHandle(parts[parts.length - 1])).getFile();
    }

    // One look at the folder. app: { folder, files, changedFiles, ... }; ask(path) → true to take the file on disk
    // over the editor's unsaved edits. Gives what was done: [{ path, did: "reloaded" | "kept" | "taken" }].
    OE.check = async function (app, ask) {
        const done = [];
        if (!app.folder) return done;
        for (const path of OE.scripts(app.files)) {
            let file;
            try { file = await fileOf(app.folder, path); } catch (e) { continue; }   // (gone from disk: the editor's copy stays)
            const now = { modified: file.lastModified, size: file.size };
            const before = OE.seen.get(path);
            if (before && before.modified === now.modified && before.size === now.size) continue;
            const bytes = new Uint8Array(await file.arrayBuffer());
            OE.seen.set(path, now);
            if (!before) continue;   // (first seen: as the project was read)
            const ours = app.files[path];
            if (same(bytes, ours)) continue;
            if (app.changedFiles && app.changedFiles.has(path)) {
                if (!(await ask(path))) { done.push({ path, did: "kept" }); continue; }
                app.changedFiles.delete(path);
                app.files[path] = bytes;
                done.push({ path, did: "taken" });
            } else {
                app.files[path] = bytes;
                done.push({ path, did: "reloaded" });
            }
        }
        return done;
    };
    // The files as on disk now, taken as seen (on opening a folder, and after saving into it).
    OE.remember = async function (app) {
        OE.seen.clear();
        if (!app.folder) return;
        for (const path of OE.scripts(app.files)) {
            try { const f = await fileOf(app.folder, path); OE.seen.set(path, { modified: f.lastModified, size: f.size }); } catch (e) { /* not on disk yet */ }
        }
    };

    // ── on the page ───────────────────────────────────────────────────────────
    if (typeof document === "undefined") {
        if (typeof module !== "undefined" && module.exports) module.exports = OE;
        return;
    }
    const A = () => root.NeoApp;
    let folderNow = null, busy = false;
    function ask(path) {
        return Promise.resolve(confirm(path + " was changed outside the editor, and the editor's copy has edits not yet saved.\n\n" +
            "OK: take the file as it is on disk (the editor's edits to it are dropped).\nCancel: keep the editor's copy (saving writes it over the file on disk)."));
    }
    async function look() {
        const app = A();
        if (busy || !app || !app.project) return;
        busy = true;
        try {
            if (app.folder !== folderNow) { folderNow = app.folder; await OE.remember(app); return; }
            const done = await OE.check(app, ask);
            if (!done.length) return;
            const read = done.filter((d) => d.did !== "kept").map((d) => d.path);
            if (read.length) {
                app.changed({ outside: true });
                if (app.current && app.current.kind === "script" && read.includes(app.current.id)) app.open(app.current);
                app.toast("Read in again, changed outside the editor: " + read.join(", ") + ".", 5000);
            }
        } finally { busy = false; }
    }
    root.setInterval(() => { if (document.visibilityState === "visible") look(); }, OE.INTERVAL);
    root.addEventListener("focus", () => look());
    document.addEventListener("visibilitychange", () => { if (document.visibilityState === "visible") look(); });

    root.NeoOutsideEdits = OE;
})(typeof self !== "undefined" ? self : globalThis);
