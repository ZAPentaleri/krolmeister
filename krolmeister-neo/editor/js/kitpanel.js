// Part of the Krolmeister Project (2019-2026).
// The kit's presets as the editor sees them: one panel for any preset, built from its options schema alone (the
// JSON `krolneo GAME --kit-schema FILE` writes, kept in js/kit-schema.js). Each option is
// { id, type, default, min, max, choices, by_level, group, label, form } (docs/spec/neo-kit.md, "Options schema"):
// the panel groups the options, gives each a field by its type (part, picture and sound pickers among them), and a
// column for each difficulty level and for Easier where the option is offered by level.
//
// A preset puzzle keeps its options in `z.kit` ({ id: value }, only those the maker set) and its values by level in
// the puzzle's `levels` and `easier`, as every puzzle does. Nothing here names a preset or an option: a new preset,
// option or option type in the schema shows without a change here. A type the panel does not know is edited as
// JSON or words.
(function (root) {
    "use strict";
    const KP = {};

    // ── the schema ──────────────────────────────────────────────────────────────
    // (Lua writes an empty table as {}: a list or a map may come as either.)
    const asList = (v) => (Array.isArray(v) ? v : v && typeof v === "object" ? Object.keys(v).sort((a, b) => Number(a) - Number(b)).map((k) => v[k]) : []);
    const asMap = (v) => (v && typeof v === "object" && !Array.isArray(v) ? v : {});

    // A choice's value and label: a plain value, or { value | id, label }.
    KP.choiceOf = function (c) {
        if (c && typeof c === "object") {
            const v = "value" in c ? c.value : c.id;
            return [v, c.label != null ? String(c.label) : String(v)];
        }
        return [c, String(c)];
    };

    function normOption(o) {
        const out = Object.assign({}, o);
        out.id = String(o.id);
        out.type = String(o.type || "text");
        if (o.choices != null) out.choices = asList(o.choices);
        out.by_level = o.by_level === true;
        out.group = o.group == null || o.group === "" ? "" : String(o.group);
        return out;
    }

    // The schema as read: { presets: { name: { options, replaces } }, kinds: { registry: { name: { options } } },
    // events, option_types, make_keys }.
    KP.load = function (data) {
        data = data && typeof data === "object" ? data : {};
        const s = { presets: {}, kinds: {}, events: asList(data.events), option_types: asList(data.option_types), make_keys: asMap(data.make_keys) };
        for (const [name, p] of Object.entries(asMap(data.presets))) s.presets[name] = { options: asList(p && p.schema).filter((o) => o && o.id != null).map(normOption), replaces: !!(p && p.replaces) };
        for (const [reg, kinds] of Object.entries(data)) {
            if (["presets", "events", "option_types", "make_keys"].includes(reg) || !kinds || typeof kinds !== "object" || Array.isArray(kinds)) continue;
            s.kinds[reg] = {};
            for (const [name, k] of Object.entries(kinds)) s.kinds[reg][name] = { options: asList(k && k.schema).filter((o) => o && o.id != null).map(normOption) };
        }
        KP.schema = s;
        return s;
    };
    KP.load(root.NeoKitSchemaData);

    KP.presetNames = () => Object.keys(KP.schema.presets).sort();
    KP.isPreset = (kind) => Object.prototype.hasOwnProperty.call(KP.schema.presets, kind);
    KP.options = (kind) => (KP.isPreset(kind) ? KP.schema.presets[kind].options : []);
    KP.option = (kind, id) => KP.options(kind).find((o) => o.id === id) || null;
    // A kind's options of a registry (structure, take, effect, goal, runner, service, rules...), as read.
    KP.kindOptions = (registry, name) => ((KP.schema.kinds[registry] || {})[name] || { options: [] }).options;
    KP.kindNames = (registry) => Object.keys(KP.schema.kinds[registry] || {}).sort();
    // The options in groups, in the order the schema first names each group (options with none: "Options").
    // list (optional): the options to group, in place of a preset's.
    KP.groups = function (kind, list) {
        const out = [];
        for (const o of list || KP.options(kind)) {
            const name = o.group || "Options";
            let g = out.find((x) => x.name === name);
            if (!g) out.push(g = { name, options: [] });
            g.options.push(o);
        }
        return out;
    };
    KP.labelOf = (o) => (o.label ? String(o.label) : String(o.id).replace(/[_:.-]+/g, " ").replace(/^./, (c) => c.toUpperCase()));
    // The type of the data an option takes (a function's declared form).
    KP.dataType = (o) => (o.type === "function" ? String(o.form || "any") : o.type);

    // ── values ──────────────────────────────────────────────────────────────────
    const CANONICAL = /^-?(0|[1-9]\d*)(\.\d+)?$/;
    const isTable = (v) => v !== null && typeof v === "object";
    const json = (t) => { try { return { v: JSON.parse(t) }; } catch (e) { return null; } };
    KP.same = (a, b) => JSON.stringify(a) === JSON.stringify(b);

    // What a field's text gives for the option: undefined (blank: the default), null (does not read as the type),
    // or the value.
    KP.read = function (o, text) {
        const raw = String(text == null ? "" : text);
        const t = raw.trim();
        const type = KP.dataType(o);
        if (type === "text" && raw !== "") return raw;
        if (t === "") return undefined;
        switch (type) {
            case "int": return /^-?\d+$/.test(t) ? Number(t) : null;
            case "number": return /^-?(\d+\.?\d*|\.\d+)(e-?\d+)?$/i.test(t) ? Number(t) : null;
            case "bool": return /^(yes|true|on|1)$/i.test(t) ? true : /^(no|false|off|0)$/i.test(t) ? false : null;
            case "text": return raw;
            case "part": case "picture": case "sound": return t;
            case "choice": {
                for (const c of o.choices || []) { const [v, l] = KP.choiceOf(c); if (String(v) === t || l === t) return v; }
                return null;
            }
            case "list": {
                if (t[0] === "[" || t[0] === "{") { const j = json(t); return j && isTable(j.v) ? j.v : null; }
                return t.split(/\s*(?:,|\n)\s*/).filter((x) => x !== "").map((x) => (CANONICAL.test(x) ? Number(x) : x));
            }
            case "grid": case "graph": case "answer": {
                if (t[0] === "[" || t[0] === "{") { const j = json(t); return j ? j.v : null; }
                if (type === "answer" && (t === "true" || t === "false")) return t === "true";
                return type === "answer" ? raw : raw.replace(/\r/g, "");
            }
        }
        // A type the panel does not know: JSON where it reads as JSON, else the words.
        const j = json(t);
        return j ? j.v : raw;
    };
    // A value as a field's text (read back by KP.read to the same value).
    KP.show = function (o, v) {
        if (v === undefined || v === null || v === "") return "";
        if (typeof v === "boolean") return KP.dataType(o) === "bool" ? (v ? "yes" : "no") : String(v);
        if (typeof v === "number") return String(v);
        if (typeof v === "string") return KP.same(KP.read(o, v), v) ? v : JSON.stringify(v);
        if (Array.isArray(v) && KP.dataType(o) === "list" && v.every((x) => typeof x === "string" || typeof x === "number")) {
            const joined = v.join(", ");
            if (KP.same(KP.read(o, joined), v)) return joined;
        }
        return JSON.stringify(v);
    };
    // What is wrong with a value for its option, as the engine checks options as the puzzle opens: "" when it fits.
    KP.problem = function (o, v) {
        if (v === undefined || v === null) return "";
        const type = KP.dataType(o);
        let fits = true, want = type;
        switch (type) {
            case "int": fits = typeof v === "number" && Number.isInteger(v); want = "a whole number"; break;
            case "number": fits = typeof v === "number" && Number.isFinite(v); want = "a number"; break;
            case "bool": fits = typeof v === "boolean"; want = "yes or no"; break;
            case "text": case "part": case "picture": case "sound": fits = typeof v === "string"; want = "words"; break;
            case "choice": fits = (o.choices || []).some((c) => KP.choiceOf(c)[0] === v); want = "one of " + (o.choices || []).map((c) => KP.choiceOf(c)[1]).join(", "); break;
            case "list": fits = isTable(v); want = "a list"; break;
            case "grid": case "graph": fits = isTable(v) || typeof v === "string"; want = "a " + type + " (JSON or words)"; break;
        }
        if (!fits) return "must be " + want;
        if (typeof v === "number" && ((typeof o.min === "number" && v < o.min) || (typeof o.max === "number" && v > o.max))) return "must be from " + (o.min != null ? o.min : "any") + " to " + (o.max != null ? o.max : "any");
        return "";
    };
    KP.isDefault = (o, v) => v === undefined || (o.default !== undefined && KP.same(o.default, v));

    // The options of a preset puzzle to write: [[id, value]] in the schema's order, those at their default left out.
    KP.values = function (z) {
        const kit = z.kit || {};
        return KP.options(z.kind).filter((o) => kit[o.id] !== undefined && !KP.isDefault(o, kit[o.id])).map((o) => [o.id, kit[o.id]]);
    };
    // Option ids the puzzle holds that its preset does not have (left from another preset, or a schema now older).
    KP.strays = (z) => Object.keys(z.kit || {}).filter((id) => z.kit[id] !== undefined && !KP.option(z.kind, id));
    // The rows the puzzle's levels and Easier may change: [id, label, tune type, option], for options by level.
    KP.levelRows = (kind) => KP.options(kind).filter((o) => o.by_level).map((o) => [o.id, KP.labelOf(o), ({ int: "number", number: "number", bool: "yesno" })[KP.dataType(o)] || "any", o]);
    // The problems of a preset puzzle's options: [text], for the checks.
    KP.check = function (z, levelIds) {
        const out = [];
        if (!KP.isPreset(z.kind)) return out;
        const kit = z.kit || {};
        for (const o of KP.options(z.kind)) {
            const why = KP.problem(o, kit[o.id]);
            if (why) out.push(["error", "the option '" + KP.labelOf(o) + "' " + why + "."]);
        }
        for (const id of KP.strays(z)) out.push(["warning", "the option '" + id + "' is not an option of a " + z.kind + " puzzle: clear it on the puzzle's page."]);
        const cols = (levelIds || Object.keys(z.levels || {})).map((id) => ["level " + id, (z.levels || {})[id] || {}]).concat([["Easier", z.easier || {}]]);
        for (const [col, set] of cols) {
            for (const [id, v] of Object.entries(set)) {
                const o = KP.option(z.kind, id);
                if (!o || !o.by_level) continue;
                const why = KP.problem(o, v);
                if (why) out.push(["error", "the option '" + KP.labelOf(o) + "' (" + col + ") " + why + "."]);
            }
        }
        return out;
    };

    // The part ids a part picker offers for a puzzle: the parts the editor lays out, those its layout names, and those
    // its options already name.
    KP.partIds = function (z, W, H) {
        const ids = new Set();
        const K = root.NeoKit;
        if (K) for (const p of K.layout(z, W || 1280, H || 720)) if (!p.look) ids.add(p.id);
        for (const id of Object.keys(z.layout || {})) ids.add(id);
        for (const sp of z.spots || []) if (sp.id) ids.add(sp.id);
        for (const o of KP.options(z.kind)) if (KP.dataType(o) === "part") {
            for (const v of [o.default, (z.kit || {})[o.id]]) if (typeof v === "string" && v) ids.add(v);
        }
        return [...ids].sort();
    };

    // ── the panel ───────────────────────────────────────────────────────────────
    // The panel of a preset puzzle's options. opts: { levels: [{ id, name }], easier (bool: an Easier column),
    // onChange (after a value is kept), size: [W, H] (the game's scene, for the part picker) }.
    // With opts.options (a list of options, as a kind's schema) and opts.values (the table they are kept in), the
    // panel edits those in place of the preset's: no level columns and no strays (the base view, js/kitbase.js).
    KP.panel = function (z, opts) {
        opts = opts || {};
        const { h } = root.NeoForms;
        const A = () => root.NeoApp;
        const changed = () => { if (A() && A().changed) A().changed(); if (opts.onChange) opts.onChange(); };
        const own = Array.isArray(opts.options) ? opts.options.filter((o) => o && o.id != null).map(normOption) : null;
        z.kit = z.kit && typeof z.kit === "object" && !Array.isArray(z.kit) ? z.kit : {};
        z.levels = z.levels && typeof z.levels === "object" ? z.levels : {};
        z.easier = z.easier && typeof z.easier === "object" ? z.easier : {};
        const vals = own ? (opts.values || {}) : z.kit;
        const wrap = h("div.kit-panel", { "data-preset": own ? String(opts.name || "") : z.kind });
        const partList = "dl-kitparts-" + String(z.id).replace(/[^A-Za-z0-9_-]/g, "_");
        const parts = h("datalist", { id: partList });
        const fillParts = () => { parts.textContent = ""; for (const id of KP.partIds(z, ...(opts.size || []))) parts.append(h("option", { value: id })); };

        // A value's field. get() and put(v) read and keep it; `cell`: a level's cell (always a text box).
        const field = (o, get, put, cell) => {
            const type = KP.dataType(o);
            const mark = (el, v) => {
                const why = v === null ? "does not read as " + (type === "choice" ? "one of the choices" : type) : KP.problem(o, v);
                el.classList.toggle("bad", !!why);
                el.title = why ? why + ": not kept" : (o.label ? o.id : "");
                return !why;
            };
            const keep = (el, text) => {
                const v = KP.read(o, text);
                if (!mark(el, v)) return;
                put(v);
                if (type === "part") fillParts();
                changed();
            };
            const dflt = o.default === undefined ? "" : KP.show(o, o.default);
            if (!cell && (type === "choice" || type === "bool")) {
                const sel = h("select", { className: "kit-field", "data-option": o.id });
                sel.append(h("option", { value: "", text: "the kit's" + (dflt !== "" ? " (" + (type === "choice" ? KP.choiceOf((o.choices || []).find((c) => KP.same(KP.choiceOf(c)[0], o.default)) || o.default)[1] : dflt) + ")" : "") }));
                const choices = type === "bool" ? [[true, "yes"], [false, "no"]] : (o.choices || []).map(KP.choiceOf);
                choices.forEach(([v, l], i) => sel.append(h("option", { value: String(i), text: l })));
                const cur = get();
                const at = choices.findIndex(([v]) => KP.same(v, cur));
                if (cur !== undefined && at < 0) { sel.append(h("option", { value: "stray", text: KP.show({ type: "any" }, cur) + " (?)" })); sel.value = "stray"; mark(sel, cur); }
                else sel.value = at < 0 ? "" : String(at);
                sel.addEventListener("change", () => {
                    if (sel.value === "stray") return;
                    const v = sel.value === "" ? undefined : choices[Number(sel.value)][0];
                    sel.classList.remove("bad");
                    put(v);
                    changed();
                });
                return sel;
            }
            const area = !cell && ["list", "grid", "graph"].includes(type) || (!cell && !["int", "number", "bool", "text", "choice", "part", "picture", "sound", "answer", "selector"].includes(type));
            const el = area ? h("textarea.mono", { rows: type === "grid" ? 4 : 2 }) : h("input", { type: "text" });
            el.className += " kit-field";
            el.setAttribute("data-option", o.id);
            el.value = KP.show(o, get());
            el.placeholder = cell ? "" : dflt !== "" ? dflt.replace(/\n/g, " ") : (type === "list" ? "a, b, c or JSON" : type === "grid" || type === "graph" ? "JSON, or one row a line" : "");
            if (type === "part") el.setAttribute("list", partList);
            if (type === "picture") el.setAttribute("list", "dl-pictures");
            if (type === "sound") el.setAttribute("list", "dl-sounds");
            mark(el, get());
            el.addEventListener("input", () => keep(el, el.value));
            if (cell || (type !== "picture" && type !== "sound")) return el;
            // A picture's or a sound's picker beside its box.
            const box = h("span.row.kit-pick", null, el);
            if (type === "picture") {
                const strip = h("div.kit-pictures", { hidden: true });
                box.append(h("button.small", { text: "Pick", title: "Pick one of the game's pictures or sprite sheets", onclick: () => {
                    strip.hidden = !strip.hidden;
                    if (strip.hidden) return;
                    strip.textContent = "";
                    const F = root.NeoFormat, app = A();
                    const names = Object.keys((app && app.files) || {}).filter((f) => F.PICTURE_EXT.test(f)).sort()
                        .concat(((app && app.project && app.project.game.sprites) || []).map((s) => s.name).filter(Boolean));
                    if (!names.length) strip.append(h("span.hint", { text: "The game has no pictures yet (Assets → Import files)." }));
                    for (const name of names) {
                        const sprite = ((app.project.game.sprites) || []).find((s) => s.name === name);
                        const src = app.url ? app.url(sprite ? sprite.picture : name) : "";
                        strip.append(h("button.kit-picture", { title: name, onclick: () => { el.value = name; keep(el, name); strip.hidden = true; } },
                            src ? h("img", { src, alt: "" }) : null, h("span", { text: name.replace(/^.*\//, "") })));
                    }
                } }), strip);
            } else {
                box.append(h("button.small", { text: "▶", title: "Play", onclick: () => {
                    const app = A();
                    const url = app && app.url && app.url(el.value.trim());
                    if (url) new Audio(url).play().catch(() => {});
                } }));
            }
            return box;
        };

        const render = () => {
            wrap.textContent = "";
            fillParts();
            wrap.append(parts);
            if (!own && !KP.isPreset(z.kind)) {
                wrap.append(h("p.hint", { text: "The kit's schema in this editor (js/kit-schema.js) does not list the preset '" + z.kind + "'. Its options are kept as they are." }));
            }
            const levels = own ? [] : opts.levels || [];
            const cols = levels.map((l) => ({ head: l.name || l.id, get: () => z.levels[l.id] || {}, put: (o) => { if (Object.keys(o).length) z.levels[l.id] = o; else delete z.levels[l.id]; } }));
            if (!own && opts.easier !== false) cols.push({ head: "Easier", get: () => z.easier, put: (o) => { z.easier = o; } });
            for (const g of KP.groups(z.kind, own)) {
                const byLevel = g.options.some((o) => o.by_level);
                const t = h("table.list-table.kit-options", { "data-group": g.name });
                t.append(h("tr", null, h("th", { text: g.name }), h("th", { text: "Value" }), ...(byLevel ? cols.map((c) => h("th", { text: c.head, title: "A blank cell keeps the value at the left" })) : [])));
                for (const o of g.options) {
                    const range = typeof o.min === "number" || typeof o.max === "number" ? " (" + (o.min != null ? o.min : "") + " to " + (o.max != null ? o.max : "") + ")" : "";
                    const tr = h("tr", { "data-option": o.id },
                        h("td", { title: o.id + " · " + o.type + (o.type === "function" ? " (" + o.form + ", or a function in Lua)" : "") }, KP.labelOf(o) + range),
                        h("td", null, field(o, () => vals[o.id], (v) => { if (v === undefined) delete vals[o.id]; else vals[o.id] = v; })));
                    if (byLevel) for (const c of cols) {
                        tr.append(h("td", { className: "kit-level" }, o.by_level ? field(o, () => c.get()[o.id], (v) => {
                            const set = Object.assign({}, c.get());
                            if (v === undefined) delete set[o.id]; else set[o.id] = v;
                            c.put(set);
                        }, true) : null));
                    }
                    t.append(tr);
                }
                wrap.append(t);
            }
            if (own) return;
            const strays = KP.strays(z);
            if (strays.length) {
                const t = h("table.list-table.kit-strays");
                for (const id of strays) {
                    t.append(h("tr.stray", null, h("td", { text: id + " (not an option of this preset: clear it)" }), h("td", { text: KP.show({ type: "any" }, z.kit[id]) }),
                        h("td", null, h("button.small.danger", { text: "Clear", onclick: () => { delete z.kit[id]; changed(); render(); } }))));
                }
                wrap.append(t);
            }
            if (KP.isPreset(z.kind) && !KP.options(z.kind).length) wrap.append(h("p.hint", { text: "This preset has no options of its own." }));
            if (KP.options(z.kind).some((o) => o.by_level)) wrap.append(h("p.hint", { text: "A blank cell in a level's column keeps the value at the left. Easier applies on top of the level while the player's Easier puzzles option is on." }));
        };
        render();
        wrap.refresh = render;
        return wrap;
    };

    root.NeoKitPanel = KP;
    if (typeof module !== "undefined") module.exports = KP;
})(typeof self !== "undefined" ? self : globalThis);
