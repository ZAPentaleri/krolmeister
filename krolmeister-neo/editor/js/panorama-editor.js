// Part of the Krolmeister Project (2019-2026).
// The panorama editor: a scene whose picture goes all round (js/space.js), shown as the game shows it (the view
// turned by dragging, zoomed by the wheel, a facing's tab turning to it, Preview turning it round) or laid flat as a
// strip of the whole sphere. Click places are drawn on either as boxes or polygons of directions; the place picked
// is moved, resized and edited as in the scene editor, whose page this one is (its side, its layers, its forms).
(function (root) {
    "use strict";
    const C = (token, fallback) => (root.NeoTheme ? root.NeoTheme.color(token, fallback) : fallback);
    const F = root.NeoFormat, S = root.NeoSpace;
    const { h, text, choice, check } = root.NeoForms;
    const A = () => root.NeoApp;
    const Base = root.SceneEditor;
    const pixels = new Map();

    // A picture's points ({ w, h, data }), read once; null until it has loaded (onload is called then).
    function pixelsOf(path, onload) {
        if (!path) return null;
        const key = path + "|" + ((A().files[path] || []).length);
        if (pixels.has(key)) return pixels.get(key);
        const img = A().image(path, onload);
        if (!img) return null;
        const c = document.createElement("canvas");
        c.width = img.naturalWidth; c.height = img.naturalHeight;
        const ctx = c.getContext("2d");
        ctx.drawImage(img, 0, 0);
        const got = { w: c.width, h: c.height, data: ctx.getImageData(0, 0, c.width, c.height).data };
        pixels.set(key, got);
        return got;
    }
    root.NeoPixelsOf = pixelsOf;

    function PanoramaEditor(scene) {
        const pn = scene.panorama;
        this.look = { yaw: Number(pn.start_yaw) || 0, pitch: Number(pn.start_pitch) || 0, fov: Number(pn.fov) || 75 };
        this.layout = "view";
        Base.call(this, scene);
        if (this.facing() && this.facing().yaw !== undefined) this.turnTo(this.facing());
    }
    PanoramaEditor.prototype = Object.create(Base.prototype);
    PanoramaEditor.prototype.constructor = PanoramaEditor;

    PanoramaEditor.prototype.dispose = function () { this.previewing = false; Base.prototype.dispose.call(this); };
    PanoramaEditor.prototype.pano = function () { return this.scene.panorama; };
    PanoramaEditor.prototype.facingView = function (f) {
        const i = this.scene.facings.indexOf(f);
        const n = this.scene.facings.length;
        const yaw = f.yaw === "" || f.yaw == null ? (Number(this.pano().start_yaw) || 0) + i * 360 / Math.max(1, n) : Number(f.yaw);
        return { yaw, pitch: Number(f.pitch) || 0, fov: Number(this.pano().fov) || 75 };
    };
    PanoramaEditor.prototype.turnTo = function (f) {
        const v = this.facingView(f);
        this.look.yaw = v.yaw; this.look.pitch = v.pitch;
    };
    // Every place shown, each with its directions: the scene's and every facing's (a facing's own rectangles stand
    // where it looks).
    PanoramaEditor.prototype.places = function () {
        const s = this.scene, out = [];
        const [W, H] = this.size();
        for (const p of s.places) out.push({ p, list: s.places, shared: false, dirs: S.placeDirs(p, null, [W, H]) });
        for (const f of s.facings) for (const p of f.places) out.push({ p, list: f.places, shared: false, facing: f, dirs: S.placeDirs(p, this.facingView(f), [W, H]) });
        return out;
    };
    PanoramaEditor.prototype.targetList = function () { const f = this.facing(); return f ? f.places : this.scene.places; };

    PanoramaEditor.prototype.fit = function () {
        const [W, H] = this.size();
        const avail = Math.max(200, this.wrap.clientWidth - 32);
        this.zoom = this.layout === "strip" ? Math.min(2, avail / W) : Math.min(2, avail / W);
        this.draw();
    };
    // The editor's view on the scene's points.
    PanoramaEditor.prototype.view = null;
    PanoramaEditor.prototype.camera = function () {
        const [W, H] = this.size();
        return S.camera({ yaw: this.look.yaw, pitch: this.look.pitch, fov: this.look.fov, x: 0, y: 0, w: W, h: H });
    };

    // ── the toolbar ───────────────────────────────────────────────────────────
    PanoramaEditor.prototype.renderTop = function () {
        const s = this.scene;
        this.top.textContent = "";
        const tabs = h("span.tabs");
        const tab = (id, label) => tabs.append(h("button" + (this.view === id ? ".on" : ""), { text: label, title: id ? "Facing " + id + ": turn to it; new places go on it" : "The scene's own places",
            onclick: () => { this.view = id; this.sel = null; const f = this.facing(); if (f) this.turnTo(f); this.renderTop(); this.renderSide(); this.draw(); } }));
        if (s.facings.length) {
            tab("", "All");
            for (const f of s.facings) tab(f.id, f.id);
        }
        tabs.append(h("button.small", { text: "+ facing", title: "Add a facing: a direction the edges turn to", onclick: () => this.addFacing() }));
        const tool = (id, label, tip) => h("button" + (this.tool === id ? ".on" : ""), { text: label, title: tip, onclick: () => { this.tool = id; this.poly = null; this.renderTop(); this.draw(); } });
        const lay = (id, label, tip) => h("button.small" + (this.layout === id ? ".on" : ""), { text: label, title: tip, onclick: () => { this.layout = id; this.renderTop(); this.fit(); } });
        const k = S.panoramaKind(this.pano(), A().files);
        const badge = h("span.badge", { text: k.kind + (k.size ? " " + k.size[0] + "×" + k.size[1] : ""), title: k.problems.map((x) => x[1]).join("\n") || "The panorama's kind, by its picture's shape" });
        if (k.problems.length) badge.classList.add("bad");
        const preview = h("button.small" + (this.previewing ? ".on" : ""), { text: this.previewing ? "Stop" : "Preview turning", title: "Turn the view all the way round, as a player would", onclick: () => this.togglePreview() });
        this.top.append(h("strong", { text: s.id }), tabs, h("span.sep"),
            h("span.tools.row", null, tool("select", "Select", "Pick, move and resize places; drag anywhere else to turn the view; the wheel zooms"),
                tool("rect", "Box", "Drag to draw a click place: a box of directions"),
                tool("poly", "Polygon", "Click the corners; click the first corner, double-click or press Enter to close")),
            h("span.tools.row", null, lay("view", "View", "As the game shows it, turned"), lay("strip", "Strip", "The whole panorama laid flat")),
            preview, badge,
            (() => { const b = h("input", { type: "checkbox", checked: this.showPicture }); b.addEventListener("change", () => { this.showPicture = b.checked; this.draw(); }); return h("label.row", { title: "Show the picture (else the sketch room)" }, b, "Picture"); })(),
            h("span.hint", { text: this.layout === "view" ? "yaw " + Math.round(S.wrap(this.look.yaw)) + "°, pitch " + Math.round(this.look.pitch) + "°, view " + Math.round(this.look.fov) + "°" : "" }));
        this.topHint = this.top.lastChild;
    };
    PanoramaEditor.prototype.showLook = function () {
        if (this.topHint) this.topHint.textContent = this.layout === "view" ? "yaw " + Math.round(S.wrap(this.look.yaw)) + "°, pitch " + Math.round(this.look.pitch) + "°, view " + Math.round(this.look.fov) + "°" : "";
    };
    PanoramaEditor.prototype.togglePreview = function () {
        this.previewing = !this.previewing;
        this.layout = "view";
        this.renderTop();
        let last = performance.now();
        const step = (t) => {
            if (!this.previewing || !this.canvas.isConnected) { this.previewing = false; return; }
            this.look.yaw = S.wrap(this.look.yaw + (t - last) * 0.03);
            last = t;
            this.draw();
            this.showLook();
            requestAnimationFrame(step);
        };
        requestAnimationFrame(step);
    };
    PanoramaEditor.prototype.addFacing = function () {
        Base.prototype.addFacing.call(this);
        const f = this.facing();
        if (f) { f.yaw = Math.round(S.wrap(this.look.yaw)); f.pitch = 0; A().changed(); this.renderSide(); }
    };

    // ── drawing ───────────────────────────────────────────────────────────────
    PanoramaEditor.prototype.source = function () {
        const pn = this.pano();
        if (!this.showPicture) return null;
        const redraw = () => this.draw();
        const k = S.panoramaKind(pn, A().files);
        if (pn.faces && !pn.picture && S.FACES.some((f) => pn.faces[f])) {
            const faces = S.FACES.map((f) => pixelsOf(pn.faces[f], redraw));
            return faces.every(Boolean) ? { kind: "cube", heading: pn.heading, faces } : null;
        }
        const image = pixelsOf(pn.picture, redraw);
        return image ? { kind: k.kind, heading: pn.heading, yaw_min: pn.yaw_min, yaw_max: pn.yaw_max, image } : null;
    };
    PanoramaEditor.prototype.draw = function () {
        const [W, H] = this.size();
        const z = this.zoom;
        const c = this.canvas;
        const strip = this.layout === "strip";
        const SH = strip ? W / 2 : H;
        c.width = Math.round(W * z);
        c.height = Math.round(SH * z);
        const ctx = c.getContext("2d");
        ctx.setTransform(1, 0, 0, 1, 0, 0);
        const src = this.source();
        // (Drawn at a coarser grain while turning, finer at rest.)
        const grain = this.previewing || (this.drag && this.drag.kind === "turn") ? 2 : 1;
        const iw = Math.max(1, Math.round(c.width / grain)), ih = Math.max(1, Math.round(c.height / grain));
        const out = ctx.createImageData(iw, ih);
        const color = (F.PALETTE[this.scene.color] || F.PALETTE.slate);
        if (src) {
            if (strip) S.drawStrip(src, out); else S.drawPanorama(src, { yaw: this.look.yaw, pitch: this.look.pitch, fov: this.look.fov, x: 0, y: 0, w: W, h: H }, out);
        }
        // (Where there is no picture: the sketch room, a wall and a darker floor below the horizon.)
        const d = out.data;
        const cam = this.camera();
        for (let y = 0; y < ih; y++) {
            let below;
            if (strip) below = y / ih > 0.5;
            else { const r = S.ray(cam, (W * (0.5 + 0)) , (y + 0.5) * H / ih); below = r[1] < 0; }
            for (let x = 0; x < iw; x++) {
                const p = (y * iw + x) * 4;
                if (d[p + 3]) continue;
                const k = below ? 0.78 : 1;
                d[p] = color[0] * k; d[p + 1] = color[1] * k; d[p + 2] = color[2] * k; d[p + 3] = 255;
            }
        }
        if (grain === 1) ctx.putImageData(out, 0, 0);
        else {
            const tmp = document.createElement("canvas");
            tmp.width = iw; tmp.height = ih;
            tmp.getContext("2d").putImageData(out, 0, 0);
            ctx.imageSmoothingEnabled = true;
            ctx.drawImage(tmp, 0, 0, c.width, c.height);
        }
        ctx.setTransform(z, 0, 0, z, 0, 0);
        if (strip) {
            ctx.strokeStyle = "rgba(255,255,255,.35)"; ctx.lineWidth = 1 / z;
            for (let yaw = -180; yaw <= 180; yaw += 45) { const x = (yaw + 180) / 360 * W; ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, SH); ctx.stroke(); }
            ctx.beginPath(); ctx.moveTo(0, SH / 2); ctx.lineTo(W, SH / 2); ctx.stroke();
            // (The view now, as a box on the strip.)
            const box = this.viewOutline();
            if (box) { ctx.strokeStyle = C("--cv-mark", "#ffd75e"); ctx.setLineDash([6 / z, 4 / z]); this.path(ctx, box, true); ctx.stroke(); ctx.setLineDash([]); }
        }
        // (The facings: their names where they look.)
        for (const f of this.scene.facings) {
            const v = this.facingView(f);
            const pt = this.toCanvas(v.yaw, v.pitch + 10);
            if (!pt) continue;
            ctx.font = "bold 13px system-ui, sans-serif"; ctx.textAlign = "center"; ctx.textBaseline = "middle";
            const w = ctx.measureText(f.id).width + 14;
            ctx.fillStyle = this.view === f.id ? C("--cv-label-on", "rgba(255,244,200,.92)") : C("--cv-label", "rgba(20,22,30,.78)");
            ctx.fillRect(pt[0] - w / 2, pt[1] - 10, w, 20);
            ctx.fillStyle = this.view === f.id ? "#141414" : C("--cv-text", "#fafafa");
            ctx.fillText(f.id, pt[0], pt[1]);
            ctx.textAlign = "start";
        }
        for (const e of this.places()) this.drawWorldPlace(ctx, e);
        if (this.poly) {
            ctx.strokeStyle = C("--cv-mark", "#ffd75e"); ctx.lineWidth = 2 / z; ctx.setLineDash([6 / z, 4 / z]);
            const pts = this.poly.concat(this.hover ? [this.hover] : []).map((d2) => this.toCanvas(d2[0], d2[1])).filter(Boolean);
            ctx.beginPath(); pts.forEach((pt, i) => (i ? ctx.lineTo(pt[0], pt[1]) : ctx.moveTo(pt[0], pt[1]))); ctx.stroke(); ctx.setLineDash([]);
        }
        if (this.dragBox) {
            const outline = this.outlineOf(S.placeDirs({ at: this.dragBox }, null, [W, H]));
            if (outline) { ctx.strokeStyle = C("--cv-mark", "#ffd75e"); ctx.lineWidth = 2 / z; this.path(ctx, outline, true); ctx.stroke(); }
        }
    };
    // A direction as a point of the canvas (in the scene's points), or null where it is not shown.
    PanoramaEditor.prototype.toCanvas = function (yaw, pitch) {
        const [W] = this.size();
        if (this.layout === "strip") return [(S.wrap(yaw) + 180) / 360 * W, (90 - pitch) / 180 * (W / 2)];
        return S.project(this.camera(), yaw, pitch);
    };
    PanoramaEditor.prototype.fromCanvas = function (x, y) {
        const [W] = this.size();
        if (this.layout === "strip") return [x / W * 360 - 180, 90 - y / (W / 2) * 180];
        return S.unproject(this.camera(), x, y);
    };
    // A polygon of directions as the canvas shows it.
    PanoramaEditor.prototype.outlineOf = function (dirs) {
        if (!dirs) return null;
        if (this.layout !== "strip") return S.outline(this.camera(), dirs);
        const [W] = this.size();
        const y0 = dirs[0];
        const out = [];
        // (On the strip, yaws are taken near the place's own first, and the polygon drawn whole even past an edge.)
        for (let i = 0; i < dirs.length; i += 2) out.push((y0 + S.wrap(dirs[i] - y0) + 180) / 360 * W, (90 - dirs[i + 1]) / 180 * (W / 2));
        return out;
    };
    PanoramaEditor.prototype.viewOutline = function () {
        const [W, H] = this.size();
        const c = this.camera();
        const dirs = [];
        for (const [x, y] of [[0, 0], [W / 2, 0], [W, 0], [W, H / 2], [W, H], [W / 2, H], [0, H], [0, H / 2]]) dirs.push(...S.unproject(c, x, y));
        return this.outlineOf(dirs);
    };
    PanoramaEditor.prototype.path = function (ctx, poly, closed) {
        ctx.beginPath();
        for (let i = 0; i < poly.length; i += 2) (i ? ctx.lineTo(poly[i], poly[i + 1]) : ctx.moveTo(poly[i], poly[i + 1]));
        if (closed) ctx.closePath();
    };
    PanoramaEditor.prototype.drawWorldPlace = function (ctx, e) {
        const p = e.p, z = this.zoom;
        const use = this.usable(p);
        if (!use.shown) return;
        const selected = this.sel && this.sel.p === p;
        const kindColor = F.PALETTE[p.color] || F.PALETTE[F.SHAPE_COLORS[p.kind]] || F.PALETTE.stone;
        const css = (c, a) => "rgba(" + c[0] + "," + c[1] + "," + c[2] + "," + a + ")";
        let poly;
        if (e.dirs) poly = this.outlineOf(e.dirs);
        else if (this.layout === "view" && (!e.facing || this.view === e.facing.id)) {
            // (A place on the screen: where it is on the screen.)
            if (p.poly && p.poly.length >= 6) poly = p.poly.slice();
            else { const [x, y, w, hh] = p.rect; poly = [x, y, x + w, y, x + w, y + hh, x, y + hh]; }
        }
        if (!poly) return;
        e.poly = poly;
        const conditional = p.when && p.when.terms.length > 0;
        ctx.lineWidth = (selected ? 3 : 2) / z;
        ctx.setLineDash(conditional || !e.dirs ? [7 / z, 4 / z] : []);
        this.path(ctx, poly, true);
        ctx.fillStyle = css(kindColor, selected ? 0.4 : 0.22); ctx.fill();
        ctx.strokeStyle = selected ? C("--cv-mark", "#ffd75e") : css(kindColor.map((v) => Math.min(255, v * 1.3)), 1); ctx.stroke();
        ctx.setLineDash([]);
        const box = F.polyBox(poly);
        const label = p.label || p.id;
        ctx.font = "bold 13px system-ui, sans-serif";
        const w = Math.min(220, ctx.measureText(label).width + 14);
        const cx = box[0] + box[2] / 2, bottom = box[1] + box[3];
        ctx.fillStyle = selected ? C("--cv-label-on", "rgba(255,244,200,.92)") : C("--cv-label", "rgba(20,22,30,.78)");
        ctx.fillRect(cx - w / 2, bottom - 20, w, 18);
        ctx.fillStyle = selected ? "#141414" : C("--cv-text", "#fafafa"); ctx.textBaseline = "middle"; ctx.textAlign = "center";
        ctx.fillText(label + (e.dirs ? "" : " (screen)"), cx, bottom - 11, w - 4);
        ctx.textAlign = "start";
        if (selected) for (const [hx, hy] of this.handlePoints(e)) { ctx.fillStyle = C("--cv-mark", "#ffd75e"); ctx.fillRect(hx - 4 / z, hy - 4 / z, 8 / z, 8 / z); }
    };
    // The handles of the place picked, as canvas points: a box's four corners, or a polygon's corners.
    PanoramaEditor.prototype.handlePoints = function (e) {
        const p = e.p;
        if (Array.isArray(p.at)) {
            const d = S.placeDirs(p, null, this.size());
            const out = [];
            for (let i = 0; i < 8; i += 2) { const pt = this.toCanvas(d[i], d[i + 1]); if (pt) out.push(pt); else out.push([-1e6, -1e6]); }
            return out;
        }
        if (Array.isArray(p.dirs)) {
            const out = [];
            for (let i = 0; i < p.dirs.length; i += 2) { const pt = this.toCanvas(p.dirs[i], p.dirs[i + 1]); out.push(pt || [-1e6, -1e6]); }
            return out;
        }
        return [];
    };

    // ── pointer ───────────────────────────────────────────────────────────────
    function insidePoly(pts, x, y) {
        let hit = false;
        for (let i = 0, j = pts.length - 2; i < pts.length; j = i, i += 2) {
            const xi = pts[i], yi = pts[i + 1], xj = pts[j], yj = pts[j + 1];
            if ((yi > y) !== (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) hit = !hit;
        }
        return hit;
    }
    PanoramaEditor.prototype.hit = function (x, y) {
        const all = this.places();
        for (let i = all.length - 1; i >= 0; i--) {
            const e = all[i];
            const use = this.usable(e.p);
            if (!use.shown || use.locked) continue;
            let poly = e.dirs ? this.outlineOf(e.dirs) : null;
            if (!poly && !e.dirs && this.layout === "view" && (!e.facing || this.view === e.facing.id)) {
                const p = e.p;
                poly = p.poly && p.poly.length >= 6 ? p.poly : [p.rect[0], p.rect[1], p.rect[0] + p.rect[2], p.rect[1], p.rect[0] + p.rect[2], p.rect[1] + p.rect[3], p.rect[0], p.rect[1] + p.rect[3]];
            }
            if (poly && insidePoly(poly, x, y)) return e;
        }
        return null;
    };
    // A place that stands where a facing looks becomes one that stands by direction (its box of directions), so that
    // it can be moved on the panorama.
    PanoramaEditor.prototype.byDirection = function (e) {
        const p = e.p;
        if (Array.isArray(p.at) || Array.isArray(p.dirs) || p.screen) return;
        const d = S.placeDirs(p, e.facing ? this.facingView(e.facing) : null, this.size());
        if (d) p.at = S.dirBox(d).map((v) => Math.round(v * 10) / 10);
    };
    PanoramaEditor.prototype.bind = function () {
        const c = this.canvas;
        c.addEventListener("wheel", (e) => {
            if (this.layout !== "view") return;
            e.preventDefault();
            this.look.fov = Math.max(10, Math.min(150, this.look.fov * (e.deltaY > 0 ? 1.1 : 1 / 1.1)));
            this.draw(); this.showLook();
        }, { passive: false });
        c.addEventListener("pointerdown", (e) => {
            c.focus({ preventScroll: true });
            const [x, y] = this.at(e);
            const here = this.fromCanvas(x, y);
            const tol = 7 / this.zoom;
            try { c.setPointerCapture(e.pointerId); } catch (err) { /* a synthetic pointer */ }
            if (this.tool === "rect") { this.drag = { kind: "new", from: here }; this.dragBox = [here[0], here[1], 0, 0]; return; }
            if (this.tool === "poly") {
                if (!this.poly) this.poly = [];
                const first = this.poly[0] && this.toCanvas(this.poly[0][0], this.poly[0][1]);
                if (first && this.poly.length >= 3 && Math.abs(first[0] - x) <= tol * 1.5 && Math.abs(first[1] - y) <= tol * 1.5) return this.closePoly();
                this.poly.push(here);
                this.draw();
                return;
            }
            if (this.sel) {
                const e2 = this.places().find((q) => q.p === this.sel.p);
                if (e2) {
                    const hs = this.handlePoints(e2);
                    for (let i = 0; i < hs.length; i++) if (Math.abs(hs[i][0] - x) <= tol && Math.abs(hs[i][1] - y) <= tol) { this.drag = { kind: Array.isArray(e2.p.at) ? "corner" : "vertex", i, at: (e2.p.at || []).slice() }; return; }
                }
            }
            const hit = this.hit(x, y);
            if (!hit) {
                if (this.sel) { this.sel = null; this.renderSide(); }
                if (this.layout === "view") this.drag = { kind: "turn", x, y, yaw: this.look.yaw, pitch: this.look.pitch };
                this.draw();
                return;
            }
            if (!this.sel || this.sel.p !== hit.p) { this.sel = { p: hit.p, list: hit.list, shared: false }; this.renderSide(); }
            this.drag = { kind: "move", from: here, at: hit.p.at ? hit.p.at.slice() : null, dirs: hit.p.dirs ? hit.p.dirs.slice() : null, e: hit, moved: false };
            this.draw();
        });
        c.addEventListener("pointermove", (e) => {
            const [x, y] = this.at(e);
            const here = this.fromCanvas(x, y);
            if (this.tool === "poly" && this.poly) { this.hover = here; this.draw(); return; }
            const d = this.drag;
            if (!d) {
                const hit = this.tool === "select" ? this.hit(x, y) : null;
                c.style.cursor = this.tool !== "select" ? "crosshair" : hit ? "move" : (this.layout === "view" ? "grab" : "default");
                c.title = hit ? (hit.p.label || hit.p.id) : "";
                return;
            }
            if (d.kind === "turn") {
                const per = this.look.fov / this.size()[0];
                this.look.yaw = S.wrap(d.yaw - (x - d.x) * per);
                this.look.pitch = Math.max(-89, Math.min(89, d.pitch + (y - d.y) * per));
                this.showLook();
            } else if (d.kind === "new") {
                const y0 = d.from[0], y1 = y0 + S.wrap(here[0] - y0);
                this.dragBox = [S.wrap((y0 + y1) / 2), (d.from[1] + here[1]) / 2, Math.abs(y1 - y0), Math.abs(here[1] - d.from[1])];
            } else if (d.kind === "move") {
                const p = this.sel.p;
                if (!d.moved) { this.byDirection(d.e); d.at = p.at ? p.at.slice() : null; d.moved = true; }
                const dy = S.wrap(here[0] - d.from[0]), dp = here[1] - d.from[1];
                if (d.at) p.at = [Math.round(S.wrap(d.at[0] + dy) * 10) / 10, Math.round(Math.max(-90, Math.min(90, d.at[1] + dp)) * 10) / 10, d.at[2], d.at[3]];
                else if (d.dirs) p.dirs = d.dirs.map((v, i) => Math.round((i % 2 ? Math.max(-90, Math.min(90, v + dp)) : S.wrap(v + dy)) * 10) / 10);
            } else if (d.kind === "corner") {
                const p = this.sel.p, a = d.at;
                const box = [a[0] - a[2] / 2, a[1] + a[3] / 2, a[0] + a[2] / 2, a[1] - a[3] / 2];
                const yaw = a[0] + S.wrap(here[0] - a[0]);
                if (d.i === 0 || d.i === 3) box[0] = yaw; else box[2] = yaw;
                if (d.i === 0 || d.i === 1) box[1] = here[1]; else box[3] = here[1];
                p.at = [Math.round(S.wrap((box[0] + box[2]) / 2) * 10) / 10, Math.round((box[1] + box[3]) / 2 * 10) / 10, Math.round(Math.max(0.5, Math.abs(box[2] - box[0])) * 10) / 10, Math.round(Math.max(0.5, Math.abs(box[1] - box[3])) * 10) / 10];
                d.moved = true;
            } else if (d.kind === "vertex") {
                const p = this.sel.p;
                p.dirs[d.i * 2] = Math.round(S.wrap(here[0]) * 10) / 10; p.dirs[d.i * 2 + 1] = Math.round(here[1] * 10) / 10;
                d.moved = true;
            }
            this.draw();
        });
        c.addEventListener("pointerup", () => {
            const d = this.drag;
            this.drag = null;
            if (!d) return;
            if (d.kind === "turn") { this.draw(); return; }
            if (d.kind === "new") {
                const b = this.dragBox;
                this.dragBox = null;
                if (b && b[2] >= 1 && b[3] >= 1) this.addPlace({ at: b.map((v) => Math.round(v * 10) / 10) });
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
            const step = e.shiftKey ? 10 : 1;
            const d = { ArrowLeft: [-step, 0], ArrowRight: [step, 0], ArrowUp: [0, step], ArrowDown: [0, -step] }[e.key];
            if (!this.sel) {
                if (d && this.layout === "view") { e.preventDefault(); this.look.yaw = S.wrap(this.look.yaw + d[0] * 5); this.look.pitch = Math.max(-89, Math.min(89, this.look.pitch + d[1] * 5)); this.draw(); this.showLook(); }
                return;
            }
            const p = this.sel.p;
            if (e.key === "Delete") { e.preventDefault(); this.removeSelected(); return; }
            if (!d) return;
            e.preventDefault();
            if (Array.isArray(p.at)) p.at = [S.wrap(p.at[0] + d[0]), Math.max(-90, Math.min(90, p.at[1] + d[1])), p.at[2], p.at[3]];
            else if (Array.isArray(p.dirs)) p.dirs = p.dirs.map((v, i) => (i % 2 ? v + d[1] : S.wrap(v + d[0])));
            else if (p.poly) p.poly = p.poly.map((v, i) => v + (i % 2 ? -d[1] : d[0]));
            else p.rect = [p.rect[0] + d[0], p.rect[1] - d[1], p.rect[2], p.rect[3]];
            A().changed();
            this.draw();
            this.renderSide();
        });
    };
    PanoramaEditor.prototype.closePoly = function () {
        const pts = this.poly;
        this.poly = null;
        this.hover = null;
        if (!pts || pts.length < 3) { this.draw(); return; }
        this.addPlace({ dirs: [].concat(...pts).map((v) => Math.round(v * 10) / 10) });
    };
    PanoramaEditor.prototype.addPlace = function (shape) {
        const all = this.scene.places.concat(...this.scene.facings.map((f) => f.places));
        const p = F.newPlace(F.freshId(all.map((x) => x.id), "place"), [0, 0, 10, 10]);
        if (shape.at) p.at = shape.at;
        if (shape.dirs) p.dirs = shape.dirs;
        const active = this.activeLayer().id;
        if (active && root.NeoLayers.find(this.layerOwner(), "scene", active)) p.layer = active;
        const list = this.targetList();
        list.push(p);
        this.sel = { p, list, shared: false };
        this.tool = "select";
        A().changed();
        this.renderTop(); this.renderSide(); this.draw();
    };

    // ── the forms: where a place stands, a facing's direction ─────────────────
    PanoramaEditor.prototype.areaRow = function (p, redraw) {
        const row = h("div.row");
        const changed = () => { A().changed(); this.draw(); };
        if (Array.isArray(p.at)) {
            ["yaw", "pitch", "width°", "height°"].forEach((label, i) => {
                const b = h("input", { type: "number", value: p.at[i], title: label, step: "any", style: "width:64px;flex:0 0 64px" });
                b.addEventListener("input", () => { p.at[i] = Number(b.value) || 0; changed(); });
                row.append(h("span.hint", { text: label }), b);
            });
            row.append(h("button.small", { text: "To polygon", onclick: () => { p.dirs = S.placeDirs(p, null, this.size()).map((v) => Math.round(v * 10) / 10); p.at = null; changed(); this.renderSide(); } }));
        } else if (Array.isArray(p.dirs)) {
            row.append(h("span.hint", { text: p.dirs.length / 2 + " corners, by direction" }),
                h("button.small", { text: "To box", onclick: () => { p.at = S.dirBox(p.dirs).map((v) => Math.round(v * 10) / 10); p.dirs = null; changed(); this.renderSide(); } }));
        } else if (p.screen) {
            row.append(h("span.hint", { text: "on the screen at " + (p.poly ? "a polygon" : p.rect.join(", ")) }));
        } else {
            row.append(h("span.hint", { text: this.facing() ? "where the facing looks, at " + p.rect.join(", ") : "on the screen at " + p.rect.join(", ") }),
                h("button.small", { text: "Stand by direction", title: "Give it a box of directions on the panorama", onclick: () => {
                    const e = this.places().find((q) => q.p === p);
                    const d = e && (e.dirs || S.placeDirs(p, this.facingView(this.facing() || { yaw: this.look.yaw, pitch: this.look.pitch }), this.size()));
                    if (d) p.at = S.dirBox(d).map((v) => Math.round(v * 10) / 10);
                    changed(); this.renderSide();
                } }));
        }
        const pin = h("input", { type: "checkbox", checked: !!p.screen });
        pin.addEventListener("change", () => { p.screen = pin.checked; if (p.screen) { p.at = null; p.dirs = null; } changed(); this.renderSide(); });
        row.append(h("label.row", { title: "Stays where it is on the screen as the view turns" }, pin, "On the screen"));
        return row;
    };
    PanoramaEditor.prototype.facingRows = function (f) {
        const v = this.facingView(f);
        if (f.yaw === "" || f.yaw == null) f.yaw = v.yaw;
        return [["Direction", h("div.row", null, "yaw", text(f, "yaw", { number: true, width: "70px", onChange: () => this.draw() }),
            "pitch", text(f, "pitch", { number: true, width: "70px", onChange: () => this.draw() }),
            h("button.small", { text: "Look here", onclick: () => { this.turnTo(f); this.draw(); this.showLook(); } }),
            h("button.small", { text: "Set to the view now", onclick: () => { f.yaw = Math.round(S.wrap(this.look.yaw)); f.pitch = Math.round(this.look.pitch); A().changed(); this.renderSide(); this.draw(); } }))]];
    };

    // ── the scene's settings: the panorama's own (for every scene: make one, or make it flat again) ───────────────
    const X = {};
    X.scenePage = (s) => (s.panorama ? new PanoramaEditor(s) : null);
    X.sceneRows = function (s, page, f) {
        const rows = [];
        const reopen = () => { A().changed(); A().open({ kind: "scene", id: s.id }); };
        if (!s.panorama) {
            rows.push(["Panorama", h("div.row", null, h("button.small", { text: "Make it a panorama", title: "A view that turns all round: a sphere, a cylinder or a cube",
                onclick: () => { s.panorama = S.newPanorama(); s.panorama.picture = s.picture || ""; reopen(); } }),
                h("span.hint", { text: "the scene's picture goes all round" }))]);
        } else {
            const pn = s.panorama;
            const k = S.panoramaKind(pn, A().files);
            const redraw = () => page.draw();
            const info = h("div.hint", { text: "Read as " + k.kind + (k.size ? ", " + k.size[0] + "×" + k.size[1] : "") + (k.problems.length ? ": " + k.problems.map((x) => x[1]).join(" ") : "") });
            const faces = h("details", null, h("summary", { text: "Six faces of a cube, one picture each" }),
                f.form(S.FACES.map((name) => [name, (() => { pn.faces = pn.faces || {}; return text(pn.faces, name, { list: "dl-pictures", onChange: redraw }); })()])));
            const pair = (a, b, la, lb) => h("div.row", null, la, text(pn, a, { number: true, width: "70px", onChange: redraw }), lb, text(pn, b, { number: true, width: "70px", onChange: redraw }));
            rows.push(["Panorama", h("div", null,
                f.form([
                    ["Picture", text(pn, "picture", { list: "dl-pictures", onChange: () => { page.renderTop(); redraw(); }, placeholder: "empty: a sketch room" })],
                    ["", info], ["", faces],
                    ["Kind", choice(pn, "kind", S.KINDS, { empty: "by its shape" })],
                    ["View (degrees)", text(pn, "fov", { number: true, width: "70px", onChange: (v) => { page.look.fov = Number(v) || 75; redraw(); } })],
                    ["Zoom", pair("zoom_min", "zoom_max", "narrowest", "widest")],
                    ["Pitch", pair("pitch_min", "pitch_max", "lowest", "highest")],
                    ["Yaws (a part view)", pair("yaw_min", "yaw_max", "from", "to")],
                    ["Heading", text(pn, "heading", { number: true, width: "70px", placeholder: "0", title: "The yaw of the picture's middle" })],
                    ["Start", h("div.row", null, pair("start_yaw", "start_pitch", "yaw", "pitch"),
                        h("button.small", { text: "Set to the view now", onclick: () => { pn.start_yaw = Math.round(S.wrap(page.look.yaw)); pn.start_pitch = Math.round(page.look.pitch); A().changed(); page.renderSide(); } }))],
                    ["Edge step (degrees)", text(pn, "step", { number: true, width: "70px", placeholder: s.facings.length > 1 ? "to the next facing" : "45" })],
                    ["Turn time (ms)", text(pn, "turn_ms", { number: true, width: "70px", placeholder: "300" })],
                    ["", h("div.row", null, check(pn, "drag", "Dragged"), check(pn, "keys", "Keys"), check(pn, "edges", "Edges turn"), check(pn, "edge_pan", "Edges pan while pointed at"),
                        check(pn, "keep_view", "Keeps its view between visits"))],
                ]),
                h("button.small.danger", { text: "Make it flat", title: "A flat scene again (places by direction stay, unused)", onclick: () => { if (confirm("Make scene " + s.id + " flat again?")) { s.panorama = null; reopen(); } } })),
            ]);
        }
        rows.push(["Model", h("div.row", null, (() => { const box = h("input", { type: "text", value: s.model ? s.model.file : "", placeholder: "a 3D model shown here (OBJ, glTF, GLB)" });
            box.setAttribute("list", "dl-model-files");
            box.addEventListener("change", () => { if (box.value) { s.model = s.model || S.newModel(); s.model.file = box.value; } else s.model = null; A().changed(); page.renderSide(); });
            return box; })(),
            s.model ? h("button.small", { text: "Regions and parts…", onclick: () => A().open({ kind: "model", id: "scene:" + s.id }) }) : null)]);
        return rows;
    };
    X.layerRows = function (l, f, redraw, o) {
        if (!o || o.kind !== "scene") return [];
        const scene = A().project.scenes.find((s) => s === o.owner || s.facings.includes(o.owner));
        if (!scene || !scene.panorama) return [];
        const on = h("input", { type: "checkbox", checked: Array.isArray(l.at) });
        const fields = h("div.row");
        const show = () => {
            fields.textContent = "";
            if (!Array.isArray(l.at)) return;
            ["yaw", "pitch", "width°", "height°"].forEach((label, i) => {
                const b = h("input", { type: "number", value: l.at[i], step: "any", style: "width:64px;flex:0 0 64px" });
                b.addEventListener("input", () => { l.at[i] = Number(b.value) || 0; A().changed(); redraw(); });
                fields.append(h("span.hint", { text: label }), b);
            });
        };
        on.addEventListener("change", () => { l.at = on.checked ? [0, 0, 20, 15] : null; A().changed(); show(); redraw(); });
        show();
        return [["On the sphere", h("div", null, h("label.row", { title: "Its picture laid on the panorama, standing still in the world as the view turns" }, on, "Stands in the world, at a box of directions"), fields)]];
    };
    X.itemRows = function (it) {
        const box = h("input", { type: "text", value: it.inspect ? it.inspect.file : "", placeholder: "a 3D model to look at closely (right click in the bar)" });
        box.setAttribute("list", "dl-model-files");
        const row = h("div.row", null, box);
        box.addEventListener("change", () => { if (box.value) { it.inspect = it.inspect || S.newModel(); it.inspect.file = box.value; } else it.inspect = null; A().changed(); A().open({ kind: "item", id: it.id }); });
        if (it.inspect) row.append(h("button.small", { text: "Regions and parts…", onclick: () => A().open({ kind: "model", id: "item:" + it.id }) }));
        return [["Looked at closely", row]];
    };
    X.gameRows = (g) => [["Most triangles a model", text(g, "model_triangles", { number: true, width: "90px", placeholder: String(S.DEFAULT_TRIANGLES),
        title: "Models are drawn in software: the checks warn of one with more triangles than this" })]];
    F.extend(X);

    root.PanoramaEditor = PanoramaEditor;
})(typeof self !== "undefined" ? self : globalThis);
