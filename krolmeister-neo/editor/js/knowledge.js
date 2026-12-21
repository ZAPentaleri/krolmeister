// Part of the Krolmeister Project (2019-2026).
// Knowledge and documents in the project (docs/spec/neo-package-format.md, "Knowledge and documents"): the data
// model, the steps and conditions they add, the Lua they compile to, their checks and their part in the progression
// chart. The pages that edit them are js/knowledge-pages.js; the clue board is js/clue-board.js.
//
// In neo-project.json:
//   knowledge: { notebook, layout ("people" | "board"), title, announce, wrong, categories ("id | Name" a line),
//                documents_list ("journal" | "menu" | "both" | "none"),
//                facts: [{ id, text, category, about, source, note, hidden }],
//                deductions: [{ id, from: [fact ids], text, say, learn, partial, wrong, hint, auto, steps }],
//                wrong_links: [{ facts: [fact ids], say }] }
//   documents: [{ id, title, kind, font, paper, text_color, size, keep, list, remember_page, on_open, on_close,
//                 pages: [{ picture, text, heading, font, text_size, color, paper, read,
//                           spots: [{ id, label, rect, learn: [fact ids], say, when, steps }] }] }]
(function (root) {
    "use strict";
    const F = root.NeoFormat || (typeof require !== "undefined" ? require("./format.js") : null);
    const NeoLua = root.NeoLua || (typeof require !== "undefined" ? require("./lua.js") : null);
    const L = F.luaString;

    const K = {};
    K.CATEGORIES = ["person", "place", "clue", "motive", "alibi"];
    K.KINDS = ["letter", "newspaper", "file", "book", "note", "photo", "ticket"];
    K.LAYOUTS = ["people", "board"];
    K.LISTS = ["journal", "menu", "both", "none"];

    const arr = (v) => (Array.isArray(v) ? v : []);
    const fill = (base, v) => Object.assign(base, v || {});
    const cond = (v) => (v && Array.isArray(v.terms) ? { any: !!v.any, terms: v.terms } : F.newCondition());
    const ids = (v) => (Array.isArray(v) ? v : String(v || "").split(",")).map((x) => String(x).trim()).filter(Boolean);
    K.ids = ids;

    K.newFact = (id) => ({ id, text: "", category: "clue", about: "", source: "", note: "", hidden: false });
    K.newDeduction = (id) => ({ id, from: [], text: "", say: "", learn: "", partial: "", wrong: "", hint: "", auto: false, steps: [] });
    K.newSpot = (id) => ({ id, label: "", rect: [100, 100, 200, 80], learn: [], say: "", when: F.newCondition(), steps: [] });
    K.newPage = () => ({ picture: "", text: "", heading: "", font: "", text_size: "", color: "", paper: "", read: "", spots: [] });
    K.newDocument = (id) => ({ id, title: "", kind: "letter", font: "", paper: "", text_color: "", size: null, keep: true, list: true,
        remember_page: false, on_open: [], on_close: [], pages: [K.newPage()] });
    K.newKnowledge = () => ({ notebook: false, layout: "people", title: "", announce: true, wrong: "", categories: "", documents_list: "journal",
        facts: [], deductions: [], wrong_links: [] });

    K.normalizeKnowledge = function (k) {
        const out = fill(K.newKnowledge(), k);
        out.facts = arr(out.facts).map((f) => fill(K.newFact(f.id || ""), f));
        out.deductions = arr(out.deductions).map((d) => { const x = fill(K.newDeduction(d.id || ""), d); x.from = ids(x.from); x.steps = arr(x.steps); return x; });
        out.wrong_links = arr(out.wrong_links).map((w) => ({ facts: ids(w.facts), say: w.say || "" }));
        return out;
    };
    K.normalizeDocument = function (d) {
        const x = fill(K.newDocument(d.id || ""), d);
        x.on_open = arr(x.on_open); x.on_close = arr(x.on_close);
        x.pages = arr(x.pages).map((pg) => {
            const y = fill(K.newPage(), pg);
            y.spots = arr(y.spots).map((sp) => { const z = fill(K.newSpot(sp.id || ""), sp); z.learn = ids(z.learn); z.when = cond(z.when); z.steps = arr(z.steps); return z; });
            return y;
        });
        if (!x.pages.length) x.pages.push(K.newPage());
        return x;
    };
    // The categories a game uses: its own list ("id | Name" a line), else the stock five; then any a fact names.
    K.categoriesOf = function (k) {
        const own = String(k.categories || "").split("\n").map((l) => l.split("|").map((x) => x.trim())).filter((f) => f[0]);
        const out = own.length ? own.map((f) => ({ id: f[0], name: f[1] || f[0] })) : K.CATEGORIES.map((id) => ({ id, name: "" }));
        for (const f of k.facts) if (f.category && !out.some((c) => c.id === f.category)) out.push({ id: f.category, name: "" });
        return out;
    };
    // A deduction's conclusion as a fact: the one it names, else one of its own (its words).
    K.conclusionOf = (d) => d.learn || (d.text ? "deduction." + d.id : "");

    // ── steps and conditions ──────────────────────────────────────────────────
    Object.assign(F.STEPS, {
        learn: { label: "Learn a fact", fields: ["fact"] },
        forget: { label: "Forget a fact", fields: ["fact"] },
        deduce: { label: "Make a deduction", fields: ["deduction"] },
        read: { label: "Read a document", fields: ["document", "page"] },
        give_document: { label: "Keep a document", fields: ["document"] },
        close_document: { label: "Close the document", fields: [] },
    });
    Object.assign(F.TERMS, {
        knows: { label: "Fact known", fields: ["fact", "is"] },
        deduced: { label: "Deduction made", fields: ["deduction", "is"] },
        document: { label: "Document kept", fields: ["document", "is"] },
    });

    const yes = (t) => t.is !== false && t.is !== "false";
    const X = {};
    X.normalize = function (out, raw) {
        out.knowledge = K.normalizeKnowledge(raw.knowledge);
        out.documents = arr(raw.documents).map(K.normalizeDocument);
    };
    X.walk = function (p, fn, cfn) {
        for (const d of p.knowledge.deductions) fn(d.steps, { kind: "knowledge", id: d.id, part: "deduction " + d.id });
        for (const doc of p.documents) {
            const w = { kind: "documents", id: doc.id };
            fn(doc.on_open, Object.assign({ part: "on open" }, w));
            fn(doc.on_close, Object.assign({ part: "on close" }, w));
            doc.pages.forEach((pg, i) => {
                for (const sp of pg.spots) {
                    const sw = Object.assign({ part: "page " + (i + 1) + ", spot " + sp.id }, w);
                    cfn(sp.when, sw);
                    fn(sp.steps, sw);
                }
            });
        }
    };
    X.stepLines = function (p, s) {
        switch (s.kind) {
            case "learn": return ["neo.learn(" + L(s.fact) + ")"];
            case "forget": return ["neo.forget(" + L(s.fact) + ")"];
            case "deduce": return ["neo.deduce(" + L(s.deduction) + ")"];
            case "read": return ["neo.read(" + L(s.document) + (Number(s.page) > 0 ? ", " + Number(s.page) : "") + ")"];
            case "give_document": return ["neo.documents.give(" + L(s.document) + ")"];
            case "close_document": return ["neo.close_document()"];
        }
        return null;
    };
    X.termLua = function (t) {
        switch (t.kind) {
            case "knows": return (yes(t) ? "" : "not ") + "neo.knows(" + L(t.fact) + ")";
            case "deduced": return (yes(t) ? "" : "not ") + "neo.deduced(" + L(t.deduction) + ")";
            case "document": return (yes(t) ? "" : "not ") + "neo.documents.has(" + L(t.document) + ")";
        }
        return null;
    };

    // ── compiling ─────────────────────────────────────────────────────────────
    function pairs(list, ind) {
        const kept = list.filter(([, v]) => v != null && v !== "");
        if (!kept.length) return "{}";
        if (ind == null) return "{ " + kept.map(([k, v]) => k + " = " + v).join(", ") + " }";
        return "{\n" + kept.map(([k, v]) => ind + "    " + k + " = " + v).join(",\n") + ",\n" + ind + "}";
    }
    const strs = (xs) => "{ " + xs.map(L).join(", ") + " }";
    const num = (v) => (v === "" || v == null || !Number.isFinite(Number(v)) ? null : String(Number(v)));
    const words = (v) => (v ? L(v) : null);

    X.compileLua = function (p, out) {
        const k = p.knowledge;
        const facts = k.facts.filter((f) => f.id), deds = k.deductions.filter((d) => d.id), docs = p.documents.filter((d) => d.id);
        if (!facts.length && !deds.length && !docs.length && !k.notebook) return;
        out.push("-- Knowledge and documents.");
        if (k.notebook) {
            const cats = String(k.categories || "").split("\n").map((l) => l.split("|").map((x) => x.trim())).filter((f) => f[0]);
            out.push("neo.notebook(" + pairs([["layout", k.layout && k.layout !== "people" ? L(k.layout) : null], ["title", words(k.title)],
                ["announce", k.announce === false ? "false" : null], ["wrong", words(k.wrong)],
                ["categories", cats.length ? "{ " + cats.map((c) => "{ " + L(c[0]) + ", " + L(c[1] || c[0]) + " }").join(", ") + " }" : null]]) + ")");
        }
        for (const f of facts) {
            out.push("neo.fact(" + L(f.id) + ", " + pairs([["text", L(f.text || f.id)], ["category", f.category && f.category !== "clue" ? L(f.category) : null],
                ["about", words(f.about)], ["source", words(f.source)], ["notebook", f.hidden ? "false" : null]]) + ")");
        }
        for (const d of deds) {
            out.push("neo.deduction(" + L(d.id) + ", " + pairs([["from", strs(d.from)], ["text", words(d.text)], ["say", words(d.say)],
                ["learn", words(d.learn)], ["partial", words(d.partial)], ["wrong", words(d.wrong)], ["hint", words(d.hint)],
                ["auto", d.auto ? "true" : null], ["on_deduce", F.stepsLua(p, d.steps, "d", "    ")]], "") + ")");
        }
        for (const w of k.wrong_links) if (w.facts.length >= 2) out.push("neo.wrong_link(" + strs(w.facts) + ", " + L(w.say) + ")");
        for (const d of docs) {
            const pages = d.pages.map((pg) => pairs([["picture", words(pg.picture)], ["heading", words(pg.heading)], ["text", words(pg.text)],
                ["font", words(pg.font)], ["text_size", num(pg.text_size)], ["color", words(pg.color)], ["paper", words(pg.paper)], ["read", words(pg.read)],
                ["spots", pg.spots.length ? "{\n" + pg.spots.map((sp) => "                " + pairs([["id", L(sp.id)], ["label", words(sp.label)],
                    ["rect", "{ " + arr(sp.rect).map((v) => Math.round(Number(v) || 0)).join(", ") + " }"],
                    ["learn", sp.learn.length ? strs(sp.learn) : null], ["say", words(sp.say)],
                    ["when", F.conditionLua(sp.when)], ["on_click", F.stepsLua(p, sp.steps, "doc, spot", "                ")]], "                ")).join(",\n") + ",\n            }" : null]], "            "));
            out.push("neo.document(" + L(d.id) + ", " + pairs([["title", L(d.title || d.id)], ["kind", words(d.kind)], ["font", words(d.font)],
                ["paper", words(d.paper)], ["text_color", words(d.text_color)],
                ["size", Array.isArray(d.size) && d.size.length === 2 && Number(d.size[0]) > 0 ? "{ " + Number(d.size[0]) + ", " + Number(d.size[1]) + " }" : null],
                ["keep", d.keep === false ? "false" : null], ["list", d.list === false ? "false" : null], ["remember_page", d.remember_page ? "true" : null],
                ["on_open", F.stepsLua(p, d.on_open, "doc", "    ")], ["on_close", F.stepsLua(p, d.on_close, "doc", "    ")],
                ["pages", "{\n" + pages.map((x) => "        " + x).join(",\n") + ",\n    }"]], "") + ")");
        }
        if (k.documents_list && k.documents_list !== "journal") out.push("neo.documents.options({ list = " + (k.documents_list === "none" ? "false" : L(k.documents_list)) + " })");
        out.push("");
    };

    // ── checks ────────────────────────────────────────────────────────────────
    X.validate = function (p, files, add) {
        const k = p.knowledge;
        const has = (path) => Object.keys(files || {}).some((f) => f.toLowerCase() === String(path).toLowerCase());
        const lua = Object.keys(files || {}).filter((f) => /\.lua$/i.test(f) && !F.isGenerated(f) && !F.leftOut(f)).map((f) => F.text(files[f])).join("\n");
        const mentioned = new Set(NeoLua.strings(lua));
        const factIds = new Set(k.facts.map((f) => f.id));
        for (const d of k.deductions) if (!d.learn && d.text) factIds.add("deduction." + d.id);
        const dedIds = new Set(k.deductions.map((d) => d.id)), docIds = new Set(p.documents.map((d) => d.id));
        const known = (set, id) => set.has(id) || mentioned.has(id);
        const idRule = /^[A-Za-z0-9_.-]+$/;
        for (const [what, list, where] of [["fact", k.facts, "knowledge"], ["deduction", k.deductions, "knowledge"], ["document", p.documents, "documents"]]) {
            const seen = new Set();
            for (const x of list) {
                const w = { kind: where, id: where === "documents" ? x.id : what + ":" + x.id };
                if (!x.id) add("error", "A " + what + " has no id.", w);
                else if (!idRule.test(x.id)) add("error", "The " + what + " id '" + x.id + "' has letters other than A-Z, 0-9, _ . -", w);
                else if (seen.has(x.id)) add("error", "Two " + what + "s share the id '" + x.id + "'.", w);
                seen.add(x.id);
            }
        }
        for (const f of k.facts) if (!f.text) add("warning", "The fact " + f.id + " has no text: the notebook shows its id.", { kind: "knowledge", id: "fact:" + f.id });
        for (const d of k.deductions) {
            const w = { kind: "knowledge", id: "deduction:" + d.id };
            if (d.from.length < 2) add("error", "The deduction " + d.id + " needs two facts or more to link.", w);
            for (const f of d.from) if (!known(factIds, f)) add("error", "The deduction " + d.id + " links an unknown fact '" + f + "'.", w);
            if (d.learn && !known(factIds, d.learn)) add("error", "The deduction " + d.id + " concludes an unknown fact '" + d.learn + "'.", w);
            if (!d.learn && !d.text) add("warning", "The deduction " + d.id + " has neither a conclusion fact nor words: the notebook shows nothing for it.", w);
            const same = k.deductions.find((o) => o !== d && o.from.length === d.from.length && o.from.every((f) => d.from.includes(f)));
            if (same) add("error", "The deductions " + d.id + " and " + same.id + " link the same facts.", w);
        }
        for (const wl of k.wrong_links) for (const f of wl.facts) if (!known(factIds, f)) add("error", "A wrong link names an unknown fact '" + f + "'.", { kind: "knowledge" });
        if (k.deductions.some((d) => !d.auto) && !k.notebook) add("warning", "The game has deductions for the player to make, but no notebook to link facts in.", { kind: "knowledge" });
        if (!K.LAYOUTS.includes(k.layout)) add("error", "Unknown notebook layout '" + k.layout + "'.", { kind: "knowledge" });
        for (const doc of p.documents) {
            const w = { kind: "documents", id: doc.id };
            if (!doc.pages.length) add("error", "The document " + doc.id + " has no pages.", w);
            const spotIds = new Set();
            doc.pages.forEach((pg, i) => {
                if (!pg.picture && !pg.text && !pg.heading) add("warning", "Page " + (i + 1) + " of " + doc.id + " shows nothing (no picture and no text).", w);
                if (pg.picture && !F.PICTURE_EXT.test(pg.picture) && !p.game.sprites.some((x) => x.name === pg.picture)) add("error", "Page " + (i + 1) + " of " + doc.id + ": " + pg.picture + " is not a PNG.", w);
                else if (pg.picture && !has(pg.picture) && !p.game.sprites.some((x) => x.name === pg.picture)) add("warning", "Page " + (i + 1) + " of " + doc.id + ": the picture " + pg.picture + " is missing; the page is drawn as paper.", w);
                if (pg.picture && !pg.text && !pg.read) add("note", "Page " + (i + 1) + " of " + doc.id + " is a picture with no transcript: the Read button shows nothing.", w);
                for (const sp of pg.spots) {
                    if (!sp.id) add("error", "A spot on page " + (i + 1) + " of " + doc.id + " has no id.", w);
                    else if (spotIds.has(sp.id)) add("error", "The document " + doc.id + " has two spots named '" + sp.id + "'.", w);
                    spotIds.add(sp.id);
                    const r = arr(sp.rect);
                    if (r.length !== 4 || !(Number(r[2]) > 0 && Number(r[3]) > 0)) add("error", "The spot " + sp.id + " of " + doc.id + " has no area.", w);
                    for (const f of sp.learn) if (!known(factIds, f)) add("error", "The spot " + sp.id + " of " + doc.id + " teaches an unknown fact '" + f + "'.", w);
                    if (!sp.learn.length && !sp.say && !sp.steps.length) add("warning", "The spot " + sp.id + " of " + doc.id + " does nothing.", w);
                }
            });
        }
        // Steps and conditions that name facts, deductions and documents.
        const learned = new Set(), opened = new Set();
        for (const doc of p.documents) for (const pg of doc.pages) for (const sp of pg.spots) for (const f of sp.learn) learned.add(f);
        for (const d of k.deductions) learned.add(K.conclusionOf(d));
        F.walk(p, (steps, where) => {
            for (const s of steps) {
                const ref = (set, id, what) => { if (!id) add("error", "A step has no " + what + " (" + F.whereText(where) + ").", where); else if (!known(set, id)) add("error", "Unknown " + what + " '" + id + "' (" + F.whereText(where) + ").", where); };
                if (s.kind === "learn" || s.kind === "forget") { ref(factIds, s.fact, "fact"); if (s.kind === "learn" && s.fact) learned.add(s.fact); }
                if (s.kind === "deduce") ref(dedIds, s.deduction, "deduction");
                if (s.kind === "read" || s.kind === "give_document") { ref(docIds, s.document, "document"); if (s.document) opened.add(s.document); }
            }
        }, (c, where) => {
            for (const t of c.terms) {
                const ref = (set, id, what) => { if (id && !known(set, id)) add("error", "Unknown " + what + " '" + id + "' (" + F.whereText(where) + ").", where); };
                if (t.kind === "knows") ref(factIds, t.fact, "fact");
                if (t.kind === "deduced") ref(dedIds, t.deduction, "deduction");
                if (t.kind === "document") ref(docIds, t.document, "document");
            }
        });
        for (const it of p.items) if (it.read) { if (!known(docIds, it.read)) add("error", "Item " + it.id + " reads an unknown document '" + it.read + "'.", { kind: "item", id: it.id }); else opened.add(it.read); }
        for (const f of k.facts) if (f.id && !learned.has(f.id) && !mentioned.has(f.id)) add("warning", "The fact " + f.id + " is never learned.", { kind: "knowledge", id: "fact:" + f.id });
        for (const d of p.documents) if (d.id && !opened.has(d.id) && !mentioned.has(d.id)) add("warning", "The document " + d.id + " is never opened or kept.", { kind: "documents", id: d.id });
        for (const d of k.deductions) for (const f of d.from) if (factIds.has(f) && !learned.has(f) && !mentioned.has(f)) add("warning", "The deduction " + d.id + " can never be made: nothing teaches " + f + ".", { kind: "knowledge", id: "deduction:" + d.id });
    };
    X.reach = function (p, follow) {
        for (const d of p.knowledge.deductions) follow(d.steps);
        for (const doc of p.documents) { follow(doc.on_open); follow(doc.on_close); for (const pg of doc.pages) for (const sp of pg.spots) follow(sp.steps); }
    };
    X.leftOut = (path) => path === "clue-board.json";
    X.words = (p) => [].concat(p.knowledge.facts.map((f) => f.id), p.knowledge.deductions.map((d) => d.id), p.documents.map((d) => d.id));
    X.lists = (p) => ({
        "dl-facts": p.knowledge.facts.map((f) => f.id).concat(p.knowledge.deductions.filter((d) => !d.learn && d.text).map((d) => "deduction." + d.id)),
        "dl-deductions": p.knowledge.deductions.map((d) => d.id),
        "dl-documents": p.documents.map((d) => d.id),
        "dl-fact-categories": K.categoriesOf(p.knowledge).map((c) => c.id).concat(["conclusion"]),
        "dl-fonts": ["arial", "arial-bold"].concat(Object.keys((() => { try { return JSON.parse(p.game.extra || "{}").fonts || {}; } catch (e) { return {}; } })())),
    });

    // ── the progression chart ─────────────────────────────────────────────────
    // A fact learned is read as "fact:ID" by a condition that knows it; a deduction is a box of its own, reached
    // once its facts can all be known (the player links them in the notebook); a document is a box that a Read step
    // leads to, and its spots do what they do there.
    X.termFact = function (t) {
        if (t.kind === "knows") return t.fact ? "fact:" + t.fact : null;
        if (t.kind === "deduced") return t.deduction ? "deduction:" + t.deduction : null;
        if (t.kind === "document") return t.document ? "document:" + t.document : null;
        return null;
    };
    X.progressStep = function (s, owner, api) {
        if (s.kind === "learn" && s.fact) { api.produce(owner, "fact:" + s.fact); teach(api.box(owner), s.fact); }
        if (s.kind === "deduce" && s.deduction) api.edge(owner, "deduction:" + s.deduction, "leads");
        if ((s.kind === "read" || s.kind === "give_document") && s.document) {
            api.edge(owner, "document:" + s.document, "leads");
            if (s.kind === "give_document") api.produce(owner, "document:" + s.document);
        }
    };
    X.progressGraph = function (p, files, api) {
        for (const doc of p.documents) {
            if (!doc.id) continue;
            const b = api.box("document:" + doc.id, "document", doc.title || doc.id, { kind: "documents", id: doc.id }, "document");
            if (doc.keep !== false) api.produce(b.id, "document:" + doc.id);
            api.effects(doc.on_open, b.id);
            api.effects(doc.on_close, b.id);
            doc.pages.forEach((pg, i) => {
                for (const sp of pg.spots) {
                    let owner = b.id;
                    if (sp.when && sp.when.terms && sp.when.terms.length) {
                        owner = api.box("spot:" + doc.id + "/" + sp.id, "document", sp.label || sp.id, { kind: "documents", id: doc.id }, "spot on page " + (i + 1)).id;
                        api.edge(b.id, owner, "leads");
                        api.gate(owner, sp.when);
                    }
                    for (const f of sp.learn) { api.produce(owner, "fact:" + f); teach(api.box(owner), f); }
                    api.effects(sp.steps, owner);
                }
            });
        }
        for (const it of p.items) if (it.read && p.documents.some((d) => d.id === it.read)) api.edge("item:" + it.id, "document:" + it.read, "leads");
        for (const d of p.knowledge.deductions) {
            if (!d.id) continue;
            const b = api.box("deduction:" + d.id, "deduction", d.text ? short(d.text) : d.id, { kind: "knowledge", id: "deduction:" + d.id }, "deduction");
            api.edge("start", b.id, "leads");
            api.gate(b.id, { any: false, terms: d.from.map((f) => ({ kind: "knows", fact: f, is: true })) });
            api.produce(b.id, "deduction:" + d.id);
            const c = K.conclusionOf(d);
            if (c) { api.produce(b.id, "fact:" + c); teach(b, c); }
            api.effects(d.steps, b.id);
        }
        const board = root.NeoBoard;
        if (board) board.progressGraph(p, files, api);
    };
    // (The facts a box teaches, for the clue board's "found at a fact".)
    const teach = (b, fact) => { if (b) (b.teaches = b.teaches || []).push(fact); };
    const short = (s) => { s = String(s).replace(/\s+/g, " ").trim(); return s.length > 30 ? s.slice(0, 29) + "…" : s; };

    // ── the step and condition fields (forms.js) ──────────────────────────────
    X.stepFields = function (s, f) {
        switch (s.kind) {
            case "learn": case "forget": return [f.text(s, "fact", { list: "dl-facts", placeholder: "fact" })];
            case "deduce": return [f.text(s, "deduction", { list: "dl-deductions", placeholder: "deduction" })];
            case "read": return [f.text(s, "document", { list: "dl-documents", placeholder: "document" }), "at page", f.text(s, "page", { number: true, width: "70px", placeholder: "1" })];
            case "give_document": return [f.text(s, "document", { list: "dl-documents", placeholder: "document" }), f.h("span.hint", { text: "kept without opening it" })];
            case "close_document": return [f.h("span.hint", { text: "closes the reader" })];
        }
        return null;
    };
    X.termFields = function (t, f) {
        const yn = (a, b) => f.choice(t, "is", [["true", a], ["false", b]], { bool: true });
        switch (t.kind) {
            case "knows": return [f.text(t, "fact", { list: "dl-facts", placeholder: "fact" }), yn("is known", "is not known")];
            case "deduced": return [f.text(t, "deduction", { list: "dl-deductions", placeholder: "deduction" }), yn("is made", "is not made")];
            case "document": return [f.text(t, "document", { list: "dl-documents", placeholder: "document" }), yn("is kept", "is not kept")];
        }
        return null;
    };
    X.tree = function (p, section) {
        const k = p.knowledge;
        section("knowledge", "Knowledge", null, { kind: "knowledge" });
        section("documents", "Documents", p.documents.map((d) => ({ kind: "documents", id: d.id, label: d.title ? d.title + " (" + d.id + ")" : d.id, badge: d.pages.length + "p" })),
            { add: () => root.NeoKnowledgePages && root.NeoKnowledgePages.addDocument() });
        section("board", "Clue board", null, { kind: "board" });
        return k;
    };

    F.extend(X);
    root.NeoKnowledge = K;
    if (typeof module !== "undefined" && module.exports) {
        module.exports = K;
        require("./clue-board.js");
    }
})(typeof self !== "undefined" ? self : globalThis);
