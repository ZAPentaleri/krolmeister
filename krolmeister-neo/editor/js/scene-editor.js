// Part of the Krolmeister Project (2019-2026).
// The scene editor: the scene's picture, or its sketch as the engine draws it, with its click places drawn over it
// as rectangles or polygons; a place picked is edited beside it (label, sketch shape, what a click does, when it is
// live). A scene's views are the whole scene (places in every facing) and each facing. Each view has its layers
// (the layers panel), and a place's picture may be a sprite frame and be warped with handles.
(function (root) {
    "use strict";
    const C = (token, fallback) => (root.NeoTheme ? root.NeoTheme.color(token, fallback) : fallback);
    const F = root.NeoFormat;
    const { h, text, choice, check, form, condition, steps } = root.NeoForms;
    const A = () => root.NeoApp;
    const K = root.NeoKit, D = root.NeoDraw, NL = root.NeoLayers;
    // The layer new places go on, by scene and view, kept while the editor is open.
    const activeLayers = new Map();

    function rgb(c, fallback) {
        if (Array.isArray(c)) return c;
        if (typeof c === "string" && /^#[0-9a-f]{6}/i.test(c)) return [parseInt(c.slice(1, 3), 16), parseInt(c.slice(3, 5), 16), parseInt(c.slice(5, 7), 16)];
        return F.PALETTE[c] || F.PALETTE[fallback] || F.PALETTE.stone;
    }
    const css = (c, a) => "rgba(" + c[0] + "," + c[1] + "," + c[2] + "," + (a == null ? 1 : a) + ")";
    const shade = (c, k) => c.map((v) => Math.max(0, Math.min(255, Math.round(v * k))));

    function wrapText(ctx, text, width) {
        const out = [];
        for (const para of String(text).split("\n")) {
            let line = "";
            for (const word of para.split(" ")) {
                const t = line ? line + " " + word : word;
                if (ctx.measureText(t).width > width && line) { out.push(line); line = word; } else line = t;
            }
            out.push(line);
        }
        return out;
    }

    function SceneEditor(scene) {
        this.scene = scene;
        this.view = scene.facings.length ? scene.facings[0].id : "";
        this.tool = "select";
        this.sel = null;
        this.poly = null;
        this.zoom = 1;
        this.canvas = h("canvas", { tabIndex: 0 });
        this.side = h("div.scene-side");
        this.top = h("div.scene-top");
        this.wrap = h("div.scene-canvas-wrap", null, this.canvas);
        this.el = h("div", { style: "display:flex;flex-direction:column;flex:1;min-height:0" }, this.top, h("div.scene-body", null, this.wrap, this.side));
        this.bind();
        this.renderTop();
        this.renderSide();
        requestAnimationFrame(() => this.fit());
        this.onResize = () => this.fit();
        window.addEventListener("resize", this.onResize);
    }

    SceneEditor.prototype.dispose = function () { window.removeEventListener("resize", this.onResize); };

    SceneEditor.prototype.size = function () {
        const g = A().project.game;
        return [Number(g.scene[0]) || 1280, Number(g.scene[1]) || 720];
    };
    SceneEditor.prototype.facing = function () { return this.scene.facings.find((f) => f.id === this.view) || null; };
    // The places shown: the view's own, and (in a facing) the scene's places, which are in every facing.
    SceneEditor.prototype.places = function () {
        const f = this.facing();
        if (!f) return this.scene.places.map((p) => ({ p, list: this.scene.places, shared: false }));
        return this.scene.places.map((p) => ({ p, list: this.scene.places, shared: true })).concat(f.places.map((p) => ({ p, list: f.places, shared: false })));
    };
    SceneEditor.prototype.targetList = function () { const f = this.facing(); return f ? f.places : this.scene.places; };
    // What holds the view's layers: the facing, or the scene.
    SceneEditor.prototype.layerOwner = function () { return this.facing() || this.scene; };
    SceneEditor.prototype.activeLayer = function () {
        const key = this.scene.id + "/" + this.view;
        if (!activeLayers.has(key)) activeLayers.set(key, { id: "" });
        return activeLayers.get(key);
    };
    // The layer a place is on, and whether it can be seen and picked.
    SceneEditor.prototype.placeLayer = function (p) { return p.layer || NL.itemsLayer(this.layerOwner(), "scene"); };
    SceneEditor.prototype.usable = function (p) { return NL.usable(this.layerOwner(), "scene", this.placeLayer(p)); };

    SceneEditor.prototype.fit = function () {
        const [W] = this.size();
        const avail = Math.max(200, this.wrap.clientWidth - 32);
        this.zoom = Math.min(2, avail / W);
        this.draw();
    };

    // ── the toolbar ───────────────────────────────────────────────────────────
    SceneEditor.prototype.renderTop = function () {
        const s = this.scene;
        this.top.textContent = "";
        const tabs = h("span.tabs");
        const tab = (id, label) => tabs.append(h("button" + (this.view === id ? ".on" : ""), { text: label, title: id ? "Facing " + id : "The scene's own places, in every facing", onclick: () => { this.view = id; this.sel = null; this.renderTop(); this.renderSide(); this.draw(); } }));
        if (s.facings.length) {
            tab("", "All facings");
            for (const f of s.facings) tab(f.id, f.id);
        }
        tabs.append(h("button.small", { text: "+ facing", title: "Add a facing: a turning view of this place", onclick: () => this.addFacing() }));
        const tool = (id, label, tip) => h("button" + (this.tool === id ? ".on" : ""), { text: label, title: tip, onclick: () => { this.tool = id; this.poly = null; this.renderTop(); this.draw(); } });
        const mode = (id, label, tip) => h("button.small" + (this.mode === id ? ".on" : ""), { text: label, title: tip, onclick: () => { this.mode = id; this.renderTop(); this.draw(); } });
        this.top.append(h("strong", { text: s.id }), tabs, h("span.sep"),
            h("span.tools.row", null, tool("select", "Select", "Pick, move and resize places (arrows nudge, Delete removes)"),
                tool("rect", "Rectangle", "Drag to draw a click place"),
                tool("poly", "Polygon", "Click the corners; click the first corner, double-click or press Enter to close")),
            h("span.tools.row", { title: "Handles of the place picked, when it has a picture" }, mode("box", "Size", "Corner handles resize the place"),
                mode("warp", "Warp", "Handles stretch, squash, turn and skew the place's picture"), mode("corners", "Corners", "Drag the four corners of the place's picture freely")),
            h("span.sep"),
            (() => { const b = h("input", { type: "checkbox", checked: this.showPicture }); b.addEventListener("change", () => { this.showPicture = b.checked; this.draw(); }); return h("label.row", { title: "Show the picture where there is one (else the sketch)" }, b, "Picture"); })(),
            h("span.hint", { text: this.tool === "poly" ? "Click corners, Enter to close, Escape to drop" : "" }));
    };
    SceneEditor.prototype.showPicture = true;
    SceneEditor.prototype.mode = "box";

    SceneEditor.prototype.addFacing = function () {
        const s = this.scene;
        const names = ["north", "east", "south", "west"];
        const id = F.freshId(s.facings.map((f) => f.id), names.find((n) => !s.facings.some((f) => f.id === n)) || "facing");
        const f = F.newFacing(id);
        if (s.facings.length === 0) {
            // (The scene's picture and description become its first facing's.)
            f.picture = s.picture; f.description = s.description;
            s.picture = ""; s.description = "";
        }
        s.facings.push(f);
        this.view = id;
        A().changed();
        this.renderTop(); this.renderSide(); this.draw();
    };

    // ── drawing ───────────────────────────────────────────────────────────────
    SceneEditor.prototype.draw = function () {
        const [W, H] = this.size();
        const z = this.zoom;
        const c = this.canvas;
        c.width = Math.round(W * z);
        c.height = Math.round(H * z);
        const ctx = c.getContext("2d");
        ctx.setTransform(z, 0, 0, z, 0, 0);
        const f = this.facing();
        const picPath = f ? f.picture : (this.scene.facings.length ? "" : this.scene.picture);
        const img = this.showPicture && picPath ? A().image(picPath, () => this.draw()) : null;
        const sketch = !img;
        const color = rgb((f && f.color) || this.scene.color || "slate", "slate");
        const owner = this.layerOwner();
        const picLayer = NL.pictureLayer("scene");
        const all = this.places();
        ctx.fillStyle = "#111"; ctx.fillRect(0, 0, W, H);
        D.layers(ctx, NL.stack(owner, "scene"), W, H, (cx, l) => {
            if (l.id === picLayer) {
                if (img) cx.drawImage(img, 0, 0, W, H);
                else {
                    cx.fillStyle = css(color); cx.fillRect(0, 0, W, H);
                    const floorY = Math.floor(H * 0.68);
                    cx.fillStyle = css(shade(color, 0.78)); cx.fillRect(0, floorY, W, H - floorY);
                    cx.strokeStyle = css(shade(color, 0.6)); cx.lineWidth = 2; cx.beginPath(); cx.moveTo(0, floorY); cx.lineTo(W, floorY); cx.stroke();
                }
            }
            if (l.color) { cx.fillStyle = css(rgb(l.color, "night")); cx.fillRect(0, 0, W, H); }
            const lp = l.picture && this.showPicture ? D.resolve(l.picture, l.frame, () => this.draw()) : null;
            if (lp) cx.drawImage(lp.img, lp.src[0], lp.src[1], lp.src[2], lp.src[3], 0, 0, W, H);
            for (const { p, shared } of all) if (this.placeLayer(p) === l.id) this.drawPlace(cx, p, sketch, shared);
        });
        // (Places on a layer the view does not have are drawn on top, so that they can be found.)
        const known = new Set(F.allLayers(NL.stack(owner, "scene")).map((l) => l.id));
        for (const { p, shared } of all) if (!known.has(this.placeLayer(p))) this.drawPlace(ctx, p, sketch, shared);
        if (sketch) {
            const desc = (f && f.description) || this.scene.description;
            if (desc) {
                ctx.font = "15px system-ui, sans-serif";
                const lines = wrapText(ctx, desc, W - 60);
                const bh = lines.length * 19 + 14;
                ctx.fillStyle = "rgba(0,0,0,.6)"; ctx.fillRect(20, 10, W - 40, bh);
                ctx.fillStyle = "rgb(240,236,220)"; ctx.textBaseline = "top";
                lines.forEach((l, i) => ctx.fillText(l, 30, 17 + i * 19));
            }
        }
        if (this.scene.facings.length > 1 && this.scene.turn !== false && f) {
            ctx.fillStyle = "rgba(255,255,255,.08)"; ctx.fillRect(0, 0, 36, H); ctx.fillRect(W - 36, 0, 36, H);
        }
        if (this.scene.back !== "none" && (this.scene.back || this.isCloseUp())) {
            ctx.fillStyle = "rgba(255,255,255,.08)"; ctx.fillRect(36, H - 34, W - 72, 34);
        }
        if (this.poly) {
            ctx.strokeStyle = C("--cv-mark", "#ffd75e"); ctx.lineWidth = 2 / z; ctx.setLineDash([6 / z, 4 / z]);
            ctx.beginPath();
            this.poly.forEach((pt, i) => (i ? ctx.lineTo(pt[0], pt[1]) : ctx.moveTo(pt[0], pt[1])));
            if (this.hover) ctx.lineTo(this.hover[0], this.hover[1]);
            ctx.stroke(); ctx.setLineDash([]);
            for (const pt of this.poly) { ctx.fillStyle = C("--cv-mark", "#ffd75e"); ctx.fillRect(pt[0] - 3 / z, pt[1] - 3 / z, 6 / z, 6 / z); }
        }
        if (this.dragRect) {
            const r = this.dragRect;
            ctx.strokeStyle = C("--cv-mark", "#ffd75e"); ctx.lineWidth = 2 / z; ctx.strokeRect(r[0], r[1], r[2], r[3]);
        }
    };
    // (A scene some other scene opens as a close-up shows its back edge in the game.)
    SceneEditor.prototype.isCloseUp = function () {
        let found = false;
        F.walk(A().project, (st) => { if (st.some((x) => x.kind === "zoom" && x.scene === this.scene.id)) found = true; });
        return found;
    };

    SceneEditor.prototype.drawPlace = function (ctx, p, sketch, shared) {
        const z = this.zoom;
        const use = this.usable(p);
        if (!use.shown) return;
        const pic = p.picture && this.showPicture ? D.resolve(p.picture, p.frame, () => this.draw()) : null;
        if (pic) D.picture(ctx, pic.img, pic.src, p.poly && p.poly.length >= 6 ? F.polyBox(p.poly) : p.rect, p.warp);
        const kindColor = rgb(p.color || F.SHAPE_COLORS[p.kind] || "stone", "stone");
        const selected = this.sel && this.sel.p === p;
        const conditional = p.when && p.when.terms.length > 0;
        ctx.lineWidth = (selected ? 3 : 2) / z;
        ctx.setLineDash(conditional || shared ? [7 / z, 4 / z] : []);
        ctx.beginPath();
        let box;
        if (p.poly && p.poly.length >= 6) {
            for (let i = 0; i < p.poly.length; i += 2) (i ? ctx.lineTo(p.poly[i], p.poly[i + 1]) : ctx.moveTo(p.poly[i], p.poly[i + 1]));
            ctx.closePath();
            box = F.polyBox(p.poly);
        } else {
            box = p.rect;
            ctx.rect(box[0], box[1], box[2], box[3]);
        }
        ctx.fillStyle = sketch || p.draw ? css(kindColor, shared ? 0.55 : 0.9) : css(kindColor, selected ? 0.35 : 0.18);
        ctx.fill();
        ctx.strokeStyle = selected ? C("--cv-mark", "#ffd75e") : css(shade(kindColor, sketch ? 0.45 : 1.3));
        ctx.stroke();
        ctx.setLineDash([]);
        if (sketch && !p.poly) this.drawKind(ctx, p.kind, box, kindColor);
        const label = p.label || p.id;
        if (label) {
            ctx.font = "bold 13px system-ui, sans-serif";
            const w = Math.min(220, ctx.measureText(label).width + 14);
            const cx = box[0] + box[2] / 2, bottom = box[1] + box[3];
            ctx.fillStyle = selected ? C("--cv-label-on", "rgba(255,244,200,.92)") : C("--cv-label", "rgba(20,22,30,.78)");
            ctx.fillRect(cx - w / 2, bottom - 20, w, 18);
            ctx.fillStyle = selected ? "#141414" : C("--cv-text", "#fafafa"); ctx.textBaseline = "middle"; ctx.textAlign = "center";
            ctx.fillText(label, cx, bottom - 11, w - 4);
            ctx.textAlign = "start";
        }
        if (conditional) {
            ctx.fillStyle = C("--cv-mark", "#ffd75e"); ctx.font = "bold 12px system-ui, sans-serif"; ctx.textBaseline = "top";
            ctx.fillText("when", box[0] + 3, box[1] + 3);
        }
        if (selected && !p.poly && (this.mode === "box" || !p.picture)) {
            for (const [hx, hy] of this.handles(p)) { ctx.fillStyle = C("--cv-mark", "#ffd75e"); ctx.fillRect(hx - 4 / z, hy - 4 / z, 8 / z, 8 / z); }
        }
        if (selected && this.mode !== "box" && p.picture) D.drawHandles(ctx, p.poly && p.poly.length >= 6 ? F.polyBox(p.poly) : p.rect, p.warp || {}, this.mode, z);
        if (use.locked) { ctx.fillStyle = "rgba(0,0,0,.25)"; ctx.fillRect(box[0], box[1], box[2], box[3]); }
        if (selected && p.poly) {
            for (let i = 0; i < p.poly.length; i += 2) { ctx.fillStyle = C("--cv-mark", "#ffd75e"); ctx.fillRect(p.poly[i] - 4 / z, p.poly[i + 1] - 4 / z, 8 / z, 8 / z); }
        }
    };

    // A few marks so a sketch's shapes are told apart (the engine draws them more fully).
    SceneEditor.prototype.drawKind = function (ctx, kind, b, c) {
        const [x, y, w, hh] = b;
        ctx.strokeStyle = css(shade(c, 0.55)); ctx.lineWidth = 1.5 / this.zoom;
        if (kind === "door" || kind === "exit") { ctx.strokeRect(x + w * 0.15, y + hh * 0.08, w * 0.7, hh * 0.36); ctx.strokeRect(x + w * 0.15, y + hh * 0.5, w * 0.7, hh * 0.4); }
        else if (kind === "window") { ctx.beginPath(); ctx.moveTo(x + w / 2, y); ctx.lineTo(x + w / 2, y + hh); ctx.moveTo(x, y + hh / 2); ctx.lineTo(x + w, y + hh / 2); ctx.stroke(); }
        else if (kind === "bookcase" || kind === "shelf") { for (let k = 1; k < 4; k++) { ctx.beginPath(); ctx.moveTo(x, y + hh * k / 4); ctx.lineTo(x + w, y + hh * k / 4); ctx.stroke(); } }
        else if (kind === "person") { ctx.beginPath(); ctx.arc(x + w / 2, y + hh * 0.18, Math.min(w, hh) * 0.16, 0, Math.PI * 2); ctx.stroke(); }
        else if (kind === "safe" || kind === "keypad" || kind === "clock") { ctx.beginPath(); ctx.arc(x + w / 2, y + hh / 2, Math.min(w, hh) * 0.25, 0, Math.PI * 2); ctx.stroke(); }
        else if (kind === "desk" || kind === "table" || kind === "counter") { ctx.strokeRect(x, y, w, hh * 0.18); }
    };

    SceneEditor.prototype.handles = function (p) {
        const [x, y, w, hh] = p.rect;
        return [[x, y], [x + w, y], [x, y + hh], [x + w, y + hh]];
    };

    // ── pointer ───────────────────────────────────────────────────────────────
    SceneEditor.prototype.at = function (e) {
        const r = this.canvas.getBoundingClientRect();
        return [Math.round((e.clientX - r.left) * (this.canvas.width / r.width) / this.zoom), Math.round((e.clientY - r.top) * (this.canvas.height / r.height) / this.zoom)];
    };
    function insidePoly(pts, x, y) {
        let hit = false;
        for (let i = 0, j = pts.length - 2; i < pts.length; j = i, i += 2) {
            const xi = pts[i], yi = pts[i + 1], xj = pts[j], yj = pts[j + 1];
            if ((yi > y) !== (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) hit = !hit;
        }
        return hit;
    }
    SceneEditor.prototype.hit = function (x, y) {
        const all = this.places();
        // (Topmost first: by layer from the top, then the later drawn.)
        const order = F.allLayers(NL.stack(this.layerOwner(), "scene")).map((l) => l.id);
        const rank = (p) => { const i = order.indexOf(this.placeLayer(p)); return i < 0 ? order.length : i; };
        const sorted = all.map((x, i) => ({ x, i })).sort((a, b) => rank(a.x.p) - rank(b.x.p) || a.i - b.i).map((v) => v.x);
        for (let i = sorted.length - 1; i >= 0; i--) {
            const p = sorted[i].p;
            const use = this.usable(p);
            if (!use.shown || use.locked) continue;
            if (p.poly && p.poly.length >= 6 ? insidePoly(p.poly, x, y) : (x >= p.rect[0] && y >= p.rect[1] && x < p.rect[0] + p.rect[2] && y < p.rect[1] + p.rect[3])) return sorted[i];
        }
        return null;
    };

    SceneEditor.prototype.bind = function () {
        const c = this.canvas;
        c.addEventListener("pointerdown", (e) => {
            c.focus({ preventScroll: true });
            const [x, y] = this.at(e);
            const tol = 6 / this.zoom;
            if (this.tool === "rect") { this.drag = { kind: "new", x0: x, y0: y }; this.dragRect = [x, y, 0, 0]; c.setPointerCapture(e.pointerId); return; }
            if (this.tool === "poly") {
                if (!this.poly) this.poly = [];
                const first = this.poly[0];
                if (first && this.poly.length >= 3 && Math.abs(first[0] - x) <= tol * 1.5 && Math.abs(first[1] - y) <= tol * 1.5) return this.closePoly();
                this.poly.push([x, y]);
                this.draw();
                return;
            }
            // (Select: a handle or a corner of the place picked first, then any place, topmost first.)
            if (this.sel && this.mode !== "box" && this.sel.p.picture) {
                const p = this.sel.p;
                const box = p.poly && p.poly.length >= 6 ? F.polyBox(p.poly) : p.rect;
                const hd = D.hitHandle(box, p.warp || {}, this.mode, x, y, this.zoom);
                if (hd) {
                    p.warp = p.warp || {};
                    if (this.mode === "corners" && !K.isQuad(p.warp)) D.startQuad(box, p.warp);
                    this.drag = { kind: "warp", handle: hd.kind, box, start: JSON.parse(JSON.stringify(p.warp)) };
                    try { c.setPointerCapture(e.pointerId); } catch (err) { /* a synthetic pointer */ }
                    return;
                }
            } else if (this.sel) {
                const p = this.sel.p;
                if (p.poly) {
                    for (let i = 0; i < p.poly.length; i += 2) if (Math.abs(p.poly[i] - x) <= tol && Math.abs(p.poly[i + 1] - y) <= tol) { this.drag = { kind: "vertex", i }; c.setPointerCapture(e.pointerId); return; }
                } else {
                    const hs = this.handles(p);
                    for (let i = 0; i < 4; i++) if (Math.abs(hs[i][0] - x) <= tol && Math.abs(hs[i][1] - y) <= tol) { this.drag = { kind: "corner", i, r0: p.rect.slice() }; c.setPointerCapture(e.pointerId); return; }
                }
            }
            const hit = this.hit(x, y);
            if (!hit) { if (this.sel) { this.sel = null; this.renderSide(); this.draw(); } return; }
            if (!this.sel || this.sel.p !== hit.p) { this.sel = hit; this.renderSide(); }
            this.drag = { kind: "move", x0: x, y0: y, rect: hit.p.rect.slice(), poly: hit.p.poly ? hit.p.poly.slice() : null, warp: hit.p.warp ? JSON.parse(JSON.stringify(hit.p.warp)) : null, moved: false };
            c.setPointerCapture(e.pointerId);
            this.draw();
        });
        c.addEventListener("pointermove", (e) => {
            const [x, y] = this.at(e);
            if (this.tool === "poly" && this.poly) { this.hover = [x, y]; this.draw(); return; }
            const d = this.drag;
            if (!d) {
                const hit = this.tool === "select" ? this.hit(x, y) : null;
                c.style.cursor = this.tool !== "select" ? "crosshair" : hit ? "move" : "default";
                c.title = hit ? (hit.p.label || hit.p.id) + (hit.shared ? " (in every facing)" : "") : "";
                return;
            }
            const [W, H] = this.size();
            const clampX = (v) => Math.max(0, Math.min(W, v)), clampY = (v) => Math.max(0, Math.min(H, v));
            if (d.kind === "new") {
                const x1 = clampX(x), y1 = clampY(y);
                this.dragRect = [Math.min(d.x0, x1), Math.min(d.y0, y1), Math.abs(x1 - d.x0), Math.abs(y1 - d.y0)];
            } else if (d.kind === "move") {
                const dx = x - d.x0, dy = y - d.y0;
                if (Math.abs(dx) + Math.abs(dy) > 0) d.moved = true;
                const p = this.sel.p;
                if (d.poly) p.poly = d.poly.map((v, i) => v + (i % 2 ? dy : dx));
                else p.rect = [d.rect[0] + dx, d.rect[1] + dy, d.rect[2], d.rect[3]];
                if (d.warp) p.warp = K.moveWarp(JSON.parse(JSON.stringify(d.warp)), dx, dy);
            } else if (d.kind === "corner") {
                const p = this.sel.p, r = d.r0;
                let x0 = r[0], y0 = r[1], x1 = r[0] + r[2], y1 = r[1] + r[3];
                if (d.i === 0 || d.i === 2) x0 = clampX(x); else x1 = clampX(x);
                if (d.i === 0 || d.i === 1) y0 = clampY(y); else y1 = clampY(y);
                p.rect = [Math.min(x0, x1), Math.min(y0, y1), Math.max(1, Math.abs(x1 - x0)), Math.max(1, Math.abs(y1 - y0))];
                d.moved = true;
            } else if (d.kind === "warp") {
                D.dragHandle(d.handle, d.box, this.sel.p.warp, x, y, d.start);
                d.moved = true;
            } else if (d.kind === "vertex") {
                const p = this.sel.p;
                p.poly[d.i] = clampX(x); p.poly[d.i + 1] = clampY(y);
                d.moved = true;
            }
            this.draw();
        });
        c.addEventListener("pointerup", () => {
            const d = this.drag;
            this.drag = null;
            if (!d) return;
            if (d.kind === "new") {
                const r = this.dragRect;
                this.dragRect = null;
                if (r && r[2] >= 4 && r[3] >= 4) this.addPlace({ rect: r });
                else this.draw();
                return;
            }
            if (d.moved) { A().changed(); this.renderSide(); }
        });
        c.addEventListener("dblclick", () => { if (this.tool === "poly" && this.poly) { this.poly.pop(); this.closePoly(); } });
        c.addEventListener("keydown", (e) => {
            if (this.tool === "poly" && this.poly) {
                if (e.key === "Enter") { e.preventDefault(); this.closePoly(); }
                else if (e.key === "Escape") { this.poly = null; this.draw(); }
                else if (e.key === "Backspace") { e.preventDefault(); this.poly.pop(); this.draw(); }
                return;
            }
            if (!this.sel) return;
            const p = this.sel.p;
            if (e.key === "Delete") { e.preventDefault(); this.removeSelected(); return; }
            const step = e.shiftKey ? 10 : 1;
            const d = { ArrowLeft: [-step, 0], ArrowRight: [step, 0], ArrowUp: [0, -step], ArrowDown: [0, step] }[e.key];
            if (!d) return;
            e.preventDefault();
            if (p.poly) p.poly = p.poly.map((v, i) => v + (i % 2 ? d[1] : d[0]));
            else p.rect = [p.rect[0] + d[0], p.rect[1] + d[1], p.rect[2], p.rect[3]];
            if (p.warp) K.moveWarp(p.warp, d[0], d[1]);
            A().changed();
            this.draw();
            this.renderSide();
        });
    };

    SceneEditor.prototype.closePoly = function () {
        const pts = this.poly;
        this.poly = null;
        this.hover = null;
        if (!pts || pts.length < 3) { this.draw(); return; }
        const poly = [].concat(...pts);
        this.addPlace({ poly, rect: F.polyBox(poly) });
    };

    SceneEditor.prototype.addPlace = function (shape) {
        const all = this.scene.places.concat(...this.scene.facings.map((f) => f.places));
        const p = F.newPlace(F.freshId(all.map((x) => x.id), "place"), shape.rect);
        if (shape.poly) p.poly = shape.poly;
        p.label = "";
        const active = this.activeLayer().id;
        if (active && NL.find(this.layerOwner(), "scene", active)) p.layer = active;
        const list = this.targetList();
        list.push(p);
        this.sel = { p, list, shared: false };
        this.tool = "select";
        A().changed();
        this.renderTop(); this.renderSide(); this.draw();
    };

    SceneEditor.prototype.removeSelected = function () {
        if (!this.sel) return;
        const { p, list } = this.sel;
        if (!confirm("Remove the click place '" + (p.label || p.id) + "'?")) return;
        list.splice(list.indexOf(p), 1);
        this.sel = null;
        A().changed();
        this.renderSide(); this.draw();
    };

    // ── the side: a place's settings, or the scene's ──────────────────────────
    SceneEditor.prototype.renderSide = function () {
        const side = this.side;
        side.textContent = "";
        if (this.sel) side.append(this.placeForm(this.sel));
        else side.append(this.sceneForm());
    };

    SceneEditor.prototype.placeForm = function (sel) {
        const p = sel.p;
        const redraw = () => this.draw();
        const area = h("div.row");
        if (p.poly) {
            area.append(h("span.hint", { text: (p.poly.length / 2) + " corners" }),
                h("button.small", { text: "To rectangle", onclick: () => { p.rect = F.polyBox(p.poly); p.poly = null; A().changed(); this.renderSide(); redraw(); } }));
        } else {
            for (let i = 0; i < 4; i++) {
                const box = h("input", { type: "number", value: p.rect[i], title: ["x", "y", "width", "height"][i], style: "width:64px;flex:0 0 64px" });
                box.addEventListener("input", () => { p.rect[i] = Number(box.value) || 0; A().changed(); redraw(); });
                area.append(box);
            }
            area.append(h("button.small", { text: "To polygon", onclick: () => { const [x, y, w, hh] = p.rect; p.poly = [x, y, x + w, y, x + w, y + hh, x, y + hh]; A().changed(); this.renderSide(); redraw(); } }));
        }
        const frames = h("div");
        const showFrames = () => { frames.textContent = ""; frames.append(text(p, "frame", { number: true, width: "70px", placeholder: "1", title: "The frame of a sprite sheet", onChange: redraw }), D.framePicker(p.picture, p.frame, (f) => { p.frame = f; A().changed(); this.renderSide(); redraw(); })); };
        showFrames();
        const uses = h("div");
        const renderUses = () => {
            uses.textContent = "";
            p.uses.forEach((u, i) => {
                uses.append(h("div.card.nested", null,
                    h("div.card-head", null, h("span", { text: "Item" }), text(u, "item", { list: "dl-items", placeholder: "item" }), h("span.grow"),
                        h("button.small.danger", { text: "✕", onclick: () => { p.uses.splice(i, 1); A().changed(); renderUses(); } })),
                    steps(u.steps, { label: "what using it does" })));
            });
            uses.append(h("button.small", { text: "+ item used here", onclick: () => { p.uses.push({ item: "", steps: [] }); A().changed(); renderUses(); } }));
        };
        renderUses();
        const head = h("div.card-head", null, h("strong.grow", { text: "Click place" + (sel.shared ? " (in every facing)" : "") }),
            h("button.small", { text: "Duplicate", onclick: () => {
                const copy = JSON.parse(JSON.stringify(p));
                const all = this.scene.places.concat(...this.scene.facings.map((f) => f.places));
                copy.id = F.freshId(all.map((x) => x.id), p.id);
                if (copy.poly) copy.poly = copy.poly.map((v) => v + 12); else copy.rect = [copy.rect[0] + 12, copy.rect[1] + 12, copy.rect[2], copy.rect[3]];
                sel.list.push(copy);
                this.sel = { p: copy, list: sel.list, shared: sel.shared };
                A().changed(); this.renderSide(); redraw();
            } }),
            h("button.small.danger", { text: "Remove", onclick: () => this.removeSelected() }),
            h("button.small", { text: "Done", title: "Back to the scene's settings", onclick: () => { this.sel = null; this.renderSide(); redraw(); } }));
        return h("div", null, head, form([
            ["Id", text(p, "id", { onCommit: () => A().refreshTree() })],
            ["Label", text(p, "label", { onChange: redraw, placeholder: "shown on the sketch" })],
            ["Shape", text(p, "kind", { list: "dl-shapes", onChange: redraw, placeholder: "door, desk, person..." })],
            ["Color", text(p, "color", { list: "dl-colors", onChange: redraw, placeholder: "the shape's own" })],
            ["Area", this.areaRow ? this.areaRow(p, redraw) : area],
            ["Picture", text(p, "picture", { list: "dl-pictures", placeholder: "drawn at the place (optional)", onChange: () => { showFrames(); redraw(); } })],
            ["Frame", frames],
            ["Layer", NL.select(this.layerOwner(), "scene", p, "layer", redraw)],
            ["", check(p, "draw", "Draw its sketch over a picture too", { onChange: redraw })],
            ["Pointer", choice(p, "pointer", F.POINTERS, { empty: "by what it does" })],
            ["Sound", text(p, "sound", { list: "dl-sounds", placeholder: "played on each click" })],
            ["Look", text(p, "look", { area: true, rows: 2, placeholder: "said on a right click (and on a click, when nothing else happens)" })],
            ...[].concat(...F.extensions.filter((x) => x.placeRows).map((x) => x.placeRows(p, root.NeoForms, redraw))),
        ]), h("details", null, h("summary", { text: "Warp its picture" }), D.warpForm(p, "warp", redraw)),
        h("h3", { text: "When it is live" }), condition(p.when, "Live when"),
        h("h3", { text: "A click" }), steps(p.click, { label: "what a click does", empty: "Go, open a close-up, take an item, talk, open a puzzle..." }),
        h("h3", { text: "Items used on it" }), uses);
    };

    SceneEditor.prototype.sceneForm = function () {
        const s = this.scene;
        const f = this.facing();
        const out = h("div");
        const g = A().project.game;
        const isStart = g.start.scene === s.id;
        const owner = this.layerOwner();
        const panel = new NL.Panel({ owner, kind: "scene", title: "Layers of " + (f ? "facing " + f.id : "scene " + s.id), active: this.activeLayer(),
            onChange: () => this.draw(),
            onRename: (from, to) => { for (const { p } of this.places()) if (p.layer === from) p.layer = to; } });
        out.append(panel.el);
        if (f) {
            out.append(h("div.card-head", null, h("strong.grow", { text: "Facing " + f.id }),
                h("button.small", { text: "←", title: "Earlier in the turn", onclick: () => this.moveFacing(-1) }),
                h("button.small", { text: "→", title: "Later in the turn", onclick: () => this.moveFacing(1) }),
                h("button.small.danger", { text: "Remove facing", onclick: () => this.removeFacing() })),
            form([
                ["Id", text(f, "id", { onCommit: () => { this.view = f.id; this.renderTop(); } })],
                ["Picture", text(f, "picture", { list: "dl-pictures", onChange: () => this.draw(), placeholder: "empty: drawn as a sketch" })],
                ["Description", text(f, "description", { area: true, rows: 3, onChange: () => this.draw(), placeholder: "the sketch's words" })],
                ["Color", text(f, "color", { list: "dl-colors", onChange: () => this.draw(), placeholder: "the scene's" })],
                ...(this.facingRows ? this.facingRows(f) : []),
            ]));
        }
        out.append(h("div.card-head", { style: "margin-top:10px" }, h("strong.grow", { text: "Scene " + s.id }),
            isStart ? h("span.hint", { text: "the start scene" }) : h("button.small", { text: "Make it the start", onclick: () => { g.start = { scene: s.id, facing: f ? f.id : "" }; A().changed(); this.renderSide(); } }),
            h("button.small.danger", { text: "Remove scene", onclick: () => A().removeThing("scene", s.id) })));
        const rows = [
            ["Id", A().idField("scene", s)],
            ["Title", text(s, "title", { placeholder: "for the editor and the menu" })],
        ];
        if (s.facings.length === 0) {
            rows.push(["Picture", text(s, "picture", { list: "dl-pictures", onChange: () => this.draw(), placeholder: "empty: drawn as a sketch" })]);
            rows.push(["Description", text(s, "description", { area: true, rows: 3, onChange: () => this.draw(), placeholder: "the sketch's words: what the player sees" })]);
        }
        rows.push(["Color", text(s, "color", { list: "dl-colors", onChange: () => this.draw() })]);
        if (s.facings.length) {
            rows.push(["Start facing", choice(s, "start_facing", s.facings.map((x) => x.id), { empty: "the first" })]);
            rows.push(["", check(s, "turn", "Edges turn between facings", { invert: false })]);
        }
        for (const x of F.extensions) if (x.sceneRows) rows.push(...x.sceneRows(s, this, root.NeoForms));
        rows.push(["Back edge", text(s, "back", { list: "dl-scenes", placeholder: "a close-up's scene under it; a scene; or none", title: "Empty: back to the scene under a close-up. A scene id: goes there. 'none': no back edge." })]);
        rows.push(["Music", text(s, "music", { list: "dl-sounds", placeholder: "looped while here" })]);
        rows.push(["Note", text(s, "note", { area: true, rows: 2, placeholder: "for the maker only" })]);
        out.append(form(rows),
            h("h3", { text: "On entering" }), steps(s.on_enter),
            h("h3", { text: "On leaving" }), steps(s.on_leave),
            h("p.hint", { text: "Draw a click place with Rectangle or Polygon; pick one with Select to edit it. In a facing, places of \"All facings\" show dashed." }));
        return out;
    };

    SceneEditor.prototype.moveFacing = function (d) {
        const list = this.scene.facings, i = list.indexOf(this.facing());
        const j = i + d;
        if (i < 0 || j < 0 || j >= list.length) return;
        [list[i], list[j]] = [list[j], list[i]];
        A().changed();
        this.renderTop();
    };
    SceneEditor.prototype.removeFacing = function () {
        const f = this.facing();
        if (!f || !confirm("Remove the facing '" + f.id + "' and its click places?")) return;
        const s = this.scene;
        s.facings.splice(s.facings.indexOf(f), 1);
        if (s.facings.length === 0) { s.picture = f.picture; s.description = f.description; }
        this.view = s.facings.length ? s.facings[0].id : "";
        A().changed();
        this.renderTop(); this.renderSide(); this.draw();
    };

    root.SceneEditor = SceneEditor;
})(typeof self !== "undefined" ? self : globalThis);
