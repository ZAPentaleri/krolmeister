// Part of the Krolmeister Project (2019-2026).
// The inspector: the editor's side of the authoring link on the page (js/authoring.js holds the protocol and the
// model). A drawer at the right of the page, opened by Inspect (and by Play), while the game plays in the authoring
// player's window: the state (scene, clock, flags, values, items, the journal, tasks, timers, the conversation and
// puzzle open), each editable; a watch list; the history of changes with what caused each; breakpoints, pausing and
// stepping; jumps to a scene with its route's state and named start points; snapshots kept in the project; hot
// reload as the project is edited; and the game's log and errors.
//
// The window messages (any origin, as Play's hand-over):
//   editor → player   { type: "krol-author", cmd }           a command (docs/spec/neo-package-format.md, "The
//                                                             authoring link")
//   player → editor   { type: "krol-author-opened", protocol }  a game has opened: the editor says hello
//                     { type: "krol-author-reply", reply }    an answer, or a frame's reports
//                     { type: "krol-author-log", text }       a line of the engine's log
(function (root) {
    "use strict";
    if (typeof document === "undefined") return;
    const AU = root.NeoAuthoring, F = root.NeoFormat;
    const A = () => root.NeoApp;
    const { h } = root.NeoForms;
    const $ = (id) => document.getElementById(id);

    const ui = { open: false, tab: "state", session: null, connected: false, live: true, marks: null, pendingRestore: null,
        trial: false, timer: null, reloadTimer: null, notice: null, filter: "" };

    // ── the link to the player's window ────────────────────────────────────────
    function playerWindow() { return root.NeoPlay && root.NeoPlay.windowNow ? root.NeoPlay.windowNow() : null; }
    function newSession() {
        const s = new AU.Session({ send: (cmd) => { const w = playerWindow(); if (w && !w.closed) w.postMessage({ type: "krol-author", cmd }, "*"); } });
        if (ui.session) { s.watch = ui.session.watch; s.breaks = ui.session.breaks; }
        s.setProject(A().project);
        s.on((what) => { if (what === "paused" || what === "resumed" || what === "hello") draw(); else schedule(); });
        ui.session = s;
        return s;
    }
    root.addEventListener("message", async (e) => {
        const m = e.data;
        if (!m || typeof m.type !== "string" || !m.type.startsWith("krol-author")) return;
        const w = playerWindow();
        if (w && e.source !== w) return;
        if (m.type === "krol-author-opened") {
            const s = newSession();
            ui.connected = true;
            await s.start();
            if (ui.pendingRestore) {
                const r = await s.request({ cmd: "restore", state: ui.pendingRestore });
                ui.pendingRestore = null;
                say(r.restored ? "Restarted from where the game was." : "The game restarted, but its state could not be put back: " + misfitText(r), r.restored ? "success" : "warning");
            }
            draw();
        } else if (m.type === "krol-author-reply" && ui.session) {
            ui.session.receive({ type: "reply", reply: m.reply });
        } else if (m.type === "krol-author-log" && ui.session) {
            ui.session.receive({ type: "log", text: m.text });
        }
    });
    function misfitText(r) { return (r.misfits || []).map((x) => x.text).join("; ") || r.error || ""; }
    function ask(cmd) {
        if (!ui.session || !ui.connected) { say("No game is playing in the authoring player: press Play.", "warning"); return Promise.resolve({ ok: false }); }
        return ui.session.request(cmd).then((r) => { if (!r.ok && r.error) say(r.error, "danger"); return r; });
    }
    function say(text, role) { ui.notice = { text, role: role || "note" }; draw(); }
    // (The link for other pages: a voice's Play asks the game playing for the engine's babble, js/voice.js.)
    root.NeoAuthorLink = { connected: () => !!(ui.session && ui.connected), ask: (cmd) => ui.session.request(cmd) };

    // ── Play, edits and hot reload ─────────────────────────────────────────────
    function hook() {
        const app = A();
        const play = app.play, tryPuzzle = app.tryPuzzle, changed = app.changed;
        app.play = function () {
            ui.trial = false;
            ui.marks = app.project ? AU.packageMarks(app.project, app.files, app.playView) : null;
            ui.connected = false;
            const r = play.apply(this, arguments);
            if (app.project) show(true);
            return r;
        };
        app.tryPuzzle = function () {
            ui.trial = true;
            ui.marks = null;
            ui.connected = false;
            return tryPuzzle.apply(this, arguments);
        };
        app.changed = function () {
            const r = changed.apply(this, arguments);
            if (ui.connected && ui.live && !ui.trial) { clearTimeout(ui.reloadTimer); ui.reloadTimer = setTimeout(reload, 900); }
            return r;
        };
    }
    async function reload() {
        const app = A();
        if (!ui.connected || !app.project || ui.trial) return;
        let made;
        try { made = AU.reloadCommand(app.project, app.files, app.playView, ui.marks); } catch (e) { say("The project cannot be compiled for a reload: " + e.message, "danger"); return; }
        if (!made.count) return;
        const r = await ask(made.command);
        if (!r.ok) return;
        ui.marks = made.marks;
        ui.session.setProject(app.project);
        ui.restart = r.picked_up ? null : r.restart;
        if (r.picked_up) say("The game picked up the change" + (r.notes && r.notes.length > 1 ? " (" + r.notes.slice(1).join("; ") + ")" : "") + ".", "success");
        else say("This change needs a restart: " + r.restart.join("; ") + ".", "warning");
    }
    async function restartHere() {
        if (!ui.connected) return A().play();
        const snap = await ask({ cmd: "snapshot" });
        if (snap.ok) ui.pendingRestore = snap.state;
        ui.restart = null;
        A().play();
    }

    // ── the drawer ─────────────────────────────────────────────────────────────
    let drawer = null, body = null;
    function show(open) {
        ui.open = open;
        if (!drawer) build();
        drawer.hidden = !open;
        $("btnInspect").classList.toggle("on", open);
        $("btnInspect").setAttribute("aria-pressed", String(open));
        if (open) draw();
    }
    function build() {
        drawer = h("aside.inspector", { "aria-label": "Inspector" });
        body = h("div.inspector-body");
        drawer.append(body);
        document.querySelector(".main").append(drawer);
    }
    function schedule() { if (!ui.open || ui.timer) return; ui.timer = setTimeout(() => { ui.timer = null; draw(); }, 200); }

    const TABS = [["state", "State"], ["watch", "Watch"], ["history", "History"], ["breaks", "Breakpoints"], ["jump", "Jump"], ["snapshots", "Snapshots"], ["log", "Log"]];
    function draw() {
        if (!drawer || drawer.hidden) return;
        const s = ui.session;
        const focused = document.activeElement && drawer.contains(document.activeElement) && /^(INPUT|SELECT|TEXTAREA)$/.test(document.activeElement.tagName);
        if (focused && ui.tab === "state") return;  // (an edit being typed is not drawn over)
        body.textContent = "";
        const paused = s && s.paused;
        const status = !ui.connected ? "Not connected: press Play (the authoring player must be open)"
            : paused ? "Paused: " + (paused.text || paused.kind) + ((paused.also || []).length ? " (also: " + paused.also.map((x) => x.text).join("; ") + ")" : "")
            : "Playing" + (s.state ? " · " + (s.state.scene || "") + (s.state.facing ? " (" + s.state.facing + ")" : "") + " · " + (s.state.clock ? s.state.clock.text : "") : "");
        body.append(h("div.inspector-head", null,
            h("strong", { text: "Inspector" }), h("span.hint.grow", { text: status }),
            h("button.small", { text: "Back", title: "Hide the inspector", onclick: () => show(false) })));
        body.append(h("div.row.inspector-controls", null,
            paused ? h("button.small.primary", { text: "Resume", onclick: () => ask({ cmd: "resume" }) }) : h("button.small", { text: "Pause", onclick: () => ask({ cmd: "pause" }), disabled: !ui.connected }),
            h("button.small", { text: "Step a frame", disabled: !paused, onclick: () => ask({ cmd: "step", frames: 1 }) }),
            h("button.small", { text: "Step to the next change", disabled: !paused, onclick: () => ask({ cmd: "step", to: "change" }) }),
            h("label.hint", null, h("input", { type: "checkbox", checked: ui.live, onchange: (e) => { ui.live = e.target.checked; } }), " Live reload"),
            h("button.small", { text: "Reload now", disabled: !ui.connected || ui.trial, onclick: () => { ui.marks = null; reload(); } }),
            h("button.small", { text: "Restart here", title: "Play the project as it is now, from where the game is", disabled: !ui.connected, onclick: restartHere })));
        if (ui.notice) body.append(h("div.notice." + ui.notice.role, null, ui.notice.text, " ", h("button.small", { text: "Back", onclick: () => { ui.notice = null; draw(); } })));
        if (paused && paused.event && paused.event.locals) body.append(localsCard(paused.event));
        const tabs = h("div.tabs");
        for (const [k, label] of TABS) tabs.append(h("button.small" + (ui.tab === k ? ".on" : ""), { text: label, onclick: () => { ui.tab = k; draw(); } }));
        body.append(tabs);
        const pane = h("div.inspector-pane");
        body.append(pane);
        ({ state: drawState, watch: drawWatch, history: drawHistory, breaks: drawBreaks, jump: drawJump, snapshots: drawSnapshots, log: drawLog })[ui.tab](pane);
    }
    function localsCard(ev) {
        const rows = Object.entries(ev.locals || {}).map(([k, v]) => h("tr", null, h("td", { text: k }), h("td.mono", { text: AU.show(v) })));
        return h("div.card", null, h("div.hint", { text: "At " + AU.lineText({ source: ev.source, line: ev.line }, ui.session.map) + ", the running steps' own values:" }),
            rows.length ? h("table.list-table", null, rows) : h("div.hint", { text: "(none)" }));
    }

    // (A value typed: true, false, a number, or text.)
    function typed(v) { const t = String(v).trim(); if (t === "true") return true; if (t === "false") return false; if (t !== "" && isFinite(Number(t))) return Number(t); return t; }
    function watchButton(kind, name) {
        const on = ui.session && ui.session.watch.some((w) => w.kind === kind && w.name === name);
        const b = h("button.small.icon" + (on ? ".on" : ""), { text: "+", title: on ? "Watched" : "Watch", "aria-label": (on ? "Watched: " : "Watch ") + name,
            "aria-pressed": String(on), onclick: () => { if (!on) ui.session.watch.push({ kind, name }); draw(); } });
        // (The design's icons: the add icon to watch, the done icon once watched.)
        const T = root.NeoTheme;
        if (T && T.icon) { b.textContent = ""; b.append(T.icon(on ? "check" : "add")); }
        return b;
    }
    function section(title, ...kids) { return h("div.card", null, h("div.card-head", null, h("strong", { text: title })), ...kids); }

    function drawState(pane) {
        const s = ui.session, st = s && s.state;
        if (!st) { pane.append(h("p.hint", { text: "The game's state shows here once it plays." })); return; }
        const p = A().project;
        // Scene and clock.
        const sceneSel = h("select", null, p.scenes.map((x) => h("option", { value: x.id, text: x.title ? x.title + " (" + x.id + ")" : x.id, selected: x.id === st.scene })));
        const day = h("input", { type: "number", value: st.clock.day, style: "width:5em" });
        const time = h("input", { type: "time", value: st.clock.time });
        pane.append(section("Where and when",
            h("div.row", null, "Scene", sceneSel, h("button.small", { text: "Go", onclick: () => ask({ cmd: "go", scene: sceneSel.value }) })),
            h("div.row", null, "Day", day, "Time", time, h("button.small", { text: "Set the clock", onclick: () => ask({ cmd: "clock", day: Number(day.value), time: time.value }) })),
            h("div.hint", { text: [st.talk ? "Conversation: " + st.talk.conversation + ", part " + st.talk.node : "", st.puzzle ? "Puzzle open: " + st.puzzle.puzzle : "",
                st.countdown ? "Countdown: " + Math.ceil(st.countdown.left / 1000) + " s" : "", st.ending ? "Ended: " + st.ending.kind : "", "Played " + Math.round(st.playtime / 1000) + " s"].filter(Boolean).join(" · ") })));
        // Flags.
        const flagRows = Object.keys(st.flags).sort().map((k) => h("tr", null, h("td", { text: k }),
            h("td", null, h("input", { type: "checkbox", checked: st.flags[k] === true, onchange: (e) => ask({ cmd: "set", what: "flag", name: k, value: e.target.checked }) })),
            h("td", null, watchButton("flag", k))));
        const newFlag = h("input", { list: "dl-flags", placeholder: "flag" });
        pane.append(section("Flags", h("table.list-table", null, flagRows),
            h("div.row", null, newFlag, h("button.small", { text: "+ Set flag", onclick: () => newFlag.value && ask({ cmd: "set", what: "flag", name: newFlag.value.trim(), value: true }) }))));
        // Values.
        const valueRows = [];
        for (const [what, store] of [["var", st.vars], ["keep", st.keep || {}]]) {
            for (const k of Object.keys(store).sort()) {
                const input = h("input", { value: AU.show(store[k]).replace(/^"|"$/g, "") });
                input.addEventListener("change", () => ask({ cmd: "set", what, name: k, value: typed(input.value) }));
                valueRows.push(h("tr", null, h("td", { text: (what === "keep" ? "keep." : "") + k }), h("td", null, input), h("td", null, watchButton(what, k))));
            }
        }
        const newVar = h("input", { list: "dl-vars", placeholder: "value name" }), newVal = h("input", { placeholder: "value" });
        pane.append(section("Values", h("table.list-table", null, valueRows),
            h("div.row", null, newVar, newVal, h("button.small", { text: "+ Set value", onclick: () => newVar.value && ask({ cmd: "set", what: "var", name: newVar.value.trim(), value: typed(newVal.value) }) }))));
        // Items.
        const itemSel = h("select", null, p.items.filter((x) => !st.items.includes(x.id)).map((x) => h("option", { value: x.id, text: x.name || x.id })));
        pane.append(section("Items carried",
            h("div", null, st.items.length ? st.items.map((it) => h("div.row", null, h("span.grow", { text: it + (st.hand === it ? " (in hand)" : "") }), watchButton("item", it),
                h("button.small", { text: "Remove", onclick: () => ask({ cmd: "take", item: it }) }))) : h("span.hint", { text: "(none)" })),
            h("div.row", null, itemSel, h("button.small", { text: "+ Give", disabled: !itemSel.options.length, onclick: () => ask({ cmd: "give", item: itemSel.value }) }))));
        // Journal and tasks.
        const jSel = h("select", null, p.journal.filter((j) => !st.journal.some((e) => e.id === j.id)).map((j) => h("option", { value: j.id, text: j.id })));
        pane.append(section("Journal",
            ...st.journal.map((e) => h("div.row", null, h("span.grow", { text: e.text }), h("button.small", { text: "Remove", onclick: () => ask({ cmd: "journal", id: e.id, remove: true }) }))),
            h("div.row", null, jSel, h("button.small", { text: "+ Add entry", disabled: !jSel.options.length, onclick: () => { const j = p.journal.find((x) => x.id === jSel.value); ask({ cmd: "journal", id: j.id, text: j.text }); } }))));
        const tSel = h("select", null, p.tasks.filter((t) => !st.tasks.some((x) => x.id === t.id)).map((t) => h("option", { value: t.id, text: t.id })));
        pane.append(section("Tasks",
            ...st.tasks.map((t) => h("label.row", null, h("input", { type: "checkbox", checked: t.done, onchange: (e) => ask({ cmd: "task", id: t.id, done: e.target.checked }) }), t.text)),
            h("div.row", null, tSel, h("button.small", { text: "+ Add task", disabled: !tSel.options.length, onclick: () => { const t = p.tasks.find((x) => x.id === tSel.value); ask({ cmd: "task", id: t.id, text: t.text, done: false }); } }))));
        // Timers.
        const timers = Object.entries(st.timers || {});
        pane.append(section("Timers and alarms",
            ...timers.map(([name, t]) => h("div.row", null, h("span.grow", { text: name + ": " + Math.ceil(t.left / 100) / 10 + " s" + (t.every ? ", every " + t.every / 1000 + " s" : "") }),
                h("button.small", { text: "Now", title: "Run out now", onclick: () => ask({ cmd: "timer", name, ms: 1 }) }), h("button.small", { text: "Remove", onclick: () => ask({ cmd: "timer", name, stop: true }) }))),
            ...(st.alarms || []).map((a) => h("div.hint", { text: "Alarm: " + a.handler + " at " + a.time + (a.day ? " on day " + a.day : "") })),
            timers.length || (st.alarms || []).length ? null : h("span.hint", { text: "(none)" })));
    }

    async function drawWatch(pane) {
        const s = ui.session;
        if (!s) { pane.append(h("p.hint", { text: "Nothing to watch until the game plays." })); return; }
        const list = h("table.list-table");
        pane.append(list);
        const kind = h("select", null, [["flag", "Flag"], ["var", "Value"], ["keep", "Kept value"], ["item", "Item carried"], ["lua", "Lua expression"]].map(([v, l]) => h("option", { value: v, text: l })));
        const name = h("input", { placeholder: "name, or a Lua expression such as neo.clock.time()" });
        pane.append(h("div.row", null, kind, name, h("button.small", { text: "+ Watch", onclick: () => { if (name.value.trim()) { s.watch.push({ kind: kind.value, name: name.value.trim() }); draw(); } } })));
        const values = ui.connected ? await s.watchValues() : s.watch.map((w) => ({ watch: w, value: undefined }));
        values.forEach(({ watch, value }, i) => list.append(h("tr", null, h("td", { text: watch.kind }), h("td", { text: watch.name }), h("td.mono", { text: AU.show(value) }),
            h("td", null, h("button.small", { text: "Remove", onclick: () => { s.watch.splice(i, 1); draw(); } })))));
        if (!values.length) list.append(h("tr", null, h("td.hint", { text: "Nothing watched: add flags, values, items or Lua here, or with Watch (+) on the State tab." })));
    }

    function openWhere(w) {
        if (!w) return;
        if (w.kind === "scene") A().open({ kind: "scene", id: w.id, place: w.place, facing: w.facing });
        else if (w.kind === "conversation") A().open({ kind: "conversation", id: w.id, node: w.node });
        else if (w.kind === "game") A().open({ kind: "game" });
        else A().open({ kind: w.kind, id: w.id });
    }
    function stepLink(ev, text) {
        const e = ev && ev.at && ui.session.map && ev.at.source === ui.session.map.source ? ui.session.map.at(ev.at.line) : null;
        if (!e) return h("span.hint", { text });
        return h("a", { href: "#", text, onclick: (x) => { x.preventDefault(); openWhere(e.where); } });
    }
    function drawHistory(pane) {
        const s = ui.session;
        if (!s) { pane.append(h("p.hint", { text: "The history shows here once the game plays." })); return; }
        const filter = h("input", { placeholder: "Filter: a flag, an item, a scene, a cause...", value: ui.filter });
        filter.addEventListener("input", () => { ui.filter = filter.value; draw(); filter.focus(); });
        pane.append(h("div.row", null, filter, h("span.hint", { text: s.history.length + " changes" })));
        const t = h("table.list-table");
        const f = ui.filter.toLowerCase();
        const rows = s.history.filter((e) => !f || (e.text + " " + e.cause + " " + e.step).toLowerCase().includes(f)).slice(-300).reverse();
        for (const e of rows) {
            t.append(h("tr.history-" + e.kind, null, h("td.hint", { text: (e.t / 1000).toFixed(1) + " s" }), h("td", { text: e.text }),
                h("td.hint", { text: e.cause }), h("td", null, e.step ? stepLink(e.ev, e.step) : null)));
        }
        pane.append(t);
    }

    const BREAK_KINDS = [["flag", "A flag changes"], ["var", "A value changes"], ["item", "An item is given or taken"], ["scene", "A scene is entered"],
        ["talk", "A conversation begins"], ["puzzle_open", "A puzzle opens"], ["puzzle_solved", "A puzzle is solved"], ["step", "A step runs"],
        ["line", "A line of Lua runs"], ["error", "A script error"]];
    function breakText(b) {
        const k = (BREAK_KINDS.find(([v]) => v === b.kind) || [0, b.kind])[1];
        if (b.kind === "step") { const e = ui.session.map && ui.session.map.find(b.step); return k + ": " + (e ? e.label : "(a step no longer there)"); }
        if (b.kind === "line") return k + ": " + b.source + " line " + b.line;
        const what = b.name || b.scene || b.puzzle || b.conversation || b.item || "any";
        return k + ": " + what + (b.value !== undefined && b.value !== "" ? " " + (b.op || "=") + " " + b.value : "");
    }
    function drawBreaks(pane) {
        const s = ui.session || newSession();
        const send = () => { if (ui.connected) s.sendBreaks(); draw(); };
        for (const [i, b] of s.breaks.entries()) {
            pane.append(h("div.row", null, h("input", { type: "checkbox", checked: b.on !== false, title: "On", onchange: (e) => { b.on = e.target.checked; send(); } }),
                h("span.grow", { text: breakText(b) }), h("button.small", { text: "Remove", onclick: () => { s.breaks.splice(i, 1); send(); } })));
        }
        if (!s.breaks.length) pane.append(h("p.hint", { text: "No breakpoints. The game pauses at the end of the frame in which one holds; then step or resume." }));
        const p = A().project;
        const kind = h("select", null, BREAK_KINDS.map(([v, l]) => h("option", { value: v, text: l })));
        const fields = h("div.row");
        const form = {};
        const field = (key, el) => { form[key] = el; fields.append(el); };
        const refill = () => {
            fields.textContent = "";
            for (const k of Object.keys(form)) delete form[k];
            const k = kind.value;
            if (k === "flag" || k === "var") { field("name", h("input", { list: k === "flag" ? "dl-flags" : "dl-vars", placeholder: "name (none: any)" })); if (k === "var") field("op", h("select", null, ["=", "~=", "<", "<=", ">", ">="].map((o) => h("option", { value: o, text: o })))); field("value", h("input", { placeholder: k === "flag" ? "becomes (none: any change)" : "value (none: any change)" })); }
            if (k === "item") field("item", h("input", { list: "dl-items", placeholder: "item (none: any)" }));
            if (k === "scene") field("scene", h("select", null, [h("option", { value: "", text: "any scene" })].concat(p.scenes.map((x) => h("option", { value: x.id, text: x.id })))));
            if (k === "talk") field("conversation", h("select", null, [h("option", { value: "", text: "any" })].concat(p.conversations.map((x) => h("option", { value: x.id, text: x.id })))));
            if (k === "puzzle_open" || k === "puzzle_solved") field("puzzle", h("select", null, [h("option", { value: "", text: "any puzzle" })].concat(p.puzzles.map((x) => h("option", { value: x.id, text: x.id })))));
            if (k === "step") field("step", h("select", null, ((s.map && s.map.steps) || []).filter((e) => e.line).map((e) => h("option", { value: String(e.id), text: e.label }))));
            if (k === "line") { field("source", h("input", { list: "dl-scripts", placeholder: "game.lua or scripts/x.lua", value: F.MAIN_SCRIPT })); field("line", h("input", { type: "number", min: 1, placeholder: "line" })); }
        };
        kind.addEventListener("change", refill);
        refill();
        pane.append(h("div.card", null, h("div.card-head", null, h("strong", { text: "+ Breakpoint" })), h("div.row", null, kind), fields,
            h("div.row", null, h("button.small.primary", { text: "+ Breakpoint", onclick: () => {
                const b = { kind: kind.value };
                for (const [key, el] of Object.entries(form)) if (el.value !== "") b[key] = key === "value" ? typed(el.value) : key === "line" || key === "step" ? Number(el.value) : el.value;
                if (b.kind === "flag" && b.value === undefined) delete b.value;
                s.breaks.push(b);
                send();
            } }))));
    }

    // A jump's own values, as lines: "flag NAME = true", "value NAME = 3", "item ID", "without ID", "clock DAY HH:MM".
    function overFromText(t) {
        const over = { flags: {}, vars: {}, items: [], without: [] };
        for (const line of String(t || "").split("\n").map((x) => x.trim()).filter(Boolean)) {
            let m;
            if ((m = line.match(/^flag\s+(\S+)\s*(?:=\s*(\S+))?$/))) over.flags[m[1]] = m[2] === undefined ? true : typed(m[2]);
            else if ((m = line.match(/^value\s+(\S+)\s*=\s*(.*)$/))) over.vars[m[1]] = typed(m[2]);
            else if ((m = line.match(/^item\s+(\S+)$/))) over.items.push(m[1]);
            else if ((m = line.match(/^without\s+(\S+)$/))) over.without.push(m[1]);
            else if ((m = line.match(/^clock\s+(\d+)(?:\s+(\d{1,2}:\d\d))?$/))) over.clock = { day: Number(m[1]), time: m[2] };
            else if ((m = line.match(/^level\s+(\S+)$/))) over.difficulty = m[1];
        }
        return over;
    }
    function overToText(o) {
        o = o || {};
        return [].concat(Object.entries(o.flags || {}).map(([k, v]) => "flag " + k + " = " + v), Object.entries(o.vars || {}).map(([k, v]) => "value " + k + " = " + v),
            (o.items || []).map((x) => "item " + x), (o.without || []).map((x) => "without " + x), o.clock ? ["clock " + (o.clock.day || 1) + (o.clock.time ? " " + o.clock.time : "")] : [],
            o.difficulty ? ["level " + o.difficulty] : []).join("\n");
    }
    function setStarts(list) { A().setFile(AU.STARTS, AU.startsText(list)); }
    function drawJump(pane) {
        const app = A(), p = app.project;
        const sceneSel = h("select", null, p.scenes.map((x) => h("option", { value: x.id, text: x.title ? x.title + " (" + x.id + ")" : x.id, selected: ui.jumpScene === x.id })));
        const facingSel = h("select");
        const over = h("textarea.mono", { rows: 3, placeholder: "Values over the route's, a line each: flag NAME = true · value NAME = 3 · item ID · without ID · clock 2 14:30 · level ID", value: ui.jumpOver || "" });
        over.addEventListener("input", () => { ui.jumpOver = over.value; });
        const preview = h("div.card");
        const fill = () => {
            ui.jumpScene = sceneSel.value;
            const sc = p.scenes.find((x) => x.id === sceneSel.value);
            facingSel.textContent = "";
            facingSel.append(h("option", { value: "", text: "its first facing" }));
            for (const f of (sc && sc.facings) || []) facingSel.append(h("option", { value: f.id, text: f.id }));
            const route = AU.routeTo(p, app.files, sceneSel.value);
            preview.textContent = "";
            preview.append(h("div.hint", { text: "On the way: " + route.boxes.map((b) => b.label).join(" → ") }),
                h("div", { text: "Flags: " + (Object.keys(route.set.flags).join(", ") || "none") }),
                h("div", { text: "Items: " + (route.set.items.join(", ") || "none") }),
                route.set.tasks.length ? h("div", { text: "Tasks: " + route.set.tasks.map((t) => t.id + (t.done ? " (done)" : "")).join(", ") }) : null,
                ...route.notes.map((n) => h("div.notice.warning", { text: n })));
        };
        sceneSel.addEventListener("change", fill);
        fill();
        const jump = (scene, facing, o) => ask(AU.startCommand(AU.routeTo(p, app.files, scene, facing), o)).then((r) => { if (r.ok) say("Jumped to " + scene + ".", "success"); });
        pane.append(section("Jump to a scene",
            h("p.hint", { text: "A new game at the scene, with the state a route there gives: the steps on the way, from the progression chart, set its flags, values, items, tasks and journal." }),
            h("div.row", null, sceneSel, facingSel), preview, over,
            h("div.row", null, h("button.small.primary", { text: "Jump", disabled: !ui.connected, onclick: () => jump(sceneSel.value, facingSel.value, overFromText(over.value)) }),
                h("button.small", { text: "Save as a start point…", onclick: () => {
                    const name = root.prompt("A name for this start point (for example: day 3, after the radio)");
                    if (!name) return;
                    const list = AU.readStarts(app.files).filter((x) => x.name !== name);
                    list.push({ name, scene: sceneSel.value, facing: facingSel.value || undefined, over: overFromText(over.value) });
                    setStarts(list);
                    draw();
                } }))));
        const starts = AU.readStarts(app.files);
        pane.append(section("Start points",
            starts.length ? null : h("p.hint", { text: "None yet. They are kept in the project's " + AU.STARTS + ", which the package leaves out." }),
            ...starts.map((sp, i) => h("div.row", null, h("span.grow", { text: sp.name + " · " + sp.scene + (overToText(sp.over) ? " · " + overToText(sp.over).replace(/\n/g, ", ") : "") }),
                h("button.small", { text: "Jump", disabled: !ui.connected, onclick: () => jump(sp.scene, sp.facing, sp.over) }),
                h("button.small", { text: "Edit", onclick: () => { ui.jumpScene = sp.scene; ui.jumpOver = overToText(sp.over); draw(); } }),
                h("button.small", { text: "Remove", onclick: () => { starts.splice(i, 1); setStarts(starts); draw(); } })))));
    }

    function drawSnapshots(pane) {
        const app = A();
        pane.append(h("div.row", null, h("button.small.primary", { text: "Take a snapshot…", disabled: !ui.connected, onclick: async () => {
            const st = ui.session.state || {};
            const name = root.prompt("A name for the snapshot", (st.scene || "snapshot") + ", " + (st.clock ? st.clock.text : ""));
            if (!name) return;
            const r = await ask({ cmd: "snapshot" });
            if (!r.ok) return;
            const record = AU.snapshotRecord(name, r, { scene: st.scene, facing: st.facing, flags: st.flags, vars: st.vars, items: st.items }, app.project);
            app.setFile(AU.snapshotPath(name), JSON.stringify(record, null, 1) + "\n");
            say("Snapshot kept in " + AU.snapshotPath(name) + " (saved with the project; the package leaves it out).", "success");
        } }), h("span.hint", { text: "Kept in the project's " + AU.SNAPSHOTS })));
        const snaps = AU.readSnapshots(app.files);
        if (!snaps.length) pane.append(h("p.hint", { text: "No snapshots yet." }));
        for (const sn of snaps) {
            const notes = AU.snapshotNotes(sn, app.project);
            pane.append(h("div.card", null, h("div.card-head", null, h("strong.grow", { text: sn.name }), h("span.hint", { text: new Date(sn.made).toLocaleString() }),
                h("button.small", { text: "Restore", disabled: !ui.connected, onclick: async () => {
                    const r = await ask({ cmd: "restore", state: sn.state });
                    if (r.ok) say(r.restored ? "Restored " + sn.name + (r.misfits.length ? ": but " + misfitText(r) : ".") : "Not restored: " + misfitText(r), r.restored ? (r.misfits.length ? "warning" : "success") : "danger");
                } })),
                h("div.hint", { text: [sn.about.title || sn.about.scene, sn.about.clock, (sn.about.items || []).join(", ")].filter(Boolean).join(" · ") }),
                ...notes.map((n) => h("div.notice.warning", { text: n }))));
        }
    }

    function drawLog(pane) {
        const s = ui.session;
        if (!s) { pane.append(h("p.hint", { text: "The game's log shows here once it plays." })); return; }
        const t = h("div.inspector-log.mono");
        for (const e of s.log.slice(-400)) {
            if (e.ev === "error") t.append(h("div.notice.danger", null, e.text, e.where ? h("div", null, "at ", stepLink({ at: { source: e.source, line: e.line } }, e.where)) : null,
                e.causeText ? h("div.hint", { text: "while: " + e.causeText }) : null));
            else t.append(h("div", { text: e.text }));
        }
        pane.append(t);
    }

    // ── on the page ────────────────────────────────────────────────────────────
    function setUp() {
        const play = $("btnPlay");
        if (!play || $("btnInspect")) return;
        const b = h("button", { id: "btnInspect", title: "The inspector: the game's state while it plays, breakpoints, jumps, snapshots", text: "Inspect" });
        b.setAttribute("aria-pressed", "false");
        b.addEventListener("click", () => { if (A().project) show(!ui.open); });
        play.after(b);
        hook();
    }
    setUp();
    root.NeoInspector = { show, ui, overFromText, overToText };
})(typeof self !== "undefined" ? self : globalThis);
