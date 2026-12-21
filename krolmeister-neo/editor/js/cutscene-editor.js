// Part of the Krolmeister Project (2019-2026).
// The cutscene editor: a timeline of tracks (their keys dragged along it, snapped, zoomed, scrubbed), the stage above
// it drawn at the playhead the way the player draws it (the scene or a backdrop under it, pictures, shapes and text,
// the camera, fades, the letterbox bars and the caption), motion paths edited on the stage, each key's easing as a
// curve, the cutscene played from any point here or in the real player (the authoring link), and its checks beside
// it. The data and the numbers are js/cutscenes.js.
(function (root) {
    "use strict";
    // (The pointer kept by the element while it drags; a pointer the browser no longer knows is let be.)
    const capture = (el, e) => { try { el.setPointerCapture(e.pointerId); } catch (err) { /* dragged without it */ } };
    const F = root.NeoFormat, C = root.NeoCutscenes, D = root.NeoDraw, K = root.NeoKit;
    const { h, text, choice, check, form, condition, steps } = root.NeoForms;
    const A = () => root.NeoApp;
    const P = root.NeoPanels;
    const col = (token, fallback) => (root.NeoTheme ? root.NeoTheme.color(token, fallback) : fallback);
    const changed = () => A().changed();

    const ROW = 30, RULER = 24, HEAD_W = 190, PAD = 12;
    const SNAPS = [["0", "no snapping"], ["50", "50 ms"], ["100", "100 ms"], ["250", "250 ms"], ["500", "half seconds"], ["1000", "seconds"], ["keys", "to keys and the playhead"]];
    const ADDABLE = ["picture", "shape", "text", "film", "place", "camera", "view", "fade", "caption", "sound", "music", "layer", "flags", "steps", "wait"];
    const KIND_COLOR = { picture: "--cv-part", shape: "--cv-part", text: "--cv-part", film: "--cv-part", place: "--cv-spot", camera: "--cv-guide",
        fade: "--cv-guide", view: "--cv-guide", caption: "--cv-label-on", sound: "--cv-key", music: "--cv-key", layer: "--cv-spot", flags: "--cv-hidden", steps: "--cv-hidden", wait: "--cv-mark" };

    function rgb(c, fallback) {
        if (Array.isArray(c)) return c;
        if (typeof c === "string" && /^#[0-9a-f]{6}/i.test(c)) return [parseInt(c.slice(1, 3), 16), parseInt(c.slice(3, 5), 16), parseInt(c.slice(5, 7), 16), c.length >= 9 ? parseInt(c.slice(7, 9), 16) / 255 : 1];
        return F.PALETTE[c] || F.PALETTE[fallback] || F.PALETTE.stone;
    }
    const css = (c, a) => { const k = rgb(c, "stone"); return "rgba(" + k[0] + "," + k[1] + "," + k[2] + "," + (a == null ? (k[3] == null ? 1 : k[3]) : a) + ")"; };
    const shade = (c, f) => rgb(c, "stone").slice(0, 3).map((v) => Math.max(0, Math.min(255, Math.round(v * f))));
    const msText = (ms) => (Math.round(ms) / 1000).toFixed(2) + " s";
    const theme = () => (root.NeoLook ? root.NeoLook.resolve(A().project.game.theme) : root.NeoTheme.SCHEMES.dark);
    function wrapText(ctx, s, width) {
        const out = [];
        for (const para of String(s).split("\n")) {
            let line = "";
            for (const word of para.split(" ")) {
                const t = line ? line + " " + word : word;
                if (ctx.measureText(t).width > width && line) { out.push(line); line = word; } else line = t;
            }
            out.push(line);
        }
        return out;
    }
    // A sprite's frame at a time of its own, as the runtime's R.sprite_frame.
    function spriteFrame(sp, frame, ms) {
        const n = Math.max(1, Number(sp.frames) || 1);
        if (typeof frame === "number" && Number.isFinite(frame)) return Math.max(1, Math.min(n, Math.floor(frame)));
        const k = Math.floor(ms / Math.max(1, Number(sp.ms) || 100));
        if (sp.loop === false) return Math.min(n, k + 1);
        return (k % n) + 1;
    }

    // ── the page ──────────────────────────────────────────────────────────────
    function CutsceneEditor(cut) {
        this.cut = cut;
        this.t = 0;
        this.sel = null;              // { track } or { track, key }
        this.keys = new Set();        // the keys picked
        this.pxPerSec = 160;
        this.scroll = 0;              // ms at the timeline's left edge
        this.snap = "100";
        this.view = "camera";         // "camera" (as the player shows it) or "stage" (the whole stage, the camera's frame on it)
        this.playing = false;
        // (Shown over the scene it plays on entering, else the scene of a step that plays it, else the start scene.)
        let from = "";
        F.walk(A().project, (st, w) => { if (!from && w && w.kind === "scene" && st.some((x) => x.kind === "cutscene" && x.cutscene === cut.id)) from = w.id; });
        this.over = cut.enter || from || A().project.game.start.scene || (A().project.scenes[0] && A().project.scenes[0].id) || "";
        this.el = h("div.cut-page", { tabindex: "0" });
        this.fill = true;
        this.build();
        this.onResize = () => this.layout();
        window.addEventListener("resize", this.onResize);
        setTimeout(() => this.layout(), 0);
    }
    CutsceneEditor.prototype.dispose = function () {
        this.playing = false;
        window.removeEventListener("resize", this.onResize);
    };
    CutsceneEditor.prototype.area = function () { const g = A().project.game; return [Number(g.scene[0]) || 1280, Number(g.scene[1]) || 720]; };
    CutsceneEditor.prototype.sizeOf = function (name) {
        const sp = A().project.game.sprites.find((x) => x.name === name);
        if (sp) return [Number(sp.frame_w) || 1, Number(sp.frame_h) || 1];
        const img = A().image(name, () => this.drawStage());
        return img ? [img.naturalWidth, img.naturalHeight] : null;
    };
    CutsceneEditor.prototype.length = function () { return Math.max(1000, C.length(this.cut)); };

    CutsceneEditor.prototype.build = function () {
        const cut = this.cut;
        this.timeLabel = h("span.cut-time.mono");
        this.playBtn = h("button.small", { text: "▶", title: "Play from the playhead (Space)", onclick: () => this.togglePlay() });
        const addSel = h("select", { title: "Add a track" }, h("option", { value: "", text: "+ track" }), ...ADDABLE.map((k) => h("option", { value: k, text: C.KINDS[k].label })));
        addSel.addEventListener("change", () => { if (addSel.value) this.addTrack(addSel.value); addSel.value = ""; });
        const snapSel = h("select", { title: "Snapping" }, ...SNAPS.map(([v, l]) => h("option", { value: v, text: l })));
        snapSel.value = this.snap;
        snapSel.addEventListener("change", () => { this.snap = snapSel.value; });
        const zoom = h("input", { type: "range", min: "20", max: "1200", value: String(this.pxPerSec), title: "Zoom the timeline (Ctrl and the wheel)" });
        zoom.addEventListener("input", () => { this.pxPerSec = Number(zoom.value); this.drawLanes(); });
        this.zoomInput = zoom;
        const viewSel = h("select", { title: "What the stage shows" }, h("option", { value: "camera", text: "As the player sees it" }), h("option", { value: "stage", text: "The whole stage, the camera's frame on it" }));
        viewSel.addEventListener("change", () => { this.view = viewSel.value; this.drawStage(); });
        const overSel = h("select", { title: "The scene the preview is drawn over" }, ...A().project.scenes.map((s) => h("option", { value: s.id, text: "over " + (s.title || s.id) })));
        overSel.value = this.over;
        overSel.addEventListener("change", () => { this.over = overSel.value; this.drawStage(); });
        const top = h("div.cut-top", null,
            h("strong", { text: cut.title || cut.id }), h("span.hint", { text: cut.id }),
            h("button.small", { text: "⏮", title: "To the start (Home)", onclick: () => this.seek(0) }),
            this.playBtn, this.timeLabel,
            h("button.small", { text: "Play in the player", title: "Plays the cutscene from the playhead in the authoring player (the authoring link)", onclick: () => this.playInPlayer() }),
            h("span.grow"),
            addSel, h("label.row.hint", null, "Snap", snapSel), h("label.row.hint", null, "Zoom", zoom), viewSel, cut.under === "scene" ? overSel : null,
            h("button.small", { text: "Settings", title: "The cutscene's own settings", onclick: () => { this.sel = null; this.keys.clear(); this.renderSide(); this.drawLanes(); } }));
        this.stage = h("canvas.cut-stage", { tabindex: "-1" });
        this.stageWrap = h("div.cut-stage-wrap", null, this.stage);
        this.side = h("div.cut-side");
        this.ruler = h("canvas.cut-ruler");
        this.lanes = h("canvas.cut-lanes");
        this.heads = h("div.cut-heads");
        this.problemsBox = h("div.cut-problems");
        const timeline = h("div.cut-timeline", null,
            h("div.cut-ruler-row", null, h("div.cut-corner", { style: "width:" + HEAD_W + "px" }, this.problemsCount = h("span.hint")), this.ruler),
            h("div.cut-scroll", null, h("div.cut-rows", null, this.heads, this.lanes)));
        this.el.append(top, h("div.cut-middle", null, this.stageWrap, this.side), timeline);
        this.bindLanes();
        this.bindStage();
        this.el.addEventListener("keydown", (e) => this.onKey(e));
        this.renderHeads();
        this.renderSide();
    };
    CutsceneEditor.prototype.layout = function () {
        const [aw, ah] = this.area();
        this.stage.width = aw; this.stage.height = ah;
        const w = Math.max(200, this.lanes.parentElement.clientWidth - HEAD_W);
        this.laneW = w;
        this.ruler.width = w; this.ruler.height = RULER;
        this.lanes.width = w; this.lanes.height = Math.max(ROW, this.cut.tracks.length * ROW + 8);
        this.lanes.style.width = w + "px"; this.ruler.style.width = w + "px";
        this.drawAll();
    };
    CutsceneEditor.prototype.drawAll = function () { this.drawStage(); this.drawLanes(); this.timeLabel.textContent = msText(this.t) + " / " + msText(C.length(this.cut)); };

    // ── tracks and keys ───────────────────────────────────────────────────────
    CutsceneEditor.prototype.addTrack = function (kind) {
        const cut = this.cut;
        const id = F.freshId(cut.tracks.map((t) => t.id), kind);
        const tr = C.newTrack(kind, id);
        const [aw, ah] = this.area();
        if (kind === "picture" || kind === "film") { tr.x = Math.round(aw / 2 - 100); tr.y = Math.round(ah / 2 - 100); }
        if (kind === "shape") { tr.x = Math.round(aw / 2 - 60); tr.y = Math.round(ah / 2 - 60); }
        if (kind === "text") { tr.x = Math.round(aw / 2 - 300); tr.y = Math.round(ah / 3); tr.text = "Title"; }
        if (kind === "camera" && cut.tracks.some((t) => t.kind === "camera")) { A().toast("A cutscene has one camera track."); return; }
        if (kind === "camera") cut.tracks.unshift(tr); else cut.tracks.push(tr);
        const key = C.newKey(this.t);
        if (kind === "caption") key.text = "";
        if (kind === "flags") key.set = [];
        if (kind === "steps") key.steps = [];
        if (kind === "fade") { key.opacity = 1; tr.keys.push(key); const k2 = C.newKey(this.t + 800); k2.opacity = 0; k2.ease = "out"; tr.keys.push(k2); }
        else tr.keys.push(key);
        this.sel = { track: tr, key };
        this.keys = new Set([key]);
        changed();
        this.renderHeads(); this.layout(); this.renderSide();
    };
    CutsceneEditor.prototype.addKeyAt = function (tr, at) {
        at = Math.max(0, Math.round(at));
        const key = C.newKey(at);
        // (A new key on a moving track holds the values the track has there, so nothing jumps.)
        if (C.isElement(tr.kind)) { const e = C.element(tr, at); if (e) { key.x = round(e.x); key.y = round(e.y); key.opacity = round(e.opacity); } else { key.x = Number(tr.x) || 0; key.y = Number(tr.y) || 0; } }
        if (tr.kind === "camera") { const cam = C.camera(this.cut, at, this.area(), (n) => this.sizeOf(n)); key.x = round(cam.cx); key.y = round(cam.cy); key.zoom = round(cam.zoom); }
        if (tr.kind === "place") { const [x, y] = C.position(tr, at, 0, 0); key.x = round(x); key.y = round(y); }
        if (tr.kind === "fade") key.opacity = round(C.value(tr, "opacity", at, 0) || 0);
        if (tr.kind === "view") { const v = C.view(tr, at, C.startView(this.overScene()) || { yaw: 0, pitch: 0, fov: 75 }, 75) || C.startView(this.overScene()) || { yaw: 0, pitch: 0 }; key.yaw = round(v.yaw); key.pitch = round(v.pitch); }
        if (tr.kind === "caption") key.text = "";
        if (tr.kind === "flags") key.set = [];
        if (tr.kind === "steps") key.steps = [];
        tr.keys.push(key);
        this.sel = { track: tr, key };
        this.keys = new Set([key]);
        changed();
        this.drawAll(); this.renderSide();
        return key;
    };
    const round = (v) => (typeof v === "number" ? Math.round(v * 100) / 100 : v);
    CutsceneEditor.prototype.removeKeys = function () {
        if (!this.keys.size) return;
        for (const tr of this.cut.tracks) tr.keys = tr.keys.filter((k) => !this.keys.has(k));
        this.keys.clear();
        if (this.sel) this.sel = { track: this.sel.track };
        changed();
        this.drawAll(); this.renderSide();
    };
    CutsceneEditor.prototype.trackOf = function (key) { return this.cut.tracks.find((t) => t.keys.includes(key)) || null; };

    // ── the track headers ─────────────────────────────────────────────────────
    CutsceneEditor.prototype.renderHeads = function () {
        const cut = this.cut;
        this.heads.textContent = "";
        this.heads.style.width = HEAD_W + "px";
        cut.tracks.forEach((tr, i) => {
            const on = this.sel && this.sel.track === tr;
            const row = h("div.cut-head" + (on ? ".selected" : ""), { style: "height:" + ROW + "px", title: C.KINDS[tr.kind] ? C.KINDS[tr.kind].label : tr.kind },
                h("span.cut-swatch", { style: "background:" + col(KIND_COLOR[tr.kind] || "--cv-part", "#9fd3ff") }),
                h("span.grow.cut-name", { text: tr.id }), h("span.hint", { text: (C.KINDS[tr.kind] || {}).label || tr.kind }),
                h("button.small", { text: "↑", title: "Up (drawn under)", disabled: i === 0, onclick: (e) => { e.stopPropagation(); [cut.tracks[i - 1], cut.tracks[i]] = [cut.tracks[i], cut.tracks[i - 1]]; changed(); this.renderHeads(); this.drawAll(); } }),
                h("button.small.danger", { text: "✕", title: "Remove the track", onclick: (e) => { e.stopPropagation(); if (!confirm("Remove the track " + tr.id + " and its keys?")) return; cut.tracks.splice(i, 1); this.sel = null; this.keys.clear(); changed(); this.renderHeads(); this.layout(); this.renderSide(); } }));
            row.addEventListener("click", () => { this.sel = { track: tr }; this.keys.clear(); this.renderHeads(); this.renderSide(); this.drawAll(); });
            this.heads.append(row);
        });
        if (!cut.tracks.length) this.heads.append(h("div.hint", { style: "padding:6px", text: "No tracks yet: + track adds one." }));
    };

    // ── the timeline ──────────────────────────────────────────────────────────
    CutsceneEditor.prototype.xOf = function (ms) { return PAD + (ms - this.scroll) * this.pxPerSec / 1000; };
    CutsceneEditor.prototype.msOf = function (x) { return this.scroll + (x - PAD) * 1000 / this.pxPerSec; };
    CutsceneEditor.prototype.snapTime = function (ms, moving) {
        ms = Math.max(0, ms);
        if (this.snap === "0") return Math.round(ms);
        const near = 8 * 1000 / this.pxPerSec;
        if (Math.abs(ms - this.t) < near * 0.75) return Math.round(this.t);
        if (this.snap === "keys") {
            let best = null;
            for (const tr of this.cut.tracks) for (const k of tr.keys) {
                if (moving && moving.has(k)) continue;
                const d = Math.abs((Number(k.at) || 0) - ms);
                if (d < near && (best == null || d < Math.abs(best - ms))) best = Number(k.at) || 0;
            }
            return best == null ? Math.round(ms) : best;
        }
        const step = Number(this.snap) || 1;
        return Math.round(ms / step) * step;
    };
    CutsceneEditor.prototype.drawLanes = function () {
        if (!this.laneW) return;
        const cut = this.cut;
        const len = C.length(cut);
        const W = this.laneW;
        // (The ruler: seconds, and finer marks as the zoom allows.)
        const r = this.ruler.getContext("2d");
        r.clearRect(0, 0, W, RULER);
        r.fillStyle = col("--surface", "#fff"); r.fillRect(0, 0, W, RULER);
        const steps = [50, 100, 250, 500, 1000, 2000, 5000, 10000];
        const minor = steps.find((s) => s * this.pxPerSec / 1000 >= 12) || 10000;
        const major = steps.find((s) => s >= minor * 5) || minor * 5;
        r.font = "11px system-ui, sans-serif"; r.textBaseline = "top";
        for (let ms = Math.floor(this.scroll / minor) * minor; this.xOf(ms) < W; ms += minor) {
            if (ms < 0) continue;
            const x = Math.round(this.xOf(ms)) + 0.5;
            const big = ms % major === 0;
            r.strokeStyle = col("--line", "#ccc"); r.beginPath(); r.moveTo(x, big ? 10 : 16); r.lineTo(x, RULER); r.stroke();
            if (big) { r.fillStyle = col("--muted", "#666"); r.fillText(msText(ms), x + 3, 2); }
        }
        const endX = this.xOf(len);
        r.fillStyle = col("--mark", "#f2c94c"); r.fillRect(endX - 1, 0, 2, RULER);
        // (The lanes.)
        const c = this.lanes.getContext("2d");
        const H = this.lanes.height;
        c.clearRect(0, 0, W, H);
        cut.tracks.forEach((tr, i) => {
            const y = i * ROW;
            c.fillStyle = this.sel && this.sel.track === tr ? col("--selected", "#dbe6f6") : (i % 2 ? col("--raised", "#eee") : col("--surface", "#fff"));
            c.fillRect(0, y, W, ROW);
            const keys = C.sortedKeys(tr);
            const color = col(KIND_COLOR[tr.kind] || "--cv-part", "#9fd3ff");
            // (Between the keys of a moving track, a line: dashed where the value cuts at the key.)
            if (C.isMoving(tr.kind)) {
                for (let j = 1; j < keys.length; j++) {
                    const x0 = this.xOf(Number(keys[j - 1].at) || 0), x1 = this.xOf(Number(keys[j].at) || 0);
                    c.strokeStyle = color; c.lineWidth = 2; c.setLineDash(keys[j].ease === "cut" ? [4, 4] : []);
                    c.beginPath(); c.moveTo(x0, y + ROW / 2); c.lineTo(x1, y + ROW / 2); c.stroke(); c.setLineDash([]);
                }
            }
            for (const k of keys) {
                const x = this.xOf(Number(k.at) || 0);
                const span = C.keySpan(tr, k);
                const picked = this.keys.has(k);
                if (span > 0) {
                    const x1 = this.xOf((Number(k.at) || 0) + span);
                    c.fillStyle = color; c.globalAlpha = 0.45; c.fillRect(x, y + 6, Math.max(3, x1 - x), ROW - 12); c.globalAlpha = 1;
                    c.strokeStyle = picked ? col("--cv-mark", "#ffd75e") : color; c.lineWidth = picked ? 2 : 1; c.strokeRect(x + 0.5, y + 6.5, Math.max(3, x1 - x) - 1, ROW - 13);
                    const label = tr.kind === "caption" ? (k.text || k.line || "") : (k.sound || k.music || k.does || "");
                    if (label && x1 - x > 30) { c.save(); c.beginPath(); c.rect(x + 3, y, x1 - x - 6, ROW); c.clip(); c.fillStyle = col("--text", "#222"); c.font = "11px system-ui, sans-serif"; c.textBaseline = "middle"; c.fillText(label, x + 6, y + ROW / 2); c.restore(); }
                }
                c.fillStyle = picked ? col("--cv-mark", "#ffd75e") : color;
                c.strokeStyle = col("--text", "#222"); c.lineWidth = 1;
                c.beginPath();
                if (C.isMoving(tr.kind)) { c.moveTo(x, y + 7); c.lineTo(x + 7, y + ROW / 2); c.lineTo(x, y + ROW - 7); c.lineTo(x - 7, y + ROW / 2); c.closePath(); }
                else c.arc(x, y + ROW / 2, 6, 0, Math.PI * 2);
                c.fill(); c.stroke();
            }
        });
        // (Beyond the end, shaded; the playhead over all.)
        c.fillStyle = "rgba(0,0,0,.08)"; c.fillRect(endX, 0, Math.max(0, W - endX), H);
        const px = this.xOf(this.t);
        c.fillStyle = col("--accent", "#3a6bb0"); c.fillRect(px - 1, 0, 2, H);
        r.fillStyle = col("--accent", "#3a6bb0"); r.beginPath(); r.moveTo(px - 6, 0); r.lineTo(px + 6, 0); r.lineTo(px, 10); r.closePath(); r.fill(); r.fillRect(px - 1, 0, 2, RULER);
        this.timeLabel.textContent = msText(this.t) + " / " + msText(len);
    };
    CutsceneEditor.prototype.keyAt = function (x, y) {
        const i = Math.floor(y / ROW);
        const tr = this.cut.tracks[i];
        if (!tr) return { track: null };
        let best = null, bd = 9;
        for (const k of tr.keys) { const d = Math.abs(this.xOf(Number(k.at) || 0) - x); if (d < bd) { bd = d; best = k; } }
        if (!best) for (const k of tr.keys) { const span = C.keySpan(tr, k); if (span > 0 && x >= this.xOf(Number(k.at) || 0) && x <= this.xOf((Number(k.at) || 0) + span)) best = k; }
        return { track: tr, key: best };
    };
    CutsceneEditor.prototype.bindLanes = function () {
        const pos = (e, el) => { const b = el.getBoundingClientRect(); return [(e.clientX - b.left) * el.width / b.width, (e.clientY - b.top) * el.height / b.height]; };
        const scrub = (e) => { const [x] = pos(e, this.ruler); this.seek(this.snapTime(this.msOf(x))); };
        this.ruler.addEventListener("pointerdown", (e) => {
            capture(this.ruler, e);
            scrub(e);
            const move = (ev) => scrub(ev);
            const up = () => { this.ruler.removeEventListener("pointermove", move); this.ruler.removeEventListener("pointerup", up); };
            this.ruler.addEventListener("pointermove", move); this.ruler.addEventListener("pointerup", up);
        });
        this.lanes.addEventListener("pointerdown", (e) => {
            this.el.focus({ preventScroll: true });
            const [x, y] = pos(e, this.lanes);
            const hit = this.keyAt(x, y);
            if (!hit.track) return;
            if (!hit.key) {
                this.sel = { track: hit.track };
                if (!e.shiftKey) this.keys.clear();
                this.seek(this.snapTime(this.msOf(x)));
                this.renderHeads(); this.renderSide();
                return;
            }
            if (e.shiftKey) { if (this.keys.has(hit.key)) this.keys.delete(hit.key); else this.keys.add(hit.key); }
            else if (!this.keys.has(hit.key)) this.keys = new Set([hit.key]);
            this.sel = { track: hit.track, key: hit.key };
            this.renderHeads(); this.renderSide(); this.drawAll();
            const start = new Map([...this.keys].map((k) => [k, Number(k.at) || 0]));
            const x0 = x;
            let moved = false;
            capture(this.lanes, e);
            const move = (ev) => {
                const [mx] = pos(ev, this.lanes);
                const dt = (mx - x0) * 1000 / this.pxPerSec;
                if (!moved && Math.abs(mx - x0) < 3) return;
                moved = true;
                const lead = this.snapTime(start.get(hit.key) + dt, this.keys) - start.get(hit.key);
                for (const [k, at] of start) k.at = Math.max(0, Math.round(at + lead));
                this.drawAll();
            };
            const up = () => {
                this.lanes.removeEventListener("pointermove", move); this.lanes.removeEventListener("pointerup", up);
                if (moved) { changed(); this.renderSide(); }
            };
            this.lanes.addEventListener("pointermove", move); this.lanes.addEventListener("pointerup", up);
        });
        this.lanes.addEventListener("dblclick", (e) => {
            const [x, y] = pos(e, this.lanes);
            const hit = this.keyAt(x, y);
            if (hit.track && !hit.key) this.addKeyAt(hit.track, this.snapTime(this.msOf(x)));
        });
        const wheel = (e) => {
            if (e.ctrlKey || e.metaKey) {
                e.preventDefault();
                const [x] = pos(e, e.currentTarget);
                const at = this.msOf(x);
                this.pxPerSec = Math.max(20, Math.min(1200, this.pxPerSec * (e.deltaY < 0 ? 1.15 : 1 / 1.15)));
                this.scroll = Math.max(0, at - (x - PAD) * 1000 / this.pxPerSec);
                this.zoomInput.value = String(Math.round(this.pxPerSec));
                this.drawLanes();
            } else if (e.shiftKey || Math.abs(e.deltaX) > Math.abs(e.deltaY)) {
                e.preventDefault();
                this.scroll = Math.max(0, this.scroll + (e.deltaX || e.deltaY) * 1000 / this.pxPerSec);
                this.drawLanes();
            }
        };
        this.lanes.addEventListener("wheel", wheel, { passive: false });
        this.ruler.addEventListener("wheel", wheel, { passive: false });
    };
    CutsceneEditor.prototype.onKey = function (e) {
        if (/^(INPUT|TEXTAREA|SELECT)$/.test(e.target.tagName)) return;
        const keys = [].concat(...this.cut.tracks.map((t) => t.keys.map((k) => Number(k.at) || 0))).sort((a, b) => a - b);
        if (e.key === " ") { e.preventDefault(); this.togglePlay(); }
        else if (e.key === "Delete" || e.key === "Backspace") { e.preventDefault(); this.removeKeys(); }
        else if (e.key === "Home") this.seek(0);
        else if (e.key === "End") this.seek(C.length(this.cut));
        else if (e.key === "ArrowLeft") { e.preventDefault(); this.seek(e.shiftKey ? (keys.filter((t) => t < this.t).pop() || 0) : this.t - 1000 / 30); }
        else if (e.key === "ArrowRight") { e.preventDefault(); this.seek(e.shiftKey ? (keys.find((t) => t > this.t) == null ? this.t : keys.find((t) => t > this.t)) : this.t + 1000 / 30); }
        else if ((e.key === "k" || e.key === "K") && this.sel) this.addKeyAt(this.sel.track, this.t);
    };
    CutsceneEditor.prototype.seek = function (ms) {
        this.t = Math.max(0, Math.round(ms));
        const W = this.laneW || 600;
        if (this.xOf(this.t) > W - 20) this.scroll = this.t - (W - 80) * 1000 / this.pxPerSec;
        if (this.xOf(this.t) < PAD) this.scroll = Math.max(0, this.t - 200);
        this.drawAll();
    };
    CutsceneEditor.prototype.togglePlay = function () {
        if (this.playing) { this.playing = false; this.playBtn.textContent = ""; this.playBtn.append(root.NeoTheme.icon("play")); return; }
        if (this.t >= C.length(this.cut)) this.t = 0;
        this.playing = true;
        this.playBtn.textContent = "❚❚";
        let last = performance.now();
        const step = (now) => {
            if (!this.playing || !this.el.isConnected) { this.playing = false; return; }
            this.t += now - last;
            last = now;
            if (this.t >= C.length(this.cut)) { this.t = C.length(this.cut); this.playing = false; this.playBtn.textContent = ""; this.playBtn.append(root.NeoTheme.icon("play")); }
            this.seek(this.t);
            if (this.playing) requestAnimationFrame(step);
        };
        requestAnimationFrame(step);
    };

    // ── in the real player ────────────────────────────────────────────────────
    CutsceneEditor.prototype.playInPlayer = function () {
        const I = root.NeoInspector;
        const code = "neo.cutscene.play(" + F.luaString(this.cut.id) + ", { at = " + Math.round(this.t) + " })";
        const send = () => I.ui.session.request({ cmd: "eval", code }).then((r) => A().toast(r.ok ? "Playing " + this.cut.id + " from " + msText(this.t) + " in the player." : "The player said: " + (r.error || "no"), 4000));
        if (I && I.ui.connected && I.ui.session) return send();
        if (!I) return A().toast("The authoring link is not in this editor.");
        A().play();
        let tries = 0;
        const wait = () => {
            if (I.ui.connected && I.ui.session && I.ui.session.hello) return send();
            if (++tries < 80) setTimeout(wait, 250); else A().toast("The authoring player did not answer: open it with Play first.", 6000);
        };
        setTimeout(wait, 500);
    };

    // ── the stage ─────────────────────────────────────────────────────────────
    // The transform from stage points to the canvas: the camera's (as the player shows it) or the whole stage fitted.
    CutsceneEditor.prototype.transform = function () {
        const [aw, ah] = this.area();
        const cam = C.camera(this.cut, this.t, [aw, ah], (n) => this.sizeOf(n));
        if (this.view === "stage") {
            const [sw, sh] = cam.stage;
            const s = Math.min(aw / sw, ah / sh);
            return { s, ox: (aw - sw * s) / 2, oy: (ah - sh * s) / 2, cam };
        }
        return { s: cam.s, ox: aw / 2 - cam.cx * cam.s, oy: ah / 2 - cam.cy * cam.s, cam };
    };
    CutsceneEditor.prototype.drawStage = function () {
        const ctx = this.stage.getContext("2d");
        if (!ctx || !A().project) return;
        const cut = this.cut, [aw, ah] = this.area();
        const st = C.state(cut, this.t, [aw, ah], (n) => this.sizeOf(n), this.overScene());
        const tf = this.transform();
        ctx.setTransform(1, 0, 0, 1, 0, 0);
        ctx.fillStyle = "#000"; ctx.fillRect(0, 0, aw, ah);
        ctx.setTransform(tf.s, 0, 0, tf.s, tf.ox, tf.oy);
        const [sw, sh] = tf.cam.stage;
        if (cut.under === "scene") this.drawScene(ctx, st);
        else {
            ctx.fillStyle = css(cut.color || "black"); ctx.fillRect(0, 0, sw, sh);
            if (cut.under === "backdrop" && cut.backdrop) {
                const pic = D.resolve(cut.backdrop, null, () => this.drawStage());
                if (pic) ctx.drawImage(pic.img, pic.src[0], pic.src[1], pic.src[2], pic.src[3], 0, 0, sw, sh);
            }
        }
        for (const e of st.elements) this.drawElement(ctx, e);
        if (this.view === "stage") {
            ctx.strokeStyle = col("--cv-guide", "#5ec8ff"); ctx.lineWidth = 2 / tf.s; ctx.setLineDash([8 / tf.s, 5 / tf.s]);
            const vw = aw / tf.cam.s, vh = ah / tf.cam.s;
            ctx.strokeRect(tf.cam.cx - vw / 2, tf.cam.cy - vh / 2, vw, vh); ctx.setLineDash([]);
        }
        this.drawPath(ctx, tf);
        ctx.setTransform(1, 0, 0, 1, 0, 0);
        for (const f of st.fades) if (f.opacity > 0) { ctx.fillStyle = css(f.color, Math.max(0, Math.min(1, f.opacity))); ctx.fillRect(0, 0, aw, ah); }
        const bars = Number(cut.bars) || 0;
        if (bars > 0) {
            const len = C.length(cut);
            const k = Math.max(0, Math.min(1, Math.min(this.t / 400, (len - this.t) / 400)));
            const bh = Math.round(bars * C.ease("smooth", k));
            ctx.fillStyle = "#000"; ctx.fillRect(0, 0, aw, bh); ctx.fillRect(0, ah - bh, aw, bh);
        }
        this.drawCaption(ctx, st.captions[st.captions.length - 1]);
        const wait = cut.tracks.filter((t) => t.kind === "wait").map((t) => t.keys.find((k) => Math.abs((Number(k.at) || 0) - this.t) < 40)).find(Boolean);
        if (wait) { const T = theme(); ctx.fillStyle = T.veil_text; ctx.beginPath(); ctx.moveTo(aw - 48, ah - 48); ctx.lineTo(aw - 24, ah - 34); ctx.lineTo(aw - 48, ah - 20); ctx.closePath(); ctx.fill(); }
    };
    // The scene under the cutscene, as the player draws it: its picture, or its sketch (backdrop, floor, the click
    // places as shapes with their labels), with the place tracks' looks.
    CutsceneEditor.prototype.overScene = function () { return A().project.scenes.find((x) => x.id === this.over) || null; };
    // A panorama scene drawn at the view the cutscene's view track gives (else its start), as the player turns it.
    CutsceneEditor.prototype.drawPanorama = function (ctx, s, st) {
        const [aw, ah] = this.area();
        const SP = root.NeoSpace, PE = root.PanoramaEditor;
        const v = st.views.length ? st.views[st.views.length - 1] : C.startView(s);
        const color = rgb(s.color || "slate", "slate");
        const grain = 4;
        const iw = Math.round(aw / grain), ih = Math.round(ah / grain);
        const out = new ImageData(iw, ih);
        const src = SP && PE ? PE.prototype.source.call({ pano: () => s.panorama, showPicture: true, draw: () => this.drawStage() }) : null;
        // (Held within the panorama's limits, as the runtime holds a turn: its zoom range, else its own field of view.)
        const pn = s.panorama, own = Number(pn.fov) || 75;
        const zmin = pn.zoom_min !== "" && pn.zoom_min != null ? Number(pn.zoom_min) : own, zmax = pn.zoom_max !== "" && pn.zoom_max != null ? Number(pn.zoom_max) : own;
        const lim = (x, a, b) => Math.max(a, Math.min(b, x));
        const view = { yaw: v.yaw, pitch: lim(v.pitch, pn.pitch_min !== "" && pn.pitch_min != null ? Number(pn.pitch_min) : -85, pn.pitch_max !== "" && pn.pitch_max != null ? Number(pn.pitch_max) : 85),
            fov: lim(v.fov, Math.min(zmin, zmax), Math.max(zmin, zmax)), x: 0, y: 0, w: aw, h: ah };
        if (src) SP.drawPanorama(src, view, out);
        const cam = SP ? SP.camera(view) : null;
        for (let y = 0; y < ih; y++) {
            const below = cam ? SP.ray(cam, aw / 2, (y + 0.5) * grain)[1] < 0 : y > ih / 2;
            for (let x = 0; x < iw; x++) {
                const i = (y * iw + x) * 4;
                if (out.data[i + 3]) continue;
                const k = below ? 0.78 : 1;
                out.data[i] = color[0] * k; out.data[i + 1] = color[1] * k; out.data[i + 2] = color[2] * k; out.data[i + 3] = 255;
            }
        }
        const off = document.createElement("canvas");
        off.width = iw; off.height = ih;
        off.getContext("2d").putImageData(out, 0, 0);
        ctx.imageSmoothingEnabled = true;
        ctx.drawImage(off, 0, 0, aw, ah);
        ctx.fillStyle = "rgba(255,255,255,.85)"; ctx.font = "12px system-ui, sans-serif"; ctx.textBaseline = "top";
        ctx.fillText("view " + Math.round(view.yaw) + "°, " + Math.round(view.pitch) + "°, field " + Math.round(view.fov) + "°", 8, ah - 20);
    };
    CutsceneEditor.prototype.drawScene = function (ctx, st) {
        const p = A().project;
        const s = p.scenes.find((x) => x.id === this.over);
        const [aw, ah] = this.area();
        if (!s) { ctx.fillStyle = css("night"); ctx.fillRect(0, 0, aw, ah); return; }
        if (s.panorama) return this.drawPanorama(ctx, s, st);
        const f = s.facings[0] || null;
        const picPath = f ? f.picture : s.picture;
        const img = picPath ? A().image(picPath, () => this.drawStage()) : null;
        const color = rgb((f && f.color) || s.color || "slate", "slate");
        if (img) ctx.drawImage(img, 0, 0, aw, ah);
        else {
            ctx.fillStyle = css(color); ctx.fillRect(0, 0, aw, ah);
            const floorY = Math.floor(ah * 0.68);
            ctx.fillStyle = css(shade(color, 0.78)); ctx.fillRect(0, floorY, aw, ah - floorY);
        }
        const looks = new Map();
        for (const l of st.places) {
            const id = String(l.track.place || "");
            const pid = id.includes("/") ? id.split("/")[1] : id;
            if (!id.includes("/") || id.split("/")[0] === s.id) looks.set(pid, l);
        }
        for (const pl of s.places.concat(f ? f.places : [])) {
            const look = looks.get(pl.id) || {};
            if (look.hidden === true || look.hidden === "true") continue;
            const box = pl.poly && pl.poly.length >= 6 ? F.polyBox(pl.poly) : pl.rect;
            const b = [box[0] + (look.dx || 0), box[1] + (look.dy || 0), box[2], box[3]];
            ctx.save();
            if (look.opacity != null) ctx.globalAlpha = Math.max(0, Math.min(1, look.opacity));
            const picName = look.picture || pl.picture;
            const pic = picName ? D.resolve(picName, look.frame != null ? Math.floor(look.frame) : pl.frame, () => this.drawStage()) : null;
            if (pic) D.picture(ctx, pic.img, pic.src, b, pl.warp);
            else if (!img || pl.draw) {
                const kc = rgb(pl.color || F.SHAPE_COLORS[pl.kind] || "stone", "stone");
                ctx.fillStyle = css(kc, 0.9); ctx.fillRect(b[0], b[1], b[2], b[3]);
                ctx.strokeStyle = css(shade(kc, 0.5)); ctx.lineWidth = 2; ctx.strokeRect(b[0], b[1], b[2], b[3]);
                const label = pl.label || "";
                if (label) {
                    ctx.font = "bold 13px system-ui, sans-serif";
                    const w = Math.min(220, ctx.measureText(label).width + 14);
                    ctx.fillStyle = "rgba(20,22,30,.78)"; ctx.fillRect(b[0] + b[2] / 2 - w / 2, b[1] + b[3] - 20, w, 18);
                    ctx.fillStyle = "#fafafa"; ctx.textAlign = "center"; ctx.textBaseline = "middle"; ctx.fillText(label, b[0] + b[2] / 2, b[1] + b[3] - 11); ctx.textAlign = "start";
                }
            }
            ctx.restore();
        }
    };
    CutsceneEditor.prototype.elementBox = function (e) {
        let w = e.w, hh = e.h;
        if ((w == null || hh == null) && e.picture) { const sz = this.sizeOf(e.picture); if (sz) { w = w == null ? sz[0] : w; hh = hh == null ? sz[1] : hh; } }
        if (e.kind === "film" && w == null) { const st = C.camera(this.cut, this.t, this.area(), (n) => this.sizeOf(n)).stage; return [0, 0, st[0], st[1]]; }
        w = w == null ? 100 : w; hh = hh == null ? 100 : hh;
        const sw = w * e.scale, sh = hh * e.scale;
        return [e.x + (w - sw) / 2, e.y + (hh - sh) / 2, sw, sh];
    };
    CutsceneEditor.prototype.drawElement = function (ctx, e) {
        const tr = this.cut.tracks.find((t) => t.id === e.id);
        const b = this.elementBox(e);
        ctx.save();
        ctx.globalAlpha = Math.max(0, Math.min(1, e.opacity));
        const cx = b[0] + b[2] / 2, cy = b[1] + b[3] / 2;
        ctx.translate(cx, cy);
        if (e.rotate) ctx.rotate(e.rotate * Math.PI / 180);
        if (e.flip === "x" || e.flip === "xy") ctx.scale(-1, 1);
        if (e.flip === "y" || e.flip === "xy") ctx.scale(1, -1);
        ctx.translate(-cx, -cy);
        let drawn = false;
        const name = e.kind === "film" ? (e.picture || (tr && tr.film)) : e.picture;
        if ((e.kind === "picture" || e.kind === "film") && name) {
            const sp = A().project.game.sprites.find((x) => x.name === name);
            const firstAt = tr && tr.keys.length ? Number(C.sortedKeys(tr)[0].at) || 0 : 0;
            const frame = sp ? spriteFrame(sp, e.frame, this.t - firstAt) : null;
            const pic = D.resolve(name, frame, () => this.drawStage());
            if (pic) { ctx.drawImage(pic.img, pic.src[0], pic.src[1], pic.src[2], pic.src[3], b[0], b[1], b[2], b[3]); drawn = true; }
        }
        if (e.kind === "text") {
            const size = (Number(e.size) || 32) * e.scale;
            ctx.font = "bold " + size + "px Arial, sans-serif";
            ctx.fillStyle = css(e.color || "white");
            ctx.textBaseline = "middle";
            const align = Number(tr && tr.align) || 0;
            ctx.textAlign = align < 0 ? "left" : align > 0 ? "right" : "center";
            const lines = wrapText(ctx, e.text || "", b[2]);
            const lh = size * 1.2;
            lines.forEach((l, i) => ctx.fillText(l, align < 0 ? b[0] : align > 0 ? b[0] + b[2] : cx, cy - (lines.length - 1) * lh / 2 + i * lh));
            drawn = true;
        }
        if (!drawn) {
            const kc = rgb(e.color || "stone", "stone");
            ctx.fillStyle = css(kc, 0.9); ctx.fillRect(b[0], b[1], b[2], b[3]);
            ctx.strokeStyle = css(shade(kc, 0.5)); ctx.lineWidth = 2; ctx.strokeRect(b[0], b[1], b[2], b[3]);
            if (e.label || e.kind !== "shape") { ctx.fillStyle = "#fafafa"; ctx.font = "bold 13px system-ui, sans-serif"; ctx.textAlign = "center"; ctx.textBaseline = "middle"; ctx.fillText(e.label || name || e.id, cx, cy); }
        }
        ctx.restore();
        if (this.sel && this.sel.track && this.sel.track.id === e.id) {
            ctx.strokeStyle = col("--cv-mark", "#ffd75e"); ctx.lineWidth = 2 / this.transform().s; ctx.setLineDash([6, 4]);
            ctx.strokeRect(b[0], b[1], b[2], b[3]); ctx.setLineDash([]);
        }
    };
    // The caption shown, as the player draws it: the veil across the scene's foot, the speaker's name, the words.
    CutsceneEditor.prototype.drawCaption = function (ctx, cap) {
        if (!cap) return;
        const [aw, ah] = this.area();
        const T = theme();
        const p = A().project;
        const ch = p.characters.find((c) => c.id === cap.who);
        const name = cap.who === "narrator" ? "" : cap.who === "player" ? (p.game.player.name || "") : (ch ? ch.name || ch.id : cap.who);
        const color = cap.who === "player" ? (p.game.player.color || "sky") : (ch && ch.color) || "cream";
        ctx.font = T.text_body + "px Arial, sans-serif";
        const w = aw - 40;
        const lines = wrapText(ctx, cap.text || "[" + cap.line + "]", w - 24);
        const th = lines.length * (T.text_body + 3);
        const top = ah - th - 30 - (name ? 18 : 0);
        ctx.fillStyle = T.veil; ctx.fillRect(20, top, w, ah - 10 - top);
        let y = top + 8;
        ctx.textBaseline = "top";
        if (name) { ctx.font = "bold " + T.text_reply + "px Arial, sans-serif"; ctx.fillStyle = css(color); ctx.fillText(name, 32, y); y += 18; }
        ctx.font = T.text_body + "px Arial, sans-serif"; ctx.fillStyle = T.veil_text;
        lines.forEach((l, i) => ctx.fillText(l, 32, y + i * (T.text_body + 3)));
    };

    // ── paths on the stage ────────────────────────────────────────────────────
    // The selected key's motion: from where the track is at the key before, along its path, to the key; handles for
    // the key's point and the path's points.
    CutsceneEditor.prototype.pathInfo = function () {
        const sel = this.sel;
        if (!sel || !sel.key || !C.isMoving(sel.track.kind) || sel.track.kind === "fade") return null;
        const tr = sel.track, k = sel.key;
        const hasXY = (x) => x.x !== undefined && x.x !== "" || x.y !== undefined && x.y !== "";
        if (!hasXY(k)) return null;
        const keys = C.sortedKeys(tr);
        const at = Number(k.at) || 0;
        const before = keys.filter((x) => (Number(x.at) || 0) < at && hasXY(x));
        const base = tr.kind === "camera" ? C.camera(this.cut, Math.max(0, at - 1), this.area(), (n) => this.sizeOf(n)) : null;
        let x0, y0;
        if (tr.kind === "camera") [x0, y0] = before.length ? C.position(tr, Number(before[before.length - 1].at) || 0, base.stage[0] / 2, base.stage[1] / 2) : [base.stage[0] / 2, base.stage[1] / 2];
        else[x0, y0] = C.position(tr, before.length ? Number(before[before.length - 1].at) || 0 : -1, tr.kind === "place" ? 0 : Number(tr.x) || 0, tr.kind === "place" ? 0 : Number(tr.y) || 0);
        const [x1, y1] = C.position(tr, at, 0, 0);
        // (A place's path is its offset: drawn from the place's own spot.)
        let ox = 0, oy = 0;
        if (tr.kind === "place") {
            const s = A().project.scenes.find((x) => x.id === this.over);
            const id = String(tr.place || "").split("/").pop();
            const pl = s && s.places.concat(...s.facings.map((f) => f.places)).find((x) => x.id === id);
            if (pl) { const b = pl.poly && pl.poly.length >= 6 ? F.polyBox(pl.poly) : pl.rect; ox = b[0] + b[2] / 2; oy = b[1] + b[3] / 2; }
        } else if (C.isElement(tr.kind)) {
            const e = C.element(tr, at) || { w: tr.w, h: tr.h, scale: 1 };
            const bw = Number(e.w) || (this.sizeOf(e.picture || tr.picture) || [100])[0], bh = Number(e.h) || (this.sizeOf(e.picture || tr.picture) || [0, 100])[1];
            ox = bw / 2; oy = bh / 2;
        }
        return { tr, k, x0, y0, x1, y1, ox, oy, path: Array.isArray(k.path) ? k.path : [] };
    };
    CutsceneEditor.prototype.drawPath = function (ctx, tf) {
        const info = this.pathInfo();
        if (!info) return;
        const { x0, y0, x1, y1, ox, oy, path, k } = info;
        const z = tf.s;
        ctx.strokeStyle = col("--cv-guide", "#5ec8ff"); ctx.lineWidth = 2 / z;
        ctx.beginPath();
        for (let i = 0; i <= 48; i++) {
            const [px, py] = C.pathPoint(x0, y0, path, x1, y1, i / 48, k.smooth);
            if (i) ctx.lineTo(px + ox, py + oy); else ctx.moveTo(px + ox, py + oy);
        }
        ctx.stroke();
        // (Ticks at even times along it, so the easing shows as their spacing.)
        ctx.fillStyle = col("--cv-guide", "#5ec8ff");
        for (let i = 1; i < 10; i++) { const [px, py] = C.pathPoint(x0, y0, path, x1, y1, C.ease(k.ease, i / 10), k.smooth); ctx.fillRect(px + ox - 2 / z, py + oy - 2 / z, 4 / z, 4 / z); }
        for (let i = 0; i + 1 < path.length; i += 2) { ctx.beginPath(); ctx.arc(Number(path[i]) + ox, Number(path[i + 1]) + oy, 6 / z, 0, Math.PI * 2); ctx.fillStyle = col("--cv-key", "#c08cff"); ctx.fill(); }
        ctx.fillStyle = col("--cv-mark", "#ffd75e"); ctx.fillRect(x1 + ox - 6 / z, y1 + oy - 6 / z, 12 / z, 12 / z);
        ctx.strokeStyle = "#000"; ctx.lineWidth = 1 / z; ctx.strokeRect(x0 + ox - 4 / z, y0 + oy - 4 / z, 8 / z, 8 / z);
    };
    CutsceneEditor.prototype.bindStage = function () {
        const toStage = (e) => {
            const b = this.stage.getBoundingClientRect();
            const cx = (e.clientX - b.left) * this.stage.width / b.width, cy = (e.clientY - b.top) * this.stage.height / b.height;
            const tf = this.transform();
            return [(cx - tf.ox) / tf.s, (cy - tf.oy) / tf.s, tf.s];
        };
        const drag = (e, onMove) => {
            capture(this.stage, e);
            const move = (ev) => { onMove(toStage(ev)); this.drawStage(); };
            const up = () => { this.stage.removeEventListener("pointermove", move); this.stage.removeEventListener("pointerup", up); changed(); this.renderSide(); this.drawLanes(); };
            this.stage.addEventListener("pointermove", move); this.stage.addEventListener("pointerup", up);
        };
        this.stage.addEventListener("pointerdown", (e) => {
            this.el.focus({ preventScroll: true });
            const [x, y, s] = toStage(e);
            const near = 9 / s;
            const info = this.pathInfo();
            if (info) {
                const { ox, oy, k } = info;
                const path = Array.isArray(k.path) ? k.path : [];
                for (let i = 0; i + 1 < path.length; i += 2) {
                    if (Math.hypot(Number(path[i]) + ox - x, Number(path[i + 1]) + oy - y) < near) {
                        if (e.altKey || e.button === 2) { path.splice(i, 2); k.path = path.length ? path : undefined; changed(); this.drawStage(); this.renderSide(); return; }
                        return drag(e, ([mx, my]) => { path[i] = Math.round(mx - ox); path[i + 1] = Math.round(my - oy); });
                    }
                }
                if (Math.hypot(info.x1 + ox - x, info.y1 + oy - y) < near) {
                    return drag(e, ([mx, my]) => { k.x = Math.round(mx - ox); k.y = Math.round(my - oy); });
                }
            }
            // (An element under the pointer: picked, and dragged to a key at the playhead, made if there is none.)
            const st = C.state(this.cut, this.t, this.area(), (n) => this.sizeOf(n));
            for (let i = st.elements.length - 1; i >= 0; i--) {
                const el = st.elements[i];
                const b = this.elementBox(el);
                if (x >= b[0] && y >= b[1] && x < b[0] + b[2] && y < b[1] + b[3]) {
                    const tr = this.cut.tracks.find((t) => t.id === el.id);
                    let key = tr.keys.find((k) => Math.abs((Number(k.at) || 0) - this.t) < 1);
                    this.sel = { track: tr, key: key || null };
                    this.keys = key ? new Set([key]) : new Set();
                    this.renderHeads(); this.renderSide(); this.drawAll();
                    const gx = x - el.x, gy = y - el.y;
                    return drag(e, ([mx, my]) => {
                        if (!key) { key = this.addKeyAt(tr, this.t); }
                        key.x = Math.round(mx - gx); key.y = Math.round(my - gy);
                    });
                }
            }
        });
        this.stage.addEventListener("dblclick", (e) => {
            const info = this.pathInfo();
            if (!info) return;
            const [x, y, s] = toStage(e);
            const { x0, y0, x1, y1, ox, oy, k } = info;
            const path = Array.isArray(k.path) ? k.path.slice() : [];
            // (A point put on the path where it is clicked, between the points it falls between.)
            let best = -1, bd = 14 / s, seg = 0;
            const pts = [[x0, y0]];
            for (let i = 0; i + 1 < path.length; i += 2) pts.push([Number(path[i]), Number(path[i + 1])]);
            pts.push([x1, y1]);
            for (let i = 0; i <= 96; i++) {
                const [px, py] = C.pathPoint(x0, y0, path, x1, y1, i / 96, k.smooth);
                const d = Math.hypot(px + ox - x, py + oy - y);
                if (d < bd) { bd = d; best = i; }
            }
            if (best < 0) return;
            const tx = x - ox, ty = y - oy;
            let at = 0, bestD = Infinity;
            for (let j = 0; j < pts.length - 1; j++) {
                const [ax, ay] = pts[j], [bx, by] = pts[j + 1];
                const L2 = (bx - ax) ** 2 + (by - ay) ** 2 || 1;
                const u = Math.max(0, Math.min(1, ((tx - ax) * (bx - ax) + (ty - ay) * (by - ay)) / L2));
                const d = Math.hypot(ax + u * (bx - ax) - tx, ay + u * (by - ay) - ty);
                if (d < bestD) { bestD = d; at = j; }
            }
            seg = at;
            path.splice(seg * 2, 0, Math.round(tx), Math.round(ty));
            k.path = path;
            changed(); this.drawStage(); this.renderSide();
        });
        this.stage.addEventListener("contextmenu", (e) => { if (this.pathInfo()) e.preventDefault(); });
    };

    // ── the side: the cutscene's settings, a track's, a key's ─────────────────
    CutsceneEditor.prototype.renderSide = function () {
        const side = this.side;
        side.textContent = "";
        const redraw = () => this.drawAll();
        const sel = this.sel;
        if (sel && sel.key && sel.track.keys.includes(sel.key)) side.append(this.keyForm(sel.track, sel.key, redraw));
        else if (sel && this.cut.tracks.includes(sel.track)) side.append(this.trackForm(sel.track, redraw));
        else side.append(this.settingsForm(redraw));
        side.append(this.problemsBox);
        this.renderProblems();
    };
    CutsceneEditor.prototype.renderProblems = function () {
        const p = A().project;
        const list = C.problems(this.cut, { project: p, files: A().files, lineIds: null, mentioned: new Set() });
        this.problemsBox.textContent = "";
        this.problemsCount.textContent = list.length ? list.length + " to look at" : "no problems";
        if (!list.length) return;
        this.problemsBox.append(h("h3", { text: "Checks" }));
        for (const pr of list) {
            const li = h("div.notice." + (pr.level === "error" ? "danger" : pr.level === "warning" ? "warning" : "note"), { text: pr.text, style: "margin:4px 0;cursor:pointer" });
            li.addEventListener("click", () => {
                const tr = this.cut.tracks.find((t) => t.id === pr.track);
                if (!tr) return;
                const key = pr.key != null ? tr.keys[pr.key] : null;
                this.sel = { track: tr, key };
                this.keys = key ? new Set([key]) : new Set();
                if (key) this.seek(Number(key.at) || 0);
                this.renderHeads(); this.renderSide();
            });
            this.problemsBox.append(li);
        }
    };
    CutsceneEditor.prototype.settingsForm = function (redraw) {
        const cut = this.cut;
        const p = A().project;
        const stage = h("span.row", null, text(cut.stage, 0, { number: true, width: "80px", placeholder: "width", onChange: redraw }), "×", text(cut.stage, 1, { number: true, width: "80px", placeholder: "height", onChange: redraw }));
        return h("div", null, h("h3", { text: "The cutscene" }), form([
            ["Id", text(cut, "id", { onCommit: () => A().refreshTree() })],
            ["Title", text(cut, "title", { placeholder: "for you (and the log)" })],
            ["Shown over", choice(cut, "under", [["scene", "the scene it plays in"], ["color", "a color"], ["backdrop", "a backdrop picture"]], { onChange: () => { this.build2(); } })],
            cut.under !== "scene" ? ["Color", text(cut, "color", { list: "dl-colors", placeholder: "black", onChange: redraw })] : null,
            cut.under === "backdrop" ? ["Backdrop", text(cut, "backdrop", { list: "dl-pictures", placeholder: "a picture, larger than the screen for the camera to move over", onChange: redraw })] : null,
            ["Stage", stage],
            ["Length", text(cut, "length", { number: true, placeholder: "ms (else where its last key ends)", onChange: redraw })],
            ["Skipping", choice(cut, "skip", [["yes", "the player may skip it"], ["seen", "only once seen to its end"], ["no", "it cannot be skipped"]])],
            ["Saved during it", choice(cut, "resume", [["start", "resumes at its start"], ["after", "resumes after it (as if skipped)"]])],
            ["Letterbox", text(cut, "bars", { number: true, placeholder: "0: none; bars of so many points", onChange: redraw })],
            [null, check(cut, "bar", "Show the bar (the inventory and buttons, not clickable) while it plays")],
            ["Music after", choice(cut, "music_after", [["keep", "what the cutscene left playing"], ["scene", "the scene's own music"]])],
            ["Plays on entering", text(cut, "enter", { list: "dl-scenes", placeholder: "a scene (or none: a step plays it)" })],
            cut.enter ? [null, check(cut, "once", "Only the first time")] : null,
        ]), cut.enter ? condition(cut.when, "Plays when") : null,
        h("h3", { text: "After it" }), steps(cut.then, { label: "step when it ends (or is skipped)" }),
        h("h3", { text: "Note" }), text(cut, "note", { area: true, rows: 3, placeholder: "for you" }),
        h("p.hint", { text: "Double-click a track's lane to add a key, drag keys along it (Shift picks more), drag the ruler to scrub. Space plays, K keys the picked track at the playhead, Delete removes keys, Shift and the arrows step from key to key. On the stage, drag a picture to move it (a key is made at the playhead), drag the path's points, double-click the path to add a point, Alt-click one to remove it." }));
    };
    CutsceneEditor.prototype.build2 = function () { this.el.textContent = ""; this.build(); this.layout(); };
    CutsceneEditor.prototype.trackForm = function (tr, redraw) {
        const rows = [["Id", text(tr, "id", { onChange: () => this.renderHeads() })]];
        const add = (label, el) => rows.push([label, el]);
        switch (tr.kind) {
            case "picture": add("Picture", text(tr, "picture", { list: "dl-pictures", placeholder: "a picture or a sprite", onChange: redraw })); break;
            case "film": add("Film", text(tr, "film", { list: "dl-sprites", placeholder: "a sprite sheet (Game, Sprites)", onChange: redraw })); add("Its sound", text(tr, "sound", { list: "dl-sounds", placeholder: "played from its first key" })); break;
            case "shape": add("Shape", text(tr, "shape", { list: "dl-shapes", onChange: redraw })); add("Color", text(tr, "color", { list: "dl-colors", onChange: redraw })); add("Label", text(tr, "label", { onChange: redraw })); break;
            case "text": add("Words", text(tr, "text", { area: true, rows: 2, onChange: redraw })); add("Size", text(tr, "size", { number: true, onChange: redraw })); add("Color", text(tr, "color", { list: "dl-colors", onChange: redraw }));
                add("Aligned", choice(tr, "align", [["-1", "left"], ["0", "centered"], ["1", "right"]], { onChange: redraw })); break;
            case "place": add("Click place", text(tr, "place", { list: "dl-place-paths", placeholder: "scene/place, or a place of the scene it plays in", onChange: redraw })); rows.push([null, check(tr, "keep", "It stays as the cutscene leaves it")]); break;
            case "caption": add("Said by", text(tr, "who", { list: "dl-speakers", placeholder: "narrator" })); break;
            case "sound": add("Sound", text(tr, "sound", { list: "dl-sounds", placeholder: "keys may name others" })); add("As", choice(tr, "sound_kind", [["effects", "an effect"], ["voice", "a voice"], ["music", "music"]])); break;
            case "layer": add("Layer", text(tr, "layer", { list: "dl-layers" })); add("Of the scene", text(tr, "owner", { list: "dl-scenes", placeholder: "the scene it plays in" })); break;
        }
        if (C.isElement(tr.kind)) {
            const box = h("span.row", null, ...["x", "y", "w", "h"].map((n) => text(tr, n, { number: true, width: "70px", placeholder: n, onChange: redraw })));
            add("Where", box);
        }
        return h("div", null, h("h3", { text: (C.KINDS[tr.kind] || {}).label + " track" }), form(rows),
            h("h3", { text: "Keys" }), h("div", null, ...C.sortedKeys(tr).map((k) => h("div.row", null,
                h("button.small", { text: msText(Number(k.at) || 0), onclick: () => { this.sel = { track: tr, key: k }; this.keys = new Set([k]); this.seek(Number(k.at) || 0); this.renderSide(); } }),
                h("span.hint", { text: this.keySummary(tr, k) })))),
            h("button.small", { text: "+ key at the playhead", onclick: () => this.addKeyAt(tr, this.t) }));
    };
    CutsceneEditor.prototype.keySummary = function (tr, k) {
        const parts = [];
        for (const n of C.KINDS[tr.kind].keys) if (k[n] !== undefined && k[n] !== "" && n !== "steps" && n !== "set") parts.push(n + " " + (typeof k[n] === "string" && k[n].length > 24 ? k[n].slice(0, 23) + "…" : k[n]));
        if (tr.kind === "steps") parts.push((k.steps || []).length + " steps");
        if (tr.kind === "flags") parts.push((k.set || []).map((f) => f.name + "=" + f.value).join(", "));
        if (k.ease && k.ease !== "linear") parts.push(Array.isArray(k.ease) ? "curve" : k.ease);
        return parts.join(" · ");
    };
    // A key's own field: empty means the key does not set it (the value then comes from the keys around it).
    function keyField(k, name, opts, redraw, now) {
        const el = text(k, name, Object.assign({ onChange: (v) => { if (v === "") delete k[name]; redraw(); } }, opts || {}));
        if (now !== undefined && now !== null && (k[name] === undefined || k[name] === "")) el.placeholder = "(" + (typeof now === "number" ? Math.round(now * 100) / 100 : now) + ")";
        return el;
    }
    CutsceneEditor.prototype.keyForm = function (tr, k, redraw) {
        const at = Number(k.at) || 0;
        const rows = [["Time", text(k, "at", { number: true, onChange: () => this.drawAll() })]];
        const add = (label, el) => rows.push([label, el]);
        const elem = C.isElement(tr.kind) ? C.element(tr, at) : null;
        if (C.isMoving(tr.kind)) {
            add("Eased by", this.easeField(k, redraw));
            if (tr.kind === "camera") {
                const cam = C.camera(this.cut, at, this.area(), (n) => this.sizeOf(n));
                add("Looks at", h("span.row", null, keyField(k, "x", { number: true, width: "80px" }, redraw, cam.cx), keyField(k, "y", { number: true, width: "80px" }, redraw, cam.cy)));
                add("Zoom", keyField(k, "zoom", { number: true, title: "1: the stage fills the scene's part; 2: twice as near" }, redraw, cam.zoom));
            } else if (tr.kind === "view") {
                const v = C.view(tr, at, C.startView(this.overScene()) || { yaw: 0, pitch: 0, fov: 75 }, this.overScene() && this.overScene().panorama ? Number(this.overScene().panorama.fov) || 75 : 75) || {};
                add("Looks to", h("span.row", null, keyField(k, "yaw", { number: true, width: "80px", title: "yaw, degrees to the right" }, redraw, v.yaw), keyField(k, "pitch", { number: true, width: "80px", title: "pitch, degrees up" }, redraw, v.pitch)));
                add("Zoom", keyField(k, "zoom", { number: true, title: "the panorama's own field of view divided by this (2: twice as near)" }, redraw));
                add("Or field", keyField(k, "fov", { number: true, title: "the field of view in degrees" }, redraw, v.fov));
            } else if (tr.kind === "fade") {
                add("Opacity", keyField(k, "opacity", { number: true, title: "0 (none) to 1 (all the color)" }, redraw, C.value(tr, "opacity", at, 0)));
                add("Color", keyField(k, "color", { list: "dl-colors" }, redraw, C.value(tr, "color", at, tr.color)));
            } else {
                const look = tr.kind === "place" ? C.placeLook(tr, at) : elem || {};
                add(tr.kind === "place" ? "Moved by" : "Where", h("span.row", null, keyField(k, "x", { number: true, width: "70px" }, redraw, tr.kind === "place" ? look.dx || 0 : look.x), keyField(k, "y", { number: true, width: "70px" }, redraw, tr.kind === "place" ? look.dy || 0 : look.y)));
                if (tr.kind !== "place") add("Size", h("span.row", null, keyField(k, "w", { number: true, width: "70px", placeholder: "w" }, redraw, look.w), keyField(k, "h", { number: true, width: "70px", placeholder: "h" }, redraw, look.h)));
                if (tr.kind !== "place") add("Scale", keyField(k, "scale", { number: true }, redraw, look.scale));
                if (tr.kind === "picture" || tr.kind === "shape") add("Turned", keyField(k, "rotate", { number: true, title: "degrees, clockwise" }, redraw, look.rotate));
                add("Opacity", keyField(k, "opacity", { number: true, title: "0 to 1" }, redraw, look.opacity));
                if (tr.kind === "picture" || tr.kind === "film" || tr.kind === "place") add("Frame", keyField(k, "frame", { number: true, title: "a sprite's frame (none: it plays)" }, redraw, look.frame));
                if (tr.kind === "picture" || tr.kind === "place") add("Picture", keyField(k, "picture", { list: "dl-pictures" }, redraw, look.picture));
                if (tr.kind === "picture") add("Flipped", choice(k, "flip", [["x", "across"], ["y", "upside down"], ["xy", "both"]], { empty: "as it is", onChange: redraw }));
                if (tr.kind === "text") { add("Words", keyField(k, "text", { area: true, rows: 2 }, redraw)); add("Size", keyField(k, "size", { number: true }, redraw, look.size)); }
                if (tr.kind === "text" || tr.kind === "shape") add("Color", keyField(k, "color", { list: "dl-colors" }, redraw, look.color));
                if (tr.kind === "place") add("Hidden", choice(k, "hidden", [["true", "hidden"], ["false", "shown"]], { empty: "as before", onChange: redraw }));
                if (tr.kind !== "place") add("Shown", choice(k, "visible", [["true", "shown"], ["false", "hidden"]], { empty: "as before", onChange: redraw }));
                const path = Array.isArray(k.path) ? k.path : [];
                add("Path", h("span.row", null, h("span.hint", { text: path.length / 2 + " points" }),
                    h("button.small", { text: "Clear", disabled: !path.length, onclick: () => { delete k.path; changed(); this.renderSide(); this.drawStage(); } }),
                    check(k, "smooth", "Straight lines", { invert: true, onChange: redraw })));
            }
        }
        switch (tr.kind) {
            case "caption":
                add("Said by", text(k, "who", { list: "dl-speakers", placeholder: tr.who || "narrator" }));
                add("Words", text(k, "text", { area: true, rows: 3, onChange: () => this.drawAll() }));
                add("Line", text(k, "line", { list: "dl-lines", placeholder: "a line's id (its voice and translations)" }));
                add("Filter", choice(k, "filter", F.FILTERS, { empty: "none" }));
                add("Lasts", text(k, "ms", { number: true, placeholder: "ms (else its reading time, " + C.captionEstimate(k.text) + ")", onChange: () => this.drawAll() }));
                rows.push([null, check(k, "wait", "The cutscene waits for it to be read (caption speed and hold stretch it)", { invert: false })]);
                if (k.wait === undefined) k.wait = true;
                break;
            case "sound":
                add("Sound", text(k, "sound", { list: "dl-sounds", placeholder: tr.sound || "the track's" }));
                add("Volume", text(k, "volume", { number: true, placeholder: "100" }));
                add("Fades over", text(k, "fade", { number: true, placeholder: "ms (in, or out with Stop)" }));
                rows.push([null, check(k, "loop", "Loops (stops with the cutscene)")]);
                rows.push([null, check(k, "stop", "Stops the sound instead")]);
                break;
            case "music":
                add("Music", text(k, "music", { list: "dl-sounds" }));
                add("Volume", text(k, "volume", { number: true, placeholder: "70" }));
                add("Fades over", text(k, "fade", { number: true, placeholder: "ms" }));
                rows.push([null, check(k, "stop", "Stops the music instead")]);
                break;
            case "layer":
                add("Does", choice(k, "does", [["show", "show"], ["hide", "hide"], ["fade", "fade to an opacity"], ["move", "move to an offset"], ["set", "set"]], { onChange: () => this.renderSide() }));
                if (k.does === "fade" || k.does === "set") add("Opacity", text(k, "opacity", { number: true }));
                if (k.does === "move" || k.does === "set") add("Offset", h("span.row", null, text(k, "x", { number: true, width: "70px" }), text(k, "y", { number: true, width: "70px" })));
                if (k.does === "fade" || k.does === "move") add("Over", text(k, "ms", { number: true, placeholder: "ms", onChange: () => this.drawAll() }));
                break;
            case "flags":
                k.set = Array.isArray(k.set) ? k.set : [];
                rows.push([null, root.NeoForms.table(k.set, [{ key: "name", label: "Flag", opts: { list: "dl-flags" } }, { key: "value", label: "Value", width: "90px", opts: { placeholder: "true" } }], () => ({ name: "", value: true }), { addLabel: "+ flag" })]);
                break;
            case "steps":
                k.steps = Array.isArray(k.steps) ? k.steps : [];
                rows.push([null, steps(k.steps, { label: "step at this time (a skip runs it too)" })]);
                break;
            case "wait":
                add("Words", text(k, "text", { placeholder: "shown while it waits (optional)" }));
                add("At most", text(k, "ms", { number: true, placeholder: "ms (none: until a click); no limit with No timers or held captions" }));
                break;
        }
        return h("div", null, h("div.card-head", null, h("strong.grow", { text: "Key of " + tr.id + " at " + msText(at) }),
            h("button.small", { text: "Go to it", onclick: () => this.seek(at) }),
            h("button.small.danger", { text: "Remove", onclick: () => { this.keys = new Set([k]); this.removeKeys(); } })), form(rows));
    };
    // The easing: a named curve or a curve of one's own, drawn as it goes from the key before to this one.
    CutsceneEditor.prototype.easeField = function (k, redraw) {
        const box = h("div");
        const canvas = h("canvas.cut-ease", { width: 120, height: 80 });
        const custom = Array.isArray(k.ease);
        const sel = h("select", null, ...C.EASINGS.map((e) => h("option", { value: e, text: C.EASING_NAMES[e] })), h("option", { value: "custom", text: "a curve of my own" }));
        sel.value = custom ? "custom" : (k.ease || "linear");
        const nums = h("span.row");
        const draw = () => {
            const c = canvas.getContext("2d");
            c.clearRect(0, 0, 120, 80);
            c.strokeStyle = col("--line", "#ccc"); c.strokeRect(10.5, 10.5, 100, 60);
            c.strokeStyle = col("--accent", "#3a6bb0"); c.lineWidth = 2; c.beginPath();
            for (let i = 0; i <= 50; i++) { const x = i / 50, y = C.ease(k.ease, x); const px = 10 + x * 100, py = 70 - y * 60; if (i) c.lineTo(px, py); else c.moveTo(px, py); }
            c.stroke();
        };
        const showNums = () => {
            nums.textContent = "";
            if (!Array.isArray(k.ease)) return;
            k.ease.forEach((v, i) => { const b = h("input", { type: "number", step: "0.05", value: v, style: "width:58px;flex:0 0 58px", title: ["x1", "y1", "x2", "y2"][i] }); b.addEventListener("input", () => { k.ease[i] = Number(b.value) || 0; changed(); draw(); redraw(); }); nums.append(b); });
        };
        sel.addEventListener("change", () => {
            if (sel.value === "custom") k.ease = [0.4, 0, 0.2, 1];
            else if (sel.value === "linear") delete k.ease;
            else k.ease = sel.value;
            changed(); draw(); showNums(); redraw();
        });
        draw(); showNums();
        box.append(h("div.row", null, sel, canvas), nums);
        return box;
    };

    // ── on the page ───────────────────────────────────────────────────────────
    P.cutscene = function (id) {
        const cut = A().project.cutscenes.find((c) => c.id === id);
        if (!cut) return P.cutscenes ? P.cutscenes() : P.game();
        return new CutsceneEditor(cut);
    };
    function addCutscene() {
        const p = A().project;
        const id = F.freshId(p.cutscenes.map((c) => c.id), "cutscene");
        const cut = C.newCutscene(id);
        const fade = C.newTrack("fade", "fade");
        fade.keys.push(Object.assign(C.newKey(0), { opacity: 1 }), Object.assign(C.newKey(800), { opacity: 0, ease: "out" }));
        const lines = C.newTrack("caption", "lines");
        lines.keys.push(Object.assign(C.newKey(600), { text: "" }));
        cut.tracks.push(fade, lines);
        p.cutscenes.push(cut);
        changed();
        A().refreshTree();
        A().open({ kind: "cutscene", id });
    }
    root.NeoCutsceneEditor = { add: addCutscene, Editor: CutsceneEditor };
})(typeof self !== "undefined" ? self : globalThis);
