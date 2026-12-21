// Part of the Krolmeister Project (2019-2026).
// Progression: how the story unlocks, from the project's own steps and conditions, as a read-only chart.
//
// Boxes are the start, scenes, click places that do something gated (and items used on places), items (and their
// combinations), conversations (and replies that are gated or do something), puzzles, handlers, If steps that do
// something, Lua, and the win. Arrows of two sorts:
//   leads    a box opens another: a click goes to a scene, a step starts a conversation, opens a puzzle, gives an
//            item, starts a timer, wins; a scene holds its gated places, a conversation its replies.
//   unlocks  a box sets what another's condition reads: a flag set, an item given, a puzzle solved (solved.ID), a
//            scene reached, a journal entry or task done, a variable set.
// A box is reached when a reached box leads to it and its conditions can hold with what reached boxes set. Lua is
// opaque: a Lua condition is taken to hold, and names a script mentions count as led to (as the checks do).
// Marked: boxes never reached, flags set but never read, flags read but never set, and cycles of boxes that only
// unlock each other.
(function (root) {
    "use strict";
    const C = (token, fallback) => (root.NeoTheme ? root.NeoTheme.color(token, fallback) : fallback);
    const F = root.NeoFormat || (typeof require !== "undefined" ? require("./format.js") : null);
    const NeoLua = root.NeoLua || (typeof require !== "undefined" ? require("./lua.js") : null);

    const EFFECTS = new Set(["go", "zoom", "talk", "puzzle", "timer", "give", "take", "flag", "var", "journal", "task_add", "task_done", "win", "lose", "lua"]);
    function doesSomething(steps) {
        return (steps || []).some((s) => EFFECTS.has(s.kind) || (s.kind === "if" && doesSomething(s.then)));
    }
    const short = (s, n) => { s = String(s || "").replace(/\s+/g, " ").trim(); return s.length > n ? s.slice(0, n - 1) + "…" : s; };

    // The chart's data: { boxes: [{id, kind, label, sub, target, reached, marks: [text]}], edges: [{from, to, kind, fact}],
    // problems: [{text, box}] }.
    function graph(p, files) {
        files = files || {};
        const boxes = new Map();
        const edges = [];
        const producers = new Map();     // fact -> Set(box id)
        const gates = new Map();         // box id -> [condition]
        const reads = [];                // {fact, box, positive}
        const flagSets = new Map();      // flag -> Set(box id), flags set by steps
        const flagReads = new Set();
        const free = new Set();          // boxes taken as reached (Lua)
        const scenes = new Map(p.scenes.map((s) => [s.id, s]));
        const convs = new Set(p.conversations.map((c) => c.id));
        const puzzles = new Set(p.puzzles.map((z) => z.id));
        const items = new Set(p.items.map((i) => i.id));
        const handlers = new Set(p.handlers.map((h) => h.name));
        const taskIds = new Set(p.tasks.map((t) => t.id));
        const journalIds = new Set(p.journal.map((j) => j.id));
        let luaCount = 0, ifCount = 0;

        const box = (id, kind, label, target, sub) => {
            if (!boxes.has(id)) boxes.set(id, { id, kind, label: label || id, sub: sub || "", target, marks: [] });
            return boxes.get(id);
        };
        const edgeKeys = new Set();
        const edge = (from, to, kind, fact) => {
            const k = from + ">" + to + ">" + kind + ">" + (fact || "");
            if (from === to && kind === "leads") return;
            if (!edgeKeys.has(k)) { edgeKeys.add(k); edges.push({ from, to, kind, fact: fact || "" }); }
        };
        const produce = (boxId, fact) => {
            if (!producers.has(fact)) producers.set(fact, new Set());
            producers.get(fact).add(boxId);
        };
        const gate = (boxId, c) => {
            if (!c || !c.terms || !c.terms.length) return;
            if (!gates.has(boxId)) gates.set(boxId, []);
            gates.get(boxId).push(c);
            for (const t of c.terms) {
                const fact = termFact(t);
                if (t.kind === "flag" && t.name) flagReads.add(t.name);
                if (t.kind === "lua") {
                    const lb = luaBox(t.code, box(boxId).target);
                    free.add(lb.id);
                    edge(lb.id, boxId, "unlocks", "Lua");
                }
                if (fact) reads.push({ fact, box: boxId, positive: termPositive(t) });
            }
        };
        const scenesTarget = (sid, facing, pid) => ({ kind: "scene", id: sid, facing: facing || undefined, place: pid || undefined });
        // (What features in modules of their own are handed: F.extensions' progressStep and progressGraph.)
        const api = { box, edge, produce, gate, scenesTarget, flagReads };

        // Lua: a box of its own; as a step, it leads to what it names in strings, sets the flags it sets, and wins
        // if it wins.
        const luaBox = (code, target, step) => {
            const b = box("lua#" + (++luaCount), "lua", "Lua", target, short(code, 40));
            if (step) luaReach(b.id, code);
            return b;
        };
        const luaReach = (boxId, code) => {
            code = String(code || "");
            for (const s of NeoLua.strings(code)) {
                if (scenes.has(s)) edge(boxId, "scene:" + s, "leads");
                if (convs.has(s)) edge(boxId, "conversation:" + s, "leads");
                if (puzzles.has(s)) edge(boxId, "puzzle:" + s, "leads");
                if (items.has(s)) edge(boxId, "item:" + s, "leads");
                if (handlers.has(s)) edge(boxId, "handler:" + s, "leads");
                if (taskIds.has(s)) produce(boxId, "task:" + s);
                if (journalIds.has(s)) produce(boxId, "journal:" + s);
            }
            for (const m of code.matchAll(/neo\.flag(?:\.([A-Za-z_][A-Za-z0-9_]*)|\[\s*["']([^"']+)["']\s*\])\s*=[^=]/g)) produce(boxId, "flag:" + (m[1] || m[2]));
            if (/neo\.win\s*\(/.test(code)) edge(boxId, "win", "leads");
        };

        // What a list of steps does, put on the box that owns it.
        const owned = new Map();         // box id -> [step], the steps that run there (for a route's state)
        const effects = (steps, owner) => {
            for (const s of steps || []) {
                if (s.kind !== "if") { if (!owned.has(owner)) owned.set(owner, []); owned.get(owner).push(s); }
                switch (s.kind) {
                    case "go": case "zoom": if (scenes.has(s.scene)) edge(owner, "scene:" + s.scene, "leads"); break;
                    case "talk": if (convs.has(s.conversation)) edge(owner, "conversation:" + s.conversation, "leads"); break;
                    case "puzzle": if (puzzles.has(s.puzzle)) edge(owner, "puzzle:" + s.puzzle, "leads"); break;
                    case "timer": if (handlers.has(s.handler)) edge(owner, "handler:" + s.handler, "leads"); break;
                    case "give": if (items.has(s.item)) edge(owner, "item:" + s.item, "leads"); break;
                    case "flag":
                        if (!s.name) break;
                        if (!flagSets.has(s.name)) flagSets.set(s.name, new Set());
                        flagSets.get(s.name).add(owner);
                        if (s.value !== false && s.value !== "false") produce(owner, "flag:" + s.name);
                        break;
                    case "var": if (s.name) produce(owner, "var:" + s.name); break;
                    case "journal": if (s.entry) produce(owner, "journal:" + s.entry); break;
                    case "task_done": if (s.task) produce(owner, "task:" + s.task); break;
                    case "win": edge(owner, "win", "leads"); break;
                    case "lua": edge(owner, luaBox(s.code, box(owner).target, true).id, "leads"); break;
                    default: for (const x of F.extensions) if (x.progressStep) x.progressStep(s, owner, api); break;
                    case "if": {
                        const c = s.when || F.newCondition();
                        if (c.terms && c.terms.length && doesSomething(s.then)) {
                            const ib = box("if#" + (++ifCount), "if", "If", box(owner).target, short(F.conditionExpr(c), 40));
                            edge(owner, ib.id, "leads");
                            gate(ib.id, c);
                            effects(s.then, ib.id);
                        } else {
                            for (const t of (c.terms || [])) if (t.kind === "flag" && t.name) flagReads.add(t.name);
                            effects(s.then, owner);
                        }
                        break;
                    }
                }
            }
        };

        api.effects = effects;

        // The start, and what the game sets at its start.
        box("start", "start", "Start", { kind: "game" });
        if (scenes.has(p.game.start.scene)) edge("start", "scene:" + p.game.start.scene, "leads");
        for (const f of p.flags) if (f.name && f.initial) produce("start", "flag:" + f.name);
        for (const v of p.vars) if (v.name && v.initial !== "" && v.initial != null) produce("start", "var:" + v.name);
        effects(p.game.on_start, "start");
        box("win", "win", "Win", { kind: "game" });

        for (const s of p.scenes) box("scene:" + s.id, "scene", s.title || s.id, scenesTarget(s.id), s.title ? s.id : "scene");
        for (const it of p.items) box("item:" + it.id, "item", it.name || it.id, { kind: "item", id: it.id }, "item");
        for (const c of p.conversations) box("conversation:" + c.id, "conversation", c.id, { kind: "conversation", id: c.id }, "conversation" + (c.with ? " with " + c.with : ""));
        for (const z of p.puzzles) box("puzzle:" + z.id, "puzzle", z.title || z.id, { kind: "puzzle", id: z.id }, "puzzle " + z.kind);
        for (const hd of p.handlers) if (hd.name) box("handler:" + hd.name, "handler", hd.name, { kind: "handlers" }, "handler");

        for (const s of p.scenes) {
            const sb = "scene:" + s.id;
            produce(sb, "visited:" + s.id);
            effects(s.on_enter, sb);
            effects(s.on_leave, sb);
            if (s.back && s.back !== "none" && scenes.has(s.back)) edge(sb, "scene:" + s.back, "leads");
            const views = [{ facing: "", places: s.places }].concat(s.facings.map((f) => ({ facing: f.id, places: f.places })));
            for (const v of views) {
                for (const pl of v.places) {
                    const target = scenesTarget(s.id, v.facing, pl.id);
                    const name = pl.label || pl.id;
                    let owner = sb;
                    const gated = pl.when && pl.when.terms && pl.when.terms.length;
                    if (gated && (doesSomething(pl.click) || pl.uses.length)) {
                        owner = box("place:" + s.id + "/" + (v.facing || "") + "/" + pl.id, "place", name, target, "place in " + s.id).id;
                        edge(sb, owner, "leads");
                        gate(owner, pl.when);
                    } else if (gated) {
                        for (const t of pl.when.terms) if (t.kind === "flag" && t.name) flagReads.add(t.name);
                    }
                    effects(pl.click, owner);
                    for (const u of pl.uses) {
                        if (!u.item) continue;
                        const ub = box("use:" + s.id + "/" + (v.facing || "") + "/" + pl.id + "/" + u.item, "place", u.item + " on " + name, target, "item used in " + s.id);
                        edge(owner, ub.id, "leads");
                        gate(ub.id, { any: false, terms: [{ kind: "item", item: u.item, is: true }] });
                        effects(u.steps, ub.id);
                    }
                }
            }
        }
        for (const it of p.items) {
            for (const c of it.combine) {
                if (!c.with || !doesSomething(c.steps)) continue;
                const cb = box("combine:" + it.id + "+" + c.with, "item", it.id + " with " + c.with, { kind: "item", id: it.id }, "items combined");
                edge("item:" + it.id, cb.id, "leads");
                gate(cb.id, { any: false, terms: [{ kind: "item", item: c.with, is: true }] });
                effects(c.steps, cb.id);
            }
        }
        for (const c of p.conversations) {
            const cb = "conversation:" + c.id;
            effects(c.on_end, cb);
            for (const n of c.nodes) {
                effects(n.steps, cb);
                n.replies.forEach((r, i) => {
                    let owner = cb;
                    const gated = r.when && r.when.terms && r.when.terms.length;
                    const sets = Object.keys(r.set || {}).some((k) => r.set[k]);
                    if (gated || doesSomething(r.steps) || sets) {
                        owner = box("reply:" + c.id + "/" + n.id + "/" + i, "reply", "“" + short(r.text || "reply " + (i + 1), 26) + "”", { kind: "conversation", id: c.id, node: n.id }, "reply in " + c.id).id;
                        edge(cb, owner, "leads");
                        if (gated) gate(owner, r.when);
                    }
                    for (const [k, v] of Object.entries(r.set || {})) if (v) produce(owner, "flag:" + k);
                    effects(r.steps, owner);
                });
            }
        }
        for (const z of p.puzzles) {
            const zb = "puzzle:" + z.id;
            produce(zb, "flag:solved." + z.id);
            effects(z.on_solve, zb);
            effects(z.on_leave, zb);
            effects(z.on_wrong, zb);
            for (const sp of z.spots || []) effects(sp.steps, zb);
            if (z.kind === "custom") luaReach(zb, (z.draw_lua || "") + "\n" + (z.tick_lua || ""));
        }
        for (const hd of p.handlers) if (hd.name) effects(hd.steps, "handler:" + hd.name);
        // (Features in modules of their own: their boxes, and what their steps do.)
        for (const x of F.extensions) if (x.progressGraph) x.progressGraph(p, files, api);
        for (const hn of p.hints) for (const t of (hn.when && hn.when.terms) || []) if (t.kind === "flag" && t.name) flagReads.add(t.name);

        // The maker's scripts: one box, taken as reached.
        const scripts = Object.keys(files).filter((f) => /\.lua$/i.test(f) && !F.isGenerated(f) && !F.leftOut(f)).sort();
        const scriptText = scripts.map((f) => F.text(files[f])).join("\n");
        if (scriptText.replace(/--[^\n]*/g, "").trim()) {
            const sb = box("scripts", "lua", "Lua scripts", { kind: "script", id: p.scripts[0] || scripts[0] }, scripts.length + " file(s)");
            free.add(sb.id);
            luaReach(sb.id, scriptText);
        }
        const luaText = scriptText + "\n" + allStepLua(p);

        // Unlocking arrows: from what sets a fact to what reads it (an item from its own box).
        for (const r of reads) {
            if (!r.positive) continue;
            if (r.fact.startsWith("item:")) { if (boxes.has(r.fact)) edge(r.fact, r.box, "unlocks", r.fact.slice(5)); continue; }
            for (const from of producers.get(r.fact) || []) edge(from, r.box, "unlocks", r.fact.replace(/^[a-z]+:/, ""));
        }

        // Reached: from the start, through leads, wherever the conditions can hold.
        const reached = new Set(["start"]);
        for (const id of free) reached.add(id);
        const order = [...reached];      // the boxes in the order they are reached
        const factHolds = (fact) => {
            if (fact.startsWith("item:")) return reached.has(fact);
            for (const b of producers.get(fact) || []) if (reached.has(b)) return true;
            return false;
        };
        const termHolds = (t) => {
            if (!termPositive(t)) return true;
            const fact = termFact(t);
            if (!fact || fact.startsWith("var:")) return true;
            return factHolds(fact);
        };
        const condHolds = (c) => (c.any ? c.terms.some(termHolds) : c.terms.every(termHolds));
        const into = new Map();
        for (const e of edges) if (e.kind === "leads") { if (!into.has(e.to)) into.set(e.to, []); into.get(e.to).push(e.from); }
        for (let changed = true; changed;) {
            changed = false;
            for (const b of boxes.values()) {
                if (reached.has(b.id)) continue;
                if (!(into.get(b.id) || []).some((f) => reached.has(f))) continue;
                if (!(gates.get(b.id) || []).every(condHolds)) continue;
                reached.add(b.id);
                order.push(b.id);
                changed = true;
            }
        }

        // Marks.
        const problems = [];
        const mark = (id, text) => { const b = boxes.get(id); if (b) { b.marks.push(text); problems.push({ text: b.label + ": " + text, box: id }); } };
        for (const b of boxes.values()) {
            b.reached = reached.has(b.id);
            if (!b.reached) mark(b.id, b.id === "win" ? "nothing leads to the win" : "never reached");
        }
        const initial = new Set(p.flags.filter((f) => f.name && f.initial).map((f) => f.name));
        for (const [name, by] of flagSets) {
            if (flagReads.has(name) || luaText.includes(name)) continue;
            for (const id of by) mark(id, "sets the flag " + name + ", which nothing reads");
        }
        const readBy = new Map();
        for (const r of reads) if (r.fact.startsWith("flag:")) { const n = r.fact.slice(5); if (!readBy.has(n)) readBy.set(n, new Set()); readBy.get(n).add(r.box); }
        for (const [name, by] of readBy) {
            if (flagSets.has(name) || initial.has(name) || producers.has("flag:" + name)) continue;
            for (const id of by) mark(id, "reads the flag " + name + ", which nothing sets");
        }
        for (const comp of cycles([...boxes.keys()], edges)) {
            if (comp.some((id) => reached.has(id))) continue;
            const inside = new Set(comp);
            if (!edges.some((e) => e.kind === "unlocks" && inside.has(e.from) && inside.has(e.to))) continue;
            for (const id of comp) mark(id, "in a cycle that only unlocks itself (" + comp.map((x) => boxes.get(x).label).join(", ") + ")");
        }
        if (boxes.get("win") && edges.some((e) => e.to === "win")) {
            const first = edges.find((e) => e.to === "win");
            boxes.get("win").target = boxes.get(first.from).target;
        }
        // (route: what a route to a box is made from, for the authoring link's jumps, js/authoring-route.js.)
        return { boxes: [...boxes.values()], edges, problems, route: { owned, gates, producers, order, into } };
    }

    function termFact(t) {
        switch (t.kind) {
            case "flag": return t.name ? "flag:" + t.name : null;
            case "item": return t.item ? "item:" + t.item : null;
            case "visited": return t.scene ? "visited:" + t.scene : null;
            case "task": return t.task ? "task:" + t.task : null;
            case "journal": return t.entry ? "journal:" + t.entry : null;
            case "var": return t.name ? "var:" + t.name : null;
        }
        for (const x of F.extensions) { const r = x.termFact && x.termFact(t); if (r != null) return r; }
        return null;
    }
    function termPositive(t) {
        if (t.kind === "var") return true;
        return t.is !== false && t.is !== "false";
    }
    function allStepLua(p) {
        const parts = [];
        F.walk(p, (steps) => { for (const s of steps) if (s.kind === "lua") parts.push(s.code || ""); }, (c) => { for (const t of c.terms) if (t.kind === "lua") parts.push(t.code || ""); });
        for (const z of p.puzzles) parts.push(z.draw_lua || "", z.tick_lua || "");
        return parts.join("\n");
    }

    // Strongly connected parts of more than one box (or a box that unlocks itself), by Tarjan's method.
    function cycles(ids, edges) {
        const out = new Map(ids.map((id) => [id, []]));
        const self = new Set();
        for (const e of edges) { if (out.has(e.from) && out.has(e.to)) out.get(e.from).push(e.to); if (e.from === e.to) self.add(e.from); }
        let n = 0;
        const index = new Map(), low = new Map(), on = new Set(), stack = [], found = [];
        const visit = (v) => {
            // (Iterative, so that a long chain does not run out of stack.)
            const work = [[v, 0]];
            index.set(v, n); low.set(v, n); n++; stack.push(v); on.add(v);
            while (work.length) {
                const top = work[work.length - 1];
                const [u, i] = top;
                const next = out.get(u);
                if (i < next.length) {
                    top[1]++;
                    const w = next[i];
                    if (!index.has(w)) { index.set(w, n); low.set(w, n); n++; stack.push(w); on.add(w); work.push([w, 0]); }
                    else if (on.has(w)) low.set(u, Math.min(low.get(u), index.get(w)));
                } else {
                    work.pop();
                    if (work.length) { const parent = work[work.length - 1][0]; low.set(parent, Math.min(low.get(parent), low.get(u))); }
                    if (low.get(u) === index.get(u)) {
                        const comp = [];
                        let w;
                        do { w = stack.pop(); on.delete(w); comp.push(w); } while (w !== u);
                        if (comp.length > 1 || self.has(u)) found.push(comp);
                    }
                }
            }
        };
        for (const id of ids) if (!index.has(id)) visit(id);
        return found;
    }

    // Layers from the start to the win, by the longest path over the arrows (those closing a cycle left out), and
    // an order in each layer that keeps arrows short. Sets each box's layer and row.
    function layout(g) {
        const ids = g.boxes.map((b) => b.id);
        const out = new Map(ids.map((id) => [id, []]));
        for (const e of g.edges) if (out.has(e.from) && out.has(e.to) && e.from !== e.to) out.get(e.from).push(e.to);
        // Arrows closing a cycle, found depth first from the start, then from every box not yet seen.
        const state = new Map(), back = new Set();
        const order = [];
        const dfs = (v0) => {
            const work = [[v0, 0]];
            state.set(v0, 1);
            while (work.length) {
                const top = work[work.length - 1];
                const [u, i] = top;
                const next = out.get(u);
                if (i < next.length) {
                    top[1]++;
                    const w = next[i];
                    if (state.get(w) === 1) back.add(u + ">" + w);
                    else if (!state.has(w)) { state.set(w, 1); work.push([w, 0]); }
                } else { work.pop(); state.set(u, 2); order.push(u); }
            }
        };
        if (out.has("start")) dfs("start");
        for (const id of ids) if (!state.has(id) && id !== "win") dfs(id);
        if (!state.has("win")) dfs("win");
        order.reverse();
        const layer = new Map(ids.map((id) => [id, 0]));
        for (const u of order) for (const w of out.get(u)) if (!back.has(u + ">" + w)) layer.set(w, Math.max(layer.get(w), layer.get(u) + 1));
        // (A box nothing leads to, other than the start, sits just before the first box it leads to.)
        const hasIn = new Set();
        for (const u of ids) for (const w of out.get(u)) if (!back.has(u + ">" + w)) hasIn.add(w);
        for (const id of ids) {
            const next = out.get(id).filter((w) => !back.has(id + ">" + w)).map((w) => layer.get(w));
            if (id === "start" || hasIn.has(id) || !next.length) continue;
            layer.set(id, Math.max(0, Math.min(...next) - 1));
        }
        let last = 0;
        for (const id of ids) if (id !== "win") last = Math.max(last, layer.get(id));
        layer.set("win", Math.max(layer.get("win"), last + 1));
        const layers = [];
        for (const b of g.boxes) { const l = layer.get(b.id); b.layer = l; (layers[l] = layers[l] || []).push(b); }
        const preds = new Map(ids.map((id) => [id, []]));
        for (const e of g.edges) if (preds.has(e.to) && e.from !== e.to) preds.get(e.to).push(e.from);
        const row = new Map();
        layers.forEach((list) => (list || []).forEach((b, i) => row.set(b.id, i)));
        for (let pass = 0; pass < 3; pass++) {
            for (const list of layers) {
                if (!list) continue;
                const key = (b) => {
                    const ps = preds.get(b.id).filter((x) => layer.get(x) < b.layer);
                    return ps.length ? ps.reduce((s, x) => s + row.get(x), 0) / ps.length : row.get(b.id);
                };
                const keys = new Map(list.map((b) => [b.id, key(b)]));
                list.sort((a, b) => keys.get(a.id) - keys.get(b.id));
                list.forEach((b, i) => row.set(b.id, i));
            }
        }
        for (const b of g.boxes) b.row = row.get(b.id);
        g.layers = layers.map((l) => l || []);
        return g;
    }

    const NeoProgress = { graph, layout, cycles };
    root.NeoProgress = NeoProgress;
    if (typeof module !== "undefined" && module.exports) module.exports = NeoProgress;
    if (typeof document === "undefined") return;

    // ── the page ───────────────────────────────────────────────────────────────
    const A = () => root.NeoApp;
    const BW = 176, BH = 46, GX = 84, GY = 22;
    const SVG = "http://www.w3.org/2000/svg";
    const KIND_COLOR = {
        start: "#d9b44a", win: "#d9b44a", scene: "#4a5568", place: "#7a5a38", item: "#a8862c", conversation: "#6e4a6e",
        reply: "#5b4a78", puzzle: "#2f6f86", handler: "#55606e", if: "#4d6b46", lua: "#3a3d55",
        fact: "#6b5a2e", deduction: "#7a4f2a", document: "#5e6a4a", clue: "#8a3b3b",
    };
    const s = (tag, attrs, ...kids) => {
        const el = document.createElementNS(SVG, tag);
        for (const [k, v] of Object.entries(attrs || {})) if (v != null) el.setAttribute(k, v);
        for (const kid of kids) if (kid != null) el.append(kid.nodeType ? kid : document.createTextNode(String(kid)));
        return el;
    };

    function ProgressView() {
        const { h } = root.NeoForms;
        this.svg = s("svg", { class: "progress-svg" });
        this.wrap = h("div.map-wrap.progress-wrap", null, this.svg);
        this.list = h("ul.progress-problems");
        this.view = { x: 20, y: 20, k: 1 };
        this.el = h("div", { style: "display:flex;flex-direction:column;flex:1;min-height:0" },
            h("div.scene-top", null, h("strong", { text: "Progression" }),
                h("span.hint", { text: "How the story unlocks, from the start (left) to the win (right). Gray: leads to; gold: unlocks (the flag, item or puzzle on it). Red: never reached, a flag set and never read or read and never set, or a cycle. Lua is taken to work. Drag to pan, wheel to zoom, click a box to open it." }),
                h("button.small", { text: "Fit", onclick: () => this.fit() }),
                h("button.small", { text: "+", title: "Zoom in", onclick: () => this.zoomBy(1.25) }),
                h("button.small", { text: "−", title: "Zoom out", onclick: () => this.zoomBy(0.8) })),
            this.wrap, this.list);
        this.draw();
        this.bind();
        requestAnimationFrame(() => this.fit());
    }
    ProgressView.prototype.dispose = function () {};

    ProgressView.prototype.draw = function () {
        const p = A().project;
        const g = layout(graph(p, A().files));
        this.g = g;
        const svg = this.svg;
        svg.textContent = "";
        const red = C("--cv-hidden", "#ef5a4c");
        svg.append(s("defs", null,
            s("marker", { id: "pg-lead", viewBox: "0 0 10 10", refX: 10, refY: 5, markerWidth: 7, markerHeight: 7, orient: "auto-start-reverse" }, s("path", { d: "M0,0 L10,5 L0,10 z", fill: C("--line-on-canvas", "#9aa0aa") })),
            s("marker", { id: "pg-unlock", viewBox: "0 0 10 10", refX: 10, refY: 5, markerWidth: 7, markerHeight: 7, orient: "auto-start-reverse" }, s("path", { d: "M0,0 L10,5 L0,10 z", fill: C("--cv-mark", "#e0b84e") }))));
        const world = s("g", { class: "progress-world" });
        this.world = world;
        svg.append(world);
        const tallest = Math.max(1, ...g.layers.map((l) => l.length));
        const pos = new Map();
        for (const b of g.boxes) {
            const n = g.layers[b.layer].length;
            const top = ((tallest - n) * (BH + GY)) / 2;
            pos.set(b.id, { x: b.layer * (BW + GX), y: top + b.row * (BH + GY) });
        }
        this.pos = pos;
        const byId = new Map(g.boxes.map((b) => [b.id, b]));
        const edgesG = s("g");
        const labelsG = s("g");
        for (const e of g.edges) {
            const a = pos.get(e.from), b = pos.get(e.to);
            if (!a || !b) continue;
            const unlock = e.kind === "unlocks";
            let d;
            if (b.x > a.x) {
                const x1 = a.x + BW, y1 = a.y + BH / 2, x2 = b.x, y2 = b.y + BH / 2, mx = (x1 + x2) / 2;
                d = "M" + x1 + "," + y1 + " C" + mx + "," + y1 + " " + mx + "," + y2 + " " + x2 + "," + y2;
            } else {
                // (Backward or within a layer: a loop below the boxes.)
                const x1 = a.x + BW / 2, y1 = a.y + BH, x2 = b.x + BW / 2, y2 = b.y + BH, dip = Math.max(y1, y2) + 40 + Math.abs(a.x - b.x) / 8;
                d = "M" + x1 + "," + y1 + " C" + x1 + "," + dip + " " + x2 + "," + dip + " " + x2 + "," + y2;
            }
            const both = byId.get(e.from).reached || byId.get(e.to).reached;
            edgesG.append(s("path", { d, fill: "none", stroke: unlock ? C("--cv-mark", "#e0b84e") : C("--line-on-canvas", "#9aa0aa"), "stroke-width": unlock ? 2 : 1.5,
                "stroke-dasharray": unlock ? null : "5 4", opacity: both ? 0.9 : 0.45, "marker-end": unlock ? "url(#pg-unlock)" : "url(#pg-lead)" },
                s("title", null, byId.get(e.from).label + (unlock ? " unlocks " : " leads to ") + byId.get(e.to).label + (e.fact ? " (" + e.fact + ")" : ""))));
            if (unlock && e.fact && b.x > a.x) {
                labelsG.append(s("text", { x: (a.x + BW + b.x) / 2, y: (a.y + b.y + BH) / 2 - 4, "text-anchor": "middle", class: "progress-fact" }, e.fact));
            }
        }
        world.append(edgesG, labelsG);
        for (const b of g.boxes) {
            const { x, y } = pos.get(b.id);
            const bad = b.marks.length > 0;
            const el = s("g", { class: "progress-box", "data-id": b.id, transform: "translate(" + x + "," + y + ")" },
                s("title", null, b.label + (b.sub ? " (" + b.sub + ")" : "") + (bad ? "\n" + b.marks.join("\n") : "")),
                s("rect", { width: BW, height: BH, rx: b.kind === "start" || b.kind === "win" ? 22 : 5, fill: KIND_COLOR[b.kind] || "#555",
                    stroke: bad ? red : "rgba(255,255,255,.55)", "stroke-width": bad ? 3 : 1.2, "stroke-dasharray": b.reached ? null : "6 4" }),
                s("text", { x: 8, y: 18, class: "progress-label" }, short(b.label, 24)),
                s("text", { x: 8, y: 36, class: "progress-sub" }, bad ? "⚠ " + short(b.marks[0], 26) : short(b.sub, 28)));
            world.append(el);
        }
        this.apply();
        // The marks, listed under the chart.
        const { h } = root.NeoForms;
        this.list.textContent = "";
        if (!g.problems.length) this.list.append(h("li.hint", { text: "Nothing marked: every box is reached, and every flag set is read." }));
        for (const pr of g.problems) {
            const li = h("li", null, h("span.lv-error", { text: "● " }), pr.text);
            li.addEventListener("click", () => this.go(pr.box));
            this.list.append(li);
        }
    };

    ProgressView.prototype.go = function (id) {
        const b = this.g.boxes.find((x) => x.id === id);
        if (b && b.target) A().open(b.target);
    };
    ProgressView.prototype.apply = function () {
        if (this.world) this.world.setAttribute("transform", "translate(" + this.view.x + "," + this.view.y + ") scale(" + this.view.k + ")");
    };
    ProgressView.prototype.fit = function () {
        const W = this.wrap.clientWidth || 800, H = this.wrap.clientHeight || 500;
        let x1 = 0, y1 = 0;
        for (const v of this.pos.values()) { x1 = Math.max(x1, v.x + BW); y1 = Math.max(y1, v.y + BH + 60); }
        const k = Math.max(0.2, Math.min(1.4, (W - 40) / Math.max(1, x1), (H - 40) / Math.max(1, y1)));
        this.view = { k, x: Math.max(20, (W - x1 * k) / 2), y: 20 };
        this.apply();
    };
    ProgressView.prototype.zoomBy = function (f, cx, cy) {
        const W = this.wrap.clientWidth || 800, H = this.wrap.clientHeight || 500;
        if (cx == null) { cx = W / 2; cy = H / 2; }
        const k = Math.max(0.15, Math.min(4, this.view.k * f));
        this.view.x = cx - ((cx - this.view.x) * k) / this.view.k;
        this.view.y = cy - ((cy - this.view.y) * k) / this.view.k;
        this.view.k = k;
        this.apply();
    };
    ProgressView.prototype.bind = function () {
        const svg = this.svg;
        let drag = null;
        svg.addEventListener("pointerdown", (e) => {
            const boxEl = e.target.closest && e.target.closest(".progress-box");
            drag = { x: e.clientX, y: e.clientY, vx: this.view.x, vy: this.view.y, moved: false, box: boxEl ? boxEl.getAttribute("data-id") : null };
            if (svg.setPointerCapture) try { svg.setPointerCapture(e.pointerId); } catch (err) { /* a synthetic pointer */ }
        });
        svg.addEventListener("pointermove", (e) => {
            if (!drag) return;
            const dx = e.clientX - drag.x, dy = e.clientY - drag.y;
            if (Math.abs(dx) + Math.abs(dy) > 4) drag.moved = true;
            if (drag.moved) { this.view.x = drag.vx + dx; this.view.y = drag.vy + dy; this.apply(); }
        });
        svg.addEventListener("pointerup", () => {
            const d = drag;
            drag = null;
            if (d && !d.moved && d.box) this.go(d.box);
        });
        svg.addEventListener("wheel", (e) => {
            e.preventDefault();
            const r = svg.getBoundingClientRect();
            this.zoomBy(e.deltaY < 0 ? 1.15 : 1 / 1.15, e.clientX - r.left, e.clientY - r.top);
        }, { passive: false });
    };

    root.ProgressView = ProgressView;
})(typeof self !== "undefined" ? self : globalThis);
