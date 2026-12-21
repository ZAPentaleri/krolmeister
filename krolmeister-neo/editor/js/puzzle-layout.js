// Part of the Krolmeister Project (2019-2026).
// A puzzle's layout view: the puzzle drawn at the game's scene size, every part where the kit puts it unless the
// puzzle's `layout` moves it. Parts are moved and resized by dragging; a part picked is restyled beside the canvas
// (picture, sprite frame, shape, color, label, hidden, layer, press behavior, sounds, and a look for each state).
// Decor (drawn, never clicked) and spots (extra click places with steps) are added and placed the same way. A
// picture picked shows handles that warp it. The puzzle's layers are in a panel of their own.
(function (root) {
    "use strict";
    const C = (token, fallback) => (root.NeoTheme ? root.NeoTheme.color(token, fallback) : fallback);
    const F = root.NeoFormat, K = root.NeoKit, D = root.NeoDraw, NL = root.NeoLayers;
    const { h, text, choice, check, form, condition, steps } = root.NeoForms;
    const A = () => root.NeoApp;

    function rgb(c, fallback) {
        if (Array.isArray(c)) return c;
        if (typeof c === "string" && /^#[0-9a-f]{6}/i.test(c)) return [parseInt(c.slice(1, 3), 16), parseInt(c.slice(3, 5), 16), parseInt(c.slice(5, 7), 16)];
        return F.PALETTE[c] || F.PALETTE[fallback] || F.PALETTE.stone;
    }
    const css = (c, a) => "rgba(" + c[0] + "," + c[1] + "," + c[2] + "," + (a == null ? 1 : a) + ")";
    const shade = (c, k) => c.map((v) => Math.max(0, Math.min(255, Math.round(v * k))));

    // The layer new decor and spots go on, kept by puzzle id while the editor is open.
    const activeLayers = new Map();

    function PuzzleLayout(z) {
        this.z = z;
        this.state = "normal";
        this.sel = null;          // { type: "part" | "decor" | "spot", id }
        this.mode = "box";        // handles: "box" (move, resize), "warp", "corners"
        this.zoom = 0.5;
        if (!activeLayers.has(z.id)) activeLayers.set(z.id, { id: "" });
        this.active = activeLayers.get(z.id);
        this.canvas = h("canvas.layout-canvas", { tabIndex: 0 });
        this.top = h("div.row.layout-top");
        this.side = h("div.layout-side");
        this.tabs = "part";
        this.el = h("div.layout-view", null, this.top, h("div.layout-body", null, h("div.layout-canvas-wrap", null, this.canvas), this.side));
        this.bind();
        this.renderTop();
        this.renderSide();
        this.draw();
        requestAnimationFrame(() => this.fit());
    }

    PuzzleLayout.prototype.size = function () {
        const g = A().project.game;
        return [Number(g.scene[0]) || 1280, Number(g.scene[1]) || 720];
    };
    PuzzleLayout.prototype.fit = function () {
        const [W] = this.size();
        const wrap = this.canvas.parentElement;
        const avail = Math.max(240, (wrap && wrap.clientWidth ? wrap.clientWidth : 640) - 4);
        this.zoom = Math.min(1, avail / W);
        this.draw();
    };

    // ── the things on the canvas ──────────────────────────────────────────────
    PuzzleLayout.prototype.parts = function () {
        const [W, H] = this.size();
        return K.layout(this.z, W, H);
    };
    // Everything drawn: [{ type, id, box, e (as drawn), layer, ref }], in drawing order (decor, then parts, then spots).
    PuzzleLayout.prototype.items = function () {
        const z = this.z;
        const def = NL.itemsLayer(z, "puzzle");
        const out = [];
        z.decor.forEach((d) => out.push({ type: "decor", id: d.id, box: [d.x, d.y, d.w, d.h], e: Object.assign({ draw: "decor", offset: [0, 0] }, d), layer: d.layer || def, ref: d }));
        for (const part of this.parts()) {
            const e = K.effective(part, z.layout[part.id], this.state);
            out.push({ type: "part", id: part.id, box: [e.x, e.y, e.w, e.h], e, layer: e.layer || def, ref: part });
        }
        z.spots.forEach((sp) => out.push({ type: "spot", id: sp.id, box: [sp.x, sp.y, sp.w, sp.h], e: Object.assign({ draw: "spot", offset: [0, 0] }, sp), layer: sp.layer || def, ref: sp }));
        return out;
    };
    PuzzleLayout.prototype.selected = function () {
        if (!this.sel) return null;
        return this.items().find((it) => it.type === this.sel.type && it.id === this.sel.id) || null;
    };
    // The warp the handles change: a part's (in the layout), a decor's.
    PuzzleLayout.prototype.warpHolder = function (it) {
        if (it.type === "part") return this.override(it.id, true);
        if (it.type === "decor") return it.ref;
        return null;
    };
    // A part's layout entry (made when make is true).
    PuzzleLayout.prototype.override = function (id, make) {
        const z = this.z;
        if (!z.layout[id] && make) z.layout[id] = {};
        return z.layout[id] || null;
    };

    // ── drawing ───────────────────────────────────────────────────────────────
    PuzzleLayout.prototype.draw = function () {
        const [W, H] = this.size();
        const zm = this.zoom, c = this.canvas, z = this.z;
        c.width = Math.round(W * zm); c.height = Math.round(H * zm);
        const ctx = c.getContext("2d");
        ctx.setTransform(zm, 0, 0, zm, 0, 0);
        ctx.fillStyle = "#111"; ctx.fillRect(0, 0, W, H);
        const items = this.items();
        const picLayer = NL.pictureLayer("puzzle");
        D.layers(ctx, NL.stack(z, "puzzle"), W, H, (cx, l) => {
            if (l.id === picLayer) {
                const pic = z.picture && !this.sketch ? D.resolve(z.picture, null, () => this.draw()) : null;
                if (pic) cx.drawImage(pic.img, pic.src[0], pic.src[1], pic.src[2], pic.src[3], 0, 0, W, H);
                else { cx.fillStyle = css(rgb(z.color || "night", "night")); cx.fillRect(0, 0, W, H); }
            }
            if (l.color) { cx.fillStyle = css(rgb(l.color, "night")); cx.fillRect(0, 0, W, H); }
            const lp = l.picture && !this.sketch ? D.resolve(l.picture, l.frame, () => this.draw()) : null;
            if (lp) cx.drawImage(lp.img, lp.src[0], lp.src[1], lp.src[2], lp.src[3], 0, 0, W, H);
            for (const it of items) if (it.layer === l.id) this.drawItem(cx, it);
        });
        // (Things on a layer that does not exist are drawn on top, so that they can be found and moved.)
        const known = new Set(F.allLayers(NL.stack(z, "puzzle")).map((l) => l.id));
        for (const it of items) if (!known.has(it.layer)) this.drawItem(ctx, it);
        const s = this.selected();
        if (s) {
            ctx.save();
            ctx.strokeStyle = C("--cv-mark", "#ffd75e"); ctx.lineWidth = 2 / zm; ctx.strokeRect(s.box[0], s.box[1], s.box[2], s.box[3]);
            if (this.mode === "box") for (const [hx, hy] of this.handles(s.box)) { ctx.fillStyle = C("--cv-mark", "#ffd75e"); ctx.fillRect(hx - 4 / zm, hy - 4 / zm, 8 / zm, 8 / zm); }
            else if (this.warpHolder(s)) D.drawHandles(ctx, s.box, this.warpHolder(s).warp || {}, this.mode, zm);
            ctx.restore();
        }
    };
    PuzzleLayout.prototype.handles = function (b) { return [[b[0], b[1]], [b[0] + b[2], b[1]], [b[0], b[1] + b[3]], [b[0] + b[2], b[1] + b[3]]]; };

    PuzzleLayout.prototype.drawItem = function (ctx, it) {
        const e = it.e, zm = this.zoom;
        const use = NL.usable(this.z, "puzzle", it.layer);
        if (!use.shown) return;
        const box = [e.x + e.offset[0], e.y + e.offset[1], e.w, e.h];
        ctx.save();
        if (e.hidden) { if (!this.showHidden) { ctx.restore(); return; } ctx.globalAlpha *= 0.35; }
        const pic = e.picture && !this.sketch ? D.resolve(e.picture, e.frame, () => this.draw()) : null;
        if (pic) D.picture(ctx, pic.img, pic.src, box, e.warp);
        else D.warped(ctx, box, e.warp, (cx) => this.sketchItem(cx, it, box));
        if (it.type === "spot") {
            ctx.setLineDash([6 / zm, 4 / zm]); ctx.strokeStyle = C("--cv-spot", "#5ee0a0"); ctx.lineWidth = 2 / zm; ctx.strokeRect(box[0], box[1], box[2], box[3]); ctx.setLineDash([]);
        }
        if (this.graybox || e.hidden) {
            ctx.globalAlpha = 1;
            ctx.strokeStyle = e.hidden ? C("--cv-hidden", "#ff8a7a") : C("--cv-part", "#9fd3ff"); ctx.lineWidth = 1 / zm; ctx.strokeRect(box[0], box[1], box[2], box[3]);
            ctx.fillStyle = e.hidden ? C("--cv-hidden", "#ff8a7a") : C("--cv-part", "#9fd3ff"); ctx.font = (11 / Math.max(zm, 0.5)) + "px system-ui, sans-serif"; ctx.textBaseline = "top";
            ctx.fillText(it.id + (e.hidden ? " (hidden)" : ""), box[0] + 2, box[1] + 2);
        }
        if (use.locked) { ctx.fillStyle = "rgba(0,0,0,.25)"; ctx.fillRect(box[0], box[1], box[2], box[3]); }
        ctx.restore();
    };

    // The kit's look of each part, roughly (the engine draws them in full).
    PuzzleLayout.prototype.sketchItem = function (ctx, it, b) {
        const e = it.e, st = this.state;
        const [x, y, w, hh] = b;
        const lit = st === "pressed" || st === "lit" || st === "selected" || st === "hover";
        const color = rgb(e.color || (e.draw === "circle" ? "red" : e.draw === "piece" ? "sand" : "steel"), "steel");
        const label = (cx, s, size, col, align) => {
            if (!s) return;
            cx.fillStyle = col || "#fff"; cx.font = (size || 15) + "px system-ui, sans-serif"; cx.textBaseline = "middle";
            cx.textAlign = align === "left" ? "left" : "center";
            cx.fillText(String(s), align === "left" ? x + 8 : x + w / 2, y + hh / 2, w - 8);
            cx.textAlign = "start";
        };
        // (The game's look, as the player draws the stock parts with it: js/look.js.)
        const th = root.NeoLook && root.NeoApp && root.NeoApp.project ? root.NeoLook.resolve(root.NeoApp.project.game.theme) : root.NeoTheme.SCHEMES.dark;
        const tc = (v) => (v && v.length === 9 ? "rgba(" + parseInt(v.slice(1, 3), 16) + "," + parseInt(v.slice(3, 5), 16) + "," + parseInt(v.slice(5, 7), 16) + "," + (parseInt(v.slice(7), 16) / 255).toFixed(2) + ")" : v);
        const tri = (pts, col) => { ctx.fillStyle = col; ctx.beginPath(); ctx.moveTo(pts[0], pts[1]); ctx.lineTo(pts[2], pts[3]); ctx.lineTo(pts[4], pts[5]); ctx.closePath(); ctx.fill(); };
        if (e.shape) {
            ctx.fillStyle = css(color, 0.9); ctx.fillRect(x, y, w, hh);
            ctx.strokeStyle = css(shade(color, 0.5)); ctx.lineWidth = 2; ctx.strokeRect(x, y, w, hh);
            label(ctx, e.label, 14, "#fff");
            return;
        }
        switch (e.draw) {
            case "text": label(ctx, e.label, e.size || 15, "#fff"); break;
            case "up": tri([x + w / 2, y + 4, x + w - 10, y + 30, x + 10, y + 30], lit ? tc(th.scene_title) : tc(th.scene_text)); break;
            case "down": tri([x + 10, y + 4, x + w - 10, y + 4, x + w / 2, y + 30], lit ? tc(th.scene_title) : tc(th.scene_text)); break;
            case "dial": ctx.fillStyle = tc(th.surface); ctx.fillRect(x, y, w, hh); ctx.strokeStyle = st === "solved" || st === "correct" ? tc(th.success) : tc(th.control_line); ctx.lineWidth = 2; ctx.strokeRect(x, y, w, hh); label(ctx, e.label, 40, tc(th.text)); break;
            case "display": ctx.fillStyle = "rgb(20,26,22)"; ctx.fillRect(x, y, w, hh); ctx.strokeStyle = tc(th.control_line); ctx.lineWidth = 2; ctx.strokeRect(x, y, w, hh); label(ctx, this.z.mask ? "• • • •" : "_ _ _ _", 26, "#9fe0a0"); break;
            case "button": case "key": {
                if (!e.color) {
                    ctx.fillStyle = tc(lit ? th.control_hover : th.control); ctx.beginPath(); ctx.roundRect(x, y, w, hh, th.radius_control); ctx.fill();
                    ctx.strokeStyle = tc(lit ? th.accent : th.control_line); ctx.lineWidth = 1; ctx.stroke();
                    label(ctx, e.label, e.draw === "key" ? 20 : 15, tc(th.control_text));
                    break;
                }
                const c = lit ? shade(color, 1.3) : color;
                ctx.fillStyle = css(c); ctx.fillRect(x, y, w, hh);
                ctx.strokeStyle = css(shade(c, 0.6)); ctx.lineWidth = 2; ctx.strokeRect(x, y, w, hh);
                label(ctx, e.label, e.draw === "key" ? 20 : 15, "#fff");
                break;
            }
            case "piece": ctx.fillStyle = css(color); ctx.fillRect(x, y, w, hh); ctx.strokeStyle = lit ? C("--cv-mark", "#ffd75e") : css(shade(color, 0.6)); ctx.lineWidth = lit ? 3 : 2; ctx.strokeRect(x, y, w, hh); label(ctx, e.label, 15, "#222"); break;
            case "row": ctx.fillStyle = tc(th.control); ctx.fillRect(x, y, w, hh); if (st === "correct" || st === "solved" || lit) { ctx.globalAlpha = 0.31; ctx.fillStyle = tc(st === "correct" || st === "solved" ? th.success : th.mark); ctx.fillRect(x, y, w, hh); ctx.globalAlpha = 1; } label(ctx, e.label, 15, tc(th.control_text), "left"); break;
            case "circle": {
                const r = Math.min(w, hh) / 2 - 4;
                ctx.fillStyle = css(shade(color, lit ? 1.6 : 0.6)); ctx.beginPath(); ctx.arc(x + w / 2, y + hh / 2, Math.max(1, r), 0, Math.PI * 2); ctx.fill();
                ctx.strokeStyle = "#fff"; ctx.lineWidth = 2; ctx.stroke();
                ctx.fillStyle = "#fff"; ctx.font = "13px system-ui, sans-serif"; ctx.textAlign = "center"; ctx.textBaseline = "top"; ctx.fillText(String(e.label || ""), x + w / 2, y + hh + 4, w); ctx.textAlign = "start";
                break;
            }
            case "bar": ctx.fillStyle = tc(th.veil); ctx.fillRect(x, y, w, hh); ctx.fillStyle = tc(th.success); ctx.fillRect(x, y, w * 0.6, hh); break;
            case "decor": ctx.fillStyle = css(rgb(e.color || "stone", "stone"), 0.85); ctx.fillRect(x, y, w, hh); label(ctx, e.label, 14, "#fff"); break;
            case "spot": ctx.fillStyle = "rgba(94,224,160,.15)"; ctx.fillRect(x, y, w, hh); label(ctx, e.id, 13, "#c8ffe4"); break;
        }
    };

    // ── the toolbar ───────────────────────────────────────────────────────────
    PuzzleLayout.prototype.renderTop = function () {
        const t = this.top;
        t.textContent = "";
        const states = h("select", { title: "Preview each part in this state (its look for the state, where it has one)" }, ...K.STATES.map((s) => h("option", { value: s, text: K.STATE_LABELS[s] })));
        states.value = this.state;
        states.addEventListener("change", () => { this.state = states.value; this.draw(); this.renderSide(); });
        const mode = h("span.tabs", null, ...[["box", "Move and size"], ["warp", "Warp"], ["corners", "Corners"]].map(([m, l]) =>
            h("button.small" + (this.mode === m ? ".on" : ""), { text: l, title: m === "box" ? "Drag a part to move it, its corners to resize it" : m === "warp" ? "Handles stretch, squash, turn and skew the part picked" : "Drag the four corners of the part picked freely", onclick: () => { this.mode = m; this.renderTop(); this.draw(); } })));
        const toggle = (key, label, tip) => { const b = h("input", { type: "checkbox", checked: !!this[key] }); b.addEventListener("change", () => { this[key] = b.checked; this.draw(); }); return h("label.row", { title: tip }, b, label); };
        t.append(h("span.hint", { text: "State" }), states, mode,
            h("button.small", { text: "+ decor", title: "A picture or shape drawn on the puzzle, never clicked", onclick: () => this.addDecor() }),
            h("button.small", { text: "+ spot", title: "An extra place to click, with steps of its own", onclick: () => this.addSpot() }),
            toggle("graybox", "Outlines", "Outline every part with its id"), toggle("showHidden", "Hidden parts", "Show parts that are hidden, faint"),
            toggle("sketch", "Sketch only", "Draw as if no picture existed"));
    };

    PuzzleLayout.prototype.addDecor = function () {
        const z = this.z;
        const d = F.newDecor(F.freshId(z.decor.map((x) => x.id), "decor"));
        if (this.active.id) d.layer = this.active.id;
        z.decor.push(d);
        this.sel = { type: "decor", id: d.id };
        A().changed(); this.renderSide(); this.draw();
    };
    PuzzleLayout.prototype.addSpot = function () {
        const z = this.z;
        const taken = z.spots.map((x) => x.id).concat(this.parts().map((x) => x.id));
        const sp = F.newSpot(F.freshId(taken, "spot"));
        if (this.active.id) sp.layer = this.active.id;
        z.spots.push(sp);
        this.sel = { type: "spot", id: sp.id };
        A().changed(); this.renderSide(); this.draw();
    };

    // ── pointer ───────────────────────────────────────────────────────────────
    PuzzleLayout.prototype.at = function (e) {
        const r = this.canvas.getBoundingClientRect();
        return [Math.round((e.clientX - r.left) * (this.canvas.width / (r.width || 1)) / this.zoom), Math.round((e.clientY - r.top) * (this.canvas.height / (r.height || 1)) / this.zoom)];
    };
    PuzzleLayout.prototype.hit = function (x, y) {
        const items = this.items();
        // (Topmost first: by layer from the top, then the later drawn.)
        const order = F.allLayers(NL.stack(this.z, "puzzle")).map((l) => l.id);
        const rank = (it) => { const i = order.indexOf(it.layer); return i < 0 ? order.length : i; };
        const list = items.map((it, i) => ({ it, i })).sort((a, b) => rank(b.it) - rank(a.it) || b.i - a.i);
        for (const { it } of list) {
            const use = NL.usable(this.z, "puzzle", it.layer);
            if (!use.shown || use.locked || (it.e.hidden && !this.showHidden)) continue;
            const [bx, by, bw, bh] = it.box;
            if (x >= bx && y >= by && x < bx + bw && y < by + bh) return it;
        }
        return null;
    };
    PuzzleLayout.prototype.setBox = function (it, b) {
        b = b.map((v) => Math.round(v));
        if (it.type === "part") Object.assign(this.override(it.id, true), { x: b[0], y: b[1], w: b[2], h: b[3] });
        else Object.assign(it.ref, { x: b[0], y: b[1], w: b[2], h: b[3] });
    };
    PuzzleLayout.prototype.bind = function () {
        const c = this.canvas;
        c.addEventListener("pointerdown", (e) => {
            c.focus({ preventScroll: true });
            const [x, y] = this.at(e);
            const zm = this.zoom, tol = 6 / zm;
            const s = this.selected();
            if (s && this.mode === "box") {
                const hs = this.handles(s.box);
                for (let i = 0; i < 4; i++) if (Math.abs(hs[i][0] - x) <= tol && Math.abs(hs[i][1] - y) <= tol) { this.drag = { kind: "corner", i, it: s, b0: s.box.slice() }; capture(c, e); return; }
            } else if (s && this.warpHolder(s)) {
                const holder = this.warpHolder(s);
                const hd = D.hitHandle(s.box, holder.warp || {}, this.mode, x, y, zm);
                if (hd) {
                    holder.warp = holder.warp || {};
                    if (this.mode === "corners" && !K.isQuad(holder.warp)) D.startQuad(s.box, holder.warp);
                    this.drag = { kind: "warp", handle: hd.kind, it: s, start: JSON.parse(JSON.stringify(holder.warp)) };
                    capture(c, e);
                    return;
                }
            }
            const hit = this.hit(x, y);
            if (!hit) { if (this.sel) { this.sel = null; this.renderSide(); this.draw(); } return; }
            if (!this.sel || this.sel.type !== hit.type || this.sel.id !== hit.id) { this.sel = { type: hit.type, id: hit.id }; this.renderSide(); }
            this.drag = { kind: "move", x0: x, y0: y, it: hit, b0: hit.box.slice(), warp0: JSON.parse(JSON.stringify((this.warpHolder(hit) || {}).warp || null)), moved: false };
            capture(c, e);
            this.draw();
        });
        c.addEventListener("pointermove", (e) => {
            const [x, y] = this.at(e);
            const d = this.drag;
            if (!d) {
                const s = this.selected();
                const hd = s && this.mode !== "box" && this.warpHolder(s) ? D.hitHandle(s.box, this.warpHolder(s).warp || {}, this.mode, x, y, this.zoom) : null;
                const hit = hd ? null : this.hit(x, y);
                c.style.cursor = hd ? "crosshair" : hit ? "move" : "default";
                c.title = hd ? D.HANDLE_TIPS[hd.kind] : hit ? hit.id + (hit.ref && hit.ref.note ? " (" + hit.ref.note + ")" : "") : "";
                return;
            }
            if (d.kind === "move") {
                const dx = x - d.x0, dy = y - d.y0;
                if (!dx && !dy && !d.moved) return;
                d.moved = true;
                this.setBox(d.it, [d.b0[0] + dx, d.b0[1] + dy, d.b0[2], d.b0[3]]);
                const holder = this.warpHolder(d.it);
                if (holder && d.warp0) holder.warp = K.moveWarp(JSON.parse(JSON.stringify(d.warp0)), dx, dy);
            } else if (d.kind === "corner") {
                const r = d.b0;
                let x0 = r[0], y0 = r[1], x1 = r[0] + r[2], y1 = r[1] + r[3];
                if (d.i === 0 || d.i === 2) x0 = x; else x1 = x;
                if (d.i === 0 || d.i === 1) y0 = y; else y1 = y;
                this.setBox(d.it, [Math.min(x0, x1), Math.min(y0, y1), Math.max(1, Math.abs(x1 - x0)), Math.max(1, Math.abs(y1 - y0))]);
                d.moved = true;
            } else if (d.kind === "warp") {
                const holder = this.warpHolder(d.it);
                D.dragHandle(d.handle, d.it.box, holder.warp, x, y, d.start);
                d.moved = true;
            }
            this.draw();
        });
        c.addEventListener("pointerup", () => {
            const d = this.drag;
            this.drag = null;
            if (d && d.moved) { A().changed(); this.renderSide(); this.draw(); }
        });
        c.addEventListener("keydown", (e) => {
            const s = this.selected();
            if (!s) return;
            const step = e.shiftKey ? 10 : 1;
            const dd = { ArrowLeft: [-step, 0], ArrowRight: [step, 0], ArrowUp: [0, -step], ArrowDown: [0, step] }[e.key];
            if (!dd) return;
            e.preventDefault();
            this.setBox(s, [s.box[0] + dd[0], s.box[1] + dd[1], s.box[2], s.box[3]]);
            const holder = this.warpHolder(s);
            if (holder && holder.warp) K.moveWarp(holder.warp, dd[0], dd[1]);
            A().changed(); this.draw(); this.renderSide();
        });
    };
    function capture(c, e) { try { c.setPointerCapture(e.pointerId); } catch (x) { /* a synthetic pointer */ } }

    // ── the side ──────────────────────────────────────────────────────────────
    PuzzleLayout.prototype.renderSide = function () {
        const side = this.side;
        side.textContent = "";
        const tab = (id, label) => h("button.small" + (this.tabs === id ? ".on" : ""), { text: label, onclick: () => { this.tabs = id; this.renderSide(); } });
        side.append(h("div.tabs", null, tab("part", "Parts"), tab("layers", "Layers")));
        if (this.tabs === "layers") {
            const panel = new NL.Panel({ owner: this.z, kind: "puzzle", title: "Layers of " + this.z.id, active: this.active,
                onChange: () => this.draw(),
                onRename: (from, to) => {
                    for (const o of Object.values(this.z.layout)) if (o && o.layer === from) o.layer = to;
                    for (const d of this.z.decor.concat(this.z.spots)) if (d.layer === from) d.layer = to;
                } });
            side.append(panel.el);
            return;
        }
        const pick = h("select", { title: "Pick a part, decor or spot" }, h("option", { value: "", text: "pick on the canvas, or here" }),
            ...this.items().map((it) => h("option", { value: it.type + "|" + it.id, text: (it.type === "part" ? "" : it.type + " ") + it.id + (this.z.layout[it.id] && it.type === "part" ? " *" : "") })));
        pick.value = this.sel ? this.sel.type + "|" + this.sel.id : "";
        pick.addEventListener("change", () => { const [type, id] = pick.value.split("|"); this.sel = pick.value ? { type, id } : null; this.renderSide(); this.draw(); });
        side.append(pick);
        const s = this.selected();
        if (!s) {
            side.append(h("p.hint", { text: "Every part sits where the kit puts it until it is moved (* marks a part changed). Drag a part to move it and its corners to resize it; pick one to restyle it, give it a look for each state, or warp its picture. The State box above previews the looks." }));
            return;
        }
        if (s.type === "part") side.append(this.partForm(s));
        else if (s.type === "decor") side.append(this.decorForm(s));
        else side.append(this.spotForm(s));
    };

    const boxRow = (obj, redraw, onSet) => h("div.row", null, ...["x", "y", "w", "h"].map((k) => {
        const b = h("input", { type: "number", value: obj[k] == null ? "" : obj[k], title: { x: "x", y: "y", w: "width", h: "height" }[k], style: "width:62px;flex:0 0 62px" });
        b.addEventListener("input", () => { onSet(k, b.value === "" ? undefined : Number(b.value)); A().changed(); redraw(); });
        return b;
    }));

    // A look's fields (picture, sprite frame, shape, color, label), bound to o.
    PuzzleLayout.prototype.lookRows = function (o, redraw, withOffset) {
        const frames = h("div");
        const showFrames = () => { frames.textContent = ""; frames.append(D.framePicker(o.picture, o.frame, (f) => { o.frame = f; A().changed(); redraw(); })); };
        showFrames();
        const rows = [
            ["Picture", text(o, "picture", { list: "dl-pictures", placeholder: "a picture or sprite sheet (else the kit's drawing)", onChange: () => { showFrames(); redraw(); } })],
            ["Frame", h("div", null, text(o, "frame", { number: true, width: "70px", placeholder: "1", onChange: () => { showFrames(); redraw(); } }), frames)],
            ["Shape", text(o, "shape", { list: "dl-shapes", placeholder: "a sketch shape (else the kit's)", onChange: redraw })],
            ["Color", text(o, "color", { list: "dl-colors", onChange: redraw })],
            ["Label", h("div.row", null, text(o, "label", { onChange: redraw }), check(o, "no_label", "none", { onChange: redraw }))],
            ["Text", h("div.row", null, "size", text(o, "size", { number: true, width: "60px", onChange: redraw }), "color", text(o, "text_color", { list: "dl-colors", width: "110px", onChange: redraw }))],
        ];
        if (withOffset) {
            const off = (i) => { const b = h("input", { type: "number", value: (o.offset || [])[i] == null ? "" : o.offset[i], title: i ? "down" : "right", style: "width:62px;flex:0 0 62px" });
                b.addEventListener("input", () => { o.offset = Array.isArray(o.offset) ? o.offset.slice() : [0, 0]; o.offset[i] = Number(b.value) || 0; A().changed(); redraw(); }); return b; };
            rows.push(["Shifted by", h("div.row", null, "right", off(0), "down", off(1))]);
        }
        return rows;
    };

    PuzzleLayout.prototype.partForm = function (s) {
        const z = this.z;
        const id = s.id;
        // (The part's entry in the layout, kept only once something is set.)
        const o = z.layout[id] || {};
        const keep = () => { if (!z.layout[id]) z.layout[id] = o; };
        const redraw = () => { keep(); this.draw(); };
        const kit = s.ref;
        const rows = [
            ["Box", boxRow({ x: o.x != null ? o.x : kit.x, y: o.y != null ? o.y : kit.y, w: o.w != null ? o.w : kit.w, h: o.h != null ? o.h : kit.h }, redraw, (k, v) => { o[k] = v; keep(); })],
            ...this.lookRows(o, redraw, false),
            ["", h("div.row", null, check(o, "hidden", "Hidden", { onChange: redraw }), check(o, "no_marks", "No state marks", { onChange: redraw, title: "None of the kit's marks of its states (a frame round a piece picked)" }))],
            ["Layer", NL.select(z, "puzzle", o, "layer", redraw)],
            ["Press", choice(o, "press", K.PRESS, { empty: "the puzzle's (" + (z.press || "the kit's") + ")", onChange: () => { keep(); this.renderSide(); } })],
        ];
        if (o.press === "release_ms") rows.push(["Released after", text(o, "release_ms", { number: true, width: "90px", placeholder: "ms", onChange: keep })]);
        o.sounds = o.sounds || {};
        for (const ev of K.SOUND_EVENTS) rows.push(["Sound: " + ev, text(o.sounds, ev, { list: "dl-sounds", placeholder: "the puzzle's", onChange: keep })]);
        // The look for the state previewed.
        o.looks = o.looks || {};
        const st = this.state;
        const look = st === "normal" ? null : (o.looks[st] || {});
        const lookKeep = () => { keep(); if (look && !o.looks[st]) o.looks[st] = look; };
        const states = h("div");
        if (look) {
            states.append(h("h3", { text: "Look when " + K.STATE_LABELS[st].toLowerCase() }),
                form(this.lookRows(look, () => { lookKeep(); this.draw(); }, true)),
                h("details", null, h("summary", { text: "Warp in this state" }), D.warpForm(look, "warp", () => { lookKeep(); this.draw(); })),
                h("p.hint", { text: "Unset fields keep the normal look. Pick another state in the State box above." }));
        } else {
            const has = K.STATES.filter((x) => x !== "normal" && o.looks[x] && Object.keys(o.looks[x]).some((k) => o.looks[x][k] !== "" && o.looks[x][k] != null));
            states.append(h("p.hint", { text: "To give this part a look for a state (pressed, lit, solved...), pick the state in the State box above." + (has.length ? " It has looks for: " + has.join(", ") + "." : "") }));
        }
        return h("div", null,
            h("div.card-head", null, h("strong.grow", { text: "Part " + id }),
                h("button.small", { text: "Reset", title: "Back to the kit's place and look", onclick: () => { delete z.layout[id]; A().changed(); this.renderSide(); this.draw(); } })),
            kit.note ? h("p.hint", { text: "This part is " + kit.note + "." }) : null,
            form(rows),
            h("details", null, h("summary", { text: "Warp" }), D.warpForm(o, "warp", () => { keep(); this.draw(); })),
            states);
    };

    PuzzleLayout.prototype.decorForm = function (s) {
        const d = s.ref, z = this.z;
        const redraw = () => this.draw();
        d.when = d.when && d.when.terms ? d.when : F.newCondition();
        return h("div", null,
            h("div.card-head", null, h("strong.grow", { text: "Decor " + d.id }),
                h("button.small.danger", { text: "Remove", onclick: () => { z.decor.splice(z.decor.indexOf(d), 1); this.sel = null; A().changed(); this.renderSide(); this.draw(); } })),
            form([["Id", text(d, "id", { onCommit: () => { this.sel = { type: "decor", id: d.id }; this.renderSide(); } })],
                ["Box", boxRow(d, redraw, (k, v) => { d[k] = v == null ? 0 : v; })],
                ...this.lookRows(d, redraw, false),
                ["", check(d, "over", "Over the kit's parts (else under them)", { onChange: redraw })],
                ["Layer", NL.select(z, "puzzle", d, "layer", redraw)]]),
            condition(d.when, "Drawn when"),
            h("details", null, h("summary", { text: "Warp" }), D.warpForm(d, "warp", redraw)));
    };

    PuzzleLayout.prototype.spotForm = function (s) {
        const sp = s.ref, z = this.z;
        const redraw = () => this.draw();
        return h("div", null,
            h("div.card-head", null, h("strong.grow", { text: "Spot " + sp.id }),
                h("button.small.danger", { text: "Remove", onclick: () => { z.spots.splice(z.spots.indexOf(sp), 1); this.sel = null; A().changed(); this.renderSide(); this.draw(); } })),
            form([["Id", text(sp, "id", { onCommit: () => { this.sel = { type: "spot", id: sp.id }; this.renderSide(); } })],
                ["Box", boxRow(sp, redraw, (k, v) => { sp[k] = v == null ? 0 : v; })],
                ["Pointer", choice(sp, "pointer", F.POINTERS)],
                ["Layer", NL.select(z, "puzzle", sp, "layer", redraw)]]),
            (sp.when = sp.when && sp.when.terms ? sp.when : F.newCondition(), condition(sp.when, "There when")),
            h("h3", { text: "A click" }), steps(sp.steps, { label: "what a click does", empty: "Set a flag, say a line, or solve with Lua (p.solve())..." }));
    };

    root.PuzzleLayout = PuzzleLayout;
})(typeof self !== "undefined" ? self : globalThis);
