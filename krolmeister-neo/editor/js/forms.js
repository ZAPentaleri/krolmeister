// Part of the Krolmeister Project (2019-2026).
// Form pieces shared by every editor: fields bound to the project's data, the list of steps (what something does)
// and the condition (when something is live). Each change calls NeoApp.changed().
(function (root) {
    "use strict";
    const F = root.NeoFormat;
    const changed = (what) => root.NeoApp.changed(what);

    // h("div.class", {attrs}, children...): a small element builder.
    function h(spec, attrs, ...kids) {
        const [tag, ...classes] = spec.split(".");
        const el = document.createElement(tag || "div");
        if (classes.length) el.className = classes.join(" ");
        if (attrs) {
            for (const [k, v] of Object.entries(attrs)) {
                if (v == null || v === false) continue;
                if (k.startsWith("on")) el.addEventListener(k.slice(2), v);
                else if (k === "text") el.textContent = v;
                else if (k === "style") el.style.cssText = v;
                else if (k in el && k !== "list") el[k] = v;
                else el.setAttribute(k, v === true ? "" : v);
            }
        }
        for (const kid of kids.flat()) if (kid != null && kid !== false) el.append(kid.nodeType ? kid : document.createTextNode(String(kid)));
        if (tag === "button" && root.NeoTheme) root.NeoTheme.iconize(el);
        return el;
    }

    // A text field bound to obj[key]. opts: {list, placeholder, number, area, mono, rows, onChange, width}
    function text(obj, key, opts) {
        opts = opts || {};
        const el = opts.area ? h("textarea" + (opts.mono ? ".mono" : ""), { rows: opts.rows || 2 }) : h("input", { type: opts.number ? "number" : "text", step: opts.step || "any" });
        el.value = obj[key] == null ? "" : obj[key];
        if (opts.list) el.setAttribute("list", opts.list);
        if (opts.placeholder) el.placeholder = opts.placeholder;
        if (opts.title) el.title = opts.title;
        if (opts.width) el.style.cssText = "flex: 0 0 " + opts.width + "; width: " + opts.width;
        el.addEventListener("input", () => {
            obj[key] = opts.number ? (el.value === "" ? "" : Number(el.value)) : el.value;
            if (opts.onChange) opts.onChange(obj[key]);
            changed();
        });
        if (opts.onCommit) el.addEventListener("change", () => opts.onCommit(obj[key]));
        return el;
    }

    // A choice bound to obj[key]: options as strings or [value, label]; opts.empty adds a "" choice with that label.
    function choice(obj, key, options, opts) {
        opts = opts || {};
        const el = h("select");
        if (opts.empty != null) el.append(h("option", { value: "", text: opts.empty }));
        for (const o of options) {
            const [v, l] = Array.isArray(o) ? o : [o, o];
            el.append(h("option", { value: String(v), text: l }));
        }
        const cur = obj[key];
        el.value = cur === true ? "true" : cur === false ? "false" : (cur == null ? "" : String(cur));
        if (el.value !== String(cur == null ? "" : cur) && cur != null && cur !== "" && typeof cur !== "boolean") {
            el.append(h("option", { value: String(cur), text: cur + " (?)" }));
            el.value = String(cur);
        }
        if (opts.title) el.title = opts.title;
        el.addEventListener("change", () => {
            let v = el.value;
            if (opts.bool) v = v === "true";
            obj[key] = v;
            if (opts.onChange) opts.onChange(v);
            changed();
        });
        return el;
    }

    function check(obj, key, label, opts) {
        opts = opts || {};
        const box = h("input", { type: "checkbox" });
        box.checked = opts.invert ? obj[key] === false : !!obj[key];
        box.addEventListener("change", () => {
            obj[key] = opts.invert ? !box.checked : box.checked;
            if (opts.onChange) opts.onChange(obj[key]);
            changed();
        });
        return h("label.row", { title: opts.title || "" }, box, label);
    }

    // A form grid from [label, element] rows (a null label makes the element span the row).
    function form(rows) {
        const el = h("div.form");
        for (const r of rows) {
            if (!r) continue;
            if (r[0] == null) el.append(h("div.wide", null, r[1]));
            else el.append(h("label", { text: r[0] }), r[1]);
        }
        return el;
    }

    function colorField(obj, key) {
        const input = text(obj, key, { list: "dl-colors", placeholder: "palette name or #rrggbb" });
        return input;
    }

    function tools(list, i, rerender) {
        return h("span.tools", null,
            h("button.small", { title: "Up", text: "↑", disabled: i === 0, onclick: () => { [list[i - 1], list[i]] = [list[i], list[i - 1]]; changed(); rerender(); } }),
            h("button.small", { title: "Down", text: "↓", disabled: i === list.length - 1, onclick: () => { [list[i + 1], list[i]] = [list[i], list[i + 1]]; changed(); rerender(); } }),
            h("button.small.danger", { title: "Remove", text: "✕", onclick: () => { list.splice(i, 1); changed(); rerender(); } }));
    }

    // ── conditions ────────────────────────────────────────────────────────────
    function termFields(t) {
        const yesNo = (key, yes, no) => choice(t, key, [["true", yes], ["false", no]], { bool: true });
        if (t.is === undefined && t.kind !== "var" && t.kind !== "clock" && t.kind !== "lua") t.is = true;
        switch (t.kind) {
            case "flag": return [text(t, "name", { list: "dl-flags", placeholder: "flag" }), yesNo("is", "is set", "is not set")];
            case "var": return [text(t, "name", { list: "dl-vars", placeholder: "variable" }), choice(t, "op", F.OPS), text(t, "value", { placeholder: "value", width: "80px" })];
            case "item": return [text(t, "item", { list: "dl-items", placeholder: "item" }), yesNo("is", "is carried", "is not carried")];
            case "visited": return [text(t, "scene", { list: "dl-scenes", placeholder: "scene" }), yesNo("is", "was visited", "was never visited")];
            case "task": return [text(t, "task", { list: "dl-tasks", placeholder: "task" }), yesNo("is", "is done", "is not done")];
            case "journal": return [text(t, "entry", { list: "dl-journal", placeholder: "journal entry" }), yesNo("is", "is written", "is not written")];
            case "clock": return [text(t, "from", { placeholder: "09:00", width: "70px" }), "to", text(t, "to", { placeholder: "17:00", width: "70px" })];
            case "lua": return [text(t, "code", { placeholder: "a Lua expression, as neo.var.coins >= 3", title: "A Lua expression giving true or false" })];
        }
        for (const x of F.extensions) { const r = x.termFields && x.termFields(t, root.NeoForms); if (r) return r; }
        return [];
    }

    function condition(c, label) {
        const wrap = h("div.cond");
        const render = () => {
            wrap.textContent = "";
            const head = h("div.row", null, h("span", { text: label || "Live when" }));
            if (c.terms.length > 1) head.append(choice(c, "any", [["false", "all of these hold"], ["true", "any of these holds"]], { bool: true }));
            else if (c.terms.length === 0) head.append(h("span.hint", { text: "always" }));
            const add = h("select", { title: "Add a condition" }, h("option", { value: "", text: "+ condition" }),
                ...Object.entries(F.TERMS).map(([k, d]) => h("option", { value: k, text: d.label })));
            add.addEventListener("change", () => {
                if (!add.value) return;
                c.terms.push({ kind: add.value, is: true });
                changed();
                render();
            });
            head.append(add);
            wrap.append(head);
            c.terms.forEach((t, i) => {
                wrap.append(h("div.term", null, h("span.hint", { text: F.TERMS[t.kind] ? F.TERMS[t.kind].label : t.kind }), ...termFields(t), tools(c.terms, i, render)));
            });
        };
        render();
        return wrap;
    }

    // ── steps ─────────────────────────────────────────────────────────────────
    const BLANK = { say: { who: "player", text: "" }, flag: { value: true }, var: { op: "set", value: 1 }, timer: { ms: 1000 }, clock: { minutes: 10 }, if: {}, layer: { layer: "", visible: "", opacity: "", ms: 0, move: false, offset: [0, 0] } };

    function stepFields(s) {
        switch (s.kind) {
            case "say": return [text(s, "who", { list: "dl-speakers", placeholder: "who (player)", width: "110px" }), choice(s, "filter", F.FILTERS, { empty: "no filter" }), text(s, "text", { area: true, rows: 2, placeholder: "what is said" })];
            case "go": return [text(s, "scene", { list: "dl-scenes", placeholder: "scene" }), text(s, "facing", { placeholder: "facing (optional)" })];
            case "zoom": return [text(s, "scene", { list: "dl-scenes", placeholder: "close-up scene" })];
            case "back": return [h("span.hint", { text: "back to the scene under the close-up" })];
            case "give": case "take": return [text(s, "item", { list: "dl-items", placeholder: "item" })];
            case "talk": return [text(s, "conversation", { list: "dl-conversations", placeholder: "conversation" })];
            case "puzzle": return [text(s, "puzzle", { list: "dl-puzzles", placeholder: "puzzle" })];
            case "flag": return [text(s, "name", { list: "dl-flags", placeholder: "flag" }), choice(s, "value", [["true", "on"], ["false", "off"]], { bool: true })];
            case "var": return [text(s, "name", { list: "dl-vars", placeholder: "variable" }), choice(s, "op", [["set", "set to"], ["add", "add"]]), text(s, "value", { width: "90px" })];
            case "journal": return [text(s, "entry", { list: "dl-journal", placeholder: "journal entry id" })];
            case "task_add": case "task_done": return [text(s, "task", { list: "dl-tasks", placeholder: "task id" })];
            case "sound": return [text(s, "sound", { list: "dl-sounds", placeholder: "sounds/file.ogg" })];
            case "music": return [text(s, "sound", { list: "dl-sounds", placeholder: "sounds/file.ogg (empty: stop)" })];
            case "timer": return [text(s, "handler", { list: "dl-handlers", placeholder: "handler" }), text(s, "ms", { number: true, width: "90px", title: "milliseconds" }), h("span.hint", { text: "ms" })];
            case "clock": return [text(s, "minutes", { number: true, width: "90px" }), h("span.hint", { text: "minutes" })];
            case "checkpoint": return [h("span.hint", { text: "kept for Try again" })];
            case "win": case "lose": return [text(s, "text", { area: true, rows: 2, placeholder: "the ending's words" })];
            case "lua": return [text(s, "code", { area: true, mono: true, rows: 3, placeholder: "Lua; `place` is the click place where there is one" })];
            case "layer": {
                s.offset = Array.isArray(s.offset) ? s.offset : [0, 0];
                const off = (i) => { const b = h("input", { type: "number", value: s.offset[i], title: i ? "down" : "right", style: "width:60px;flex:0 0 60px" });
                    b.addEventListener("input", () => { s.offset[i] = Number(b.value) || 0; changed(); }); return b; };
                return [text(s, "layer", { list: "dl-layers", placeholder: "layer id", width: "120px" }),
                    choice(s, "visible", [["show", "show"], ["hide", "hide"]], { empty: "shown as it is" }),
                    "opacity", text(s, "opacity", { number: true, width: "60px", placeholder: "as is" }),
                    check(s, "move", "move to"), off(0), off(1), "over", text(s, "ms", { number: true, width: "70px", title: "milliseconds; 0: at once" }), h("span.hint", { text: "ms" })];
            }
            case "if": {
                s.when = s.when && s.when.terms ? s.when : F.newCondition();
                s.then = Array.isArray(s.then) ? s.then : [];
                return [h("div.if-body", null, condition(s.when, "When"), steps(s.then, { label: "then" }))];
            }
        }
        for (const x of F.extensions) { const r = x.stepFields && x.stepFields(s, root.NeoForms); if (r) return r; }
        return [];
    }

    // The editor of a list of steps. opts: {label, kinds (to offer), empty (hint when none)}
    function steps(list, opts) {
        opts = opts || {};
        const wrap = h("div.steps");
        const render = () => {
            wrap.textContent = "";
            list.forEach((s, i) => {
                const d = F.STEPS[s.kind];
                wrap.append(h("div.step", null, h("span.kind", { text: d ? d.label : s.kind }), h("span.fields", null, ...stepFields(s)), tools(list, i, render)));
            });
            const kinds = opts.kinds || Object.keys(F.STEPS);
            const add = h("select", { title: "Add a step" }, h("option", { value: "", text: list.length ? "+ then" : "+ " + (opts.label || "step") }),
                ...kinds.map((k) => h("option", { value: k, text: F.STEPS[k].label })));
            add.addEventListener("change", () => {
                if (!add.value) return;
                list.push(Object.assign({ kind: add.value }, JSON.parse(JSON.stringify(BLANK[add.value] || F.STEPS[add.value].blank || {}))));
                changed();
                render();
            });
            wrap.append(h("div.row", null, add, list.length === 0 && opts.empty ? h("span.hint", { text: opts.empty }) : null));
        };
        render();
        return wrap;
    }

    // Lines said: [{who, text, filter}].
    function lines(list, opts) {
        opts = opts || {};
        const wrap = h("div.steps");
        const render = () => {
            wrap.textContent = "";
            list.forEach((l, i) => {
                wrap.append(h("div.step", null, h("span.fields", null,
                    text(l, "who", { list: "dl-speakers", placeholder: opts.whoHint || "who", width: "120px" }),
                    choice(l, "filter", F.FILTERS, { empty: "no filter" }),
                    text(l, "text", { area: true, rows: 2, placeholder: "the line" })), tools(list, i, render)));
            });
            wrap.append(h("div.row", null, h("button.small", { text: "+ line", onclick: () => { list.push({ who: "", text: "", filter: "" }); changed(); render(); } })));
        };
        render();
        return wrap;
    }

    // A simple editable table of records: columns [{key, label, opts, kind: "text"|"check"|"area"}].
    function table(list, columns, make, opts) {
        opts = opts || {};
        const wrap = h("div");
        const render = () => {
            wrap.textContent = "";
            const t = h("table.list-table");
            t.append(h("tr", null, ...columns.map((c) => h("th", { text: c.label })), h("th")));
            list.forEach((rec, i) => {
                const tr = h("tr");
                for (const c of columns) {
                    let el;
                    if (c.kind === "check") { el = h("input", { type: "checkbox", checked: !!rec[c.key] }); el.addEventListener("change", () => { rec[c.key] = el.checked; changed(); if (opts.onChange) opts.onChange(); }); }
                    else el = text(rec, c.key, Object.assign({ area: c.kind === "area", rows: 1, onChange: opts.onChange }, c.opts || {}));
                    tr.append(h("td", { style: c.width ? "width:" + c.width : "" }, el));
                }
                tr.append(h("td", { style: "width: 90px" }, tools(list, i, render)));
                t.append(tr);
            });
            wrap.append(t, h("div.row", { style: "margin-top: 6px" }, h("button.small", { text: opts.addLabel || "+ add", onclick: () => { list.push(make()); changed(); render(); if (opts.onChange) opts.onChange(); } })));
        };
        render();
        return wrap;
    }

    root.NeoForms = { h, text, choice, check, form, colorField, condition, steps, lines, table, tools };
})(typeof self !== "undefined" ? self : globalThis);
