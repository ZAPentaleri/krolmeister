// Part of the Krolmeister Project (2019-2026).
// The editor's frame: the project held in memory, the tree of its parts, the page open, saving and opening, the
// checks below the page, undo and redo, and the package and play buttons.
(function (root) {
    "use strict";
    const F = root.NeoFormat, P = root.NeoProject, Z = root.NeoZip;
    const { h } = root.NeoForms;
    const $ = (id) => document.getElementById(id);
    const enc = new TextEncoder();

    const A = {
        project: null, files: {}, folder: null, dirty: false, changedFiles: new Set(),
        current: null, page: null, problems: [], undo: [], redo: [],
    };
    root.NeoApp = A;

    // ── messages ──────────────────────────────────────────────────────────────
    let toastTimer = null;
    A.toast = function (msg, ms) {
        const t = $("toast");
        t.textContent = msg;
        t.hidden = false;
        clearTimeout(toastTimer);
        toastTimer = setTimeout(() => { t.hidden = true; }, ms || 3500);
    };
    function fail(what, e) {
        if (e && e.name === "AbortError") return;
        console.error(e);
        A.toast(what + ": " + (e && e.message ? e.message : e), 7000);
    }

    // ── changes ───────────────────────────────────────────────────────────────
    let checkTimer = null, snapTimer = null, treeTimer = null;
    let lastSnap = null;
    // what: { outside: true } for files read in again from disk (the project's own state is as saved).
    A.changed = function (what) {
        if (!(what && what.outside)) {
            A.dirty = true;
            $("dirtyMark").hidden = false;
        }
        clearTimeout(checkTimer); checkTimer = setTimeout(() => { A.check(); A.fillLists(); }, 500);
        clearTimeout(treeTimer); treeTimer = setTimeout(() => A.refreshTree(), 400);
        clearTimeout(snapTimer); snapTimer = setTimeout(snapshot, 600);
    };
    function snapshot() {
        const now = JSON.stringify(A.project);
        if (now === lastSnap) return;
        if (lastSnap != null) { A.undo.push(lastSnap); if (A.undo.length > 200) A.undo.shift(); A.redo.length = 0; }
        lastSnap = now;
    }
    function restore(json) {
        A.project = F.normalize(JSON.parse(json));
        lastSnap = json;
        A.dirty = true;
        $("dirtyMark").hidden = false;
        A.refreshTree(); A.fillLists(); A.check();
        A.open(A.current && A.find(A.current.kind, A.current.id) ? A.current : { kind: "game" });
    }
    A.undoStep = function () {
        clearTimeout(snapTimer); snapshot();
        if (!A.undo.length) return A.toast("Nothing to undo.");
        A.redo.push(lastSnap);
        restore(A.undo.pop());
    };
    A.redoStep = function () {
        if (!A.redo.length) return A.toast("Nothing to redo.");
        A.undo.push(lastSnap);
        restore(A.redo.pop());
    };

    A.setFile = function (path, textOrBytes) {
        A.files[path] = typeof textOrBytes === "string" ? enc.encode(textOrBytes) : textOrBytes;
        A.changedFiles.add(path);
        if (urls.has(path)) { URL.revokeObjectURL(urls.get(path)); urls.delete(path); images.delete(path); }
        A.changed();
    };

    // ── looking things up ─────────────────────────────────────────────────────
    const LISTS = { scene: "scenes", item: "items", character: "characters", conversation: "conversations", puzzle: "puzzles" };
    A.find = function (kind, id) {
        if (LISTS[kind]) return A.project[LISTS[kind]].find((x) => x.id === id) || null;
        if (kind === "script") return A.files[id] != null ? id : null;
        return kind;
    };
    A.words = function () {
        const p = A.project;
        return [].concat(p.scenes.map((x) => x.id), ...p.scenes.map((s) => s.facings.map((f) => f.id)), p.items.map((x) => x.id), p.characters.map((x) => x.id),
            p.conversations.map((x) => x.id), p.puzzles.map((x) => x.id), p.flags.map((x) => x.name), p.vars.map((x) => x.name),
            p.journal.map((x) => x.id), p.tasks.map((x) => x.id), p.handlers.map((x) => x.name), ["player", "narrator"],
            Object.keys(A.files).filter((f) => !F.isGenerated(f)), F.FILTERS, Object.keys(F.PALETTE),
            ...F.extensions.filter((x) => x.words).map((x) => x.words(p)));
    };

    // The datalists that reference fields offer.
    A.fillLists = function () {
        const p = A.project;
        const fill = (id, values) => {
            const dl = $(id);
            if (!dl) return;
            dl.textContent = "";
            for (const v of [...new Set(values)].filter(Boolean)) dl.append(h("option", { value: v }));
        };
        fill("dl-scenes", p.scenes.map((s) => s.id).concat(["none"]));
        fill("dl-items", p.items.map((x) => x.id));
        fill("dl-characters", p.characters.map((x) => x.id));
        fill("dl-speakers", ["player", "narrator"].concat(p.characters.map((x) => x.id)));
        fill("dl-conversations", p.conversations.map((x) => x.id));
        fill("dl-puzzles", p.puzzles.map((x) => x.id));
        const flags = new Set(p.flags.map((x) => x.name).concat(p.puzzles.map((z) => "solved." + z.id)));
        F.walk(p, (st) => { for (const s of st) if (s.kind === "flag" && s.name) flags.add(s.name); });
        fill("dl-flags", [...flags]);
        fill("dl-vars", p.vars.map((x) => x.name));
        fill("dl-journal", p.journal.map((x) => x.id));
        fill("dl-tasks", p.tasks.map((x) => x.id));
        fill("dl-handlers", p.handlers.map((x) => x.name));
        fill("dl-pictures", Object.keys(A.files).filter((f) => F.PICTURE_EXT.test(f)).concat(p.game.sprites.map((x) => x.name)));
        const layerIds = [];
        for (const owner of p.scenes.concat(...p.scenes.map((s) => s.facings), p.puzzles)) for (const l of F.allLayers(owner.layers)) layerIds.push(l.id);
        fill("dl-layers", layerIds);
        fill("dl-sounds", Object.keys(A.files).filter((f) => F.SOUND_EXT.test(f)));
        fill("dl-colors", Object.keys(F.PALETTE));
        fill("dl-shapes", F.SHAPES);
        for (const x of F.extensions) if (x.lists) for (const [id, values] of Object.entries(x.lists(p))) { if (!$(id)) document.body.append(h("datalist", { id })); fill(id, values); }
    };

    // ── pictures from the project's files ─────────────────────────────────────
    const urls = new Map(), images = new Map();
    A.url = function (path) {
        if (!urls.has(path)) {
            const data = A.files[path] || A.files[Object.keys(A.files).find((f) => f.toLowerCase() === String(path).toLowerCase())];
            if (!data) return "";
            const type = /\.png$/i.test(path) ? "image/png" : /\.ogg$/i.test(path) ? "audio/ogg" : /\.wav$/i.test(path) ? "audio/wav" : "application/octet-stream";
            urls.set(path, URL.createObjectURL(new Blob([data], { type })));
        }
        return urls.get(path);
    };
    // The picture, once loaded (null until then; onload is called when it is).
    A.image = function (path, onload) {
        let entry = images.get(path);
        if (!entry) {
            const url = A.url(path);
            if (!url) return null;
            const img = new Image();
            entry = { img, ok: false, waiting: [] };
            img.onload = () => { entry.ok = true; for (const f of entry.waiting) f(); entry.waiting = []; };
            img.src = url;
            images.set(path, entry);
        }
        if (entry.ok) return entry.img;
        if (onload) entry.waiting.push(onload);
        return null;
    };
    A.previewImg = function (path) {
        const url = A.url(path);
        return url ? h("img", { src: url, alt: path, style: "max-width:240px;max-height:140px;image-rendering:pixelated" }) : h("span.hint", { text: path + " is missing" });
    };
    function dropUrls() {
        for (const u of urls.values()) URL.revokeObjectURL(u);
        urls.clear(); images.clear();
    }

    A.usedAssets = function () {
        const used = new Set();
        const names = Object.keys(A.files);
        const json = JSON.stringify(A.project);
        const lua = names.filter((f) => /\.lua$/i.test(f) && !F.isGenerated(f)).map((f) => F.text(A.files[f])).join("\n");
        for (const f of names) if (json.includes(JSON.stringify(f)) || lua.includes(f)) used.add(f);
        return used;
    };

    // ── ids: renamed everywhere they are used ─────────────────────────────────
    const REF_KEYS = { scene: ["scene", "back"], item: ["item", "with"], character: ["who", "with", "hint_voice"], conversation: ["conversation"], puzzle: ["puzzle"] };
    function renameEverywhere(kind, from, to) {
        const keys = REF_KEYS[kind] || [];
        const visit = (o, parentKey) => {
            if (Array.isArray(o)) { o.forEach((x) => visit(x, parentKey)); return; }
            if (!o || typeof o !== "object") return;
            for (const k of Object.keys(o)) {
                const v = o[k];
                if (typeof v === "string" && v === from && keys.includes(k)) {
                    // ("with" is a conversation's character, or an item a combination is with.)
                    if (k === "with" && kind === "character" && !("nodes" in o)) continue;
                    if (k === "with" && kind === "item" && "nodes" in o) continue;
                    o[k] = to;
                } else if (v && typeof v === "object") visit(v, k);
            }
        };
        visit(A.project);
        if (kind === "puzzle") F.walk(A.project, null, (c) => { for (const t of c.terms) if (t.kind === "flag" && t.name === "solved." + from) t.name = "solved." + to; });
    }
    A.idField = function (kind, obj) {
        const box = h("input", { type: "text", value: obj.id, title: "Renaming changes every reference in the project, and in your Lua once you confirm the lines shown" });
        box.addEventListener("change", async () => {
            const old = obj.id, now = box.value.trim();
            const list = A.project[LISTS[kind]];
            if (!now || now === old) { box.value = old; return; }
            if (list.some((x) => x !== obj && x.id === now)) { A.toast("There is already a " + kind + " named " + now + "."); box.value = old; return; }
            const renamed = await root.NeoRename.run(kind, old, now, () => {
                obj.id = now;
                renameEverywhere(kind, old, now);
                if (A.current && A.current.kind === kind && A.current.id === old) A.current.id = now;
            });
            if (!renamed) { box.value = old; return; }
            A.refreshTree();
        });
        return box;
    };

    A.removeThing = function (kind, id) {
        if (!confirm("Remove the " + kind + " '" + id + "'? Steps that use it stay, and the checks will list them.")) return;
        const list = A.project[LISTS[kind]];
        const i = list.findIndex((x) => x.id === id);
        if (i >= 0) list.splice(i, 1);
        A.changed();
        A.refreshTree();
        A.open({ kind: kind === "scene" ? "map" : "game" });
    };

    function addThing(kind) {
        const p = A.project;
        const base = { scene: "scene", item: "item", character: "character", conversation: "talk", puzzle: "puzzle" }[kind];
        const id = F.freshId(p[LISTS[kind]].map((x) => x.id), base);
        let thing;
        if (kind === "scene") thing = Object.assign(F.newScene(id), { description: "" });
        if (kind === "item") thing = Object.assign(F.newItem(id), { name: "New item" });
        if (kind === "character") thing = Object.assign(F.newCharacter(id), { name: "New character" });
        if (kind === "conversation") thing = F.newConversation(id);
        if (kind === "puzzle") thing = F.newPuzzle(id, "code");
        p[LISTS[kind]].push(thing);
        if (kind === "scene" && !p.game.start.scene) p.game.start.scene = id;
        A.changed();
        A.refreshTree();
        A.open({ kind, id });
    }

    function addScript() {
        const name = prompt("The new script's name (in scripts/):", "more.lua");
        if (!name) return;
        const path = "scripts/" + name.replace(/[^A-Za-z0-9_.-]+/g, "-").replace(/(\.lua)?$/i, ".lua");
        if (A.files[path] != null) return A.open({ kind: "script", id: path });
        A.setFile(path, "-- " + path + "\n\n");
        A.project.scripts.push(path);
        A.changed();
        A.refreshTree();
        A.open({ kind: "script", id: path });
    }

    // ── the tree ──────────────────────────────────────────────────────────────
    const collapsed = new Set();
    A.refreshTree = function () {
        const t = $("tree");
        const scroll = t.scrollTop;
        t.textContent = "";
        if (!A.project) return;
        const p = A.project;
        const bad = new Set(A.problems.filter((x) => x.level === "error" && x.where).map((x) => x.where.kind + ":" + x.where.id));
        const cur = A.current || {};
        const section = (key, label, items, opts) => {
            opts = opts || {};
            const sec = h("div.tree-section");
            const closed = collapsed.has(key);
            const head = h("div.tree-head" + (cur.kind === opts.kind && !cur.id ? ".selected" : ""), null,
                items ? h("span.caret", { text: closed ? "▸" : "▾" }) : h("span.caret"), label, items ? h("span.count", { text: " " + items.length }) : null,
                opts.add ? h("button.small.add", { text: "+", title: "Add", onclick: (e) => { e.stopPropagation(); opts.add(); } }) : null);
            head.addEventListener("click", () => {
                if (opts.kind) A.open({ kind: opts.kind });
                else if (items) { if (closed) collapsed.delete(key); else collapsed.add(key); A.refreshTree(); }
            });
            sec.append(head);
            if (items && !closed) {
                for (const it of items) {
                    const el = h("div.tree-item" + (cur.kind === it.kind && cur.id === it.id ? ".selected" : "") + (bad.has(it.kind + ":" + it.id) ? ".bad" : ""), { title: it.title || it.label },
                        it.label, it.badge ? h("span.badge", { text: it.badge }) : null);
                    el.addEventListener("click", () => A.open({ kind: it.kind, id: it.id }));
                    sec.append(el);
                }
            }
            t.append(sec);
        };
        section("game", "Game", null, { kind: "game" });
        section("map", "Map", null, { kind: "map" });
        section("progress", "Progression", null, { kind: "progress" });
        section("scenes", "Scenes", p.scenes.map((s) => ({ kind: "scene", id: s.id, label: s.title ? s.title + " (" + s.id + ")" : s.id,
            badge: (s.id === p.game.start.scene ? "start " : "") + (s.facings.length ? s.facings.length + " facings" : (s.picture ? "" : "sketch")) })), { add: () => addThing("scene") });
        section("items", "Items", p.items.map((x) => ({ kind: "item", id: x.id, label: x.name ? x.name + " (" + x.id + ")" : x.id })), { add: () => addThing("item") });
        section("characters", "Characters", p.characters.map((x) => ({ kind: "character", id: x.id, label: x.name ? x.name + " (" + x.id + ")" : x.id })), { add: () => addThing("character") });
        section("conversations", "Conversations", p.conversations.map((x) => ({ kind: "conversation", id: x.id, label: x.id, badge: x.with || "" })), { add: () => addThing("conversation") });
        section("puzzles", "Puzzles", p.puzzles.map((x) => ({ kind: "puzzle", id: x.id, label: x.title ? x.title + " (" + x.id + ")" : x.id, badge: x.kind })), { add: () => addThing("puzzle") });
        section("types", "Puzzle types", null, { kind: "types" });
        section("flags", "Flags and variables", null, { kind: "flags" });
        section("journal", "Journal and tasks", null, { kind: "journal" });
        for (const x of F.extensions) if (x.tree) x.tree(p, section);
        section("hints", "Hints", null, { kind: "hints" });
        section("handlers", "Handlers", null, { kind: "handlers" });
        const scripts = Object.keys(A.files).filter((f) => /\.lua$/i.test(f) && !F.isGenerated(f)).sort();
        section("scripts", "Scripts", scripts.map((f) => ({ kind: "script", id: f, label: f, badge: p.scripts.includes(f) ? "" : "not run" })), { add: addScript });
        section("assets", "Assets", null, { kind: "assets" });
        section("package", "Package", null, { kind: "package" });
        t.scrollTop = scroll;
    };

    // ── the page open ─────────────────────────────────────────────────────────
    A.open = function (target) {
        if (!A.project) return;
        if (A.page && A.page.dispose) A.page.dispose();
        A.current = target;
        const w = $("work");
        w.textContent = "";
        w.classList.remove("fill");
        let pg;
        const k = target.kind;
        if (k === "scene") {
            const s = A.find("scene", target.id);
            if (!s) return A.open({ kind: "map" });
            pg = null;
            for (const x of F.extensions) if (!pg && x.scenePage) pg = x.scenePage(s);
            pg = pg || new root.SceneEditor(s);
            pg.fill = true;
            if (target.place) {
                const views = [{ id: "", places: s.places }].concat(s.facings.map((f) => ({ id: f.id, places: f.places })));
                for (const v of views) {
                    const pl = v.places.find((x) => x.id === target.place);
                    if (pl) { pg.view = v.id || (target.facing || pg.view); pg.sel = { p: pl, list: v.places, shared: !v.id && s.facings.length > 0 }; pg.renderTop(); pg.renderSide(); break; }
                }
            } else if (target.facing) { pg.view = target.facing; pg.renderTop(); pg.renderSide(); }
        } else if (k === "map") { pg = new root.MapView(); pg.fill = true; }
        else if (k === "progress") { pg = new root.ProgressView(); pg.fill = true; }
        else if (k === "conversation") {
            const c = A.find("conversation", target.id);
            if (!c) return A.open({ kind: "game" });
            pg = new root.ConvoEditor(c);
            if (target.node) { const n = c.nodes.find((x) => x.id === target.node); if (n) { pg.node = n; pg.renderTree(); pg.renderEdit(); } }
        } else if (root.NeoPanels[k]) pg = root.NeoPanels[k](target.id);
        else pg = root.NeoPanels.game();
        A.page = pg;
        if (pg.fill) w.classList.add("fill");
        w.append(pg.el);
        if (k === "script" && target.line && pg.editor) pg.editor.goLine(target.line);
        A.refreshTree();
    };

    // ── checks ────────────────────────────────────────────────────────────────
    A.check = function () {
        if (!A.project) return [];
        let problems;
        try { problems = F.validate(A.project, A.files); } catch (e) { problems = [{ level: "error", text: "The checks stopped: " + e.message, where: null }]; console.error(e); }
        A.problems = problems;
        const n = { error: 0, warning: 0, note: 0 };
        for (const x of problems) n[x.level]++;
        $("problemsSummary").innerHTML = "";
        $("problemsSummary").append(problems.length === 0 ? "No problems found" : h("span", null,
            h("span.lv-error", { text: n.error + " errors" }), "  ", h("span.lv-warning", { text: n.warning + " warnings" }), "  ", h("span.lv-note", { text: n.note + " notes" })));
        const ul = $("problemsList");
        ul.textContent = "";
        for (const x of problems) {
            const li = h("li", null, h("span.lv-" + x.level, { text: x.level + " " }), x.text);
            if (x.where) li.addEventListener("click", () => goTo(x.where));
            ul.append(li);
        }
        return problems;
    };
    function goTo(w) {
        const map = { flags: "flags", journal: "journal", tasks: "journal", hints: "hints", handler: "handlers", handlers: "handlers", game: "game", script: "script" };
        if (w.kind === "scene") A.open({ kind: "scene", id: w.id, place: w.place, facing: w.facing });
        else if (w.kind === "conversation") A.open({ kind: "conversation", id: w.id, node: w.node });
        else if (LISTS[w.kind]) A.open({ kind: w.kind, id: w.id });
        else if (w.kind === "script") A.open({ kind: "script", id: w.id, line: w.line });
        else if (map[w.kind]) A.open({ kind: map[w.kind] });
        else if (root.NeoPanels[w.kind]) A.open({ kind: w.kind, id: w.id });
    }

    // ── projects in and out ───────────────────────────────────────────────────
    function load(made, folder) {
        dropUrls();
        A.project = made.project;
        A.files = made.files;
        A.folder = folder || null;
        A.dirty = false;
        A.changedFiles = new Set();
        A.undo = []; A.redo = [];
        lastSnap = JSON.stringify(A.project);
        $("dirtyMark").hidden = true;
        A.showName();
        A.fillLists();
        A.check();
        A.refreshTree();
        A.open(A.project.scenes.length ? { kind: "map" } : { kind: "game" });
        if (made.adopted) A.toast("A NEO game written by hand: its main script runs as one of the project's scripts, after what the editor defines.", 8000);
    }
    A.load = load;
    A.showName = function () {
        $("projectName").textContent = A.project ? A.project.game.title + (A.folder ? " — folder " + A.folder.name : " — not saved to a folder") : "No project";
        document.title = (A.project ? A.project.game.title + " · " : "") + "Krolmeister NEO Editor";
    };
    function leaveOk() { return !A.dirty || confirm("The project has changes that are not saved. Leave them?"); }

    A.newProject = function () {
        if (!leaveOk()) return;
        const title = prompt("The new game's title:", "New game");
        if (title == null) return;
        const made = P.fromFiles({}, title || "New game");
        made.project.game.title = title || "New game";
        load(made, null);
        A.dirty = true;
        $("dirtyMark").hidden = false;
        A.open({ kind: "scene", id: made.project.game.start.scene });
    };
    A.openFolder = async function () {
        if (!P.canUseFolders) return A.toast("This browser cannot open folders: use Open ZIP, or a Chromium browser (Chrome, Edge).", 6000);
        if (!leaveOk()) return;
        try { const made = await P.openFolder(); load(made, made.folder); } catch (e) { fail("The folder could not be opened", e); }
    };
    A.openZip = async function (file) {
        if (!leaveOk()) return;
        try { load(await P.readZip(file), null); } catch (e) { fail("The ZIP could not be opened", e); }
    };
    A.save = async function () {
        if (!A.project) return;
        clearTimeout(snapTimer); snapshot();
        try {
            if (!A.folder) {
                if (!P.canUseFolders) { A.exportZip(); return; }
                const dir = await P.chooseFolderForSave();
                let any = false;
                for await (const entry of dir.keys()) { if (entry !== F.PROJECT_FILE) { any = true; break; } }
                if (any && !confirm("The folder '" + dir.name + "' is not empty. Save the project into it (files of the same names are replaced)?")) return;
                A.folder = dir;
                await P.saveToFolder(dir, A.project, A.files, null);
            } else {
                await P.saveToFolder(A.folder, A.project, A.files, A.changedFiles);
            }
            A.changedFiles.clear();
            A.dirty = false;
            $("dirtyMark").hidden = true;
            A.showName();
            A.toast("Saved to the folder " + A.folder.name + " (with manifest.json and " + F.MAIN_SCRIPT + ").");
        } catch (e) { fail("Not saved", e); }
    };
    A.exportZip = function () {
        if (!A.project) return;
        P.download(P.projectZip(A.project, A.files), A.project.game.id + "-project.zip", "application/zip");
        if (!A.folder) { A.dirty = false; $("dirtyMark").hidden = true; }
    };

    A.importAssets = function () { $("assetInput").click(); };
    async function takeAssets(list) {
        let n = 0;
        const refused = [];
        for (const file of list) {
            if (!P.ACCEPTED.test(file.name) || /\.(json|txt|md)$/i.test(file.name)) { refused.push(file.name); continue; }
            const path = P.importPath(file.name);
            if (A.files[path] && !confirm(path + " is in the project already. Replace it?")) continue;
            A.setFile(path, new Uint8Array(await file.arrayBuffer()));
            if (/\.lua$/i.test(path) && !A.project.scripts.includes(path)) A.project.scripts.push(path);
            n++;
        }
        A.fillLists();
        A.refreshTree();
        if (A.current && A.current.kind === "assets") A.open({ kind: "assets" });
        A.toast(n + " file(s) added." + (refused.length ? " Refused: " + refused.join(", ") + "." : ""), refused.length ? 7000 : 3500);
    }

    // ── package and play ──────────────────────────────────────────────────────
    function errorsOk(what) {
        const errors = A.check().filter((x) => x.level === "error").length;
        return errors === 0 || confirm("The checks found " + errors + " error(s). " + what + " anyway?");
    }
    A.writePackage = async function () {
        if (!A.project || !errorsOk("Write the package")) return;
        const bytes = P.packageBytes(A.project, A.files);
        const name = F.packageName(A.project);
        if (A.folder) {
            try {
                await P.writeFile(A.folder, "build/" + name, bytes);
                A.toast("Written: " + A.folder.name + "/build/" + name + " (" + Math.round(bytes.length / 1024) + " KB).", 6000);
                return;
            } catch (e) { fail("Not written to the folder; downloading instead", e); }
        }
        P.download(bytes, name);
    };
    // How Play shows the game: every part and place outlined with its id, and every picture left out (the sketch).
    A.playView = { graybox: false, sketch_only: false };
    A.playBytes = function () { return Z.write(F.packageMembers(A.project, A.files, A.playView)); };
    A.play = function () {
        if (!A.project || !errorsOk("Play")) return;
        const bytes = A.playBytes();
        const name = F.packageName(A.project);
        root.NeoPlay.play(bytes, name, (why) => {
            A.toast("Could not hand the game to the player: " + why + ". The package is downloaded: open it in the player.", 9000);
            P.download(bytes, name);
        });
    };

    // One puzzle alone, at a level and with Easier on or off: trial { puzzle, level, easier } (F.trialMembers).
    A.trialBytes = function (trial) { return Z.write(F.trialMembers(A.project, A.files, trial)); };
    A.tryPuzzle = function (trial) {
        if (!A.project || !errorsOk("Try the puzzle")) return;
        const bytes = A.trialBytes(trial);
        const name = F.trialName(A.project, trial);
        root.NeoPlay.play(bytes, name, (why) => {
            A.toast("Could not hand the trial to the player: " + why + ". The trial package is downloaded: open it in the player.", 9000);
            P.download(bytes, name);
        });
    };

    // ── the page's controls ───────────────────────────────────────────────────
    function welcome() {
        const w = $("work");
        w.textContent = "";
        w.append(h("div.welcome", null, h("h2", { text: "Krolmeister NEO Editor" }),
            h("p", { text: "Make a NEO game: scenes over flat pictures (or sketches, until the pictures are drawn), click places, items, conversations, puzzles and Lua. The editor writes a package to share by hand, and plays it in Krolmeister's browser client." }),
            h("div.row", null, h("button.primary", { text: "New project", onclick: () => A.newProject() }),
                h("button", { text: "Open a project folder", onclick: () => A.openFolder(), disabled: !P.canUseFolders }),
                h("button", { text: "Open a project ZIP", onclick: () => $("zipInput").click() })),
            P.canUseFolders ? null : h("p", { text: "This browser cannot open folders: projects are opened from ZIP files and downloaded as ZIP files. Chrome and Edge can work in a folder." }),
            h("p", { text: "A sample project, Three Rooms, is in the editor's samples/three-rooms folder." })));
    }

    function bind() {
        $("btnNew").onclick = () => A.newProject();
        $("btnOpen").onclick = () => A.openFolder();
        $("btnOpen").disabled = !P.canUseFolders;
        $("btnImport").onclick = () => $("zipInput").click();
        $("zipInput").onchange = (e) => { const f = e.target.files[0]; e.target.value = ""; if (f) A.openZip(f); };
        $("assetInput").onchange = (e) => { const fs = [...e.target.files]; e.target.value = ""; if (fs.length) takeAssets(fs); };
        $("btnSave").onclick = () => A.save();
        $("btnExport").onclick = () => A.exportZip();
        $("btnUndo").onclick = () => A.undoStep();
        $("btnRedo").onclick = () => A.redoStep();
        $("btnCheck").onclick = () => { if (!A.project) return; const n = A.check().length; $("problemsList").hidden = false; A.toast(n ? n + " found: see the list below." : "No problems found."); };
        $("btnPackage").onclick = () => A.writePackage();
        $("btnPlay").onclick = () => A.play();
        for (const [id, key] of [["btnGraybox", "graybox"], ["btnSketch", "sketch_only"]]) {
            const b = $(id);
            if (!b) continue;
            b.setAttribute("aria-pressed", "false");
            b.onclick = () => { A.playView[key] = !A.playView[key]; b.classList.toggle("on", A.playView[key]); b.setAttribute("aria-pressed", String(A.playView[key])); };
        }
        $("problemsToggle").onclick = () => { $("problemsList").hidden = !$("problemsList").hidden; };
        document.addEventListener("keydown", (e) => {
            const typing = /^(INPUT|TEXTAREA|SELECT)$/.test(document.activeElement && document.activeElement.tagName);
            if ((e.ctrlKey || e.metaKey) && e.key === "s") { e.preventDefault(); A.save(); }
            else if ((e.ctrlKey || e.metaKey) && !typing && e.key === "z" && !e.shiftKey) { e.preventDefault(); A.undoStep(); }
            else if ((e.ctrlKey || e.metaKey) && !typing && (e.key === "y" || (e.key === "z" && e.shiftKey) || e.key === "Z")) { e.preventDefault(); A.redoStep(); }
        });
        root.addEventListener("beforeunload", (e) => { if (A.dirty) { e.preventDefault(); e.returnValue = ""; } });
        // (A project file dropped on the page: a ZIP opens; pictures, sounds and scripts are added.)
        document.addEventListener("dragover", (e) => e.preventDefault());
        document.addEventListener("drop", (e) => {
            e.preventDefault();
            const fs = [...(e.dataTransfer ? e.dataTransfer.files : [])];
            if (fs.length === 1 && /\.zip$/i.test(fs[0].name)) A.openZip(fs[0]);
            else if (fs.length && A.project) takeAssets(fs);
        });
    }

    // (Datalists the page does not declare.)
    for (const id of ["dl-colors", "dl-shapes", "dl-layers"]) if (!$(id)) document.body.append(h("datalist", { id }));
    bind();
    welcome();
})(typeof self !== "undefined" ? self : globalThis);
