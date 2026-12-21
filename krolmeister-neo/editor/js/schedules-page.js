// Part of the Krolmeister Project (2019-2026).
// The schedules view: a grid of the day's hours against people (or against places), each slot a bar dragged to move
// it and by its ends to change its times, clashes marked, a day at a time; where someone is at a time asked and
// answered; the time set in the playing game (the authoring link's clock, or a jump there); the scene shown in the
// progression chart; the waiting and sleeping rules and the day's parts. The data and the answers are
// js/schedules.js.
(function (root) {
    "use strict";
    // (The pointer kept by the element while it drags; a pointer the browser no longer knows is let be.)
    const capture = (el, e) => { try { el.setPointerCapture(e.pointerId); } catch (err) { /* dragged without it */ } };
    const F = root.NeoFormat, S = root.NeoSchedules;
    const { h, text, choice, check, form, condition, steps } = root.NeoForms;
    const A = () => root.NeoApp;
    const P = root.NeoPanels;
    const col = (token, fallback) => (root.NeoTheme ? root.NeoTheme.color(token, fallback) : fallback);
    const changed = () => A().changed();
    const ROW = 34, HEAD = 150, RULER = 26, SNAP = 15;
    const SWATCHES = ["#6f9bd8", "#d88f6f", "#7cc68c", "#c08cff", "#e8b04e", "#5ec8ff", "#f07f73", "#9aa0aa", "#b8d86f", "#d86fb3"];

    function SchedulesPage(focus) {
        const p = A().project;
        this.day = Number(p.game.clock.start_day) || 1;
        this.by = "person";
        this.conditions = "skip";
        this.minute = S.minutes(p.game.clock.start || "09:00");
        this.sel = null;          // { sched, index }
        this.fill = true;
        this.el = h("div.sched-page");
        this.focus = focus || null;
        if (focus) { const sc = p.schedules.find((x) => x.who === focus); if (sc) this.sel = { sched: sc, index: sc.slots.length ? 0 : -1 }; }
        this.build();
        this.onResize = () => this.draw();
        window.addEventListener("resize", this.onResize);
        setTimeout(() => this.draw(), 0);
    }
    SchedulesPage.prototype.dispose = function () { window.removeEventListener("resize", this.onResize); };
    SchedulesPage.prototype.colorOf = function (key) {
        const p = A().project;
        const keys = this.by === "person" ? p.scenes.map((s) => s.id) : p.schedules.map((s) => s.who);
        const i = keys.indexOf(key);
        return SWATCHES[(i < 0 ? keys.length : i) % SWATCHES.length];
    };
    SchedulesPage.prototype.rows = function () {
        const p = A().project;
        if (this.by === "person") return p.schedules.map((sc) => ({ key: sc.who, label: sc.who, sched: sc }));
        const scenes = new Set();
        for (const sc of p.schedules) { for (const s of sc.slots) if (s.scene) scenes.add(s.scene); if (sc.away && sc.away.scene) scenes.add(sc.away.scene); }
        return [...scenes].sort().map((s) => ({ key: s, label: s }));
    };

    SchedulesPage.prototype.build = function () {
        const p = A().project;
        this.el.textContent = "";
        const days = S.days(p);
        const dayTabs = h("div.tabs", null, ...days.map((d) => h("button.small" + (d === this.day ? ".on" : ""), { text: S.dayName(p, d), onclick: () => { this.day = d; this.build(); this.draw(); } })));
        const bySel = h("select", null, h("option", { value: "person", text: "by person" }), h("option", { value: "place", text: "by place" }));
        bySel.value = this.by;
        bySel.addEventListener("change", () => { this.by = bySel.value; this.draw(); });
        const condSel = h("select", { title: "Slots with a condition" }, h("option", { value: "skip", text: "conditions: the clock alone" }), h("option", { value: "hold", text: "conditions taken as holding" }));
        condSel.value = this.conditions;
        condSel.addEventListener("change", () => { this.conditions = condSel.value; this.draw(); });
        const whoSel = h("select", null, h("option", { value: "", text: "+ person" }), ...[...new Set(p.characters.map((c) => c.id))].filter((id) => !p.schedules.some((s) => s.who === id)).map((id) => h("option", { value: id, text: id })), h("option", { value: "?", text: "someone or something else…" }));
        whoSel.addEventListener("change", () => {
            let who = whoSel.value;
            if (who === "?") who = (prompt("Who (or what) is scheduled: an id", "") || "").trim();
            whoSel.value = "";
            if (!who || p.schedules.some((s) => s.who === who)) return;
            const sc = S.newSchedule(who);
            p.schedules.push(sc);
            this.sel = { sched: sc, index: -1 };
            changed(); this.build(); this.draw();
        });
        this.canvas = h("canvas.sched-grid");
        this.side = h("div.sched-side");
        this.answer = h("div.sched-answer");
        this.el.append(h("div.cut-top", null, h("strong", { text: "Schedules" }), dayTabs, h("span.grow"), bySel, condSel, whoSel,
            h("button.small", { text: "Waiting and the day's parts", onclick: () => { this.sel = null; this.renderSide(); } })),
        h("div.sched-middle", null, h("div.sched-grid-wrap", null, this.canvas), this.side));
        this.bind();
        this.renderSide();
    };

    // ── the grid ──────────────────────────────────────────────────────────────
    SchedulesPage.prototype.xOf = function (m) { return HEAD + (m / 1440) * (this.canvas.width - HEAD - 10); };
    SchedulesPage.prototype.mOf = function (x) { return Math.max(0, Math.min(1440, Math.round(((x - HEAD) / (this.canvas.width - HEAD - 10)) * 1440))); };
    // Each row's bars this day: [{ row, from, to, sched, index, slot, away, label, conditional }].
    SchedulesPage.prototype.bars = function () {
        const p = A().project;
        const out = [];
        const rows = this.rows();
        for (const sc of p.schedules) {
            for (const r of S.runs(p, sc, this.day, this.conditions)) {
                const rowKey = this.by === "person" ? sc.who : r.slot.scene;
                const row = rows.findIndex((x) => x.key === rowKey);
                if (row < 0) continue;
                const label = this.by === "person" ? (r.slot.scene || "nowhere") + (r.slot.doing ? ": " + r.slot.doing : "") : sc.who + (r.slot.doing ? ": " + r.slot.doing : "");
                out.push({ row, from: r.from, to: r.to, sched: sc, index: r.index, slot: r.slot, away: r.away, label,
                    color: this.colorOf(this.by === "person" ? r.slot.scene : sc.who), conditional: S.conditional(r.slot) });
            }
        }
        return out;
    };
    SchedulesPage.prototype.draw = function () {
        const c = this.canvas;
        if (!c.isConnected) return;
        const p = A().project;
        const rows = this.rows();
        const wrap = c.parentElement;
        c.width = Math.max(600, wrap.clientWidth - 20);
        c.height = Math.max(160, RULER + rows.length * ROW + 40);
        const ctx = c.getContext("2d");
        ctx.clearRect(0, 0, c.width, c.height);
        ctx.fillStyle = col("--surface", "#fff"); ctx.fillRect(0, 0, c.width, c.height);
        ctx.font = "12px system-ui, sans-serif"; ctx.textBaseline = "middle";
        // (Hours, and the day's parts behind them.)
        const periods = S.periodsOf(p);
        periods.forEach((x, i) => {
            const a = S.minutes(x[1]), b = periods[i + 1] ? S.minutes(periods[i + 1][1]) : 1440;
            ctx.fillStyle = i % 2 ? col("--raised", "#eee") : col("--surface", "#fff");
            ctx.fillRect(this.xOf(a), 0, this.xOf(b) - this.xOf(a), RULER - 10);
            ctx.fillStyle = col("--muted", "#666"); ctx.fillText(x[0], this.xOf(a) + 4, 8);
        });
        for (let hr = 0; hr <= 24; hr++) {
            const x = Math.round(this.xOf(hr * 60)) + 0.5;
            ctx.strokeStyle = col("--line", "#ddd"); ctx.beginPath(); ctx.moveTo(x, RULER - 8); ctx.lineTo(x, c.height); ctx.stroke();
            if (hr % 2 === 0 && hr < 24) { ctx.fillStyle = col("--muted", "#666"); ctx.fillText(String(hr).padStart(2, "0"), x + 2, RULER - 3); }
        }
        rows.forEach((r, i) => {
            const y = RULER + i * ROW;
            ctx.fillStyle = this.sel && this.by === "person" && this.sel.sched.who === r.key ? col("--selected", "#dbe6f6") : (i % 2 ? col("--raised", "#f4f4f4") : col("--surface", "#fff"));
            ctx.fillRect(0, y, HEAD - 4, ROW);
            ctx.fillStyle = col("--text", "#222"); ctx.font = "bold 13px system-ui, sans-serif"; ctx.fillText(r.label, 8, y + ROW / 2);
            ctx.font = "12px system-ui, sans-serif";
            ctx.strokeStyle = col("--line", "#ddd"); ctx.beginPath(); ctx.moveTo(0, y + ROW + 0.5); ctx.lineTo(c.width, y + ROW + 0.5); ctx.stroke();
        });
        if (!rows.length) { ctx.fillStyle = col("--muted", "#666"); ctx.fillText("No one has a schedule yet: + person adds one.", HEAD, RULER + 20); }
        const bars = this.bars();
        this.barList = bars;
        const clashes = S.clashes(p).filter((x) => x.day === this.day);
        for (const b of bars) {
            const x0 = this.xOf(b.from), x1 = this.xOf(b.to), y = RULER + b.row * ROW + 4;
            ctx.fillStyle = b.away ? col("--raised", "#ddd") : b.color;
            ctx.globalAlpha = b.away ? 1 : 0.85;
            ctx.fillRect(x0, y, Math.max(2, x1 - x0), ROW - 8);
            ctx.globalAlpha = 1;
            if (b.conditional) { ctx.strokeStyle = "rgba(0,0,0,.35)"; ctx.setLineDash([4, 3]); ctx.strokeRect(x0 + 0.5, y + 0.5, x1 - x0 - 1, ROW - 9); ctx.setLineDash([]); }
            const picked = this.sel && this.sel.sched === b.sched && this.sel.index === b.index && !b.away;
            if (picked) { ctx.strokeStyle = col("--cv-mark", "#ffd75e"); ctx.lineWidth = 3; ctx.strokeRect(x0 + 1.5, y + 1.5, x1 - x0 - 3, ROW - 11); ctx.lineWidth = 1; }
            const clash = clashes.some((cl) => cl.who === b.sched.who && (cl.a === b.index || cl.b === b.index) || (cl.kind === "spot" && cl.other === b.sched.who && (cl.b === b.index)));
            if (clash) { ctx.strokeStyle = col("--danger", "#b3362b"); ctx.lineWidth = 2; ctx.setLineDash([5, 3]); ctx.strokeRect(x0 + 1, y + 1, x1 - x0 - 2, ROW - 10); ctx.setLineDash([]); ctx.lineWidth = 1; }
            if (x1 - x0 > 24) {
                ctx.save(); ctx.beginPath(); ctx.rect(x0 + 2, y, x1 - x0 - 4, ROW - 8); ctx.clip();
                ctx.fillStyle = b.away ? col("--muted", "#666") : "#101216"; ctx.fillText((b.away ? "(away) " : "") + b.label, x0 + 5, y + (ROW - 8) / 2);
                ctx.restore();
            }
        }
        // (The time asked about: a line across, and the answers beside it.)
        const tx = Math.round(this.xOf(this.minute)) + 0.5;
        ctx.strokeStyle = col("--accent", "#3a6bb0"); ctx.lineWidth = 2; ctx.beginPath(); ctx.moveTo(tx, 0); ctx.lineTo(tx, c.height); ctx.stroke(); ctx.lineWidth = 1;
        ctx.fillStyle = col("--accent", "#3a6bb0"); ctx.font = "bold 12px system-ui, sans-serif"; ctx.fillText(S.time(this.minute), tx + 4, RULER + rows.length * ROW + 14);
        this.renderAnswer();
    };
    SchedulesPage.prototype.hit = function (x, y) {
        const row = Math.floor((y - RULER) / ROW);
        const m = this.mOf(x);
        for (const b of this.barList || []) {
            if (b.row !== row || b.away) continue;
            const x0 = this.xOf(b.from), x1 = this.xOf(b.to);
            if (x >= x0 - 4 && x <= x1 + 4) return { bar: b, edge: Math.abs(x - x0) < 6 ? "from" : Math.abs(x - x1) < 6 ? "to" : "body", m, row };
        }
        return { bar: null, m, row };
    };
    SchedulesPage.prototype.bind = function () {
        const c = this.canvas;
        const pos = (e) => { const b = c.getBoundingClientRect(); return [(e.clientX - b.left) * c.width / b.width, (e.clientY - b.top) * c.height / b.height]; };
        c.addEventListener("pointermove", (e) => {
            const [x, y] = pos(e);
            const hit = this.hit(x, y);
            c.style.cursor = hit.bar ? (hit.edge === "body" ? "grab" : "ew-resize") : (y < RULER ? "col-resize" : "default");
        });
        c.addEventListener("pointerdown", (e) => {
            const [x, y] = pos(e);
            if (y < RULER || x < HEAD) {
                if (x >= HEAD) { this.minute = this.mOf(x); this.draw(); }
                const row = Math.floor((y - RULER) / ROW);
                const r = this.rows()[row];
                if (r && r.sched) { this.sel = { sched: r.sched, index: -1 }; this.renderSide(); this.draw(); }
                return;
            }
            const hit = this.hit(x, y);
            if (!hit.bar) { this.minute = hit.m; this.draw(); return; }
            const b = hit.bar;
            this.sel = { sched: b.sched, index: b.index };
            this.renderSide(); this.draw();
            const slot = b.sched.slots[b.index];
            if (!slot) return;
            if (slot.period) { A().toast("This slot is a part of the day (" + slot.period + "): give it times to drag it, or change the day's parts."); return; }
            if (Number(slot.every) > 0) { A().toast("This slot is rounds (every " + slot.every + " minutes): change its times and rounds beside the grid."); return; }
            const a0 = S.minutes(slot.from || "00:00"), b0 = slot.to ? S.minutes(slot.to) : 1440;
            const startM = hit.m;
            const rows = this.rows();
            capture(c, e);
            let moved = false;
            const snap = (m) => Math.round(m / SNAP) * SNAP;
            const move = (ev) => {
                const [mx, my] = pos(ev);
                const d = snap(this.mOf(mx) - startM);
                if (!moved && Math.abs(mx - x) < 3 && Math.abs(my - y) < 3) return;
                moved = true;
                if (hit.edge === "from") slot.from = S.time(Math.max(0, Math.min(1439, snap(a0 + d))));
                else if (hit.edge === "to") { const t = Math.max(0, Math.min(1440, snap(b0 + d))); slot.to = t === 1440 ? "24:00" : S.time(t); }
                else {
                    const len = (b0 - a0 + 1440) % 1440 || 1440;
                    const na = ((snap(a0 + d) % 1440) + 1440) % 1440;
                    slot.from = S.time(na);
                    const nb = (na + len) % 1440;
                    slot.to = nb === 0 ? "24:00" : S.time(nb);
                    // (By place, a bar dragged to another place's row moves the slot there.)
                    if (this.by === "place") { const r = rows[Math.floor((my - RULER) / ROW)]; if (r && r.key !== slot.scene) { slot.scene = r.key; slot.spot = ""; } }
                }
                this.draw();
            };
            const up = () => { c.removeEventListener("pointermove", move); c.removeEventListener("pointerup", up); if (moved) { changed(); this.renderSide(); } };
            c.addEventListener("pointermove", move); c.addEventListener("pointerup", up);
        });
        c.addEventListener("dblclick", (e) => {
            const [x, y] = pos(e);
            if (x < HEAD || y < RULER) return;
            const hit = this.hit(x, y);
            if (hit.bar) return;
            const r = this.rows()[hit.row];
            if (!r) return;
            const p = A().project;
            const from = Math.floor(hit.m / 60) * 60;
            let sc = r.sched;
            const slot = S.newSlot();
            slot.from = S.time(from); slot.to = S.time(Math.min(1439, from + 60)) === "23:59" ? "24:00" : S.time(from + 60);
            if (this.by === "place") {
                sc = this.sel ? this.sel.sched : p.schedules[0];
                if (!sc) return;
                slot.scene = r.key;
            } else {
                const last = sc.slots[sc.slots.length - 1];
                slot.scene = last ? last.scene : (p.scenes[0] ? p.scenes[0].id : "");
            }
            slot.days = String(this.day);
            sc.slots.unshift(slot);
            this.sel = { sched: sc, index: 0 };
            changed(); this.renderSide(); this.draw();
        });
    };

    // ── where is someone ──────────────────────────────────────────────────────
    SchedulesPage.prototype.renderAnswer = function () {
        const p = A().project;
        this.answer.textContent = "";
        const time = h("input", { type: "text", value: S.time(this.minute), style: "width:70px;flex:0 0 70px", title: "HH:MM" });
        time.addEventListener("change", () => { if (S.isTime(time.value)) { this.minute = S.minutes(time.value); this.draw(); } });
        this.answer.append(h("div.row", null, h("strong", { text: "Where is everyone on " + S.dayName(p, this.day) + " at" }), time));
        const ul = h("ul.sched-where");
        for (const sc of p.schedules) {
            const r = S.slotNow(p, sc, this.day, this.minute, this.conditions);
            const runs = S.runs(p, sc, this.day, this.conditions);
            const run = runs.find((x) => this.minute >= x.from && this.minute < x.to);
            const where = r ? (r.slot.scene || "nowhere") + (r.slot.facing ? " (" + r.slot.facing + ")" : "") + (r.slot.spot ? ", at " + r.slot.spot : "") : "nowhere";
            const doing = r && r.slot.doing ? ", " + r.slot.doing : "";
            const until = run ? " until " + (run.to >= 1440 ? "midnight" : S.time(run.to)) : "";
            const li = h("li", null, h("strong", { text: sc.who }), ": " + where + doing + until + (r && r.away ? " (no slot holds)" : r ? " (slot " + (r.index + 1) + ")" : ""));
            if (r && r.slot.scene) {
                li.append(" ", h("button.small", { text: "Scene", title: "Open the scene", onclick: () => A().open({ kind: "scene", id: r.slot.scene, place: r.slot.spot || undefined }) }),
                    h("button.small", { text: "Progression", title: "Show the scene in the progression chart", onclick: () => this.showInProgress("scene:" + r.slot.scene) }),
                    h("button.small", { text: "Jump here", title: "A new game in the authoring player at this scene, the clock set to this day and time", onclick: () => this.jump(r.slot.scene, r.slot.facing) }));
            }
            ul.append(li);
        }
        this.answer.append(ul, h("div.row", null,
            h("button.small", { text: "Set the playing game's clock", title: "The authoring player's clock set to this day and time", onclick: () => this.setClock() })));
    };
    SchedulesPage.prototype.link = function () {
        const I = root.NeoInspector;
        if (!I || !I.ui.connected || !I.ui.session) { A().toast("No game is playing in the authoring player: press Play first.", 5000); return null; }
        return I.ui.session;
    };
    SchedulesPage.prototype.setClock = function () {
        const s = this.link();
        if (!s) return;
        s.request({ cmd: "clock", day: this.day, time: S.time(this.minute) }).then((r) => A().toast(r.ok ? "The game's clock: " + (r.clock && r.clock.text || S.dayName(A().project, this.day) + ", " + S.time(this.minute)) : "The player said: " + r.error, 4000));
    };
    SchedulesPage.prototype.jump = function (scene, facing) {
        const s = this.link();
        const AU = root.NeoAuthoring;
        if (!s || !AU) return;
        const cmd = AU.startCommand(AU.routeTo(A().project, A().files, scene, facing), { clock: { day: this.day, time: S.time(this.minute) } });
        s.request(cmd).then((r) => A().toast(r.ok ? "Jumped to " + scene + " on " + S.dayName(A().project, this.day) + ", " + S.time(this.minute) + "." : "The player said: " + r.error, 4000));
    };
    SchedulesPage.prototype.showInProgress = function (boxId) {
        A().open({ kind: "progress" });
        const pg = A().page;
        requestAnimationFrame(() => requestAnimationFrame(() => {
            if (!pg || !pg.g) return;
            const b = pg.g.boxes.find((x) => x.id === boxId);
            if (!b || b.x == null) return;
            const wrap = pg.wrap.getBoundingClientRect();
            pg.view.k = Math.max(pg.view.k, 1);
            pg.view.x = wrap.width / 2 - (b.x + 80) * pg.view.k;
            pg.view.y = wrap.height / 2 - (b.y + 22) * pg.view.k;
            pg.apply();
            const el = pg.svg.querySelector('[data-id="' + boxId.replace(/"/g, "") + '"] rect');
            if (el) { el.setAttribute("stroke", col("--cv-mark", "#ffd75e")); el.setAttribute("stroke-width", "4"); }
        }));
    };

    // ── the side ──────────────────────────────────────────────────────────────
    SchedulesPage.prototype.renderSide = function () {
        const side = this.side;
        side.textContent = "";
        const redraw = () => this.draw();
        const sel = this.sel;
        if (sel && A().project.schedules.includes(sel.sched)) {
            const sc = sel.sched;
            const slot = sc.slots[sel.index];
            if (slot) side.append(this.slotForm(sc, slot, sel.index, redraw));
            side.append(this.personForm(sc, redraw));
        } else side.append(this.rulesForm(redraw));
        side.append(this.answer);
        const p = A().project;
        const cl = S.clashes(p);
        if (cl.length) side.append(h("h3", { text: "Clashes" }), ...cl.map((x) => h("div.notice.warning", { text: x.text, style: "margin:4px 0;cursor:pointer", onclick: () => { this.day = x.day; const sc = p.schedules.find((s) => s.who === x.who); if (sc) this.sel = { sched: sc, index: x.a }; this.build(); this.draw(); } })));
    };
    SchedulesPage.prototype.slotForm = function (sc, slot, i, redraw) {
        const p = A().project;
        const lists = { "dl-sched-spots": [] };
        const s = p.scenes.find((x) => x.id === slot.scene);
        if (s) lists["dl-sched-spots"] = s.places.concat(...s.facings.map((f) => f.places)).filter((pl) => pl.who === sc.who).map((pl) => pl.id);
        let dl = document.getElementById("dl-sched-spots");
        if (!dl) { dl = h("datalist", { id: "dl-sched-spots" }); document.body.append(dl); }
        dl.textContent = "";
        for (const v of lists["dl-sched-spots"]) dl.append(h("option", { value: v }));
        return h("div", null, h("div.card-head", null, h("strong.grow", { text: sc.who + ", slot " + (i + 1) }),
            h("button.small", { text: "↑", title: "Earlier in the list (wins among slots of the same weight)", disabled: i === 0, onclick: () => { [sc.slots[i - 1], sc.slots[i]] = [sc.slots[i], sc.slots[i - 1]]; this.sel.index = i - 1; changed(); this.renderSide(); redraw(); } }),
            h("button.small", { text: "Duplicate", onclick: () => { sc.slots.splice(i + 1, 0, JSON.parse(JSON.stringify(slot))); this.sel.index = i + 1; changed(); this.renderSide(); redraw(); } }),
            h("button.small.danger", { text: "Remove", onclick: () => { sc.slots.splice(i, 1); this.sel.index = -1; changed(); this.renderSide(); redraw(); } })),
        form([
            ["Days", text(slot, "days", { placeholder: "every day (or 2, or 2, 4)", onChange: redraw, title: "A slot for some days wins over one for every day" })],
            ["From", h("span.row", null, text(slot, "from", { placeholder: "09:00", width: "80px", onChange: redraw }), "to", text(slot, "to", { placeholder: "12:00", width: "80px", onChange: redraw }))],
            ["Or all", text(slot, "period", { list: "dl-periods", placeholder: "a part of the day (instead of times)", onChange: redraw })],
            ["Rounds", h("span.row", null, "every", text(slot, "every", { number: true, width: "64px", placeholder: "min", onChange: redraw, title: "Within its times, the slot holds only part of every so many minutes (a watchman's rounds)" }),
                "for", text(slot, "lasts", { number: true, width: "64px", placeholder: "min", onChange: redraw }),
                "from", text(slot, "offset", { number: true, width: "64px", placeholder: "0", onChange: redraw, title: "minutes into each round" }))],
            ["Scene", text(slot, "scene", { list: "dl-scenes", onChange: () => { this.renderSide(); redraw(); } })],
            ["Facing", text(slot, "facing", { placeholder: "only in this facing (optional)" })],
            ["At the place", text(slot, "spot", { list: "dl-sched-spots", placeholder: "one of their click places there (optional)", onChange: redraw })],
            ["Doing", text(slot, "doing", { placeholder: "what they are doing (for you, and neo.doing)", onChange: redraw })],
            ["Pose", text(slot, "pose", { list: "dl-pictures", placeholder: "the place's picture then" })],
            ["Frame", text(slot, "frame", { number: true, placeholder: "a sprite's frame" })],
            ["Talk", text(slot, "talk", { list: "dl-conversations", placeholder: "the conversation a click starts then" })],
            ["Look", text(slot, "look", { placeholder: "said on a right click then" })],
        ]), condition(slot.when, "Holds when"));
    };
    SchedulesPage.prototype.personForm = function (sc, redraw) {
        const p = A().project;
        const away = sc.away || { scene: "", facing: "", doing: "" };
        const setAway = () => { sc.away = away.scene ? away : null; changed(); redraw(); };
        const places = S.whoPlaces(p).get(sc.who) || [];
        return h("div", null, h("h3", { text: sc.who }), form([
            ["Who", text(sc, "who", { onCommit: () => { this.build(); this.draw(); } })],
            ["When no slot holds", h("span.row", null, text(away, "scene", { list: "dl-scenes", placeholder: "nowhere", onChange: setAway }), text(away, "doing", { placeholder: "doing", onChange: setAway }))],
            ["Note", text(sc, "note", { area: true, rows: 2 })],
        ]), h("p.hint", { text: places.length ? "Shown at: " + places.map((x) => x.scene + "/" + x.place.id).join(", ") : "No click place shows " + sc.who + " yet: give a place (a person's shape) the Who " + sc.who + " in the scene editor." }),
        h("div.row", null, h("button.small", { text: "+ slot", onclick: () => { const s = S.newSlot(); s.scene = p.scenes[0] ? p.scenes[0].id : ""; sc.slots.push(s); this.sel = { sched: sc, index: sc.slots.length - 1 }; changed(); this.renderSide(); redraw(); } }),
            h("button.small.danger", { text: "Remove " + sc.who + "'s schedule", onclick: () => { if (!confirm("Remove " + sc.who + "'s schedule?")) return; p.schedules.splice(p.schedules.indexOf(sc), 1); this.sel = null; changed(); this.build(); this.draw(); } })));
    };
    SchedulesPage.prototype.rulesForm = function (redraw) {
        const p = A().project;
        const w = p.waiting, c = p.game.clock;
        const periodsText = { v: (c.periods || []).map((x) => x[0] + " " + x[1]).join("\n") };
        const periods = text(periodsText, "v", { area: true, rows: 5, placeholder: S.STOCK_PERIODS.map((x) => x[0] + " " + x[1]).join("\n"), onChange: (v) => {
            c.periods = String(v).split("\n").map((l) => l.trim().split(/\s+/)).filter((x) => x.length === 2 && S.isTime(x[1])).map((x) => [x[0], x[1]]);
            redraw();
        } });
        const namesText = { v: (c.day_names || []).join("\n") };
        const names = text(namesText, "v", { area: true, rows: 3, placeholder: "Day 1, Day 2...: one name a line", onChange: (v) => { c.day_names = String(v).split("\n").map((x) => x.trim()).filter(Boolean); } });
        return h("div", null,
            !c.on ? h("div.notice.warning", { text: "The game has no clock yet: turn it on in Game, Clock." }) : null,
            h("h3", { text: "The day's parts" }), h("p.hint", { text: "A name and its start, a line each, in order (a name may come twice: night at 00:00 and 22:00). Slots may hold for a part of the day; waiting may wait until one." }), periods,
            h("h3", { text: "Day names" }), names,
            h("h3", { text: "Waiting" }), form([
                [null, check(w, "on", "The player may wait (the clock moves on)")],
                [null, check(w, "menu", "A Wait entry in the menu")],
                ["Where", text(w, "scenes", { placeholder: "scenes, separated by commas (none: anywhere)" })],
                ["Not while", text(w, "not_when", { list: "dl-flags", placeholder: "flags, separated by commas" })],
                [null, check(w, "countdown", "Allowed while a countdown runs")],
                ["Refused", text(w, "refuse", { placeholder: "the player's words when it is not allowed" })],
                ["Said", text(w, "say", { placeholder: "words as time passes (optional)" })],
            ]),
            h("h3", { text: "The choices" }), root.NeoForms.table(w.choices, [{ key: "label", label: "Words", width: "120px", opts: { placeholder: "else from the time" } },
                { key: "minutes", label: "Minutes", width: "56px", opts: { number: true } },
                { key: "until", label: "Or until", width: "100px", opts: { list: "dl-wait-until", placeholder: "HH:MM, part, next, next_here, sleep" } }],
            () => ({ label: "", minutes: 60, until: "" }), { addLabel: "+ choice" }),
            h("h3", { text: "Sleeping" }), form([
                [null, check(w.sleep, "on", "The player may sleep (to the next morning)")],
                ["Where", text(w.sleep, "scenes", { placeholder: "scenes, separated by commas (none: anywhere)" })],
                ["Allowed from", h("span.row", null, text(w.sleep, "from", { width: "80px", placeholder: "21:00" }), "to", text(w.sleep, "to", { width: "80px", placeholder: "06:00" }))],
                ["Wakes at", text(w.sleep, "wake", { width: "80px", placeholder: "07:00" })],
                ["Too early", text(w.sleep, "too_early", { placeholder: "the player's words before it is allowed" })],
                ["Said", text(w.sleep, "say", { placeholder: "words on waking (optional)" })],
            ]), steps(w.sleep.on_wake, { label: "step on waking" }));
    };

    P.schedules = function (id) { return new SchedulesPage(id); };
    root.NeoSchedulesPage = SchedulesPage;
})(typeof self !== "undefined" ? self : globalThis);
