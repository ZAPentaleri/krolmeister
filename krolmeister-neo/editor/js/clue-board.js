// Part of the Krolmeister Project (2019-2026).
// The clue board: the mystery planned as cards and the links between them, kept in the project's clue-board.json
// (left out of packages). Cards are suspects, motives, means, opportunities, clues, red herrings, alibis, the truth
// (the solution) and notes; a card the player finds is linked to where it is found (a scene, click place, reply,
// conversation, document, puzzle, item, fact or deduction). The checks ask that every clue the solution needs can be
// found, that each suspect has a red herring or an alibi, and that no clue is only found after it is needed; the
// order comes from the progression chart (js/progress.js), or from a play-through (tests/clue-board.js).
//
// clue-board.json: { format: "krolmeister-clue-board", version: 1, title, cards: [{ id, type, title, text, x, y,
//   found: [{ kind, ref }], needed_at: { kind, ref } }], links: [{ from, to, label }] }
// A link's meaning comes from the cards it joins: truth and suspect (the culprit); truth and clue (the solution
// needs it); suspect and motive, means, opportunity or alibi (theirs); suspect and clue or red herring (pointing at
// them); clue and motive, means or opportunity (showing it).
(function (root) {
    "use strict";
    const F = root.NeoFormat || (typeof require !== "undefined" ? require("./format.js") : null);
    const NeoLua = root.NeoLua || (typeof require !== "undefined" ? require("./lua.js") : null);
    const Progress = () => root.NeoProgress || (typeof require !== "undefined" ? require("./progress.js") : null);

    const B = {};
    B.FILE = "clue-board.json";
    B.FORMAT = "krolmeister-clue-board";
    B.TYPES = {
        suspect: { label: "Suspect", color: "#8a3b3b" }, motive: { label: "Motive", color: "#7a4f2a" },
        means: { label: "Means", color: "#6b5a2e" }, opportunity: { label: "Opportunity", color: "#5e6a4a" },
        clue: { label: "Clue", color: "#2f6f86" }, red_herring: { label: "Red herring", color: "#9b5a2a" },
        alibi: { label: "Alibi", color: "#4d6b46" }, truth: { label: "The truth", color: "#a8862c" }, note: { label: "Note", color: "#55606e" },
    };
    // Where a card is found (and where the solution is needed): "kind:ref".
    B.FOUND_KINDS = ["scene", "place", "conversation", "reply", "document", "puzzle", "item", "fact", "deduction"];
    B.NEEDED_KINDS = ["win", "puzzle", "conversation", "reply", "scene", "deduction"];
    B.REF_HINT = {
        scene: "scene id", place: "scene/place", conversation: "conversation id", reply: "conversation/part/reply number",
        document: "document id", puzzle: "puzzle id", item: "item id", fact: "fact id", deduction: "deduction id", win: "(the win)",
    };

    B.newBoard = () => ({ format: B.FORMAT, version: 1, title: "", cards: [], links: [] });
    B.newCard = (id, type) => ({ id, type: type || "clue", title: "", text: "", x: 40, y: 40, found: [], needed_at: { kind: "", ref: "" } });
    B.normalize = function (b) {
        b = b && typeof b === "object" ? b : {};
        const out = Object.assign(B.newBoard(), b);
        out.cards = (Array.isArray(out.cards) ? out.cards : []).map((c) => {
            const x = Object.assign(B.newCard(c.id || "", c.type), c);
            x.found = (Array.isArray(x.found) ? x.found : []).map((f) => ({ kind: f.kind || "", ref: f.ref || "" }));
            x.needed_at = Object.assign({ kind: "", ref: "" }, x.needed_at || {});
            x.x = Number(x.x) || 0; x.y = Number(x.y) || 0;
            return x;
        });
        out.links = (Array.isArray(out.links) ? out.links : []).map((l) => ({ from: l.from || "", to: l.to || "", label: l.label || "" }));
        return out;
    };
    // The board of a project's files (an empty one when there is none, or it cannot be read).
    B.read = function (files) {
        const data = files && files[B.FILE];
        if (!data) return null;
        try { return B.normalize(JSON.parse(F.text(data))); } catch (e) { return B.normalize({ broken: String(e.message || e) }); }
    };
    B.text = (board) => JSON.stringify(board, null, 2) + "\n";
    B.key = (f) => (f && f.kind ? f.kind + (f.kind === "win" ? "" : ":" + (f.ref || "")) : "");

    // ── what the cards mean ───────────────────────────────────────────────────
    B.model = function (board) {
        const cards = new Map(board.cards.map((c) => [c.id, c]));
        const linked = (id) => {
            const out = [];
            for (const l of board.links) {
                if (l.from === id && cards.has(l.to)) out.push(cards.get(l.to));
                else if (l.to === id && cards.has(l.from)) out.push(cards.get(l.from));
            }
            return out;
        };
        const of = (c, type) => linked(c.id).filter((x) => x.type === type);
        const truths = board.cards.filter((c) => c.type === "truth");
        const truth = truths[0] || null;
        const culprits = truth ? of(truth, "suspect") : [];
        const needed = truth ? of(truth, "clue") : [];
        const suspects = board.cards.filter((c) => c.type === "suspect").map((s) => ({
            card: s, motive: of(s, "motive"), means: of(s, "means"), opportunity: of(s, "opportunity"), alibi: of(s, "alibi"),
            red_herring: of(s, "red_herring"), clue: of(s, "clue"), culprit: culprits.includes(s),
        }));
        return { cards, linked, of, truths, truth, culprits, needed, suspects };
    };

    // ── checks ────────────────────────────────────────────────────────────────
    // ctx: { exists(kind, ref) -> true | false | null (cannot tell), reached(kind, ref) -> true | false | null,
    //        rank(key) -> a number in the order of play (lower sooner) or null, order: "progression" | "play-through" | "" }
    // Gives [{ level, text, card }].
    B.check = function (board, ctx) {
        ctx = ctx || {};
        const out = [];
        const add = (level, text, card) => out.push({ level, text, card: card ? card.id : null });
        if (board.broken) { add("error", "clue-board.json cannot be read: " + board.broken); return out; }
        const m = B.model(board);
        const name = (c) => (c.title || c.id) + " (" + (B.TYPES[c.type] ? B.TYPES[c.type].label.toLowerCase() : c.type) + ")";
        const seen = new Set();
        for (const c of board.cards) {
            if (!c.id) add("error", "A card has no id.", c);
            else if (seen.has(c.id)) add("error", "Two cards share the id '" + c.id + "'.", c);
            seen.add(c.id);
            if (!B.TYPES[c.type]) add("warning", "The card " + c.id + " is of an unknown type '" + c.type + "'.", c);
        }
        for (const l of board.links) if (!m.cards.has(l.from) || !m.cards.has(l.to)) add("error", "A link joins a card that is not on the board (" + l.from + " to " + l.to + ").");
        if (!board.cards.length) return out;
        if (!m.truth) add("warning", "The board has no card for the truth (the solution).");
        if (m.truths.length > 1) add("error", "The board has " + m.truths.length + " cards for the truth; the mystery has one solution.", m.truths[1]);
        if (m.truth && !m.culprits.length) add("warning", "The truth names no culprit: link it to a suspect.", m.truth);
        if (m.truth && !m.needed.length) add("warning", "The truth rests on no clue: link it to the clues that prove it.", m.truth);
        for (const s of m.suspects) {
            if (!s.alibi.length && !s.red_herring.length) add("warning", "The suspect " + name(s.card) + " has neither a red herring nor an alibi.", s.card);
            if (s.culprit) for (const k of ["motive", "means", "opportunity"]) if (!s[k].length) add("warning", "The culprit " + name(s.card) + " has no " + k + ".", s.card);
        }
        const foundCheck = (c, must) => {
            if (!c.found.length) {
                add(must ? "error" : "warning", must ? "The solution needs " + name(c) + ", but the player finds it nowhere." : "The player never meets " + name(c) + ": it is found nowhere.", c);
                return;
            }
            for (const f of c.found) {
                if (!B.FOUND_KINDS.includes(f.kind)) { add("error", name(c) + " is found at an unknown kind of place '" + f.kind + "'.", c); continue; }
                if (!f.ref) { add("error", name(c) + " is found at a " + f.kind + " with no id.", c); continue; }
                const e = ctx.exists ? ctx.exists(f.kind, f.ref) : null;
                if (e === false) add("error", name(c) + " is found at the " + f.kind + " '" + f.ref + "', which the game does not have.", c);
                const r = e !== false && ctx.reached ? ctx.reached(f.kind, f.ref) : null;
                if (r === false) add(must ? "error" : "warning", name(c) + " is found at the " + f.kind + " '" + f.ref + "', which the player never reaches.", c);
            }
        };
        for (const c of board.cards) {
            if (c.type === "clue") foundCheck(c, m.needed.includes(c));
            else if (c.type === "red_herring" || c.type === "alibi") foundCheck(c, false);
        }
        // (No clue only found after it is needed: the earliest place it is found comes before where it is needed.)
        const neededAt = (c) => (c.needed_at && c.needed_at.kind ? c.needed_at : (m.truth && m.truth.needed_at && m.truth.needed_at.kind ? m.truth.needed_at : { kind: "win", ref: "" }));
        if (ctx.rank) {
            for (const c of m.needed) {
                const at = neededAt(c);
                if (at.kind !== "win" && ctx.exists && ctx.exists(at.kind, at.ref) === false) { add("error", "The solution is needed at the " + at.kind + " '" + at.ref + "', which the game does not have.", c); continue; }
                const need = ctx.rank(B.key(at));
                const ranks = c.found.map((f) => ctx.rank(B.key(f))).filter((x) => x != null);
                if (need == null) { if (ctx.order === "play-through") add("warning", "The play-through never reached " + (at.kind === "win" ? "the win" : "the " + at.kind + " '" + at.ref + "'") + ", where " + name(c) + " is needed.", c); continue; }
                if (!ranks.length) { if (c.found.length && ctx.order === "play-through") add("warning", "The play-through never found " + name(c) + " before the end.", c); continue; }
                if (Math.min(...ranks) > need) add("error", name(c) + " is only found after it is needed (" + (at.kind === "win" ? "at the win" : "at the " + at.kind + " '" + at.ref + "'") + ", by the " + ctx.order + ").", c);
            }
        }
        return out;
    };

    // ── the project as the checks see it ──────────────────────────────────────
    // What the editor's project has; for a game written in Lua, names its scripts mention count (null: cannot tell).
    B.projectContext = function (p, files) {
        const lua = Object.keys(files || {}).filter((f) => /\.lua$/i.test(f) && !F.isGenerated(f) && !F.leftOut(f)).map((f) => F.text(files[f])).join("\n");
        const mentioned = new Set(NeoLua.strings(lua));
        const scenes = new Map(p.scenes.map((s) => [s.id, s]));
        const convs = new Map(p.conversations.map((c) => [c.id, c]));
        const facts = new Set((p.knowledge ? p.knowledge.facts : []).map((f) => f.id));
        for (const d of p.knowledge ? p.knowledge.deductions : []) if (!d.learn && d.text) facts.add("deduction." + d.id);
        const lookup = {
            scene: (r) => scenes.has(r),
            place: (r) => { const [s, pl] = r.split("/"); const sc = scenes.get(s); return !!sc && sc.places.concat(...sc.facings.map((f) => f.places)).some((x) => x.id === pl); },
            conversation: (r) => convs.has(r),
            reply: (r) => { const [c, n, i] = r.split("/"); const cv = convs.get(c); const nd = cv && cv.nodes.find((x) => x.id === n); return !!nd && Number(i) >= 1 && Number(i) <= nd.replies.length; },
            document: (r) => (p.documents || []).some((d) => d.id === r),
            puzzle: (r) => p.puzzles.some((z) => z.id === r),
            item: (r) => p.items.some((i) => i.id === r),
            fact: (r) => facts.has(r),
            deduction: (r) => (p.knowledge ? p.knowledge.deductions : []).some((d) => d.id === r),
        };
        const exists = (kind, ref) => {
            if (kind === "win") return true;
            if (!lookup[kind]) return false;
            if (lookup[kind](ref)) return true;
            // (Lua may define it: its parts named in strings count, and then it cannot be told.)
            const parts = String(ref).split("/");
            if (parts.every((x) => mentioned.has(x) || /^\d+$/.test(x))) return null;
            return lua.trim() ? null : false;
        };
        // (The progression chart: each place the card names is a box; its layer is its order of play.)
        const g = Progress().graph(p, files);
        Progress().layout(g);
        const boxes = new Map(g.boxes.map((b) => [b.id, b]));
        const boxOf = (kind, ref) => B.boxFor(kind, ref, boxes, p, g);
        return {
            exists, order: "progression",
            reached: (kind, ref) => { const b = boxOf(kind, ref); return b ? b.reached : null; },
            rank: (key) => { const [kind, ...rest] = key.split(":"); const b = boxOf(kind, rest.join(":")); return b ? b.layer : null; },
            graph: g,
        };
    };
    // The progression box a found-at or needed-at names (null when the chart has none).
    B.boxFor = function (kind, ref, boxes, p, g) {
        const get = (id) => boxes.get(id) || null;
        switch (kind) {
            case "win": return get("win");
            case "scene": return get("scene:" + ref);
            case "place": {
                const [s, pl] = String(ref).split("/");
                for (const b of boxes.values()) if (b.id.startsWith("place:" + s + "/") && b.id.endsWith("/" + pl)) return b;
                return get("scene:" + s);
            }
            case "conversation": return get("conversation:" + ref);
            case "reply": { const [c, n, i] = String(ref).split("/"); return get("reply:" + c + "/" + n + "/" + (Number(i) - 1)) || get("conversation:" + c); }
            case "document": return get("document:" + ref);
            case "puzzle": return get("puzzle:" + ref);
            case "item": return get("item:" + ref);
            case "deduction": return get("deduction:" + ref);
            case "fact": {
                // (The first box, in the chart's order, that teaches it.)
                let best = null;
                for (const e of g.edges) if (e.kind === "unlocks" && e.fact === ref) { const b = get(e.from); if (b && (!best || b.layer < best.layer)) best = b; }
                if (best) return best;
                for (const b of boxes.values()) if (b.teaches && b.teaches.includes(ref) && (!best || (b.layer || 0) < (best.layer || 0))) best = b;
                return best;
            }
        }
        return null;
    };

    // The board in the progression chart: each card that is found becomes a box, led to from where it is found, and
    // a clue the solution needs points on to where it is needed.
    B.progressGraph = function (p, files, api) {
        const board = B.read(files);
        if (!board || board.broken) return;
        const m = B.model(board);
        const idOf = (kind, ref) => {
            switch (kind) {
                case "win": return "win";
                case "scene": return "scene:" + ref;
                case "conversation": return "conversation:" + ref;
                case "document": return "document:" + ref;
                case "puzzle": return "puzzle:" + ref;
                case "item": return "item:" + ref;
                case "deduction": return "deduction:" + ref;
                case "place": return "scene:" + String(ref).split("/")[0];
                case "reply": return "conversation:" + String(ref).split("/")[0];
            }
            return null;
        };
        for (const c of board.cards) {
            if (!["clue", "red_herring", "alibi"].includes(c.type) || !c.found.length) continue;
            const b = api.box("clue:" + c.id, "clue", c.title || c.id, { kind: "board", id: c.id }, B.TYPES[c.type].label.toLowerCase());
            for (const f of c.found) {
                if (f.kind === "fact") { api.produce(b.id, "clue-found:" + c.id); api.gate(b.id, { any: true, terms: [{ kind: "knows", fact: f.ref, is: true }] }); api.edge("start", b.id, "leads"); continue; }
                const from = idOf(f.kind, f.ref);
                if (from) api.edge(from, b.id, "leads");
            }
            if (m.needed.includes(c)) {
                const at = c.needed_at && c.needed_at.kind ? c.needed_at : (m.truth && m.truth.needed_at && m.truth.needed_at.kind ? m.truth.needed_at : { kind: "win" });
                const to = idOf(at.kind, at.ref);
                if (to) api.edge(b.id, to, "unlocks", "clue " + (c.title || c.id));
            }
        }
    };

    // ── a play-through as the checks' order ───────────────────────────────────
    // What krolneo printed for a script that turned the trace on ("test trace 1") and listed the game's names ("test
    // names"): the names the game defines, and for each place a card may name ("kind:ref"), the first line of the
    // log that reached it. Gives { names (a set of "kind ref"), rank(key), exists(kind, ref) }.
    B.readPlayThrough = function (log) {
        const names = new Set();
        const first = new Map();
        let inNames = false, n = 0;
        const seen = (key) => { if (!first.has(key)) first.set(key, n); };
        for (const raw of String(log).split(/\r?\n/)) {
            if (raw.startsWith("> ")) { inNames = raw.trim() === "> test names"; continue; }
            const named = inNames && raw.match(/^(fact|deduction|document|scene|place|conversation|reply|item) (\S+)$/);
            if (named) { names.add(named[1] + " " + named[2]); continue; }
            const m = raw.match(/^\s+\| (.*)$/);
            if (!m) continue;
            n++;
            const line = m[1];
            let x;
            if ((x = line.match(/^scene: (\S+)/))) seen("scene:" + x[1]);
            else if ((x = line.match(/^click: (\S+)/))) seen("place:" + x[1]);
            else if ((x = line.match(/^talk: (\S+)/))) seen("conversation:" + x[1]);
            else if ((x = line.match(/^replied: (\S+)/))) seen("reply:" + x[1]);
            else if ((x = line.match(/^puzzle solved: (\S+)/))) { seen("puzzle:" + x[1]); names.add("puzzle " + x[1]); }
            else if ((x = line.match(/^item given: (\S+)/))) seen("item:" + x[1]);
            else if ((x = line.match(/^deduced: (\S+)/))) seen("deduction:" + x[1]);
            else if ((x = line.match(/^(?:document: (\S+)|reading: (\S+) page)/))) seen("document:" + (x[1] || x[2]));
            else if (/^won: /.test(line)) seen("win");
            else if ((x = line.match(/^learned: (\S+) \(([a-z]+):(.*)\)$/))) {
                seen("fact:" + x[1]);
                const [kind, ref] = [x[2], x[3]];
                if (kind === "place" || kind === "reply") seen(kind + ":" + ref);
                else if (kind === "document" || kind === "conversation") seen(kind + ":" + ref.split("/")[0]);
                else if (kind === "puzzle" || kind === "item" || kind === "deduction") seen(kind + ":" + ref);
            }
        }
        // (What the game defines as it starts, or what the play-through met: a conversation may be defined later.)
        const exists = (kind, ref) => {
            if (kind === "win" || first.has(kind + ":" + ref) || names.has(kind + " " + ref)) return true;
            return kind === "puzzle" ? null : false;
        };
        return { names, rank: (key) => (first.has(key) ? first.get(key) : null), exists };
    };

    // ── the writer's view: the mystery as a printable page ────────────────────
    const esc = (s) => String(s == null ? "" : s).replace(/[&<>"]/g, (ch) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[ch]));
    const where = (f) => (f.kind === "win" ? "the win" : f.kind + " " + f.ref);
    // A page of HTML for writers: the solution, the suspects, the clues and where each is found, the knowledge and
    // the documents' words, and what the checks found. problems: B.check's; p (optional): the project.
    B.writersView = function (board, p, problems) {
        const m = B.model(board);
        const title = board.title || (p && p.game.title) || "The mystery";
        const list = (xs) => (xs.length ? xs.map((x) => esc(x.title || x.id)).join(", ") : "<i>none</i>");
        const out = [];
        out.push("<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\"><title>" + esc(title) + ": writer's view</title><style>",
            "body{font:15px/1.5 Georgia,serif;color:#222;max-width:820px;margin:32px auto;padding:0 20px}h1{font-size:26px;margin:0 0 4px}",
            "h2{font-size:19px;border-bottom:1px solid #999;margin-top:28px}h3{font-size:16px;margin:16px 0 4px}table{border-collapse:collapse;width:100%}",
            "td,th{border:1px solid #bbb;padding:4px 6px;text-align:left;vertical-align:top}th{background:#eee}.sub{color:#666}.err{color:#a00}.warn{color:#a60}",
            "pre{white-space:pre-wrap;font:14px/1.45 Georgia,serif;background:#f6f3ea;padding:8px;border:1px solid #ddd}@media print{body{margin:0}}",
            "</style></head><body>");
        out.push("<h1>" + esc(title) + "</h1><p class=\"sub\">Writer's view of the clue board" + (p ? ": " + esc(p.game.title) + " " + esc(p.game.version) : "") + "</p>");
        out.push("<h2>The truth</h2>");
        if (m.truth) {
            out.push("<p><b>" + esc(m.truth.title || "The solution") + "</b></p>" + (m.truth.text ? "<p>" + esc(m.truth.text) + "</p>" : ""));
            out.push("<p>Culprit: " + list(m.culprits) + ". Proven by: " + list(m.needed) + ". Needed at: " + esc(m.truth.needed_at && m.truth.needed_at.kind ? where(m.truth.needed_at) : "the win") + ".</p>");
        } else out.push("<p><i>No card for the truth yet.</i></p>");
        out.push("<h2>Suspects</h2>");
        for (const s of m.suspects) {
            out.push("<h3>" + esc(s.card.title || s.card.id) + (s.culprit ? " (the culprit)" : "") + "</h3>" + (s.card.text ? "<p>" + esc(s.card.text) + "</p>" : ""));
            out.push("<table><tr><th>Motive</th><td>" + list(s.motive) + "</td></tr><tr><th>Means</th><td>" + list(s.means) + "</td></tr><tr><th>Opportunity</th><td>" + list(s.opportunity) +
                "</td></tr><tr><th>Alibi</th><td>" + list(s.alibi) + "</td></tr><tr><th>Red herrings</th><td>" + list(s.red_herring) + "</td></tr><tr><th>Clues pointing here</th><td>" + list(s.clue) + "</td></tr></table>");
        }
        const found = board.cards.filter((c) => ["clue", "red_herring", "alibi"].includes(c.type));
        out.push("<h2>Clues, red herrings and alibis</h2><table><tr><th>Card</th><th>What it says</th><th>Found at</th><th>Points to</th><th>Solution needs it</th></tr>");
        for (const c of found) {
            const to = m.linked(c.id).filter((x) => x.type !== "truth").map((x) => x.title || x.id);
            out.push("<tr><td>" + esc(c.title || c.id) + "<br><span class=\"sub\">" + esc(B.TYPES[c.type].label) + "</span></td><td>" + esc(c.text) + "</td><td>" +
                (c.found.length ? c.found.map((f) => esc(where(f))).join("<br>") : "<i>nowhere</i>") + "</td><td>" + esc(to.join(", ")) + "</td><td>" + (m.needed.includes(c) ? "yes" : "") + "</td></tr>");
        }
        out.push("</table>");
        const notes = board.cards.filter((c) => ["motive", "means", "opportunity", "note"].includes(c.type));
        if (notes.length) {
            out.push("<h2>Motives, means, opportunities and notes</h2><table><tr><th>Card</th><th>What it says</th><th>Linked to</th></tr>");
            for (const c of notes) out.push("<tr><td>" + esc(c.title || c.id) + "<br><span class=\"sub\">" + esc(B.TYPES[c.type].label) + "</span></td><td>" + esc(c.text) + "</td><td>" + list(m.linked(c.id)) + "</td></tr>");
            out.push("</table>");
        }
        if (p && p.knowledge && (p.knowledge.facts.length || p.knowledge.deductions.length)) {
            out.push("<h2>Knowledge</h2><table><tr><th>Fact</th><th>Category</th><th>About</th><th>Text</th></tr>");
            for (const f of p.knowledge.facts) out.push("<tr><td>" + esc(f.id) + "</td><td>" + esc(f.category) + "</td><td>" + esc(f.about) + "</td><td>" + esc(f.text) + "</td></tr>");
            out.push("</table>");
            if (p.knowledge.deductions.length) {
                out.push("<h3>Deductions</h3><table><tr><th>Deduction</th><th>Links</th><th>Concludes</th></tr>");
                for (const d of p.knowledge.deductions) out.push("<tr><td>" + esc(d.id) + "</td><td>" + esc(d.from.join(" + ")) + "</td><td>" + esc(d.text || d.learn) + "</td></tr>");
                out.push("</table>");
            }
        }
        if (p && p.documents && p.documents.length) {
            out.push("<h2>Documents</h2>");
            for (const d of p.documents) {
                out.push("<h3>" + esc(d.title || d.id) + " <span class=\"sub\">(" + esc(d.kind) + ", " + d.pages.length + " page" + (d.pages.length === 1 ? "" : "s") + ")</span></h3>");
                d.pages.forEach((pg, i) => {
                    const words = [pg.heading, pg.read || pg.text].filter(Boolean).join("\n\n");
                    out.push("<p class=\"sub\">Page " + (i + 1) + (pg.picture ? ": " + esc(pg.picture) : "") + "</p>" + (words ? "<pre>" + esc(words) + "</pre>" : ""));
                });
            }
        }
        out.push("<h2>Checks</h2>");
        if (!problems || !problems.length) out.push("<p>The board's checks found nothing.</p>");
        else out.push("<ul>" + problems.map((x) => "<li class=\"" + (x.level === "error" ? "err" : x.level === "warning" ? "warn" : "") + "\">" + esc(x.level + ": " + x.text) + "</li>").join("") + "</ul>");
        out.push("</body></html>");
        return out.join("\n");
    };

    // The board's checks among the project's (F.validate).
    F.extend({
        validate(p, files, add) {
            const board = B.read(files);
            if (!board) return;
            let ctx;
            try { ctx = B.projectContext(p, files); } catch (e) { ctx = {}; }
            for (const x of B.check(board, ctx)) add(x.level, "Clue board: " + x.text, { kind: "board", id: x.card || "" });
        },
    });

    root.NeoBoard = B;
    if (typeof module !== "undefined" && module.exports) module.exports = B;
})(typeof self !== "undefined" ? self : globalThis);
