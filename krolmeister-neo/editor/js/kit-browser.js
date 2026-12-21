// Part of the Krolmeister Project (2019-2026).
// The Puzzle types page: every type the kit offers (the stock kinds, every preset in the kit's schema, and the base
// kind `make`), grouped by family and searched by name, by what the player does and by family. For each type: what it
// is and what the player does, a preview, the puzzles it makes, its options with their defaults, its part ids, what a
// level and Easier change, and detaching to the base. Use this type makes a puzzle from its starting example; Try it
// plays that example alone through the Try hand-over.
//
// The words come from the schema (a preset's `about`, `player`, `examples`, `start` and an option's `help`), else from
// js/kit-docs.js. The part ids and previews come from js/kit-types.js (written by tests/kit-types.js --write).
(function (root) {
    "use strict";
    const C = (token, fallback) => (root.NeoTheme ? root.NeoTheme.color(token, fallback) : fallback);
    const KB = {};
    const KP = () => root.NeoKitPanel;
    const F = () => root.NeoFormat;
    const K = () => root.NeoKit;
    const D = () => root.NeoKitDocs || { FAMILIES: [], GENERAL: [], TYPES: {}, DETACH: "" };
    const T = () => root.NeoKitTypesData || { parts: {}, thumbs: {} };
    const asList = (v) => (Array.isArray(v) ? v : v && typeof v === "object" ? Object.keys(v).sort((a, b) => Number(a) - Number(b)).map((k) => v[k]) : []);
    const copy = (v) => (v === undefined ? undefined : JSON.parse(JSON.stringify(v)));
    const plain = (v) => { try { return JSON.stringify(v) !== undefined && !/"function"/.test(JSON.stringify(v)); } catch (e) { return false; } };
    // Whether a table mixes a list's items with named keys (a Lua table the editor cannot write back as it was).
    const mixed = (v) => v !== null && typeof v === "object" && (Array.isArray(v) ? v.some(mixed)
        : (Object.keys(v).some((k) => /^\d+$/.test(k)) && Object.keys(v).some((k) => !/^\d+$/.test(k))) || Object.values(v).some(mixed));

    // The editor's folder, where the preview pictures are (types/NAME.png), from this script's own address.
    const HOME = typeof document !== "undefined" && document.currentScript && document.currentScript.src ? new URL("../", document.currentScript.src).href : "";

    // The base kind, listed after the presets.
    KB.BASE = "make";
    // A type's name as words: "safe_dial" -> "Safe dial".
    KB.labelOf = (name) => String(name).replace(/[_:.-]+/g, " ").replace(/^./, (c) => c.toUpperCase());

    // Every type's name: the stock kinds (in their order), the presets the schema has beyond them, then the base.
    KB.names = function () {
        const stock = F().PUZZLE_KINDS;
        return stock.concat(KP().presetNames().filter((n) => !stock.includes(n) && n !== KB.BASE), [KB.BASE]);
    };
    KB.kindOf = (name) => (name === KB.BASE ? "base" : F().PUZZLE_KINDS.includes(name) ? "stock" : KP().isPreset(name) ? "preset" : "unknown");

    // The editor's own options of a stock kind, in the schema's form.
    const stockOption = ([id, label, type, d, choices], group) => ({ id, label, group, type: type === "yesno" ? "bool" : type,
        default: d === "" ? undefined : d, choices: choices ? choices.map(([v, l]) => ({ value: v, label: l })) : undefined });

    // One type, as the page shows it.
    KB.info = function (name) {
        const kind = KB.kindOf(name);
        const doc = D().TYPES[name] || {};
        const raw = (root.NeoKitSchemaData && root.NeoKitSchemaData.presets && root.NeoKitSchemaData.presets[name]) || {};
        const own = kind === "preset" && typeof raw.about === "string" && raw.about.trim() !== "";
        const pick = (key) => (raw[key] != null && raw[key] !== "" && kind === "preset" && !(key === "start" && (mixed(raw[key]) || !plain(raw[key]))) ? raw[key] : doc[key]);
        const family = D().FAMILIES.find((f) => f.id === doc.family) || D().FAMILIES.find((f) => f.id === "other") || { id: "other", name: "Other" };
        let groups;
        if (kind === "preset") groups = KP().groups(name);
        else if (kind === "stock") {
            groups = [];
            const opts = (K().OPTIONS[name] || []).map((o) => stockOption(o, "Options of the kind"));
            if (opts.length) groups.push({ name: "Options of the kind", options: opts });
            groups.push({ name: "Behavior", options: K().BEHAVIOR.map((o) => stockOption(o, "Behavior")) });
        } else groups = [];
        const levelRows = kind === "base" ? [] : F().TUNE_COMMON.concat(F().TUNE_BY_KIND[name] || [], kind === "preset" ? KP().levelRows(name) : [])
            .map(([id, label, type]) => ({ id, label, type }));
        const start = pick("start");
        return {
            name, kind, label: KB.labelOf(name), family: family.id, familyName: family.name,
            about: pick("about") || "", player: pick("player") || "", examples: asList(pick("examples")).map(String),
            start: start && typeof start === "object" && plain(start) && !mixed(start) ? start : null,
            words: doc.words || "", levels: doc.levels || "", parts: (kind === "stock" && doc.parts) || T().parts[name] || doc.parts || "",
            thumb: T().thumbs[name] ? HOME + T().thumbs[name] : "", source: own ? "schema" : doc.about ? "fallback" : "none",
            groups, levelRows, canUse: kind === "stock" || kind === "preset" || (kind === "base" && !!root.NeoKitBase),
        };
    };
    KB.all = () => KB.names().map(KB.info);

    // The types whose words hold every word of the query, in a family (or any): by name, family, what it is, what the
    // player does, its puzzles and its search words.
    KB.search = function (query, family) {
        const words = String(query || "").toLowerCase().split(/[\s,]+/).filter(Boolean);
        return KB.all().filter((t) => {
            if (family && t.family !== family) return false;
            const hay = [t.name, t.label, t.familyName, t.about, t.player, t.words].concat(t.examples).join(" ").toLowerCase();
            return words.every((w) => hay.includes(w));
        });
    };
    // The families in the page's order, each with its types (families with none left out).
    KB.byFamily = function (types) {
        const out = [];
        for (const f of D().FAMILIES.concat([{ id: "other", name: "Other" }])) {
            if (out.some((x) => x.id === f.id)) continue;
            const list = types.filter((t) => t.family === f.id);
            if (list.length) out.push({ id: f.id, name: f.name, about: f.about || "", types: list });
        }
        return out;
    };

    // A new puzzle of a type in a project, from its starting example (not added to the project): a fresh id, the
    // example's options in `kit` (a preset) or in the puzzle's own fields (a stock kind), its title, and what the kit
    // needs to draw it.
    KB.newPuzzle = function (project, name) {
        const t = KB.info(name);
        if (!t.canUse) return null;
        const Fm = F();
        const id = Fm.freshId(project.puzzles.map((z) => z.id), name.replace(/[^A-Za-z0-9_]+/g, "_"));
        const z = Fm.newPuzzle(id, name);
        const start = copy(t.start) || {};
        for (const [k, v] of Object.entries(start)) {
            if (t.kind === "preset" && KP().option(name, k)) z.kit[k] = v;
            else if (k !== "id" && k !== "kind" && k !== "kit" && Object.prototype.hasOwnProperty.call(z, k)) z[k] = v;
        }
        if (name === "custom" && !z.draw_lua) {
            const [W, H] = project.game.scene || [1280, 720];
            z.draw_lua = "draw.fill(0, 0, " + W + ", " + H + ", \"night\")\ndraw.text(\"Press the button.\", " + Math.floor(W / 2 - 80) + ", " + Math.floor(H / 2 - 70) + ", \"cream\")\n"
                + "draw.button(\"press\", " + Math.floor(W / 2 - 80) + ", " + Math.floor(H / 2 - 30) + ", 160, 60, \"Press\", function() p.solve() end)";
        }
        if (t.kind === "base") z.base = copy(root.NeoKitBase.START);
        if (!z.title) z.title = t.label;
        const one = Fm.normalize(Object.assign(copy(project), { puzzles: [z] }));
        return one.puzzles[0];
    };

    // Use this type: the new puzzle is added to the project and opened.
    KB.use = function (name) {
        const A = root.NeoApp;
        const z = KB.newPuzzle(A.project, name);
        if (!z) return null;
        A.project.puzzles.push(z);
        A.changed();
        A.refreshTree();
        A.open({ kind: "puzzle", id: z.id });
        A.toast("Puzzle " + z.id + " made from the " + KB.labelOf(name) + " type's starting example.");
        return z;
    };
    // The trial package of a type's starting example, in a copy of the project (the project is left alone).
    KB.trial = function (project, files, name) {
        const p = F().normalize(copy(project));
        const z = KB.newPuzzle(p, name);
        if (!z) return null;
        p.puzzles.push(z);
        const trial = { puzzle: z.id, level: F().trialLevel(p, ""), easier: false };
        return { trial, name: F().trialName(p, trial), bytes: root.NeoZip.write(F().trialMembers(p, files, trial)) };
    };
    // Try it: the starting example plays alone in the browser client.
    KB.tryIt = function (name) {
        const A = root.NeoApp;
        const made = KB.trial(A.project, A.files, name);
        if (!made) return;
        root.NeoPlay.play(made.bytes, made.name, (why) => {
            A.toast("Could not hand the trial to the player: " + why + ". The trial package is downloaded: open it in the player.", 9000);
            root.NeoProject.download(made.bytes, made.name);
        });
    };

    // ── the page ────────────────────────────────────────────────────────────────
    // What the page shows across visits: the query, the family, the type open, and the puzzle it was reached from.
    KB.state = { query: "", family: "", open: "", from: "" };
    // Opens the page at a type, from a puzzle's Kind field (the puzzle may then be given the type).
    KB.openFrom = function (puzzleId, name) {
        KB.state.from = puzzleId || "";
        KB.state.open = name || "";
        root.NeoApp.open({ kind: "types", id: name || "" });
    };

    // A small drawing of a type: its preview picture, else the kit's sketch of its starting example (stock kinds), else
    // a plain card.
    function preview(t, h) {
        const W = 320, H = 180;
        const box = h("div.type-preview");
        const sketch = () => {
            const c = h("canvas", { width: W, height: H });
            const g = c.getContext && c.getContext("2d");
            if (!g) return c;
            g.fillStyle = C("--canvas", "#2b2d33"); g.fillRect(0, 0, W, H);
            const A = root.NeoApp;
            const z = t.kind === "stock" && A && A.project ? KB.newPuzzle(A.project, t.name) : null;
            const size = (A && A.project && A.project.game.scene) || [1280, 720];
            const s = Math.min(W / size[0], H / size[1]);
            if (z) {
                g.font = "10px sans-serif";
                for (const part of K().layout(z, size[0], size[1])) {
                    if (part.look || part.id === "skip") continue;
                    g.fillStyle = part.draw === "text" ? "rgba(0,0,0,0)" : "#4a5466";
                    g.strokeStyle = "#9fb4d8";
                    g.fillRect(part.x * s, part.y * s, part.w * s, part.h * s);
                    g.strokeRect(part.x * s + 0.5, part.y * s + 0.5, part.w * s - 1, part.h * s - 1);
                    if (part.label) { g.fillStyle = "#e6e6e3"; g.fillText(String(part.label).slice(0, 12), part.x * s + 2, part.y * s + Math.min(part.h * s - 2, 11)); }
                }
            } else {
                g.fillStyle = "#9a9ca3"; g.font = "14px sans-serif"; g.textAlign = "center";
                g.fillText(t.label, W / 2, H / 2 - 4); g.font = "11px sans-serif"; g.fillText(t.familyName, W / 2, H / 2 + 14);
            }
            return c;
        };
        if (t.thumb) {
            const img = h("img", { src: t.thumb, alt: "A puzzle of the " + t.label + " type", width: W, height: H });
            img.addEventListener("error", () => { box.textContent = ""; box.append(sketch()); });
            box.append(img);
        } else box.append(sketch());
        return box;
    }

    function generalLinks(h, go) {
        return h("p.hint.type-general-links", null, "Every puzzle also has: ",
            ...D().GENERAL.map((g, i) => [i ? ", " : "", h("a", { href: "#", text: g.title.toLowerCase(), onclick: (e) => { e.preventDefault(); go("general:" + g.id); } })]).flat(), ".");
    }

    function generalPage(h, id) {
        const out = h("div.type-detail", { "data-general": id || "all" });
        out.append(h("h3", { text: "What every puzzle shares" }), h("p.hint", { text: "Every type, stock kind and preset alike, has all of these, on top of its own options." }));
        for (const g of D().GENERAL) {
            const sec = h("section.type-general" + (g.id === id ? ".on" : ""), { id: "type-general-" + g.id }, h("h4", { text: g.title }));
            for (const b of g.body) sec.append(Array.isArray(b) ? h("ul", null, ...b.map((x) => h("li", { text: x }))) : h("p", { text: b }));
            out.append(sec);
        }
        return out;
    }

    function optionTable(h, t) {
        const out = [];
        for (const g of t.groups) {
            const tb = h("table.list-table.type-options", { "data-group": g.name });
            tb.append(h("tr", null, h("th", { text: g.name }), h("th", { text: "Id" }), h("th", { text: "Takes" }), h("th", { text: "Default" }), h("th", { text: "By level" }), h("th", { text: "What it does" })));
            for (const o of g.options) {
                const type = KP().dataType(o);
                const choices = type === "choice" ? (o.choices || []).map((c) => KP().choiceOf(c)[1]).join(", ") : "";
                const lo = typeof o.min === "number", hi = typeof o.max === "number";
                const range = lo && hi ? " (" + o.min + " to " + o.max + ")" : lo ? " (at least " + o.min + ")" : hi ? " (at most " + o.max + ")" : "";
                const dflt = o.default === undefined ? "" : type === "choice" ? KP().choiceOf((o.choices || []).find((c) => KP().same(KP().choiceOf(c)[0], o.default)) || o.default)[1] : KP().show(o, o.default);
                tb.append(h("tr", { "data-option": o.id },
                    h("td", { text: KP().labelOf(o) + range }), h("td.mono", { text: o.id }),
                    h("td", { text: (o.type === "function" ? type + " (or a function in Lua)" : type) + (choices ? ": " + choices : "") }),
                    h("td.mono", { text: dflt.length > 80 ? dflt.slice(0, 77) + "..." : dflt, title: dflt }),
                    h("td", { text: o.by_level ? "yes" : "" }), h("td", { text: o.help ? String(o.help) : "" })));
            }
            out.push(tb);
        }
        if (!out.length) out.push(h("p.hint", { text: t.kind === "base" ? "The base takes the kit's keys (parts, structures, takes, effects, goals, answers, lose, progress, runners, services), each with the kinds of its registry." : "This type has no options of its own." }));
        return out;
    }

    function detail(h, t, go) {
        const A = root.NeoApp;
        const out = h("div.type-detail", { "data-type": t.name });
        const from = KB.state.from && A && A.project && A.project.puzzles.find((z) => z.id === KB.state.from);
        const actions = h("div.row.type-actions", null,
            h("button.primary.type-use", { text: "Use this type", disabled: !t.canUse, title: "Make a new puzzle of this type from its starting example, and open it", onclick: () => KB.use(t.name) }),
            h("button.type-try", { text: "Try it", disabled: !t.canUse, title: "Play the starting example alone in Krolmeister's browser client", onclick: () => KB.tryIt(t.name) }),
            from && t.canUse && from.kind !== t.name ? h("button.type-choose", { text: "Make " + from.id + " this type", title: "Change the kind of the puzzle this page was opened from", onclick: () => {
                from.kind = t.name;
                A.changed();
                A.refreshTree();
                A.open({ kind: "puzzle", id: from.id });
            } }) : null);
        out.append(h("h3", { text: t.label + " (" + t.name + ")" }), h("p.hint", { text: t.familyName + " · " + (t.kind === "stock" ? "a stock kind, with its own page" : t.kind === "base" ? "the base kind" : "a preset of the kit") }),
            h("div.type-top", null, preview(t, h), h("div.type-words", null,
                h("p", { text: t.about || "No description yet." }),
                t.player ? h("p", null, h("b", { text: "The player: " }), t.player) : null,
                t.examples.length ? h("div", null, h("b", { text: "Typical puzzles:" }), h("ul.type-examples", null, ...t.examples.map((x) => h("li", { text: x })))) : null,
                t.source === "fallback" ? h("p.hint", { text: "These words are the editor's own (js/kit-docs.js) until the preset describes itself in the kit's schema." }) : null)),
            actions);
        if (!t.canUse) out.append(h("p.hint", { text: t.kind === "base" ? "The editor makes no puzzles of the base kind yet: a preset detached becomes one, and a script makes one with neo.puzzle.make{...}." : "This type is not in the editor's kit schema." }));
        out.append(h("h4", { text: "Inbuilt modifications" }), h("p.hint", { text: t.kind === "stock" ? "The kind's own settings on its puzzle page; Behavior is shared by every kind." : "Each option's field is on a puzzle's page, under its options. A blank field keeps the default." }), ...optionTable(h, t));
        out.append(h("h4", { text: "Part ids" }), h("p.mono.type-parts", { text: t.parts || "The parts show with their ids in the Layout view (Graybox) of a puzzle of this type." }),
            h("p.hint", { text: "Every puzzle also has title, prompt, leave and skip." }));
        const lv = h("div.type-levels");
        lv.append(h("h4", { text: "By difficulty level, and Easier" }));
        if (t.levelRows.length) lv.append(h("ul", null, ...t.levelRows.map((r) => h("li", { "data-level": r.id }, r.label, h("span.hint", { text: " (" + r.id + (r.type === "yesno" ? ", yes or no" : r.type === "number" ? ", a number" : "") + ")" })))));
        lv.append(h("p.hint", { text: t.kind === "base" ? "A level may replace any of the base's keys: a board, parts, goals, a lose rule." : "Each of these has a column for every difficulty level and for Easier on the puzzle's page. A level may also replace a whole board. Easier applies on top of the level while the player's Easier puzzles option is on." }));
        if (t.levels) lv.append(h("p", { text: t.levels }));
        out.append(lv);
        out.append(h("h4", { text: "Detach to base" }), h("p", { text: t.kind === "base" ? "This is the base itself: every preset detaches into it." : t.name === "custom" ? "A custom puzzle is your own Lua and has no base form." : D().DETACH }));
        out.append(generalLinks(h, go));
        return out;
    }

    // The page: { el }, opened at a type (or at "general:ID", or nothing: the list).
    KB.page = function (id) {
        const { h } = root.NeoForms;
        if (id) KB.state.open = id;
        const el = h("div.types-page");
        const list = h("div.type-list");
        const right = h("div.type-right");
        const count = h("span.hint.type-count");
        const go = (to) => { KB.state.open = to; renderList(); renderRight(); right.scrollTop = 0; };
        const search = h("input.type-search", { type: "search", placeholder: "Search: a name, what the player does (turn, drag, code, maze...), a family", value: KB.state.query });
        const fam = h("select.type-family", null, h("option", { value: "", text: "Every family" }), ...D().FAMILIES.map((f) => h("option", { value: f.id, text: f.name })));
        fam.value = KB.state.family;
        search.addEventListener("input", () => { KB.state.query = search.value; renderList(); });
        fam.addEventListener("change", () => { KB.state.family = fam.value; renderList(); });
        const renderList = () => {
            list.textContent = "";
            const found = KB.search(KB.state.query, KB.state.family);
            count.textContent = found.length + " of " + KB.names().length + " types";
            list.append(h("div.type-item.type-general-item" + (String(KB.state.open).startsWith("general") ? ".selected" : ""), { onclick: () => go("general:") }, h("b", { text: "What every puzzle shares" })));
            for (const f of KB.byFamily(found)) {
                list.append(h("div.type-family-head", { text: f.name, title: f.about }));
                for (const t of f.types) {
                    list.append(h("div.type-item" + (KB.state.open === t.name ? ".selected" : ""), { "data-type": t.name, title: t.about, onclick: () => go(t.name) },
                        h("span", { text: t.label }), t.kind === "stock" ? h("span.badge", { text: " stock" }) : t.kind === "base" ? h("span.badge", { text: " base" }) : null));
                }
            }
            if (!found.length) list.append(h("p.hint", { text: "No type matches." }));
        };
        const renderRight = () => {
            right.textContent = "";
            const open = String(KB.state.open || "");
            if (open && !open.startsWith("general") && KB.names().includes(open)) right.append(detail(h, KB.info(open), go));
            else {
                right.append(generalPage(h, open.startsWith("general:") ? open.slice(8) : ""));
                const g = open.startsWith("general:") && open.slice(8) && right.querySelector("#type-general-" + open.slice(8));
                if (g && g.scrollIntoView) setTimeout(() => g.scrollIntoView({ block: "start" }), 0);
            }
        };
        const from = KB.state.from && root.NeoApp && root.NeoApp.project && root.NeoApp.project.puzzles.some((z) => z.id === KB.state.from) ? KB.state.from : "";
        el.append(h("div.types-top", null, h("h2", { text: "Puzzle types" }), search, fam, count,
            from ? h("span.hint", null, "From the puzzle " + from + ": ", h("a", { href: "#", text: "back to it", onclick: (e) => { e.preventDefault(); root.NeoApp.open({ kind: "puzzle", id: from }); } })) : null),
            h("div.types-body", null, list, right));
        renderList();
        renderRight();
        return { el, fill: true, search, list, right, go };
    };

    root.NeoKitBrowser = KB;
    if (root.NeoPanels) root.NeoPanels.types = KB.page;
    if (typeof module !== "undefined") module.exports = KB;
})(typeof self !== "undefined" ? self : globalThis);
