// Part of the Krolmeister Project (2019-2026).
// The authoring link: the editor's side of the two-way protocol with the game playing in Krolmeister's authoring
// player (docs/spec/neo-package-format.md, "The authoring link"), and what the inspector is made from: the map from
// the compiled game's lines to the project's steps, a route's state for a jump to a scene, the session (the state,
// the history of changes with their causes, the watch list, breakpoints, pausing and stepping), snapshots and start
// points kept in the project's authoring/ folder (which the package leaves out), and the files a hot reload sends.
// No page is needed for any of it (tests/author-link.js runs it in Node); js/authoring-panel.js is the page's part.
(function (root) {
    "use strict";
    const F = root.NeoFormat || (typeof require !== "undefined" ? require("./format.js") : null);
    const G = root.NeoProgress || (typeof require !== "undefined" ? require("./progress.js") : null);

    const AU = {};
    AU.PROTOCOL = 1;
    AU.FOLDER = "authoring/";
    AU.SNAPSHOTS = "authoring/snapshots/";
    AU.STARTS = "authoring/starts.json";

    const text = (bytes) => (typeof bytes === "string" ? bytes : new TextDecoder().decode(bytes));
    const enc = new TextEncoder();

    // A short mark of text or bytes (FNV-1a), to tell when something changed.
    AU.mark = function (data) {
        const b = typeof data === "string" ? enc.encode(data) : data;
        let h = 2166136261;
        for (let i = 0; i < b.length; i++) h = Math.imul(h ^ b[i], 16777619);
        return (h >>> 0).toString(16).padStart(8, "0");
    };
    AU.base64 = function (bytes) {
        const A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        let out = "";
        for (let i = 0; i < bytes.length; i += 3) {
            const a = bytes[i], b = bytes[i + 1], c = bytes[i + 2];
            out += A[a >> 2] + A[((a & 3) << 4) | ((b || 0) >> 4)] + (b === undefined ? "=" : A[((b & 15) << 2) | ((c || 0) >> 6)]) + (c === undefined ? "=" : A[c & 63]);
        }
        return out;
    };

    // ── the map from compiled lines to steps ─────────────────────────────────────
    // { steps: [{id, step, where, index, label, line, lines}], at(line) -> entry or null, owner(line) -> entry }.
    // Each step of the project, in F.walk's order, with the lines of game.lua it is compiled to.
    AU.stepMap = function (p) {
        const ids = new Map();
        const steps = [];
        F.walk(p, (list, where) => {
            (list || []).forEach((s, i) => {
                if (ids.has(s)) return;
                ids.set(s, steps.length);
                steps.push({ id: steps.length, step: s, where, index: i, kind: s.kind,
                    label: F.whereText(where) + ", step " + (i + 1) + " (" + s.kind + ")", line: null, lines: [] });
            });
        });
        F.markStep = (s) => (ids.has(s) ? " --@krolstep:" + ids.get(s) : "");
        let code;
        try { code = F.compileLua(p); } finally { F.markStep = null; }
        const byLine = new Map();
        code.split("\n").forEach((l, n) => {
            const m = l.match(/--@krolstep:(\d+)\s*$/);
            if (!m) return;
            const e = steps[Number(m[1])];
            if (e.line == null) e.line = n + 1;
            e.lines.push(n + 1);
            byLine.set(n + 1, e);
        });
        const map = { source: "@" + F.MAIN_SCRIPT, steps, lines: code.split("\n").length };
        map.at = (line) => byLine.get(Number(line)) || null;
        // (A function's first line, as Lua gives where a function begins: the steps it runs begin on the next.)
        map.owner = (line) => byLine.get(Number(line)) || byLine.get(Number(line) + 1) || null;
        map.find = (id) => steps[Number(id)] || null;
        return map;
    };

    // ── a route's state: what the steps on the way to a scene set ────────────────
    // { scene, facing, set: {flags, vars, items, got, journal, tasks, visited}, boxes: [{id, label}], notes: [text] }.
    // From the progression chart (js/progress.js): the scene's box, one box leading to each box needed (the earliest
    // reached), and for each condition on the way one box that makes it hold; then the steps of those boxes, in the
    // order the chart reaches them, played over a new game's state.
    AU.routeTo = function (p, files, scene, facing) {
        const g = G.graph(p, files || {});
        const r = g.route;
        const byId = new Map(g.boxes.map((b) => [b.id, b]));
        const rank = new Map(r.order.map((id, i) => [id, i]));
        const notes = [];
        const target = "scene:" + scene;
        if (!byId.has(target)) return { scene, facing, set: AU.emptySet(), boxes: [], notes: ["there is no scene " + scene] };
        if (!rank.has(target)) notes.push("the progression never reaches " + scene + ": the state is what the steps on the way give, as far as they go");
        const earliest = (ids) => [...(ids || [])].filter((id) => rank.has(id)).sort((a, b) => rank.get(a) - rank.get(b))[0];
        const needed = new Set();
        const factOf = (t) => {
            switch (t.kind) {
                case "flag": return t.name ? "flag:" + t.name : null;
                case "item": return t.item ? "item:" + t.item : null;
                case "visited": return t.scene ? "visited:" + t.scene : null;
                case "task": return t.task ? "task:" + t.task : null;
                case "journal": return t.entry ? "journal:" + t.entry : null;
                case "var": return t.name ? "var:" + t.name : null;
            }
            return null;
        };
        const positive = (t) => t.kind === "var" || (t.is !== false && t.is !== "false");
        const need = (id, depth) => {
            if (needed.has(id) || depth > 400) return;
            needed.add(id);
            if (id === "start") return;
            const from = earliest(r.into.get(id));
            if (from) need(from, depth + 1);
            for (const c of r.gates.get(id) || []) {
                const terms = (c.terms || []).filter(positive);
                const pick = c.any ? terms.slice(0, 1) : terms;
                for (const t of pick) {
                    const fact = factOf(t);
                    if (!fact) continue;
                    if (fact.startsWith("item:")) { if (byId.has(fact)) need(fact, depth + 1); continue; }
                    const by = earliest(r.producers.get(fact));
                    if (by) need(by, depth + 1);
                    else if (!fact.startsWith("var:")) notes.push("nothing on the way makes " + fact.replace(":", " ") + " hold");
                }
            }
        };
        need(target, 0);
        const order = [...needed].sort((a, b) => (rank.has(a) ? rank.get(a) : 1e9) - (rank.has(b) ? rank.get(b) : 1e9));
        const set = AU.emptySet();
        const entry = (list, id) => (p[list].find((x) => x.id === id) || {}).text || "";
        const apply = (s) => {
            switch (s.kind) {
                case "flag": if (s.name) set.flags[s.name] = !(s.value === false || s.value === "false"); break;
                case "var":
                    if (!s.name) break;
                    if (s.op === "add") set.vars[s.name] = (Number(set.vars[s.name]) || 0) + (Number(s.value) || 1);
                    else set.vars[s.name] = isFinite(Number(s.value)) && s.value !== "" ? Number(s.value) : s.value;
                    break;
                case "give":
                    if (s.item && !set.items.includes(s.item)) set.items.push(s.item);
                    if (s.item && !set.got.includes(s.item)) set.got.push(s.item);
                    break;
                case "take": set.items = set.items.filter((x) => x !== s.item); break;
                case "journal": if (s.entry && !set.journal.some((e) => e.id === s.entry)) set.journal.push({ id: s.entry, text: entry("journal", s.entry) }); break;
                case "task_add": if (s.task && !set.tasks.some((t) => t.id === s.task)) set.tasks.push({ id: s.task, text: entry("tasks", s.task), done: false }); break;
                case "task_done": {
                    if (!s.task) break;
                    let t = set.tasks.find((x) => x.id === s.task);
                    if (!t) { t = { id: s.task, text: entry("tasks", s.task), done: false }; set.tasks.push(t); }
                    t.done = true;
                    break;
                }
            }
        };
        const replyOf = (id) => {
            const m = id.match(/^reply:([^/]+)\/([^/]+)\/(\d+)$/);
            if (!m) return null;
            const c = p.conversations.find((x) => x.id === m[1]);
            const n = c && c.nodes.find((x) => x.id === m[2]);
            return n ? n.replies[Number(m[3])] : null;
        };
        const boxes = [];
        for (const id of order) {
            const b = byId.get(id);
            if (!b) continue;
            boxes.push({ id, label: b.label, kind: b.kind });
            if (id === "start" || id === target) continue;   // (a new game's start runs the start's own steps; the scene's own run as it is entered)
            if (b.kind === "lua") { notes.push("Lua on the way (" + (b.sub || b.label) + "): what it sets is not known here"); continue; }
            if (b.kind === "scene") set.visited[id.slice(6)] = 1;
            let steps = r.owned.get(id) || [];
            if (b.kind === "puzzle") {
                const z = p.puzzles.find((x) => "puzzle:" + x.id === id);
                steps = z ? z.on_solve || [] : [];
                set.flags["solved." + id.slice(7)] = true;
            }
            if (b.kind === "reply") {
                const rp = replyOf(id);
                for (const [k, v] of Object.entries((rp && rp.set) || {})) if (v) set.flags[k] = true;
            }
            for (const s of steps) apply(s);
        }
        return { scene, facing: facing || "", set, boxes, notes };
    };
    AU.emptySet = () => ({ flags: {}, vars: {}, items: [], got: [], journal: [], tasks: [], visited: {} });

    // A jump's command: a route's state (or a start point's), with what the author set over it.
    AU.startCommand = function (route, over) {
        over = over || {};
        const set = JSON.parse(JSON.stringify(route.set));
        for (const [k, v] of Object.entries(over.flags || {})) set.flags[k] = v;
        for (const [k, v] of Object.entries(over.vars || {})) set.vars[k] = v;
        for (const it of over.items || []) if (!set.items.includes(it)) set.items.push(it);
        for (const it of over.without || []) set.items = set.items.filter((x) => x !== it);
        if (over.clock && (over.clock.day || over.clock.time)) set.clock = { day: Number(over.clock.day) || undefined, time: over.clock.time || undefined };
        if (over.difficulty) set.difficulty = over.difficulty;
        return { cmd: "start", scene: route.scene, facing: route.facing || undefined, set };
    };

    // ── start points and snapshots, kept in the project ──────────────────────────
    // authoring/starts.json: { starts: [{name, scene, facing, over: {flags, vars, items, without, clock, difficulty},
    // note}] }; a start point's state is its scene's route as the game is now, with `over` set over it.
    AU.readStarts = function (files) {
        const raw = files && files[AU.STARTS];
        if (!raw) return [];
        try { const j = JSON.parse(text(raw)); return Array.isArray(j.starts) ? j.starts : []; } catch (e) { return []; }
    };
    AU.startsText = (list) => JSON.stringify({ starts: list }, null, 2) + "\n";

    // authoring/snapshots/NAME.json: { name, made, mark (the compiled game's, as it was), about, values (flags, vars,
    // items, scene, facing as the inspector showed them), state (the runtime's own, as Lua text) }.
    AU.slug = (name) => String(name || "snapshot").toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "") || "snapshot";
    AU.gameMark = (p) => AU.mark(F.compileLua(p));
    AU.snapshotRecord = function (name, reply, values, p, made) {
        return { name, made: made || new Date().toISOString(), mark: AU.gameMark(p), about: reply.about || {}, values: values || {}, state: reply.state };
    };
    AU.snapshotPath = (name) => AU.SNAPSHOTS + AU.slug(name) + ".json";
    AU.readSnapshots = function (files) {
        const out = [];
        for (const path of Object.keys(files || {}).sort()) {
            if (!path.startsWith(AU.SNAPSHOTS) || !/\.json$/i.test(path)) continue;
            try { const j = JSON.parse(text(files[path])); if (j && j.state) out.push(Object.assign({ path }, j)); } catch (e) { /* not a snapshot */ }
        }
        return out;
    };
    // What a snapshot no longer fits in the project as it is now (before it is put back; the runtime says the rest).
    AU.snapshotNotes = function (snap, p) {
        const notes = [];
        if (snap.mark && snap.mark !== AU.gameMark(p)) notes.push("the game has changed since this snapshot was taken");
        const v = snap.values || {};
        const scene = p.scenes.find((s) => s.id === v.scene);
        if (v.scene && !scene) notes.push("its scene " + v.scene + " is no longer in the game: it cannot be put back");
        else if (scene && v.facing && scene.facings.length && !scene.facings.some((f) => f.id === v.facing)) notes.push("its scene " + v.scene + " no longer has the facing " + v.facing);
        const items = new Set(p.items.map((x) => x.id));
        for (const it of v.items || []) if (!items.has(it)) notes.push("the item " + it + " it carries is no longer in the game");
        const known = new Set(p.flags.map((f) => f.name));
        F.walk(p, (steps) => { for (const s of steps || []) if (s.kind === "flag" && s.name) known.add(s.name); },
            (c) => { for (const t of c.terms || []) if (t.kind === "flag" && t.name) known.add(t.name); });
        for (const k of Object.keys(v.flags || {})) if (!/^(solved|lost)\./.test(k) && !known.has(k)) notes.push("the flag " + k + " is no longer used by the game's steps");
        return notes;
    };

    // ── hot reload ────────────────────────────────────────────────────────────────
    // The reload command for the project now: every file of the package whose bytes differ from those `sent` last
    // (a map of path to mark; the package's own first), text as text and the rest as base64; the manifest beside.
    AU.reloadCommand = function (p, files, view, sent) {
        const members = F.packageMembers(p, files, view);
        const out = {}, marks = {};
        let count = 0;
        for (const [path, data] of members) {
            const bytes = typeof data === "string" ? enc.encode(data) : data;
            const m = AU.mark(bytes);
            marks[path] = m;
            if (sent && sent[path] === m) continue;
            count++;
            out[path] = /\.(lua|json|txt|csv)$/i.test(path) ? text(bytes) : { b64: AU.base64(bytes) };
        }
        const manifest = JSON.parse(text(members.find(([path]) => path === "manifest.json")[1]));
        return { command: { cmd: "reload", files: out, manifest }, marks, count };
    };
    AU.packageMarks = function (p, files, view) {
        const marks = {};
        for (const [path, data] of F.packageMembers(p, files, view)) marks[path] = AU.mark(typeof data === "string" ? enc.encode(data) : data);
        return marks;
    };

    // ── causes, in words ─────────────────────────────────────────────────────────
    AU.causeText = function (cause, p) {
        if (!cause) return "";
        const sceneTitle = (id) => { const s = p && p.scenes.find((x) => x.id === id); return s && s.title ? s.title : id; };
        const placeLabel = (scene, facing, id) => {
            const s = p && p.scenes.find((x) => x.id === scene);
            if (!s) return id;
            const views = [s.places].concat(s.facings.filter((f) => !facing || f.id === facing).map((f) => f.places));
            for (const list of views) { const pl = (list || []).find((x) => x.id === id); if (pl) return pl.label || pl.id; }
            return id;
        };
        switch (cause.kind) {
            case "place": return "click on " + placeLabel(cause.scene, cause.facing, cause.place) + " in " + sceneTitle(cause.scene) + (cause.facing ? " (" + cause.facing + ")" : "") + (cause.item ? ", with " + cause.item : "");
            case "item": return cause.held ? cause.held + " used with " + cause.item : "item " + cause.item;
            case "reply": return "reply " + (Number(cause.reply) + 1) + " in " + cause.conversation + ", part " + cause.node;
            case "node": return "conversation " + cause.conversation + ", part " + cause.node;
            case "conversation_end": return "end of conversation " + cause.conversation;
            case "enter": return "entering " + sceneTitle(cause.scene);
            case "handler": return "handler " + cause.name;
            case "start": return "the game's start";
            case "puzzle": return "puzzle " + cause.puzzle + (cause.part ? " (" + cause.part.replace("_", " ") + ")" : "");
            case "editor": return "the editor";
            case "runtime": return "the runtime";
        }
        return cause.kind;
    };
    // Where in the project a line of the game's Lua is: the step (by the map), or the script and line.
    AU.lineText = function (at, map) {
        if (!at) return "";
        if (map && at.source === map.source) {
            const e = map.at(at.line);
            return e ? e.label : "game.lua line " + at.line;
        }
        return String(at.source || "").replace(/^@/, "") + " line " + at.line;
    };

    // ── a session: the protocol, and the model the inspector shows ───────────────
    // transport: { send(message) }, and session.receive(message) for what comes back: {type: "reply", reply} or
    // {type: "events", events}. Replies are matched to requests by id.
    function Session(transport, opts) {
        this.transport = transport;
        this.opts = opts || {};
        this.next = 1;
        this.waiting = new Map();
        this.state = null;
        this.history = [];
        this.log = [];
        this.watch = [];        // [{kind: "flag"|"var"|"keep"|"item"|"lua", name}]
        this.breaks = [];       // [{kind, name, value, op, scene, facing, puzzle, conversation, item, step, source, line, on}]
        this.paused = null;
        this.hits = [];
        this.listeners = [];
        this.map = null;
        this.project = null;
        this.hello = null;
    }
    Session.prototype.on = function (fn) { this.listeners.push(fn); };
    Session.prototype.tell = function (what, data) { for (const fn of this.listeners) fn(what, data); };
    Session.prototype.setProject = function (p) {
        this.project = p;
        try { this.map = AU.stepMap(p); } catch (e) { this.map = null; }
    };
    Session.prototype.request = function (cmd) {
        const id = this.next++;
        const out = Object.assign({ id }, cmd);
        return new Promise((resolve) => {
            this.waiting.set(id, resolve);
            this.transport.send(out);
        });
    };
    Session.prototype.receive = function (m) {
        if (!m) return;
        if (m.type === "reply" && m.reply) {
            const r = m.reply;
            if (r.events) this.take(r.events);
            if (r.state) this.setState(r.state);
            const done = this.waiting.get(r.re);
            if (done) { this.waiting.delete(r.re); done(r); }
        } else if (m.type === "events" && m.events) {
            this.take(m.events);
        } else if (m.type === "log" && m.text) {
            this.addLog({ ev: "log", text: m.text, from: "engine" });
        }
    };
    Session.prototype.setState = function (s) {
        this.state = s;
        this.paused = s.paused || null;
        this.tell("state", s);
    };
    Session.prototype.addLog = function (ev) {
        this.log.push(ev);
        if (this.log.length > 1000) this.log.shift();
        this.tell("log", ev);
    };
    // The history's entries: {t, f, kind, text, cause, step, ev}.
    Session.prototype.take = function (events) {
        const p = this.project;
        for (const ev of events) {
            let entry = null;
            const cause = AU.causeText(ev.cause, p);
            const step = ev.at ? AU.lineText(ev.at, this.map) : (ev.fn && this.map && ev.fn.source === this.map.source && this.map.owner(ev.fn.line) ? this.map.owner(ev.fn.line).label.replace(/, step \d+ \([^)]*\)$/, "") : "");
            switch (ev.ev) {
                case "change": entry = { kind: ev.what, text: ev.what + " " + ev.name + ": " + show(ev.old) + " → " + show(ev.new) }; break;
                case "scene": entry = { kind: "scene", text: "scene " + ev.scene + (ev.facing ? " (" + ev.facing + ")" : "") }; break;
                case "talk": entry = { kind: "talk", text: "conversation " + ev.conversation + " began" }; break;
                case "talk_node": entry = { kind: "talk", text: "conversation " + ev.conversation + ", part " + ev.node }; break;
                case "talk_end": entry = { kind: "talk", text: "conversation " + ev.conversation + " ended" }; break;
                case "reply": entry = { kind: "reply", text: "reply chosen: " + (ev.text || "") }; break;
                case "puzzle_open": entry = { kind: "puzzle", text: "puzzle " + ev.puzzle + " opened" }; break;
                case "puzzle_close": entry = { kind: "puzzle", text: "puzzle " + ev.puzzle + (ev.solved ? " closed, solved" : " closed") }; break;
                case "puzzle_solved": entry = { kind: "puzzle", text: "puzzle " + ev.puzzle + " solved" }; break;
                case "ending": entry = { kind: "ending", text: (ev.kind === "win" ? "won" : "lost") + (ev.text ? ": " + ev.text : "") }; break;
                case "error": {
                    const where = ev.line ? AU.lineText({ source: ev.source, line: ev.line }, this.map) : "";
                    this.addLog(Object.assign({}, ev, { where, causeText: cause }));
                    entry = { kind: "error", text: "error: " + ev.text + (where ? " (at " + where + ")" : "") };
                    break;
                }
                case "log": this.addLog(ev); break;
                case "hit": this.hits.push(ev); this.tell("hit", ev); break;
                case "paused": this.paused = ev.reason; if (ev.state) this.setState(ev.state); this.tell("paused", ev.reason); break;
                case "resumed": this.paused = null; this.tell("resumed", ev); break;
            }
            if (entry) {
                entry.t = ev.t; entry.f = ev.f; entry.cause = cause; entry.step = step; entry.ev = ev;
                this.history.push(entry);
                if (this.history.length > 5000) this.history.shift();
                this.tell("history", entry);
            }
        }
    };
    function show(v) { return v === undefined || v === null ? "none" : typeof v === "string" ? JSON.stringify(v) : String(v); }
    AU.show = show;

    // The breakpoints as the runtime takes them: a step's become the line it is compiled to.
    Session.prototype.wireBreaks = function () {
        const out = [];
        for (const b of this.breaks) {
            if (b.on === false) continue;
            if (b.kind === "step") {
                const e = this.map && this.map.find(b.step);
                if (e && e.line) out.push({ kind: "line", source: this.map.source, line: e.line, step: b.step });
            } else if (b.kind === "line") {
                out.push({ kind: "line", source: String(b.source || "").startsWith("@") ? b.source : "@" + b.source, line: Number(b.line) });
            } else {
                out.push(Object.assign({}, b));
            }
        }
        return out;
    };
    Session.prototype.sendBreaks = function () { return this.request({ cmd: "breaks", list: this.wireBreaks() }); };
    Session.prototype.start = async function () {
        const r = await this.request({ cmd: "hello", protocol: AU.PROTOCOL });
        this.hello = r;
        if (r.ok && this.breaks.length) await this.sendBreaks();
        this.tell("hello", r);
        return r;
    };
    // The watch list's values from the state (a Lua watch is asked of the runtime).
    Session.prototype.watchValues = async function () {
        const s = this.state || {};
        const out = [];
        for (const w of this.watch) {
            let v;
            if (w.kind === "flag") v = (s.flags || {})[w.name];
            else if (w.kind === "var") v = (s.vars || {})[w.name];
            else if (w.kind === "keep") v = (s.keep || {})[w.name];
            else if (w.kind === "item") v = (s.items || []).includes(w.name);
            else if (w.kind === "lua") { const r = await this.request({ cmd: "eval", code: w.name }); v = r.ok ? r.value : "(" + r.error + ")"; }
            out.push({ watch: w, value: v });
        }
        return out;
    };
    AU.Session = Session;

    root.NeoAuthoring = AU;
    if (typeof module !== "undefined" && module.exports) module.exports = AU;
})(typeof self !== "undefined" ? self : globalThis);
