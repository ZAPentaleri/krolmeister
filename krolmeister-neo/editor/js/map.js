// Part of the Krolmeister Project (2019-2026).
// The map: every scene as a box, every way from one scene to another as an arrow (solid for a click's go,
// dashed for a close-up, dotted where a conversation or puzzle leads on). Scenes the start cannot reach are marked.
// Boxes are dragged to arrange the map (kept in the project); a double click opens the scene.
(function (root) {
    "use strict";
    const C = (token, fallback) => (root.NeoTheme ? root.NeoTheme.color(token, fallback) : fallback);
    const F = root.NeoFormat;
    const { h } = root.NeoForms;
    const A = () => root.NeoApp;
    const BW = 150, BH = 46;

    // The ways out of each scene: [{from, to, kind: "go" | "zoom" | "via" | "back"}].
    function links(p) {
        const out = [];
        const convs = new Map(p.conversations.map((c) => [c.id, c]));
        const puzzles = new Map(p.puzzles.map((z) => [z.id, z]));
        const flat = (steps, acc) => { for (const s of steps || []) { acc.push(s); if (s.kind === "if") flat(s.then, acc); } return acc; };
        for (const s of p.scenes) {
            const own = [];
            flat(s.on_enter, own);
            for (const pl of s.places.concat(...s.facings.map((f) => f.places))) { flat(pl.click, own); for (const u of pl.uses) flat(u.steps, own); }
            const seen = new Set();
            const add = (to, kind) => { const k = to + "|" + kind; if (to && !seen.has(k)) { seen.add(k); out.push({ from: s.id, to, kind }); } };
            for (const st of own) {
                if (st.kind === "go") add(st.scene, "go");
                else if (st.kind === "zoom") add(st.scene, "zoom");
                else if (st.kind === "talk" && convs.has(st.conversation)) {
                    const c = convs.get(st.conversation);
                    const inner = flat(c.on_end, []);
                    for (const n of c.nodes) { flat(n.steps, inner); for (const r of n.replies) flat(r.steps, inner); }
                    for (const x of inner) if (x.kind === "go" || x.kind === "zoom") add(x.scene, "via");
                } else if (st.kind === "puzzle" && puzzles.has(st.puzzle)) {
                    const z = puzzles.get(st.puzzle);
                    for (const x of flat(z.on_solve, flat(z.on_leave, []))) if (x.kind === "go" || x.kind === "zoom") add(x.scene, "via");
                }
            }
            if (s.back && s.back !== "none") add(s.back, "back");
        }
        return out;
    }

    // Places for scenes not yet placed: in columns by their distance from the start.
    function layout(p, ls) {
        const depth = new Map();
        const start = p.game.start.scene;
        const q = [];
        if (p.scenes.some((s) => s.id === start)) { depth.set(start, 0); q.push(start); }
        while (q.length) {
            const id = q.shift();
            for (const l of ls) if (l.from === id && !depth.has(l.to) && p.scenes.some((s) => s.id === l.to)) { depth.set(l.to, depth.get(id) + 1); q.push(l.to); }
        }
        const rows = new Map();
        let maxDepth = Math.max(0, ...depth.values());
        for (const s of p.scenes) {
            if (s.map && Number.isFinite(s.map.x)) continue;
            const d = depth.has(s.id) ? depth.get(s.id) : maxDepth + 1;
            const r = rows.get(d) || 0;
            rows.set(d, r + 1);
            s.map = { x: 40 + d * (BW + 70), y: 40 + r * (BH + 40) };
        }
    }

    function MapView() {
        this.canvas = h("canvas");
        this.wrap = h("div.map-wrap", null, this.canvas);
        this.el = h("div", { style: "display:flex;flex-direction:column;flex:1;min-height:0" },
            h("div.scene-top", null, h("strong", { text: "Map" }),
                h("span.hint", { text: "Drag scenes to arrange them; double-click to open one. Solid: a click goes; dashed: a close-up; dotted: by a conversation or puzzle; gray: a back edge. Red: not reached from the start." }),
                h("button.small", { text: "Arrange again", onclick: () => { for (const s of A().project.scenes) s.map = null; A().changed(); this.draw(); } })),
            this.wrap);
        this.bind();
        requestAnimationFrame(() => this.draw());
    }
    MapView.prototype.dispose = function () {};

    MapView.prototype.draw = function () {
        const p = A().project;
        const ls = links(p);
        layout(p, ls);
        const reach = F.reachability(p, A().files).scenes;
        const W = Math.max(this.wrap.clientWidth, ...p.scenes.map((s) => s.map.x + BW + 60));
        const H = Math.max(this.wrap.clientHeight - 4, ...p.scenes.map((s) => s.map.y + BH + 60));
        const c = this.canvas;
        c.width = W; c.height = H;
        const ctx = c.getContext("2d");
        ctx.fillStyle = C("--canvas", "#141518"); ctx.fillRect(0, 0, W, H);
        const pos = new Map(p.scenes.map((s) => [s.id, s.map]));
        for (const l of ls) {
            const a = pos.get(l.from), b = pos.get(l.to);
            if (!a || !b) continue;
            const x1 = a.x + BW / 2, y1 = a.y + BH / 2, x2 = b.x + BW / 2, y2 = b.y + BH / 2;
            ctx.strokeStyle = l.kind === "back" ? C("--link-back", "rgba(200,200,200,.35)") : l.kind === "via" ? C("--link-via", "#c9a7e8") : l.kind === "zoom" ? C("--link-zoom", "#8fc8ee") : C("--link-go", "#e9d38a");
            ctx.lineWidth = 2;
            ctx.setLineDash(l.kind === "zoom" ? [8, 5] : l.kind === "via" ? [2, 4] : []);
            // (The arrow stops at the box's edge.)
            const dx = x2 - x1, dy = y2 - y1;
            const t = Math.min(dx ? (BW / 2) / Math.abs(dx) : Infinity, dy ? (BH / 2) / Math.abs(dy) : Infinity);
            const ex = x2 - dx * t, ey = y2 - dy * t;
            const sx = x1 + dx * t, sy = y1 + dy * t;
            ctx.beginPath(); ctx.moveTo(sx, sy); ctx.lineTo(ex, ey); ctx.stroke();
            ctx.setLineDash([]);
            const ang = Math.atan2(dy, dx);
            ctx.fillStyle = ctx.strokeStyle;
            ctx.beginPath(); ctx.moveTo(ex, ey); ctx.lineTo(ex - 10 * Math.cos(ang - 0.4), ey - 10 * Math.sin(ang - 0.4)); ctx.lineTo(ex - 10 * Math.cos(ang + 0.4), ey - 10 * Math.sin(ang + 0.4)); ctx.closePath(); ctx.fill();
        }
        for (const s of p.scenes) {
            const { x, y } = s.map;
            const col = F.PALETTE[(s.facings[0] && s.facings[0].color) || s.color] || F.PALETTE.slate;
            ctx.fillStyle = "rgb(" + col.join(",") + ")";
            ctx.fillRect(x, y, BW, BH);
            ctx.lineWidth = s.id === p.game.start.scene ? 4 : 2;
            ctx.strokeStyle = !reach.has(s.id) ? C("--cv-hidden", "#ef5a4c") : s.id === p.game.start.scene ? C("--cv-mark", "#ffd75e") : "rgba(255,255,255,.7)";
            ctx.strokeRect(x, y, BW, BH);
            ctx.fillStyle = "rgba(0,0,0,.55)"; ctx.fillRect(x, y + BH - 22, BW, 22);
            ctx.fillStyle = "#fff"; ctx.font = "bold 13px system-ui, sans-serif"; ctx.textBaseline = "middle";
            ctx.fillText(s.title || s.id, x + 6, y + BH - 11, BW - 12);
            ctx.font = "11px system-ui, sans-serif"; ctx.fillStyle = "rgba(255,255,255,.85)";
            const pic = s.facings.length ? s.facings.length + " facings" : (s.picture ? "picture" : "sketch");
            ctx.fillText(s.id + " · " + pic, x + 6, y + 11, BW - 12);
        }
        this.ls = ls;
    };

    MapView.prototype.bind = function () {
        const c = this.canvas;
        const at = (e) => { const r = c.getBoundingClientRect(); return [e.clientX - r.left, e.clientY - r.top]; };
        const hit = (x, y) => { const ss = A().project.scenes; for (let i = ss.length - 1; i >= 0; i--) { const m = ss[i].map; if (m && x >= m.x && y >= m.y && x < m.x + BW && y < m.y + BH) return ss[i]; } return null; };
        c.addEventListener("pointerdown", (e) => {
            const [x, y] = at(e);
            const s = hit(x, y);
            if (!s) return;
            this.drag = { s, dx: x - s.map.x, dy: y - s.map.y, moved: false };
            c.setPointerCapture(e.pointerId);
        });
        c.addEventListener("pointermove", (e) => {
            const [x, y] = at(e);
            if (!this.drag) { const s = hit(x, y); c.style.cursor = s ? "grab" : "default"; c.title = s ? (s.title || s.id) : ""; return; }
            this.drag.s.map = { x: Math.max(0, Math.round(x - this.drag.dx)), y: Math.max(0, Math.round(y - this.drag.dy)) };
            this.drag.moved = true;
            this.draw();
        });
        c.addEventListener("pointerup", () => { if (this.drag && this.drag.moved) A().changed(); this.drag = null; });
        c.addEventListener("dblclick", (e) => { const [x, y] = at(e); const s = hit(x, y); if (s) A().open({ kind: "scene", id: s.id }); });
    };

    root.MapView = MapView;
    root.NeoMapLinks = links;
})(typeof self !== "undefined" ? self : globalThis);
