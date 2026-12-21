// Part of the Krolmeister Project (2019-2026).
// A project's files in and out: a folder on disk (the File System Access API, in Chromium browsers), or a ZIP file
// read and downloaded (everywhere). The project is held as {project, files}: files maps each path ("pictures/a.png")
// to its bytes; neo-project.json is kept as `project` and written out on saving.
(function (root) {
    "use strict";
    const F = root.NeoFormat, Z = root.NeoZip;
    const enc = new TextEncoder();

    const P = {};
    P.canUseFolders = typeof root.showDirectoryPicker === "function";
    // Files a project may hold, by ending; anything else is refused on import (game packages among them).
    P.ACCEPTED = /\.(png|ogg|wav|ttf|otf|lua|json|txt|md|obj|mtl|gltf|glb|bin)$/i;
    const SKIPPED = /^(\.git|node_modules|build|__pycache__)\//;

    async function readFolder(dir, base, out) {
        for await (const [name, handle] of dir.entries()) {
            const rel = base ? base + "/" + name : name;
            if (SKIPPED.test(rel + "/") || name.startsWith(".")) continue;
            if (handle.kind === "directory") await readFolder(handle, rel, out);
            else out[rel] = new Uint8Array(await (await handle.getFile()).arrayBuffer());
        }
        return out;
    }

    // A project from a set of files: its neo-project.json, or one made for a NEO game written by hand (its manifest
    // read into the game's settings, its main script run as the maker's own), or a new one.
    P.fromFiles = function (files, nameHint) {
        if (files[F.PROJECT_FILE]) {
            const project = F.normalize(JSON.parse(F.text(files[F.PROJECT_FILE])));
            delete files[F.PROJECT_FILE];
            return { project, files, adopted: false };
        }
        const project = F.newProject(nameHint || "New game");
        project.scenes = [];
        project.scripts = [];
        let adopted = false;
        if (files["manifest.json"]) {
            const m = JSON.parse(F.text(files["manifest.json"]));
            const g = project.game;
            for (const k of ["id", "title", "version", "year", "maker", "icon", "seed", "take_sound", "hints", "hint_voice", "graybox"]) if (m[k] != null) g[k] = m[k];
            if (Array.isArray(m.screen)) g.screen = m.screen;
            if (Array.isArray(m.scene)) g.scene = m.scene;
            if (m.start) g.start = Array.isArray(m.start) ? { scene: m.start[0], facing: m.start[1] || "" } : { scene: m.start, facing: "" };
            if (m.player) { g.player.name = m.player.name || g.player.name; g.player.color = m.player.color || g.player.color; if (m.player.voice) Object.assign(g.player.voice, m.player.voice); }
            if (m.clock) g.clock = Object.assign(g.clock, m.clock, { on: true });
            if (m.babble === false) g.babble = false;
            if (m.difficulty && Array.isArray(m.difficulty.levels)) {
                g.levels = m.difficulty.levels.map((l) => (typeof l === "string" ? l : [l.id, l.name || l.id, l.about || ""].join(" | ").replace(/ \| $/, ""))).join("\n");
                g.level_default = m.difficulty.default || "";
                g.level_menu = m.difficulty.menu === false ? "hidden" : (m.difficulty.menu || "show");
            }
            const own = [];
            for (const o of Array.isArray(m.accessibility) ? m.accessibility : []) {
                const id = typeof o === "string" ? o : o.id;
                if (F.STOCK_OPTIONS.includes(id)) g.access[id] = true;
                else if (id) own.push([id, o.name || id].concat(o.default ? ["on"] : []).join(" | "));
            }
            if (m.relaxed_option) g.access.no_timers = true;
            g.access_own = own.join("\n");
            const main = m.main || "main.lua";
            // (The hand-written main script keeps running, after the editor's definitions.)
            if (main !== F.MAIN_SCRIPT && files[main]) project.scripts.push(main);
            delete files["manifest.json"];
            for (const x of F.extensions) if (x.adopt) x.adopt(m, project);
            adopted = true;
        }
        if (!adopted && !Object.keys(files).some((f) => /\.lua$/i.test(f))) {
            const fresh = F.newProject(nameHint || "New game");
            project.scenes = fresh.scenes;
            project.scripts = fresh.scripts;
            project.game.start = fresh.game.start;
            files["scripts/game.lua"] = enc.encode(P.STARTER_SCRIPT);
        }
        return { project, files, adopted };
    };

    P.STARTER_SCRIPT = "-- The game's own Lua: run after everything the editor defines.\n" +
        "-- Write here what the editor's forms cannot say. The API is in docs/spec/neo-package-format.md.\n\n";

    P.openFolder = async function () {
        const dir = await root.showDirectoryPicker({ mode: "readwrite" });
        const files = await readFolder(dir, "", {});
        const made = P.fromFiles(files, dir.name);
        made.folder = dir;
        return made;
    };

    P.chooseFolderForSave = async function () {
        return root.showDirectoryPicker({ mode: "readwrite" });
    };

    async function writeFile(dir, path, bytes) {
        const parts = path.split("/");
        let d = dir;
        for (const part of parts.slice(0, -1)) d = await d.getDirectoryHandle(part, { create: true });
        const fh = await d.getFileHandle(parts[parts.length - 1], { create: true });
        const w = await fh.createWritable();
        await w.write(bytes);
        await w.close();
    }
    P.writeFile = writeFile;

    // The project's files as they are written out: neo-project.json, the generated manifest and main script, and
    // every other file.
    P.allFiles = function (project, files) {
        const out = Object.assign({}, files);
        out[F.PROJECT_FILE] = enc.encode(JSON.stringify(project, null, 2) + "\n");
        const gen = F.generated(project);
        for (const k of Object.keys(gen)) out[k] = enc.encode(gen[k]);
        return out;
    };

    // Writes to the folder: neo-project.json and the generated files always, the rest only where changed.
    P.saveToFolder = async function (folder, project, files, changed) {
        const all = P.allFiles(project, files);
        const always = [F.PROJECT_FILE].concat(Object.keys(F.generated(project)));
        for (const path of Object.keys(all)) {
            if (always.includes(path) || !changed || changed.has(path)) await writeFile(folder, path, all[path]);
        }
    };

    P.readZip = async function (file) {
        const members = await Z.read(new Uint8Array(await file.arrayBuffer()));
        let files = {};
        for (const [name, data] of members) files[name] = data;
        // (A ZIP holding one folder: that folder is the project.)
        const tops = new Set(Object.keys(files).map((n) => n.split("/")[0]));
        if (tops.size === 1 && Object.keys(files).every((n) => n.includes("/"))) {
            const top = [...tops][0] + "/";
            const inner = {};
            for (const [n, d] of Object.entries(files)) inner[n.slice(top.length)] = d;
            files = inner;
        }
        for (const n of Object.keys(files)) if (SKIPPED.test(n)) delete files[n];
        return P.fromFiles(files, file.name.replace(/\.zip$/i, ""));
    };

    P.projectZip = function (project, files) {
        const all = P.allFiles(project, files);
        return Z.write(Object.keys(all).sort().map((k) => [k, all[k]]));
    };

    P.packageBytes = function (project, files) {
        return Z.write(F.packageMembers(project, files));
    };

    P.download = function (bytes, name, type) {
        const url = URL.createObjectURL(new Blob([bytes], { type: type || "application/octet-stream" }));
        const a = document.createElement("a");
        a.href = url;
        a.download = name;
        document.body.appendChild(a);
        a.click();
        a.remove();
        setTimeout(() => URL.revokeObjectURL(url), 10000);
    };

    // Where an imported file goes, by its kind.
    P.importPath = function (name) {
        const n = name.replace(/[^A-Za-z0-9_.-]+/g, "-").toLowerCase();
        if (/\.png$/.test(n)) return "pictures/" + n;
        if (/\.(ogg|wav)$/.test(n)) return "sounds/" + n;
        if (/\.(ttf|otf)$/.test(n)) return "fonts/" + n;
        if (/\.lua$/.test(n)) return "scripts/" + n;
        return n;
    };

    root.NeoProject = P;
})(typeof self !== "undefined" ? self : globalThis);
