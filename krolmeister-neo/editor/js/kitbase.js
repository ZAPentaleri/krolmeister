// Part of the Krolmeister Project (2019-2026).
// The base view: a puzzle of the kit's base kind, `make`, edited directly. Its structures, takes, effects, goals,
// more answers, runners, services and parts are lists, each entry edited by the generic inspector (js/kitpanel.js)
// from its kind's schema; its rule keys (check, lose, progress, reset, wrong_on, try) by the rules' schemas; and any
// other key it holds (the preset's own play settings, `behavior_of`) as JSON.
//
// A make puzzle keeps its base in `z.base` (as the engine reads it: `{ structures: [...], takes: [...], ... }`) and,
// where the game's levels or Easier change it, the keys that change in `z.base_by` ({ "LEVEL|easier": { key: value } },
// LEVEL "" for none). The puzzle's own fields (title, layout, decor, spots, layers, hints, steps) are the editor's as
// for every puzzle; the script joins them over the base as the kit joins a maker's keys over a preset's.
//
// Detaching turns a preset puzzle into a make puzzle that plays the same. It is one way. The preset's options are
// turned into its base by the engine itself, in a small package the player (or krolneo) opens: each variant (its
// options, and those of each level and Easier that change them) is detached by `neo.puzzle.detach` where the
// runtime has it, else opened and what it opened as is read; each is logged as JSON. A key written "#N" in the base
// is the number N (a Lua table that mixes a list with named keys).
(function (root) {
    "use strict";
    const KB = {};
    const KP = () => root.NeoKitPanel;
    const F = () => root.NeoFormat;
    const copy = (v) => (v === undefined ? undefined : JSON.parse(JSON.stringify(v)));
    const isObj = (v) => v !== null && typeof v === "object" && !Array.isArray(v);

    KB.KIND = "make";
    // The base's lists: [key, label, registry, the key naming an entry's kind, shape ("list" or "map": by name)].
    KB.LISTS = [
        ["structures", "Structures", "structure", "kind", "list"],
        ["takes", "Takes (interactions)", "take", "take", "list"],
        ["effects", "Effects", "effect", "kind", "list"],
        ["goals", "Goals", "goal", "kind", "list"],
        ["answers", "More answers", "rules", null, "list"],
        ["runners", "Runners", "runner", "kind", "list"],
        ["services", "Services", "service", null, "map"],
        ["parts", "Parts", null, null, "list"],
    ];
    // The rule keys, each edited by the rules' schema of its name.
    KB.RULES = ["check", "lose", "progress", "reset", "wrong_on", "try"];
    KB.isMake = (z) => !!z && z.kind === KB.KIND;
    // A new make puzzle's base: two lamps in a row, each lit by a press, both lit to solve.
    KB.START = {
        structures: [{ kind: "grid", rows: 1, cols: 2, cell_size: 60 }],
        takes: [{ take: "press", parts: "cell:*" }],
        effects: [{ kind: "toggle_targets", from: "cell:*", targets: "self", on: ["press"] }],
        goals: [{ kind: "values", parts: { "cell:1:1": 1, "cell:1:2": 1 } }],
        layout: { "cell:*": { value: 0, allowed: [0, 1], looks: { by_value: { "#0": { color: "slate" }, "#1": { color: "yellow" } } } } },
    };

    // ── Lua ──────────────────────────────────────────────────────────────────
    const luaString = (s) => '"' + String(s).replace(/[\\"]/g, (c) => "\\" + c).replace(/\n/g, "\\n").replace(/\r/g, "\\r")
        .replace(/[\u0000-\u001f]/g, (c) => "\\" + c.charCodeAt(0)) + '"';
    const LUA_WORDS = new Set(["and", "break", "do", "else", "elseif", "end", "false", "for", "function", "if", "in", "local", "nil", "not", "or", "repeat", "return", "then", "true", "until", "while"]);
    const luaKey = (k) => (/^#-?\d+(\.\d+)?$/.test(k) ? "[" + k.slice(1) + "]" : /^[A-Za-z_][A-Za-z0-9_]*$/.test(k) && !LUA_WORDS.has(k) ? k : "[" + luaString(k) + "]");
    // A value of the base as Lua ("#N" keys as numbers).
    KB.lua = function (v) {
        if (v === null || v === undefined) return "nil";
        if (typeof v === "boolean") return v ? "true" : "false";
        if (typeof v === "number") return Number.isFinite(v) ? String(v) : "0";
        if (typeof v === "string") return luaString(v);
        if (Array.isArray(v)) return v.length ? "{ " + v.map(KB.lua).join(", ") + " }" : "{}";
        const ks = Object.keys(v);
        return ks.length ? "{ " + ks.map((k) => luaKey(k) + " = " + KB.lua(v[k])).join(", ") + " }" : "{}";
    };

    // The helper a script with make puzzles defines once: the variant of the base for the level and Easier in play,
    // then the puzzle's own keys joined over the base (a layout part by part; parts, decor, spots and layers after the base's).
    KB.HELPER_LUA = [
        "local function KIT_BASE(base, by, def)",
        "    local key = (neo.difficulty() or \"\") .. \"|\" .. (neo.option(\"easier_puzzles\") and \"easier\" or \"\")",
        "    local over = by and by[key]",
        "    if over then",
        "        local b = {}",
        "        for k, v in pairs(base) do b[k] = v end",
        "        for k, v in pairs(over) do b[k] = v end",
        "        base = b",
        "    end",
        "    local lists = { decor = true, spots = true, layers = true, parts = true }",
        "    for k, v in pairs(base) do",
        "        local own = def[k]",
        "        if own == nil then",
        "            def[k] = v",
        "        elseif k == \"layout\" and type(v) == \"table\" and type(own) == \"table\" then",
        "            local out = {}",
        "            for id, f in pairs(v) do local t = {} for a, x in pairs(f) do t[a] = x end out[id] = t end",
        "            for id, f in pairs(own) do local t = out[id] or {} for a, x in pairs(f) do t[a] = x end out[id] = t end",
        "            def.layout = out",
        "        elseif lists[k] and type(v) == \"table\" and type(own) == \"table\" then",
        "            local out = {}",
        "            for _, x in ipairs(v) do out[#out + 1] = x end",
        "            for _, x in ipairs(own) do out[#out + 1] = x end",
        "            def[k] = out",
        "        end",
        "    end",
        "    return def",
        "end",
    ].join("\n");

    // The call that opens a make puzzle, its own definition (Lua text) given.
    KB.openLua = function (z, defLua) {
        const by = z.base_by && Object.keys(z.base_by).length ? KB.lua(z.base_by) : "nil";
        return "neo.puzzle.make(KIT_BASE(" + KB.lua(z.base || {}) + ", " + by + ", " + defLua + "))";
    };
    KB.usesHelper = (p) => (p.puzzles || []).some(KB.isMake);

    // ── detaching ────────────────────────────────────────────────────────────
    // The option ids of a preset (the keys the base leaves out).
    const optionIds = (preset) => KP().options(preset).map((o) => o.id);
    // The variants of a preset puzzle to open: [{ key, preset, options }] ("" first: its own options; then
    // "LEVEL|" and "LEVEL|easier" for each of the game's levels, and "|easier", where levels or Easier change options).
    // The options are those of its preset's schema and any base keys (goals, answers...) the puzzle gives the preset.
    KB.requests = function (z, levelIds) {
        const ids = new Set(optionIds(z.kind).concat(Object.keys(KP().schema.make_keys || {})));
        const pick = (set) => Object.fromEntries(Object.entries(set || {}).filter(([k, v]) => ids.has(k) && v !== undefined));
        const own = pick(z.kit);
        // The puzzle's own layout goes with the options, as the kit gives it to a preset as the puzzle opens: an entry
        // that names no part (a board's `board`) places what the preset builds.
        if (z.layout && typeof z.layout === "object" && Object.keys(z.layout).length) own.layout = copy(z.layout);
        const out = [{ key: "", preset: z.kind, options: own }];
        const easier = pick(z.easier);
        const anyEasier = Object.keys(easier).length > 0;
        const levels = (levelIds || []).length ? levelIds : [""];
        for (const l of levels) {
            const lv = l ? pick((z.levels || {})[l]) : {};
            if (Object.keys(lv).length) out.push({ key: l + "|", preset: z.kind, options: Object.assign({}, own, lv) });
            if (anyEasier) out.push({ key: l + "|easier", preset: z.kind, options: Object.assign({}, own, lv, easier) });
        }
        return out;
    };
    // A Lua function json(v, out, path, fns) that writes a value as JSON into the list out (a number key as "#N"),
    // a function as null with its path added to fns.
    KB.JSON_LUA = [
        "local function json(v, out, path, fns)",
        "    local t = type(v)",
        "    if t == \"table\" then",
        "        local n, count = #v, 0",
        "        for _ in pairs(v) do count = count + 1 end",
        "        if n > 0 and count == n then",
        "            out[#out + 1] = \"[\"",
        "            for i = 1, n do",
        "                if i > 1 then out[#out + 1] = \",\" end",
        "                json(v[i], out, path .. \".\" .. i, fns)",
        "            end",
        "            out[#out + 1] = \"]\"",
        "        else",
        "            local keys = {}",
        "            for k in pairs(v) do keys[#keys + 1] = k end",
        "            table.sort(keys, function(a, b) return tostring(a) < tostring(b) end)",
        "            out[#out + 1] = \"{\"",
        "            for i, k in ipairs(keys) do",
        "                if i > 1 then out[#out + 1] = \",\" end",
        "                local name = type(k) == \"number\" and (\"#\" .. k) or tostring(k)",
        "                json(name, out, path, fns)",
        "                out[#out + 1] = \":\"",
        "                json(v[k], out, path .. \".\" .. name, fns)",
        "            end",
        "            out[#out + 1] = \"}\"",
        "        end",
        "    elseif t == \"string\" then",
        "        out[#out + 1] = '\"' .. v:gsub('[%c\"\\\\]', function(c)",
        "            if c == '\"' then return '\\\\\"' elseif c == \"\\\\\" then return \"\\\\\\\\\" elseif c == \"\\n\" then return \"\\\\n\" end",
        "            return string.format(\"\\\\u%04x\", c:byte())",
        "        end) .. '\"'",
        "    elseif t == \"number\" then",
        "        out[#out + 1] = (v ~= v or v == math.huge or v == -math.huge) and \"0\" or tostring(v)",
        "    elseif t == \"boolean\" then",
        "        out[#out + 1] = tostring(v)",
        "    else",
        "        if t == \"function\" then fns[#fns + 1] = path:sub(2) end",
        "        out[#out + 1] = \"null\"",
        "    end",
        "end",
    ].join("\n");
    const MARK = "krol-kit-detached ";
    // The Lua the detaching package runs: each variant opened, and what it opened as logged as JSON.
    KB.detachLua = function (requests) {
        const reqs = requests.map((r) => "    { key = " + luaString(r.key) + ", preset = " + luaString(r.preset) + ", options = " + KB.lua(r.options)
            + ", own = " + KB.lua(optionIds(r.preset)) + " },").join("\n");
        return [
            "-- Written by the NEO editor to detach a puzzle: each variant is opened and what it opened as is logged.",
            "local MARK = " + luaString(MARK),
            KB.JSON_LUA,
            "local REQUESTS = {",
            reqs,
            "}",
            "local function said(key, m)",
            "    local out, fns = {}, {}",
            "    json(m, out, \"\", fns)",
            "    local f = {}",
            "    json(fns, f, \"\", {})",
            "    host.log(MARK .. key .. \" \" .. (#fns > 0 and table.concat(f) or \"[]\") .. \" \" .. table.concat(out))",
            "end",
            "neo.on_start(function()",
            "    for _, r in ipairs(REQUESTS) do",
            "        local own = { enter = true, id = true }",
            "        for _, id in ipairs(r.own) do own[id] = true end",
            "        local def = r.options",
            "        if neo.puzzle.detach then",
            "            local ok, m = pcall(neo.puzzle.detach, r.preset, def)",
            "            if ok then said(r.key, m) else host.log(MARK .. r.key .. \" ! \" .. tostring(m)) end",
            "        else",
            "            def.id = \"kit_detach\"",
            "            local opened = false",
            "            def.enter = function(p)",
            "                opened = true",
            "                local m = {}",
            "                for k, v in pairs(p.def) do if not own[k] then m[k] = v end end",
            "                for k, v in pairs(p.make or {}) do m[k] = v end",
            "                local b = p.kit and p.kit.preset",
            "                if b and (b.enter or b.tick or b.reset or b.draw_extra) then m.behavior_of = r.preset end",
            "                said(r.key, m)",
            "            end",
            "            local ok, why = pcall(neo.puzzle[r.preset], def)",
            "            if not opened then host.log(MARK .. r.key .. \" ! \" .. tostring(ok and \"the puzzle did not open\" or why)) end",
            "        end",
            "    end",
            "    host.log(MARK .. \"done\")",
            "end)",
            "",
        ].join("\n");
    };
    // What the package logged: { key: { def, functions } | { error } }, with done = true once all were opened.
    KB.readLog = function (text) {
        const out = { results: {}, done: false };
        for (const raw of String(text || "").split(/\r?\n/)) {
            const at = raw.indexOf(MARK);
            if (at < 0) continue;
            const line = raw.slice(at + MARK.length);
            if (line === "done") { out.done = true; continue; }
            const sp = line.indexOf(" ");
            const key = line.slice(0, sp), rest = line.slice(sp + 1);
            if (rest.startsWith("! ")) { out.results[key] = { error: rest.slice(2) }; continue; }
            const sp2 = rest.indexOf(" ");
            try { out.results[key] = { functions: JSON.parse(rest.slice(0, sp2)), def: JSON.parse(rest.slice(sp2 + 1)) }; }
            catch (e) { out.results[key] = { error: "what the engine logged could not be read: " + e.message }; }
        }
        return out;
    };
    // The package that detaches z: [[path, bytes]], the members of a NEO game of its own.
    KB.detachMembers = function (z, levelIds, game) {
        const p = F().newProject("Kit detach");
        p.game.id = "kit-detach";
        if (game) { p.game.screen = game.screen; p.game.scene = game.scene; p.game.levels = game.levels; p.game.level_default = game.level_default; p.game.seed = game.seed; }
        p.scripts = ["scripts/kit-detach.lua"];
        const lua = KB.detachLua(KB.requests(z, levelIds));
        return F().packageMembers(p, { "scripts/kit-detach.lua": new TextEncoder().encode(lua) });
    };

    // Why z cannot be detached from these results ("" when it can).
    KB.problemOf = function (results, requests) {
        for (const r of requests) {
            const got = results[r.key];
            if (!got) return "the engine did not open the variant '" + (r.key || "as set") + "'";
            if (got.error) return "the engine could not open it: " + got.error;
            if (got.functions.length) return "the preset makes Lua functions the editor cannot keep as data (" + got.functions.slice(0, 4).join(", ") + (got.functions.length > 4 ? "..." : "") + ")";
        }
        return "";
    };
    // z turned into a make puzzle from the engine's results (one way). levelIds: the game's levels.
    KB.apply = function (z, results, levelIds) {
        const requests = KB.requests(z, levelIds);
        const why = KB.problemOf(results, requests);
        if (why) throw new Error(why);
        const ids = new Set(optionIds(z.kind));
        // A base that keeps a preset's own play (behavior_of) keeps its options too, where that play reads them; an
        // option named as a base key (check) is the preset's own there, and the base's keys are as the engine gave them.
        const makeKeys = KP().schema.make_keys || {};
        const withOptions = (def, r) => {
            if (def.behavior_of) for (const [k, v] of Object.entries(r.options)) if (def[k] === undefined && !(k in makeKeys)) def[k] = copy(v);
            return def;
        };
        const base = withOptions(results[""].def, requests[0]);
        const by = {};
        for (const r of requests.slice(1)) {
            const d = withOptions(results[r.key].def, r), diff = {};
            for (const k of new Set(Object.keys(base).concat(Object.keys(d)))) if (JSON.stringify(base[k]) !== JSON.stringify(d[k])) diff[k] = d[k] === undefined ? null : d[k];
            if (Object.keys(diff).length) by[r.key] = diff;
        }
        // A level without option changes of its own takes Easier as Easier alone does.
        const strip = (set) => { for (const k of Object.keys(set || {})) if (ids.has(k)) delete set[k]; };
        for (const l of Object.keys(z.levels || {})) { strip(z.levels[l]); if (!Object.keys(z.levels[l]).length) delete z.levels[l]; }
        strip(z.easier);
        z.detached = { preset: z.kind, options: copy(z.kit) };
        z.kind = KB.KIND;
        z.kit = {};
        z.base = base;
        z.base_by = by;
        return z;
    };
    KB.WARNING = "Detach to base turns this puzzle into a puzzle of the base kind (make): its options become the structures, takes, effects and goals the preset makes from them, to be changed one by one. It plays the same. This is one way: the preset's options panel is gone, and the puzzle cannot be turned back into a preset. Detach it?";

    // The engine's results for z, through the player (the browser): the detaching package is handed over as Try
    // hands over a trial, and the player sends back what the game logged.
    KB.inPlayer = function (z, levelIds, game) {
        return new Promise((resolve, reject) => {
            const bytes = root.NeoZip.write(KB.detachMembers(z, levelIds, game));
            let text = "";
            const done = (fn, v) => { clearTimeout(timer); root.removeEventListener("message", on); fn(v); };
            const on = (e) => {
                const m = e.data;
                if (!m || m.type !== "krol-log" || typeof m.text !== "string") return;
                text += m.text + "\n";
                const r = KB.readLog(text);
                if (r.done) done(resolve, r.results);
            };
            root.addEventListener("message", on);
            const timer = setTimeout(() => done(reject, new Error("the player did not say what the puzzle opened as (it needs a player that passes the game's log back to the editor)")), 20000);
            root.NeoPlay.play(bytes, "kit-detach.krolpkg", (why) => done(reject, new Error(why)));
        });
    };

    // ── checks ───────────────────────────────────────────────────────────────
    // [[level, text]] for a make puzzle.
    KB.check = function (z) {
        const out = [];
        if (!KB.isMake(z)) return out;
        const b = z.base || {};
        for (const [key, label, reg, kindKey, shape] of KB.LISTS) {
            const v = b[key];
            if (v === undefined) continue;
            if (!v || typeof v !== "object") { out.push(["error", label + " must be a " + (shape === "map" ? "table by name" : "list") + "."]); continue; }
            if (!reg || !kindKey) continue;
            for (const [i, e] of entriesOf(v)) {
                const kind = typeof e === "string" ? e : isObj(e) ? e[kindKey] : undefined;
                if (kind === undefined) continue;
                if (!KP().kindNames(reg).includes(kind)) out.push(["warning", label + " " + i + ": the kind '" + kind + "' is not in this editor's kit schema."]);
                else if (isObj(e)) for (const o of KP().kindOptions(reg, kind)) {
                    const why = KP().problem(o, e[o.id]);
                    if (why) out.push(["error", label + " " + i + " (" + kind + "): '" + KP().labelOf(o) + "' " + why + "."]);
                }
            }
        }
        if (b.behavior_of && !KP().isPreset(b.behavior_of)) out.push(["warning", "it keeps the play of the preset '" + b.behavior_of + "', which this editor's kit schema does not list."]);
        return out;
    };
    // A list's entries as [label, entry]: a list's items, or a "#N" table's numbered items.
    function entriesOf(v) {
        if (Array.isArray(v)) return v.map((e, i) => [String(i + 1), e]);
        if (isObj(v)) return Object.keys(v).filter((k) => /^#\d+$/.test(k)).sort((a, b) => a.slice(1) - b.slice(1)).map((k) => [k.slice(1), v[k]]);
        return [];
    }

    // ── the base view ────────────────────────────────────────────────────────
    // The panel of a make puzzle. opts: { onChange, size }.
    KB.panel = function (z, opts) {
        opts = opts || {};
        const { h } = root.NeoForms;
        const A = () => root.NeoApp;
        const changed = () => { if (A() && A().changed) A().changed(); if (opts.onChange) opts.onChange(); };
        if (!isObj(z.base)) z.base = {};
        if (!isObj(z.base_by)) z.base_by = {};
        const b = z.base;
        const wrap = h("div.kit-base");
        const open = new Set();
        // A JSON box for any value: kept as it is typed, when it reads.
        const jsonBox = (get, put, rows) => {
            const el = h("textarea.mono.kit-json", { rows: rows || 2 });
            el.value = get() === undefined ? "" : JSON.stringify(get());
            el.addEventListener("input", () => {
                const t = el.value.trim();
                if (t === "") { el.classList.remove("bad"); put(undefined); changed(); return; }
                try { put(JSON.parse(t)); el.classList.remove("bad"); el.title = ""; changed(); }
                catch (e) { el.classList.add("bad"); el.title = "does not read as JSON: not kept"; }
            });
            return el;
        };
        // An entry's inspector: its kind's options, then its other fields as JSON.
        const inspector = (list, at, reg, kindKey) => {
            const e = list[at];
            const box = h("div.kit-entry");
            if (!isObj(e)) {
                box.append(jsonBox(() => list[at], (v) => { list[at] = v === undefined ? null : v; }));
                return box;
            }
            const kind = kindKey ? e[kindKey] : reg === "rules" ? "answer" : null;
            const options = reg && kind != null ? KP().kindOptions(reg, kind).filter((o) => o.id !== kindKey) : [];
            if (options.length) box.append(KP().panel(z, { options, values: e, name: (reg || "") + ":" + kind, size: opts.size, onChange: opts.onChange }));
            const known = new Set(options.map((o) => o.id).concat(kindKey ? [kindKey] : []));
            const rest = () => Object.fromEntries(Object.entries(e).filter(([k]) => !known.has(k)));
            box.append(h("div.hint", { text: options.length ? "Its other fields (JSON):" : "Its fields (JSON):" }),
                jsonBox(() => (Object.keys(rest()).length ? rest() : undefined), (v) => {
                    for (const k of Object.keys(rest())) delete e[k];
                    if (isObj(v)) Object.assign(e, v);
                }, 3));
            return box;
        };
        // One list of the base.
        const listPart = ([key, label, reg, kindKey, shape]) => {
            const sec = h("div.kit-base-list", { "data-key": key });
            const head = h("h4", { text: label });
            sec.append(head);
            if (shape === "map") {
                // Services: { name = spec | true }.
                if (!isObj(b[key])) b[key] = b[key] === undefined ? {} : b[key];
                const m = b[key];
                const t = h("table.list-table");
                for (const name of Object.keys(m)) {
                    const id = key + ":" + name;
                    const tr = h("tr", null, h("td", { text: name }), h("td", null, h("button.small", { text: open.has(id) ? "Close" : "Edit", onclick: () => { open.has(id) ? open.delete(id) : open.add(id); render(); } })),
                        h("td", null, h("button.small.danger", { text: "✕", title: "Remove it", onclick: () => { delete m[name]; changed(); render(); } })));
                    t.append(tr);
                    if (open.has(id)) {
                        if (m[name] === true) m[name] = {};
                        const holder = { spec: m[name] };
                        const options = KP().kindOptions(reg, name);
                        const cell = h("td", { colSpan: 3 });
                        if (isObj(m[name])) cell.append(KP().panel(z, { options, values: m[name], name: reg + ":" + name, size: opts.size, onChange: opts.onChange }));
                        else cell.append(jsonBox(() => holder.spec, (v) => { m[name] = v; }));
                        t.append(h("tr", null, cell));
                    }
                }
                const pick = h("select", null, ...KP().kindNames(reg).filter((n) => !(n in m)).map((n) => h("option", { value: n, text: n })));
                sec.append(t, h("div.row", null, pick, h("button.small", { text: "+ service", onclick: () => { if (pick.value) { m[pick.value] = {}; changed(); render(); } } })));
                return sec;
            }
            if (b[key] !== undefined && !Array.isArray(b[key])) {
                // A single entry, or a table that mixes items with named keys: kept as JSON.
                sec.append(h("p.hint", { text: isObj(b[key]) && b[key][kindKey] !== undefined ? "One " + key.replace(/s$/, "") + " (not a list):" : "A table of its own shape (JSON; a key #N is the number N):" }));
                if (isObj(b[key]) && kindKey && b[key][kindKey] !== undefined) {
                    const holder = [b[key]];
                    sec.append(kindRow(holder, 0, reg, kindKey, key, () => { b[key] = holder[0]; }), inspector(holder, 0, reg, kindKey));
                    sec.append(h("button.small", { text: "Make it a list", onclick: () => { b[key] = [b[key]]; changed(); render(); } }));
                } else sec.append(jsonBox(() => b[key], (v) => { b[key] = v; }, 4));
                return sec;
            }
            const list = b[key] || [];
            const t = h("table.list-table");
            list.forEach((e, i) => {
                const id = key + ":" + i;
                t.append(h("tr", null, h("td", { text: String(i + 1) }), h("td", null, kindRow(list, i, reg, kindKey, key)),
                    h("td", null, h("button.small", { text: open.has(id) ? "Close" : "Edit", onclick: () => { open.has(id) ? open.delete(id) : open.add(id); render(); } })),
                    h("td", null, h("button.small", { text: "↑", title: "Earlier", disabled: i === 0, onclick: () => { [list[i - 1], list[i]] = [list[i], list[i - 1]]; changed(); render(); } }),
                        h("button.small", { text: "↓", title: "Later", disabled: i === list.length - 1, onclick: () => { [list[i + 1], list[i]] = [list[i], list[i + 1]]; changed(); render(); } }),
                        h("button.small.danger", { text: "✕", title: "Remove it", onclick: () => { list.splice(i, 1); if (!list.length) delete b[key]; changed(); render(); } }))));
                if (open.has(id)) t.append(h("tr", null, h("td", { colSpan: 4 }, inspector(list, i, reg, kindKey))));
            });
            const names = reg && kindKey ? KP().kindNames(reg) : [];
            const pick = names.length ? h("select", null, ...names.map((n) => h("option", { value: n, text: n }))) : null;
            sec.append(t, h("div.row", null, pick, h("button.small", { text: "+ " + (key === "answers" ? "answer" : key.replace(/s$/, "")), onclick: () => {
                const e = kindKey ? { [kindKey]: pick ? pick.value : "" } : key === "answers" ? { id: "answer" + (list.length + 1), goals: [] } : { id: "part" + (list.length + 1), x: 40, y: 40, w: 80, h: 60 };
                if (!b[key]) b[key] = list;
                list.push(e);
                open.add(key + ":" + (list.length - 1));
                changed();
                render();
            } })));
            return sec;
        };
        // An entry's kind (picked from its registry) and its id or a few words of it.
        const kindRow = (list, i, reg, kindKey, key, after) => {
            const e = list[i];
            if (!kindKey || (!isObj(e) && typeof e !== "string")) {
                const words = isObj(e) ? String(e.id || e.label || "") : JSON.stringify(e);
                return h("span", { text: words.length > 60 ? words.slice(0, 57) + "..." : words });
            }
            const cur = typeof e === "string" ? e : e[kindKey];
            const names = KP().kindNames(reg);
            const sel = h("select", { "data-entry": key + ":" + i }, ...(names.includes(cur) ? [] : [h("option", { value: String(cur), text: cur + " (?)" })]), ...names.map((n) => h("option", { value: n, text: n })));
            sel.value = String(cur);
            sel.addEventListener("change", () => {
                if (typeof list[i] === "string") list[i] = sel.value; else list[i][kindKey] = sel.value;
                if (after) after();
                changed();
                render();
            });
            const note = isObj(e) && e.id != null ? h("span.hint", { text: " " + e.id }) : null;
            return h("span", null, sel, note);
        };
        // The rule keys.
        const rulesPart = () => {
            const sec = h("div.kit-base-list", { "data-key": "rules" }, h("h4", { text: "Rules" }));
            const t = h("table.list-table");
            for (const key of KB.RULES) {
                const options = KP().kindOptions("rules", key);
                const single = options.length === 1 && options[0].id === key;
                const cell = h("td");
                if (single) {
                    const holder = { [key]: b[key] };
                    cell.append(KP().panel(z, { options, values: holder, name: "rules:" + key, onChange: () => { if (holder[key] === undefined) delete b[key]; else b[key] = holder[key]; if (opts.onChange) opts.onChange(); } }));
                } else if (options.length && (b[key] === undefined || isObj(b[key]))) {
                    const holder = isObj(b[key]) ? b[key] : {};
                    cell.append(KP().panel(z, { options, values: holder, name: "rules:" + key, onChange: () => { if (Object.keys(holder).length) b[key] = holder; else delete b[key]; if (opts.onChange) opts.onChange(); } }));
                } else cell.append(jsonBox(() => b[key], (v) => { if (v === undefined) delete b[key]; else b[key] = v; }));
                t.append(h("tr", { "data-rule": key }, h("td", { text: key }), cell));
            }
            sec.append(t);
            return sec;
        };
        // Every other key the base holds: the preset's own play settings, its layout, behavior_of.
        const otherPart = () => {
            const known = new Set(KB.LISTS.map((l) => l[0]).concat(KB.RULES));
            const keys = Object.keys(b).filter((k) => !known.has(k)).sort();
            const sec = h("div.kit-base-list", { "data-key": "other" }, h("h4", { text: "More of the base" }));
            if (!keys.length) { sec.append(h("p.hint", { text: "Nothing else." })); return sec; }
            const t = h("table.list-table");
            for (const k of keys) {
                const note = k === "behavior_of" ? "keeps the play of the preset " + b[k] + " (its own drawing and timing)" : k === "layout" ? "the parts as the preset lays them out; the layout below is joined over it, part by part" : "";
                t.append(h("tr", { "data-other": k }, h("td", { text: k, title: note }), h("td", null, jsonBox(() => b[k], (v) => { if (v === undefined) delete b[k]; else b[k] = v; }, k === "layout" ? 4 : 2)), h("td.hint", { text: note })));
            }
            sec.append(t);
            return sec;
        };
        const render = () => {
            wrap.textContent = "";
            if (z.detached && z.detached.preset) wrap.append(h("p.hint", { text: "Detached from a " + z.detached.preset + " puzzle: its options were " + JSON.stringify(z.detached.options || {}) + "." }));
            for (const l of KB.LISTS) wrap.append(listPart(l));
            wrap.append(rulesPart(), otherPart());
            const by = Object.keys(z.base_by || {});
            const bySec = h("div.kit-base-list", { "data-key": "base_by" }, h("h4", { text: "By difficulty, and Easier" }),
                h("p.hint", { text: "What the base changes to at a level (LEVEL|), with Easier (LEVEL|easier), or with Easier and no level (|easier): each key given replaces the base's." }));
            bySec.append(jsonBox(() => (by.length ? z.base_by : undefined), (v) => { z.base_by = isObj(v) ? v : {}; }, by.length ? 4 : 2));
            wrap.append(bySec, h("p.hint", { text: "Each entry's fields come from its kind's schema; a blank field keeps the kit's default. The puzzle's title, layout, decor, spots, layers, hints and steps are joined over the base." }));
        };
        render();
        wrap.refresh = render;
        return wrap;
    };

    // The Detach to base button of a preset puzzle's page. opts: { levels: [{ id }], game, onDone }.
    KB.detachButton = function (z, opts) {
        opts = opts || {};
        const { h } = root.NeoForms;
        const btn = h("button.small.danger", { text: "Detach to base", title: "Turn it into a make puzzle, edited directly (one way)" });
        btn.addEventListener("click", () => {
            if (!(root.confirm ? root.confirm(KB.WARNING) : true)) return;
            const ids = (opts.levels || []).map((l) => l.id);
            btn.disabled = true;
            KB.inPlayer(z, ids, opts.game).then((results) => {
                KB.apply(z, results, ids);
                if (root.NeoApp && root.NeoApp.changed) root.NeoApp.changed();
                if (opts.onDone) opts.onDone();
            }).catch((e) => {
                btn.disabled = false;
                const msg = "Could not detach the puzzle: " + e.message + ". It is left as it was.";
                if (root.NeoApp && root.NeoApp.toast) root.NeoApp.toast(msg, 9000); else if (root.alert) root.alert(msg);
            });
        });
        return btn;
    };

    root.NeoKitBase = KB;
    if (typeof module !== "undefined") module.exports = KB;
})(typeof self !== "undefined" ? self : globalThis);
