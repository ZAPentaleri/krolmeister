// Part of the Krolmeister Project (2019-2026).
// The layers panel, shared by scenes (and their facings and close-ups) and puzzles: a stack of layers shown top
// first, each shown or hidden, locked against edits, reordered, grouped, faded, blended, offset, warped and given a
// condition for when it shows; and the layer new places and parts go on.
//
// A scene or puzzle with no layers of its own has the default two (the picture underneath, the places or parts over
// it); they become its own as soon as one is changed.
(function (root) {
    "use strict";
    const K = root.NeoKit, F = root.NeoFormat;
    const { h, text, check, form, condition } = root.NeoForms;
    const A = () => root.NeoApp;
    const L = {};

    // The default layers of a kind ("scene" or "puzzle") as layers of their own.
    L.defaults = (kind) => K.DEFAULT_LAYERS[kind].map((d) => Object.assign(K.newLayer(d.id, d.name)));
    // The stack shown and drawn: the owner's own, else the defaults.
    L.stack = (owner, kind) => (owner.layers && owner.layers.length ? owner.layers : L.defaults(kind));
    // The layer that holds the owner's picture (the default picture layer, where the stack has it).
    L.pictureLayer = (kind) => K.DEFAULT_LAYERS[kind].find((d) => d.holds === "picture").id;
    // The layer things go on when they name none: the default one for them, else the top layer.
    L.itemsLayer = function (owner, kind) {
        const all = F.allLayers(L.stack(owner, kind)).filter((l) => !l.group);
        const want = K.DEFAULT_LAYERS[kind].find((d) => d.holds === "items").id;
        return (all.find((l) => l.id === want) || all[all.length - 1] || { id: want }).id;
    };
    L.find = (owner, kind, id) => F.allLayers(L.stack(owner, kind)).find((l) => l.id === id) || null;
    // Whether a thing on layer id can be seen and picked in the editor (its layer shown and not locked, nor any
    // group holding it).
    L.usable = function (owner, kind, id) {
        const path = [];
        const go = (xs, up) => { for (const l of xs) { const p = up.concat([l]); if (l.id === id) { path.push(...p); return true; } if (l.group && go(l.layers || [], p)) return true; } return false; };
        if (!go(L.stack(owner, kind), [])) return { shown: true, locked: false };
        return { shown: path.every((l) => l.visible !== false), locked: path.some((l) => l.locked) };
    };
    // A select of the stack's layers (groups left out) for a thing's `layer` field; "" is the default.
    L.select = function (owner, kind, obj, key, onChange) {
        const sel = h("select", null, h("option", { value: "", text: "the default (" + L.itemsLayer(owner, kind) + ")" }),
            ...F.allLayers(L.stack(owner, kind)).filter((l) => !l.group).map((l) => h("option", { value: l.id, text: l.name || l.id })));
        sel.value = obj[key] || "";
        if (sel.value !== (obj[key] || "")) { sel.append(h("option", { value: obj[key], text: obj[key] + " (?)" })); sel.value = obj[key]; }
        sel.addEventListener("change", () => { obj[key] = sel.value; if (onChange) onChange(); A().changed(); });
        return sel;
    };

    // The panel. opts: { owner (holds `layers`), kind, title, onChange() (redraw), active: { id } (the layer new
    // things go on, kept by the caller) }.
    function LayersPanel(opts) {
        this.o = opts;
        this.sel = null;
        this.el = h("div.layers-panel");
        this.render();
    }
    L.Panel = LayersPanel;

    // The owner's own stack, made from the defaults when it has none.
    LayersPanel.prototype.own = function () {
        const o = this.o.owner;
        if (!o.layers || !o.layers.length) o.layers = L.defaults(this.o.kind);
        return o.layers;
    };
    // The list holding a layer, and its index there.
    LayersPanel.prototype.place = function (id) {
        let found = null;
        const go = (xs, parent) => { xs.forEach((l, i) => { if (found) return; if (l.id === id) found = { list: xs, i, parent }; else if (l.group) go(l.layers, l); }); };
        go(this.own(), null);
        return found;
    };
    LayersPanel.prototype.changed = function () {
        A().changed();
        if (this.o.onChange) this.o.onChange();
        this.render();
    };

    LayersPanel.prototype.render = function () {
        const el = this.el;
        el.textContent = "";
        const kind = this.o.kind;
        const owner = this.o.owner;
        const stack = L.stack(owner, kind);
        const ids = F.allLayers(stack).map((l) => l.id);
        const add = (group) => {
            const own = this.own();
            const id = F.freshId(F.allLayers(own).map((l) => l.id), group ? "group" : "layer");
            const l = K.newLayer(id, id);
            if (group) l.group = true;
            own.push(l);
            this.sel = id;
            this.changed();
        };
        el.append(h("div.card-head", null, h("strong.grow", { text: this.o.title || "Layers" }),
            h("button.small", { text: "+ layer", title: "A new layer on top", onclick: () => add(false) }),
            h("button.small", { text: "+ group", title: "A group: layers blended together, then onto the rest as one", onclick: () => add(true) })));
        if (!owner.layers || !owner.layers.length) el.append(h("p.hint", { text: "The default two layers: the picture underneath and the " + (kind === "puzzle" ? "parts" : "places") + " over it. Change one to make them this " + kind + "'s own." }));
        const list = h("div.layer-list");
        const row = (l, depth) => {
            const eye = h("input", { type: "checkbox", checked: l.visible !== false, title: "Shown (in the game too)" });
            eye.addEventListener("change", () => { const own = this.place(l.id); own.list[own.i].visible = eye.checked; this.changed(); });
            const lock = h("button.small" + (l.locked ? ".on" : ""), { text: l.locked ? "locked" : "lock", title: "Locked: what is on it cannot be picked or moved in the editor" });
            lock.addEventListener("click", () => { const own = this.place(l.id); own.list[own.i].locked = !own.list[own.i].locked; this.changed(); });
            const name = h("span.layer-name", { text: (l.group ? "▾ " : "") + (l.name || l.id) + (l.when && l.when.terms && l.when.terms.length ? " (when...)" : "") });
            const active = this.o.active && this.o.active.id === l.id;
            const r = h("div.layer-row" + (this.sel === l.id ? ".selected" : "") + (l.visible === false ? ".off" : ""), { style: "padding-left:" + (6 + depth * 16) + "px", "data-layer": l.id },
                eye, name, h("span.grow"),
                !l.group ? h("button.small" + (active ? ".on" : ""), { text: active ? "new things" : "use", title: "New " + (kind === "puzzle" ? "decor and spots" : "places") + " go on this layer", onclick: (e) => { e.stopPropagation(); if (this.o.active) this.o.active.id = l.id; this.render(); } }) : null,
                lock,
                h("button.small", { text: "↑", title: "Up (drawn later, over the next)", onclick: (e) => { e.stopPropagation(); this.move(l.id, 1); } }),
                h("button.small", { text: "↓", title: "Down", onclick: (e) => { e.stopPropagation(); this.move(l.id, -1); } }));
            r.addEventListener("click", (e) => { if (e.target.tagName === "INPUT" || e.target.tagName === "BUTTON") return; this.sel = this.sel === l.id ? null : l.id; this.render(); });
            list.append(r);
            if (l.group) for (let i = (l.layers || []).length - 1; i >= 0; i--) row(l.layers[i], depth + 1);
        };
        for (let i = stack.length - 1; i >= 0; i--) row(stack[i], 0);
        el.append(list);
        if (this.sel && ids.includes(this.sel)) el.append(this.layerForm(this.sel));
    };

    // Moves a layer up (+1) or down (-1) among its neighbors; at the end of a group, out of it.
    LayersPanel.prototype.move = function (id, d) {
        const at = this.place(id);
        if (!at) return;
        const j = at.i + d;
        if (j >= 0 && j < at.list.length) [at.list[at.i], at.list[j]] = [at.list[j], at.list[at.i]];
        else if (at.parent) {
            const up = this.place(at.parent.id);
            const [l] = at.list.splice(at.i, 1);
            up.list.splice(d > 0 ? up.i + 1 : up.i, 0, l);
        } else return;
        this.changed();
    };

    LayersPanel.prototype.layerForm = function (id) {
        const at = this.place(id);
        const l = at.list[at.i];
        const redraw = () => { if (this.o.onChange) this.o.onChange(); };
        const groups = F.allLayers(this.own()).filter((x) => x.group && x.id !== l.id && !F.allLayers(l.layers || []).includes(x));
        const into = h("select", { title: "Put this layer into a group" }, h("option", { value: "", text: at.parent ? "in " + at.parent.id : "not in a group" }),
            ...(at.parent ? [h("option", { value: "-", text: "take out of " + at.parent.id })] : []),
            ...groups.filter((g) => g !== at.parent).map((g) => h("option", { value: g.id, text: "into " + g.id })));
        into.addEventListener("change", () => {
            if (!into.value) return;
            const [x] = at.list.splice(at.i, 1);
            if (into.value === "-") { const up = this.place(at.parent.id); up.list.splice(up.i + 1, 0, x); }
            else { const g = F.allLayers(this.own()).find((y) => y.id === into.value); g.layers.push(x); }
            this.changed();
        });
        const opacity = h("input", { type: "range", min: 0, max: 1, step: 0.05, value: l.opacity == null || l.opacity === "" ? 1 : l.opacity, style: "flex:1 1 120px" });
        const opLabel = h("span.hint", { text: String(opacity.value) });
        opacity.addEventListener("input", () => { l.opacity = Number(opacity.value); opLabel.textContent = opacity.value; A().changed(); redraw(); });
        const blend = h("select", null, ...K.BLENDS.map((b) => h("option", { value: b, text: b })));
        blend.value = l.blend || "normal";
        blend.addEventListener("change", () => { l.blend = blend.value; A().changed(); redraw(); });
        const off = (i) => { const b = h("input", { type: "number", value: (l.offset || [0, 0])[i], title: i ? "down" : "right", style: "width:70px;flex:0 0 70px" });
            b.addEventListener("input", () => { l.offset = (l.offset || [0, 0]).slice(); l.offset[i] = Number(b.value) || 0; A().changed(); redraw(); }); return b; };
        const idBox = text(l, "id", { onCommit: (v) => { this.rename(id, v); } });
        const frames = h("div");
        const showFrames = () => { frames.textContent = ""; frames.append(root.NeoDraw.framePicker(l.picture, l.frame, (f) => { l.frame = f; A().changed(); redraw(); })); };
        showFrames();
        l.when = l.when && l.when.terms ? l.when : F.newCondition();
        const warp = h("details", null, h("summary", { text: "Warp the whole layer" }), root.NeoDraw.warpForm(l, "warp", redraw));
        return h("div.card.nested.layer-form", null,
            h("div.card-head", null, h("strong.grow", { text: (l.group ? "Group " : "Layer ") + l.id }),
                h("button.small.danger", { text: "Remove", onclick: () => {
                    if (!confirm("Remove the layer '" + l.id + "'? What is on it goes back to the default layer.")) return;
                    at.list.splice(at.i, 1, ...(l.group ? l.layers || [] : []));
                    this.sel = null;
                    this.changed();
                } })),
            form([
                ["Id", idBox],
                ["Name", text(l, "name", { onChange: () => this.renderSoon() })],
                ["Group", into],
                ["Opacity", h("div.row", null, opacity, opLabel)],
                ["Blend", blend],
                ["Offset", h("div.row", null, "right", off(0), "down", off(1))],
                [null, check(l, "clickthrough", "Clicks pass through to the layers under it")],
                [null, check(l, "blocks", "It takes every click, so nothing under it is hit")],
                ["Picture", text(l, "picture", { list: "dl-pictures", placeholder: "drawn over the whole " + this.o.kind + " (optional)", onChange: () => { showFrames(); redraw(); } })],
                ["", frames],
                ["Fill color", text(l, "color", { list: "dl-colors", placeholder: "fills the layer (optional), as night over a scene", onChange: redraw })],
                ...[].concat(...F.extensions.filter((x) => x.layerRows).map((x) => x.layerRows(l, root.NeoForms, redraw, this.o))),
            ]),
            condition(l.when, "Shown when"),
            warp);
    };
    LayersPanel.prototype.renderSoon = function () { clearTimeout(this.t); this.t = setTimeout(() => { this.render(); if (this.o.onChange) this.o.onChange(); }, 400); };
    // A layer's new id, followed by every place, part, decor and spot on it.
    LayersPanel.prototype.rename = function (from, to) {
        if (!to || from === to) return;
        if (this.o.onRename) this.o.onRename(from, to);
        if (this.o.active && this.o.active.id === from) this.o.active.id = to;
        this.sel = to;
        this.changed();
    };

    root.NeoLayers = L;
})(typeof self !== "undefined" ? self : globalThis);
