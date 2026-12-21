// Part of the Krolmeister Project (2019-2026).
// Drawing shared by the scene editor and the puzzle layout view: pictures drawn warped (scaled, turned, skewed,
// flipped, or on four free corners) and from sprite sheets, the handles that warp a picture by dragging, layers
// composited with their opacity, blend, offset and groups, and the sprite-frame picker.
(function (root) {
    "use strict";
    const C = (token, fallback) => (root.NeoTheme ? root.NeoTheme.color(token, fallback) : fallback);
    const K = root.NeoKit;
    const D = {};

    // A picture or sprite frame by name: { img, src: [x, y, w, h] } once loaded, else null (onload called later).
    D.resolve = function (name, frame, onload) {
        if (!name) return null;
        const A = root.NeoApp;
        const sprite = A.project && A.project.game.sprites.find((x) => x.name === name);
        const img = A.image(sprite ? sprite.picture : name, onload);
        if (!img) return null;
        const src = sprite ? K.frameRect(sprite, frame || 1, img.naturalWidth, img.naturalHeight) : [0, 0, img.naturalWidth, img.naturalHeight];
        return { img, src, sprite };
    };

    // Draws src of img into box, warped. warp.src narrows the source further (in the picture's own pixels).
    D.picture = function (ctx, img, src, box, warp) {
        if (warp && Array.isArray(warp.src) && warp.src.length === 4) src = [src[0] + Number(warp.src[0]), src[1] + Number(warp.src[1]), Number(warp.src[2]), Number(warp.src[3])];
        ctx.save();
        if (warp && warp.alpha != null && warp.alpha !== "") ctx.globalAlpha *= Math.max(0, Math.min(1, Number(warp.alpha)));
        if (K.isQuad(warp)) quad(ctx, img, src, warp.quad, warp.flip);
        else {
            const m = K.warpMatrix(box, warp);
            ctx.transform(m[0], m[1], m[2], m[3], m[4], m[5]);
            ctx.drawImage(img, src[0], src[1], src[2], src[3], box[0], box[1], box[2], box[3]);
        }
        ctx.restore();
    };
    // Runs fn(ctx) with the box's warp applied (shapes and text drawn into the box follow it). Four free corners
    // are followed by their nearest parallelogram (top left, top right, bottom left).
    D.warped = function (ctx, box, warp, fn) {
        ctx.save();
        if (warp && warp.alpha != null && warp.alpha !== "") ctx.globalAlpha *= Math.max(0, Math.min(1, Number(warp.alpha)));
        if (K.isQuad(warp)) {
            const q = warp.quad.map(Number);
            const [x, y, w, h] = box;
            const a = (q[2] - q[0]) / (w || 1), b = (q[3] - q[1]) / (w || 1), c = (q[6] - q[0]) / (h || 1), d = (q[7] - q[1]) / (h || 1);
            ctx.transform(a, b, c, d, q[0] - a * x - c * y, q[1] - b * x - d * y);
        } else if (K.hasWarp(warp)) {
            const m = K.warpMatrix(box, warp);
            ctx.transform(m[0], m[1], m[2], m[3], m[4], m[5]);
        }
        fn(ctx);
        ctx.restore();
    };

    // Four free corners: the picture cut into a grid of cells, each drawn as two triangles mapped through the
    // perspective of the corners.
    function quad(ctx, img, src, q, flip) {
        const Hm = K.homography(q);
        const N = 8;
        const fx = flip === "x" || flip === "xy", fy = flip === "y" || flip === "xy";
        for (let j = 0; j < N; j++) {
            for (let i = 0; i < N; i++) {
                const u0 = i / N, u1 = (i + 1) / N, v0 = j / N, v1 = (j + 1) / N;
                const p00 = K.mapH(Hm, u0, v0), p10 = K.mapH(Hm, u1, v0), p01 = K.mapH(Hm, u0, v1), p11 = K.mapH(Hm, u1, v1);
                const su = (u) => src[0] + (fx ? 1 - u : u) * src[2], sv = (v) => src[1] + (fy ? 1 - v : v) * src[3];
                tri(ctx, img, [su(u0), sv(v0), su(u1), sv(v0), su(u0), sv(v1)], [p00, p10, p01]);
                tri(ctx, img, [su(u1), sv(v0), su(u1), sv(v1), su(u0), sv(v1)], [p10, p11, p01]);
            }
        }
    }
    // One triangle of a picture: s (source points x0 y0 x1 y1 x2 y2) onto d (three points), slightly enlarged so
    // that the cells meet without seams.
    function tri(ctx, img, s, d) {
        const cx = (d[0][0] + d[1][0] + d[2][0]) / 3, cy = (d[0][1] + d[1][1] + d[2][1]) / 3;
        const grow = (p) => [p[0] + (p[0] - cx) * 0.02, p[1] + (p[1] - cy) * 0.02];
        const e = d.map(grow);
        ctx.save();
        ctx.beginPath();
        ctx.moveTo(e[0][0], e[0][1]); ctx.lineTo(e[1][0], e[1][1]); ctx.lineTo(e[2][0], e[2][1]); ctx.closePath();
        ctx.clip();
        const [x0, y0, x1, y1, x2, y2] = s;
        const den = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
        if (Math.abs(den) > 1e-9) {
            const [[X0, Y0], [X1, Y1], [X2, Y2]] = d;
            const a = ((X1 - X0) * (y2 - y0) - (X2 - X0) * (y1 - y0)) / den;
            const b = ((Y1 - Y0) * (y2 - y0) - (Y2 - Y0) * (y1 - y0)) / den;
            const c = ((X2 - X0) * (x1 - x0) - (X1 - X0) * (x2 - x0)) / den;
            const dd = ((Y2 - Y0) * (x1 - x0) - (Y1 - Y0) * (x2 - x0)) / den;
            ctx.transform(a, b, c, dd, X0 - a * x0 - c * y0, Y0 - b * x0 - dd * y0);
            ctx.drawImage(img, 0, 0);
        }
        ctx.restore();
    }

    // ── warp handles ────────────────────────────────────────────────────────────
    // The handles of a warped box: mode "warp" (scale each axis, rotate, skew) or "corners" (the four corners).
    // [{ kind, x, y }], in the scene's points; lift is how far the turning handle stands above the box.
    D.handles = function (box, warp, mode, lift) {
        const c = K.corners(box, warp);
        if (mode === "corners") return c.map((p, i) => ({ kind: "q" + i, x: p[0], y: p[1] }));
        const mid = (a, b) => [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2];
        const top = mid(c[0], c[1]), right = mid(c[1], c[2]), bottom = mid(c[2], c[3]), left = mid(c[3], c[0]);
        const center = mid(c[0], c[2]);
        const up = [top[0] - center[0], top[1] - center[1]];
        const len = Math.hypot(up[0], up[1]) || 1;
        return [{ kind: "sx", x: right[0], y: right[1] }, { kind: "sy", x: bottom[0], y: bottom[1] },
            { kind: "kx", x: top[0], y: top[1] }, { kind: "ky", x: left[0], y: left[1] },
            { kind: "rot", x: top[0] + up[0] / len * (lift || 24), y: top[1] + up[1] / len * (lift || 24) }];
    };
    // Draws the handles (and a line to the turning one).
    D.drawHandles = function (ctx, box, warp, mode, z) {
        const hs = D.handles(box, warp, mode, 24 / z);
        const c = K.corners(box, warp);
        ctx.save();
        ctx.strokeStyle = C("--cv-guide", "#5ec8ff"); ctx.lineWidth = 1.5 / z; ctx.setLineDash([5 / z, 3 / z]);
        ctx.beginPath(); c.forEach((p, i) => (i ? ctx.lineTo(p[0], p[1]) : ctx.moveTo(p[0], p[1]))); ctx.closePath(); ctx.stroke();
        ctx.setLineDash([]);
        const rot = hs.find((x) => x.kind === "rot");
        if (rot) { const kx = hs.find((x) => x.kind === "kx"); ctx.beginPath(); ctx.moveTo(kx.x, kx.y); ctx.lineTo(rot.x, rot.y); ctx.stroke(); }
        for (const hd of hs) {
            ctx.fillStyle = hd.kind === "rot" ? C("--cv-mark", "#ffd75e") : hd.kind[0] === "k" ? C("--cv-key", "#c08cff") : C("--cv-guide", "#5ec8ff");
            ctx.beginPath();
            if (hd.kind === "rot" || hd.kind[0] === "q") ctx.arc(hd.x, hd.y, 5 / z, 0, Math.PI * 2);
            else ctx.rect(hd.x - 4 / z, hd.y - 4 / z, 8 / z, 8 / z);
            ctx.fill();
        }
        ctx.restore();
    };
    D.HANDLE_TIPS = { sx: "Stretch or squash across", sy: "Stretch or squash up and down", kx: "Skew across", ky: "Skew up and down", rot: "Turn", q0: "Top left corner", q1: "Top right corner", q2: "Bottom right corner", q3: "Bottom left corner" };
    D.hitHandle = function (box, warp, mode, x, y, z) {
        const tol = 7 / z;
        return D.handles(box, warp, mode, 24 / z).find((hd) => Math.abs(hd.x - x) <= tol && Math.abs(hd.y - y) <= tol) || null;
    };
    // Changes warp (in place) as handle kind is dragged to (x, y). start: the warp when the drag began.
    D.dragHandle = function (kind, box, warp, x, y, start) {
        const [bx, by, bw, bh] = box;
        const o = Array.isArray(warp.origin) ? [bx + Number(warp.origin[0]), by + Number(warp.origin[1])] : [bx + bw / 2, by + bh / 2];
        const r = (Number(warp.rotate) || 0) * Math.PI / 180;
        const dx = x - o[0], dy = y - o[1];
        const lx = dx * Math.cos(-r) - dy * Math.sin(-r), ly = dx * Math.sin(-r) + dy * Math.cos(-r);
        const round = (v, n) => Math.round(v * n) / n;
        const fx = warp.flip === "x" || warp.flip === "xy" ? -1 : 1, fy = warp.flip === "y" || warp.flip === "xy" ? -1 : 1;
        if (kind === "rot") {
            const a = Math.atan2(dy, dx) * 180 / Math.PI + 90;
            let deg = round(((a % 360) + 540) % 360 - 180, 1);
            if (Math.abs(deg % 15) < 2) deg = Math.round(deg / 15) * 15;
            warp.rotate = deg;
        } else if (kind === "sx") warp.sx = round(Math.max(0.05, Math.abs(lx) / (bw / 2 || 1)) * Math.sign(lx * fx || 1), 100);
        else if (kind === "sy") warp.sy = round(Math.max(0.05, Math.abs(ly) / (bh / 2 || 1)) * Math.sign(ly * fy || 1), 100);
        else if (kind === "kx") {
            const hs = (bh / 2) * (Number(warp.sy) || 1) * fy;
            warp.skew = [Math.max(-80, Math.min(80, round(Math.atan(lx / -(hs || 1)) * 180 / Math.PI, 1))), (warp.skew || [0, 0])[1] || 0];
        } else if (kind === "ky") {
            const ws = (bw / 2) * (Number(warp.sx) || 1) * fx;
            warp.skew = [(warp.skew || [0, 0])[0] || 0, Math.max(-80, Math.min(80, round(Math.atan(ly / -(ws || 1)) * 180 / Math.PI, 1)))];
        } else if (kind[0] === "q") {
            const i = Number(kind[1]) * 2;
            if (!K.isQuad(warp)) warp.quad = [].concat(...K.corners(box, start || warp)).map((v) => Math.round(v));
            warp.quad[i] = Math.round(x); warp.quad[i + 1] = Math.round(y);
        }
        return warp;
    };
    // Four free corners begun from where the warp now draws the box.
    D.startQuad = function (box, warp) {
        warp.quad = [].concat(...K.corners(box, warp)).map((v) => Math.round(v));
        return warp;
    };

    // ── layers ──────────────────────────────────────────────────────────────────
    // Draws a stack of layers (bottom first) onto ctx: drawLayer(ctx, layer) draws a layer's content. A layer not
    // visible is left out; its opacity, blend, offset and warp apply to all it holds; a group is drawn on its own
    // and then blended as one.
    D.layers = function (ctx, layers, W, H, drawLayer) {
        for (const l of layers) {
            if (l.visible === false) continue;
            ctx.save();
            ctx.globalAlpha *= l.opacity === "" || l.opacity == null ? 1 : Math.max(0, Math.min(1, Number(l.opacity)));
            ctx.globalCompositeOperation = K.BLEND_CANVAS[l.blend] || "source-over";
            if (l.group) {
                const off = document.createElement("canvas");
                off.width = ctx.canvas.width; off.height = ctx.canvas.height;
                const o = off.getContext("2d");
                o.setTransform(ctx.getTransform());
                shift(o, l, W, H);
                D.layers(o, l.layers || [], W, H, drawLayer);
                ctx.save(); ctx.setTransform(1, 0, 0, 1, 0, 0); ctx.drawImage(off, 0, 0); ctx.restore();
            } else {
                shift(ctx, l, W, H);
                drawLayer(ctx, l);
            }
            ctx.restore();
        }
    };
    function shift(ctx, l, W, H) {
        const off = Array.isArray(l.offset) ? l.offset : [0, 0];
        if (Number(off[0]) || Number(off[1])) ctx.translate(Number(off[0]) || 0, Number(off[1]) || 0);
        if (K.hasWarp(l.warp) && !K.isQuad(l.warp)) { const m = K.warpMatrix([0, 0, W, H], l.warp); ctx.transform(m[0], m[1], m[2], m[3], m[4], m[5]); }
    }

    // ── the sprite-frame picker ─────────────────────────────────────────────────
    // A strip of a sprite sheet's frames; a click on one calls onPick(frame) (frames count from 1). Empty when the
    // name is not a sprite sheet.
    D.framePicker = function (name, current, onPick) {
        const { h } = root.NeoForms;
        const A = root.NeoApp;
        const sprite = A.project && A.project.game.sprites.find((x) => x.name === name);
        const wrap = h("div.frame-picker");
        if (!sprite) return wrap;
        const fill = () => {
            wrap.textContent = "";
            const img = A.image(sprite.picture, fill);
            if (!img) { wrap.append(h("span.hint", { text: sprite.picture ? "loading " + sprite.picture + "..." : "the sprite sheet has no picture" })); return; }
            const n = K.frameCount(sprite, img.naturalWidth, img.naturalHeight);
            for (let f = 1; f <= n; f++) {
                const c = h("canvas.frame" + (Number(current) === f || (!current && f === 1) ? ".on" : ""), { width: 48, height: 48, title: "Frame " + f });
                const src = K.frameRect(sprite, f, img.naturalWidth, img.naturalHeight);
                const k = Math.min(48 / src[2], 48 / src[3]);
                const ctx = c.getContext("2d");
                ctx.imageSmoothingEnabled = false;
                ctx.drawImage(img, src[0], src[1], src[2], src[3], (48 - src[2] * k) / 2, (48 - src[3] * k) / 2, src[2] * k, src[3] * k);
                c.addEventListener("click", () => { current = f; onPick(f); fill(); });
                wrap.append(c);
            }
        };
        fill();
        return wrap;
    };

    // A form for a warp held in holder[key] (made when first set): scale, turn, skew, flip, alpha, corners and
    // part of the picture. onChange() after each change.
    D.warpForm = function (holder, key, onChange) {
        const { h, form } = root.NeoForms;
        const w = () => holder[key] || (holder[key] = {});
        const num = (get, set, title, width) => {
            const b = h("input", { type: "number", step: "any", title, value: get() == null ? "" : get(), style: "width:" + (width || 64) + "px;flex:0 0 " + (width || 64) + "px" });
            b.addEventListener("input", () => { set(b.value === "" ? undefined : Number(b.value)); clean(); onChange(); root.NeoApp.changed(); });
            return b;
        };
        const clean = () => { if (holder[key] && !K.hasWarp(holder[key])) holder[key] = null; };
        const cur = holder[key] || {};
        const listBox = (k, n, ph) => {
            const b = h("input", { type: "text", value: Array.isArray(cur[k]) ? cur[k].join(", ") : "", placeholder: ph });
            b.addEventListener("change", () => {
                const xs = b.value.split(/[ ,]+/).filter(Boolean).map(Number);
                w()[k] = xs.length === n && xs.every(Number.isFinite) ? xs : undefined;
                clean(); onChange(); root.NeoApp.changed();
            });
            return b;
        };
        const flip = h("select", null, h("option", { value: "", text: "no flip" }), ...K.FLIPS.map(([v, l]) => h("option", { value: v, text: l })));
        flip.value = cur.flip || "";
        flip.addEventListener("change", () => { w().flip = flip.value || undefined; clean(); onChange(); root.NeoApp.changed(); });
        const skew = () => (w().skew = Array.isArray(w().skew) ? w().skew : [0, 0]);
        return form([
            ["Scale", h("div.row", null, "across", num(() => cur.sx, (v) => { w().sx = v; }, "1: as drawn; 0.5: half as wide; negative: mirrored"),
                "up/down", num(() => cur.sy, (v) => { w().sy = v; }, "1: as drawn"))],
            ["Turn", h("div.row", null, num(() => cur.rotate, (v) => { w().rotate = v; }, "degrees, clockwise"), "degrees", flip)],
            ["Skew", h("div.row", null, "across", num(() => (cur.skew || [])[0], (v) => { skew()[0] = v || 0; }, "degrees"), "up/down", num(() => (cur.skew || [])[1], (v) => { skew()[1] = v || 0; }, "degrees"))],
            ["Opacity", num(() => cur.alpha, (v) => { w().alpha = v; }, "0 to 1")],
            ["Corners", listBox("quad", 8, "free corners: x y of top left, top right, bottom right, bottom left")],
            ["Part of picture", listBox("src", 4, "x, y, width, height in the picture (optional)")],
            [null, h("button.small", { text: "Clear warp", onclick: () => { holder[key] = null; onChange(true); root.NeoApp.changed(); } })],
        ]);
    };

    root.NeoDraw = D;
})(typeof self !== "undefined" ? self : globalThis);
