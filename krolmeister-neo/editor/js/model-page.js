// Part of the Krolmeister Project (2019-2026).
// The model page: a 3D model (js/space.js) seen as the game draws it, turned by dragging and zoomed by the wheel,
// with what it is made of (triangles, parts, materials, textures, its size) and the checks on it. Opened for a model
// file (the tree's Models), or for the model a scene shows or an item is looked at closely with: then its start, its
// zoom and turning, its parts (hidden, shown by a condition, tinted) and its regions (click places on it, by a part
// or by a point picked on the model and a radius, seen only from the side they face) are edited here.
(function (root) {
    "use strict";
    const F = root.NeoFormat, S = root.NeoSpace;
    const { h, text, choice, check, form, condition, steps } = root.NeoForms;
    const A = () => root.NeoApp;
    const C = (token, fallback) => (root.NeoTheme ? root.NeoTheme.color(token, fallback) : fallback);
    const decoded = new Map();

    // A material's texture as points ({ w, h, data }), read once; null until it has loaded (then onload is called).
    function textureOf(mat, onload) {
        if (mat.texture && !mat.image && root.NeoPixelsOf) return root.NeoPixelsOf(mat.texture, onload);
        if (!mat.image) return null;
        if (decoded.has(mat.image)) return decoded.get(mat.image);
        decoded.set(mat.image, null);
        const img = new Image();
        img.onload = () => {
            const c = document.createElement("canvas");
            c.width = img.naturalWidth; c.height = img.naturalHeight;
            const ctx = c.getContext("2d");
            ctx.drawImage(img, 0, 0);
            decoded.set(mat.image, { w: c.width, h: c.height, data: ctx.getImageData(0, 0, c.width, c.height).data });
            if (onload) onload();
        };
        img.src = URL.createObjectURL(new Blob([mat.image], { type: "image/png" }));
        return null;
    }

    // A viewer: a canvas showing the model, turned by a drag, zoomed by the wheel; onPick(hit) on a click (no drag).
    function Viewer(model, o) {
        this.m = model;
        this.o = o || {};
        this.turn = { yaw: Number(this.o.yaw) || 0, pitch: Number(this.o.pitch) || 0, zoom: Number(this.o.zoom) || 1 };
        this.canvas = h("canvas.model-view", { width: 560, height: 420, tabIndex: 0, title: "Drag to turn it; the wheel zooms; a click picks a point" });
        this.canvas.style.cssText = "background:" + C("--canvas", "#1c1f26") + ";border-radius:6px;max-width:100%;cursor:grab";
        const c = this.canvas;
        let drag = null;
        c.addEventListener("pointerdown", (e) => { drag = { x: e.offsetX, y: e.offsetY, yaw: this.turn.yaw, pitch: this.turn.pitch, moved: false }; try { c.setPointerCapture(e.pointerId); } catch (err) { /* a synthetic pointer */ } });
        c.addEventListener("pointermove", (e) => {
            if (!drag) { const hit = this.pick(e.offsetX, e.offsetY); c.title = hit ? hit.part : ""; return; }
            const dx = e.offsetX - drag.x, dy = e.offsetY - drag.y;
            if (Math.abs(dx) + Math.abs(dy) > 4) drag.moved = true;
            if (drag.moved) { this.turn.yaw = S.wrap(drag.yaw + dx * 0.5); this.turn.pitch = S.wrap(drag.pitch + dy * 0.5); this.draw(); if (this.o.onTurn) this.o.onTurn(this.turn); }
        });
        c.addEventListener("pointerup", (e) => {
            const d = drag;
            drag = null;
            if (d && !d.moved && this.o.onPick) { const hit = this.pick(e.offsetX, e.offsetY); if (hit) this.o.onPick(hit); }
        });
        c.addEventListener("wheel", (e) => { e.preventDefault(); this.turn.zoom = Math.max(0.3, Math.min(6, this.turn.zoom * (e.deltaY > 0 ? 1 / 1.1 : 1.1))); this.draw(); }, { passive: false });
        this.draw();
    }
    Viewer.prototype.pick = function (x, y) {
        if (!this.shot) return null;
        const k = this.canvas.width / this.canvas.clientWidth || 1;
        return S.pickModel(this.m, this.shot, x * k, y * k);
    };
    Viewer.prototype.draw = function () {
        const c = this.canvas, m = this.m;
        const textures = m.mats.map((mat) => textureOf(mat, () => this.draw()));
        const hidden = new Set(this.o.hidden ? this.o.hidden() : []);
        const tint = new Map(this.o.tint ? this.o.tint() : []);
        this.shot = S.drawModel(m, c.width, c.height, { yaw: this.turn.yaw, pitch: this.turn.pitch, zoom: this.turn.zoom, hidden, tint }, textures);
        const ctx = c.getContext("2d");
        ctx.clearRect(0, 0, c.width, c.height);
        const img = ctx.createImageData(c.width, c.height);
        img.data.set(this.shot.rgba);
        ctx.putImageData(img, 0, 0);
        if (this.o.marks) for (const mk of this.o.marks()) {
            const pt = S.projectModel(this.shot, mk.at);
            if (!pt) continue;
            const edge = S.projectModel(this.shot, [mk.at[0] + mk.radius, mk.at[1], mk.at[2]]);
            const r = edge ? Math.max(4, Math.hypot(edge[0] - pt[0], edge[1] - pt[1])) : 8;
            ctx.strokeStyle = mk.on ? C("--cv-mark", "#ffd75e") : "rgba(255,255,255,.8)"; ctx.lineWidth = mk.on ? 3 : 1.5;
            ctx.beginPath(); ctx.arc(pt[0], pt[1], r, 0, Math.PI * 2); ctx.stroke();
            ctx.font = "bold 12px system-ui, sans-serif"; ctx.fillStyle = ctx.strokeStyle; ctx.fillText(mk.label, pt[0] + r + 3, pt[1] + 4);
        }
    };

    function infoRows(path, m) {
        const b = S.bounds(m);
        const budget = Number(A().project.game.model_triangles) || S.DEFAULT_TRIANGLES;
        const size = [0, 1, 2].map((k) => (b.hi[k] - b.lo[k]).toFixed(3)).join(" × ");
        return [
            ["File", h("span", { text: path })],
            ["Triangles", h("span", { text: m.tris.length + (m.tris.length > budget ? " (over the game's " + budget + ")" : " of the game's " + budget), className: m.tris.length > budget ? "lv-warning" : "" })],
            ["Parts", h("span", { text: m.parts.join(", ") || "none" })],
            ["Materials", h("span", { text: m.mats.map((x) => x.name + (x.texture ? " (" + x.texture + ")" : "")).join(", ") || "none" })],
            ["Size", h("span", { text: size + " (its own units)" })],
            ["Missing", h("span", { text: m.missing.join(", ") || "nothing", className: m.missing.length ? "lv-error" : "" })],
        ];
    }

    // The model page for a file, "scene:ID" or "item:ID".
    root.NeoPanels.model = function (id) {
        const p = A().project;
        let owner = null, md = null, title;
        const m1 = /^(scene|item):(.+)$/.exec(String(id || ""));
        if (m1) {
            owner = { kind: m1[1], id: m1[2] };
            const thing = m1[1] === "scene" ? p.scenes.find((s) => s.id === m1[2]) : p.items.find((x) => x.id === m1[2]);
            md = thing && (m1[1] === "scene" ? thing.model : thing.inspect);
            if (!md) return { el: h("div", null, h("h2", { text: "No model there" })) };
            title = (m1[1] === "scene" ? "Scene " : "Item ") + m1[2] + ": its model";
        } else title = "Model " + id;
        const path = md ? md.file : id;
        const m = S.readModel(path, A().files);
        const el = h("div", null, h("h2", { text: title }));
        if (m.error) { el.append(h("p.lv-error", { text: path + " cannot be read: " + m.error })); return { el }; }
        const side = h("div", { style: "flex:1 1 320px;min-width:300px" });
        let sel = null;
        let renderRegion = () => {};
        const showHidden = h("input", { type: "checkbox" });
        const picking = h("input", { type: "checkbox", checked: true });
        const pickedText = h("div.hint", { text: "Click the model to pick a point." });
        const turnText = h("div.hint", { text: "" });
        const viewer = new Viewer(m, {
            yaw: md && md.start_yaw, pitch: md && md.start_pitch, zoom: md && md.zoom,
            hidden: () => (md && !showHidden.checked ? md.parts.filter((x) => x.hidden).map((x) => x.name) : []),
            tint: () => (sel && sel.part ? [[sel.part, [255, 215, 94, 110]]] : []),
            marks: () => (md ? md.regions.filter((r) => Array.isArray(r.at)).map((r) => ({ at: r.at.map(Number), radius: Number(r.radius) || 0.1, label: r.id, on: r === sel })) : []),
            onPick: (hit) => {
                pickedText.textContent = "Picked: part " + hit.part + " at " + hit.point.map((v) => v.toFixed(3)).join(", ") + (hit.material ? " (" + hit.material + ")" : "");
                if (md && sel && picking.checked) {
                    sel.part = hit.part;
                    sel.at = hit.point.map((v) => Math.round(v * 1000) / 1000);
                    sel.face = hit.normal.map((v) => Math.round(v * 100) / 100);
                    if (!(Number(sel.radius) > 0)) sel.radius = Math.round(S.bounds(m).radius * 0.1 * 1000) / 1000;
                    A().changed(); renderRegion(); viewer.draw();
                }
            },
            onTurn: () => { turnText.textContent = "yaw " + Math.round(viewer.turn.yaw) + "°, pitch " + Math.round(viewer.turn.pitch) + "°, zoom " + viewer.turn.zoom.toFixed(2); },
        });
        showHidden.addEventListener("change", () => viewer.draw());
        const left = h("div", { style: "flex:0 1 580px" }, viewer.canvas, turnText, pickedText,
            h("div.row", null, h("label.row", null, showHidden, "Show hidden parts"), md ? h("label.row", { title: "A click on the model sets the region picked: its part, point and the side it faces" }, picking, "A click sets the region") : null),
            form(infoRows(path, m)));
        el.append(h("div.row", { style: "align-items:flex-start;gap:16px;flex-wrap:wrap" }, left, side));
        if (!md) {
            const users = S.models(p).filter((x) => x.model.file === path).map((x) => (x.owner === "scene" ? "scene " : "item ") + x.id);
            side.append(h("p.hint", { text: users.length ? "Shown by " + users.join(", ") + "." : "No scene or item shows it yet: name it as a scene's Model or an item's Looked at closely." }));
            return { el };
        }
        // (The model's settings for its scene or item.)
        const redraw = () => viewer.draw();
        side.append(form([
            ["File", text(md, "file", { list: "dl-model-files", onCommit: () => A().open({ kind: "model", id }) })],
            ["Start", h("div.row", null, "yaw", text(md, "start_yaw", { number: true, width: "64px" }), "pitch", text(md, "start_pitch", { number: true, width: "64px" }),
                "zoom", text(md, "zoom", { number: true, width: "64px" }),
                h("button.small", { text: "Set to the view now", onclick: () => { md.start_yaw = Math.round(viewer.turn.yaw); md.start_pitch = Math.round(viewer.turn.pitch); md.zoom = Math.round(viewer.turn.zoom * 100) / 100; A().changed(); A().open({ kind: "model", id }); } }))],
            ["Zoom", h("div.row", null, "least", text(md, "zoom_min", { number: true, width: "64px", placeholder: "0.6" }), "most", text(md, "zoom_max", { number: true, width: "64px", placeholder: "3" }))],
            ["Turned about", choice(md, "axes", [["both", "both"], ["yaw", "its up only"], ["pitch", "over only"]])],
            ["Turning", h("div.row", null, "drag °/point", text(md, "drag_speed", { number: true, width: "64px", placeholder: "0.5" }), "key °", text(md, "key_step", { number: true, width: "64px", placeholder: "15" }))],
        ]));
        // (Its parts.)
        const partsBox = h("div");
        const renderParts = () => {
            partsBox.textContent = "";
            for (const name of m.parts) {
                let e = md.parts.find((x) => x.name === name);
                const hid = h("input", { type: "checkbox", checked: !!(e && e.hidden) });
                hid.addEventListener("change", () => {
                    if (!e) { e = { name, hidden: false, shown_when: F.newCondition(), tint: "" }; md.parts.push(e); }
                    e.hidden = hid.checked; A().changed(); renderParts(); redraw();
                });
                const card = h("div.card.nested", null, h("div.card-head", null, h("strong.grow", { text: name }), h("label.row", { title: "Hidden until a script or a step shows it, or its condition holds" }, hid, "hidden")));
                if (e && e.hidden) card.append(condition(e.shown_when, "Shown when"));
                partsBox.append(card);
            }
        };
        renderParts();
        // (Its regions.)
        const list = h("div.row", { style: "flex-wrap:wrap" });
        const regionBox = h("div");
        const renderList = () => {
            list.textContent = "";
            for (const r of md.regions) list.append(h("button.small" + (r === sel ? ".on" : ""), { text: r.id || "(no id)", onclick: () => { sel = r; renderList(); renderRegion(); redraw(); } }));
            list.append(h("button.small", { text: "+ region", onclick: () => { const r = S.newRegion(F.freshId(md.regions.map((x) => x.id), "region")); md.regions.push(r); sel = r; A().changed(); renderList(); renderRegion(); } }));
        };
        renderRegion = () => {
            regionBox.textContent = "";
            if (!sel) { regionBox.append(h("p.hint", { text: "Pick a region, or add one; then click the model where it is." })); return; }
            const r = sel;
            const at = h("div.row");
            if (Array.isArray(r.at)) {
                ["x", "y", "z"].forEach((k, i) => { const b = h("input", { type: "number", value: r.at[i], step: "any", style: "width:72px;flex:0 0 72px" }); b.addEventListener("input", () => { r.at[i] = Number(b.value) || 0; A().changed(); redraw(); }); at.append(k, b); });
                at.append("radius", text(r, "radius", { number: true, width: "72px", onChange: redraw }), h("button.small", { text: "The whole part", onclick: () => { r.at = null; A().changed(); renderRegion(); redraw(); } }));
            } else at.append(h("span.hint", { text: r.part ? "the whole part " + r.part : "click the model to place it" }));
            const face = h("div.row", null, h("span.hint", { text: Array.isArray(r.face) ? "seen while " + r.face.join(", ") + " faces the player" : "seen from every side" }),
                Array.isArray(r.face) ? h("button.small", { text: "From every side", onclick: () => { r.face = null; A().changed(); renderRegion(); } }) : null);
            regionBox.append(h("div.card-head", null, h("strong.grow", { text: "Region " + r.id }),
                h("button.small.danger", { text: "Remove", onclick: () => { md.regions.splice(md.regions.indexOf(r), 1); sel = null; A().changed(); renderList(); renderRegion(); redraw(); } })),
            form([
                ["Id", text(r, "id", { onCommit: renderList })],
                ["Label", text(r, "label", { placeholder: "shown as the pointer is over it" })],
                ["Part", choice(r, "part", m.parts, { empty: "any part (by point)" })],
                ["Point", at],
                ["Side", face],
                ["Pointer", choice(r, "pointer", F.POINTERS, { empty: "by what it does" })],
                ["Look", text(r, "look", { area: true, rows: 2, placeholder: "said on a right click" })],
            ]),
            h("h3", { text: "When it is live" }), condition(r.when, "Live when"),
            h("h3", { text: "A click" }), steps(r.click, { label: "what a click does", empty: "Say, learn a fact, give an item, show a part…" }));
        };
        renderList();
        renderRegion();
        side.append(h("h3", { text: "Regions (click places on the model)" }), list, regionBox, h("h3", { text: "Parts" }), partsBox);
        return { el };
    };

    root.NeoModelViewer = Viewer;
})(typeof self !== "undefined" ? self : globalThis);
