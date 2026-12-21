// Part of the Krolmeister Project (2019-2026).
// Check solvable on the page (js/solvability.js holds the model): a button on the Progression page that has the
// authoring player play the game through by its own rules, and the report beside the chart (winnable or not, the
// route found and its steps, the endings, dead ends, puzzles not solved, script errors and content no route
// reaches), each problem opening what is at fault and, where it has one, replaying the way there in the player; and
// a Check solvable button beside each puzzle's Try it, for that puzzle alone. It runs over the inspector's link
// (js/authoring-panel.js), opening the player with Play when none is connected.
(function (root) {
    "use strict";
    if (typeof document === "undefined") return;
    const SV = root.NeoSolve;
    const A = () => root.NeoApp;
    const { h } = root.NeoForms;
    // (A button with an icon of the design language's set before its words.)
    const iconButton = (icon, label, attrs) => {
        const b = h("button.small", attrs);
        if (root.NeoTheme && root.NeoTheme.icon) b.append(root.NeoTheme.icon(icon));
        b.append(document.createTextNode(label));
        return b;
    };

    const ui = { running: false, status: "", result: null, error: null, stop: false, settings: {}, fast: 4, puzzle: null };

    // The inspector's session, once the player is connected (Play opens it, if need be).
    async function connected(open) {
        const I = root.NeoInspector;
        if (!I) throw new Error("this editor has no authoring link");
        if (!(I.ui.connected && I.ui.session)) {
            open();
            for (let i = 0; i < 100 && !(I.ui.connected && I.ui.session); i++) await new Promise((r) => setTimeout(r, 200));
        }
        if (!(I.ui.connected && I.ui.session)) throw new Error("the authoring player did not connect (is its address right, and is it the authoring build?)");
        return I.ui.session;
    }

    async function run(more, open, redraw) {
        if (ui.running) return;
        ui.running = true;
        ui.stop = false;
        ui.error = null;
        ui.status = "Opening the player…";
        redraw();
        try {
            const session = await connected(open);
            ui.status = "Solving…";
            redraw();
            const options = SV.options(ui.settings, more);
            ui.result = await SV.run(session, options, (status) => { ui.status = status; redraw(); }, () => ui.stop);
            ui.result.options = options;
            ui.result.puzzle = more && more.puzzle;
        } catch (e) {
            ui.error = e.message;
        }
        ui.running = false;
        redraw();
    }

    async function watch(lines, upto) {
        const I = root.NeoInspector;
        if (!(I && I.ui.connected && I.ui.session)) { A().toast("Press Play first: the route is replayed in the authoring player.", 6000); return; }
        const r = await I.ui.session.request(SV.watchCommand(lines, upto, ui.fast, ui.result && ui.result.options && ui.result.options.options));
        if (!r.ok) A().toast("The route could not be replayed: " + (r.error || "?"), 8000);
        const w = root.NeoPlay && root.NeoPlay.windowNow && root.NeoPlay.windowNow();
        if (w) w.focus();
    }

    function openTarget(t) {
        if (!t) return;
        const app = A();
        if (t.kind === "scene" && !app.find("scene", t.id)) return app.toast("The scene " + t.id + " is not in the project (made in Lua?).", 5000);
        app.open(t);
    }

    // ── the report ─────────────────────────────────────────────────────────────
    function reportPane(redraw) {
        const pane = h("div.solve-report");
        const settings = h("details.solve-settings", null, h("summary", { text: "Settings" }),
            ...SV.SETTINGS.map((s) => h("label.row", null, h("span.grow", { text: s.label }),
                h("input", { type: "number", min: 1, value: ui.settings[s.id] != null ? ui.settings[s.id] : s.def, style: "width:90px",
                    oninput: (e) => { ui.settings[s.id] = e.target.value; } }))),
            h("label.row", null, h("span.grow", { text: "Replay speed (route frames a frame)" }),
                h("input", { type: "number", min: 1, max: 30, value: ui.fast, style: "width:90px", oninput: (e) => { ui.fast = Math.max(1, Number(e.target.value) || 1); } })));
        pane.append(h("div.row", null,
            ui.running ? h("button.small", { text: "Stop", onclick: () => { ui.stop = true; } }) : null,
            h("span.hint.grow", { text: ui.running ? ui.status : ui.error ? "" : ui.result ? "" : "Check solvable plays the game through in the authoring player by its own rules: places, items, replies and puzzles, with no route written by hand." })),
            settings);
        if (ui.error) pane.append(h("div.notice.danger", { text: "The check stopped: " + ui.error }));
        const res = ui.result;
        if (!res || ui.running) return pane;
        const rep = res.report;
        pane.append(h("div.notice." + (rep.winnable || (rep.mode !== "game" && !SV.problems(rep).some((p) => p.level === "error")) ? "success" : "danger"), { text: SV.summary(rep) }));
        // Problems.
        const problems = SV.problems(rep);
        if (problems.length) {
            const list = h("ul.problems-list.solve-problems");
            for (const pr of problems) {
                list.append(h("li", null, h("span.lv-" + pr.level, { text: "● " }), pr.text, " ",
                    pr.target ? h("button.small", { text: "Open", onclick: () => openTarget(pr.target) }) : null,
                    pr.lines && pr.lines.length ? iconButton("play", "Replay to here", { title: "Play the way there in the player", onclick: () => watch(pr.lines) }) : null));
            }
            pane.append(h("div.card", null, h("div.card-head", null, h("strong", { text: "Problems" })), list));
        }
        // The route.
        if (rep.route) {
            const steps = SV.steps(rep);
            const list = h("ol.solve-steps");
            for (const st of steps) {
                list.append(h("li", null, h("span.mono", { text: st.at || "" }), " ", st.step, " ",
                    st.target ? h("button.small", { text: "Open", onclick: () => openTarget(st.target) }) : null,
                    iconButton("play", "Replay to here", { title: "Play the route in the player up to this step", onclick: () => watch(res.lines, st.upto) })));
            }
            pane.append(h("div.card", null, h("div.card-head", null, h("strong", { text: "Route found (" + rep.route.actions + " actions)" }),
                h("span.grow"),
                iconButton("play", "Replay", { title: "Play the whole route in the player", onclick: () => watch(res.lines) }),
                h("button.small", { text: "Save as a test", title: "Kept in the project as tests/solved-route.txt: a script for krolneo --script", onclick: () => {
                    A().setFile("tests/solved-route.txt", res.route);
                    A().toast("Kept as tests/solved-route.txt.", 4000);
                } })), list));
        }
        // Endings and puzzles.
        if ((rep.endings || []).length) {
            pane.append(h("div.card", null, h("div.card-head", null, h("strong", { text: "Endings reached" })),
                h("ul", null, ...rep.endings.map((e) => h("li", { text: (e.kind === "win" ? "Won" : "Lost") + " in " + e.actions + " actions: " + (e.text || "") })))));
        }
        if ((rep.puzzles || []).length) {
            pane.append(h("div.card", null, h("div.card-head", null, h("strong", { text: "Puzzles" })),
                h("ul", null, ...rep.puzzles.map((z) => h("li", null, h("span.lv-" + (z.solved ? "success" : z.how ? "note" : "error"), { text: "● " }),
                    z.id + ": " + (z.solved ? "solved by " + z.how + (z.steps != null ? " (" + z.steps + " actions)" : "") : "not solved: " + (z.why || "")), " ",
                    h("button.small", { text: "Open", onclick: () => openTarget({ kind: "puzzle", id: z.id }) }))))));
        }
        const st = rep.stats || {};
        pane.append(h("p.hint", { text: "Searched " + (st.states || 0) + " states and explored " + (st.explored || 0) + " (" + (st.commands || 0) + " commands)" +
            (st.find_budget_spent || st.explore_budget_spent ? "; a budget ran out, so raise it in Settings for a fuller check" : "") + "." }));
        return pane;
    }

    // ── on the Progression page ───────────────────────────────────────────────
    function onProgress(view) {
        const top = view.el.querySelector(".scene-top");
        const aside = h("aside.solve-aside");
        const redraw = () => { aside.textContent = ""; aside.append(reportPane(redraw)); button.disabled = ui.running; };
        const button = h("button.small.primary", { text: "Check solvable", title: "Play the game through in the authoring player to prove it can be won", onclick: () => {
            ui.puzzle = null;
            run({}, () => A().play(), redraw);
        } });
        if (top) top.append(button);
        const row = h("div.solve-row");
        view.wrap.replaceWith(row);
        row.append(view.wrap, aside);
        redraw();
    }
    if (root.ProgressView) {
        const Base = root.ProgressView;
        const Wrapped = function () {
            const v = new Base();
            try { onProgress(v); } catch (e) { console.error(e); }
            return v;
        };
        Wrapped.prototype = Base.prototype;
        root.ProgressView = Wrapped;
    }

    // ── beside a puzzle's Try it ──────────────────────────────────────────────
    function onTryRow(row) {
        if (row.querySelector(".solve-try")) return;
        const out = h("div.solve-try-out");
        const redraw = () => {
            out.textContent = "";
            if (ui.running) out.append(h("span.hint", { text: ui.status }));
            else if (ui.error) out.append(h("span.lv-error", { text: "The check stopped: " + ui.error }));
            else if (ui.result && ui.result.puzzle && ui.result.report.mode === "puzzle") out.append(h("span.hint", { text: SV.summary(ui.result.report) }));
        };
        const b = h("button.small.solve-try", { text: "Check solvable", title: "Try this puzzle alone in the authoring player and have the solver solve it", onclick: () => {
            const cur = A().current;
            if (!cur || cur.kind !== "puzzle") return;
            const sel = row.querySelector("select");
            const easier = [...row.querySelectorAll("input[type=checkbox]")].find((x) => !x.className);
            const trial = { puzzle: cur.id, level: sel ? sel.value : undefined, easier: !!(easier && easier.checked) };
            run({ mode: "puzzle", puzzle: cur.id }, () => A().tryPuzzle(trial), redraw);
        } });
        row.append(b);
        row.after(out);
        redraw();
    }
    new MutationObserver(() => { for (const row of document.querySelectorAll(".try-row")) onTryRow(row); })
        .observe(document.body, { childList: true, subtree: true });

    root.NeoSolvePanel = { ui, run, watch };
})(typeof self !== "undefined" ? self : globalThis);
