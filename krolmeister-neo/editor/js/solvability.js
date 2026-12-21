// Part of the Krolmeister Project (2019-2026).
// Check solvable: the editor's side of the solver (runtime/51_authoring_solver.lua), which plays the game through by
// its own rules in the authoring player, with no route written by hand. This holds the model, with no page needed
// (tests/solvable.js runs it in Node): the run over the authoring link (the command "solve": begin, step, report,
// route, watch), the settings it is given, and the report read as problems, each with what to open in the editor
// (the scene, place, item, conversation, puzzle or route step at fault) and the commands that replay the way there.
// js/solvability-panel.js is the page's part.
(function (root) {
    "use strict";

    const SV = {};

    // The solver's settings the editor offers, with their defaults (the runtime's own, R.solver.defaults).
    SV.SETTINGS = [
        { id: "find_states", label: "States to find a win in", def: 3000 },
        { id: "explore_states", label: "States to explore", def: 1500 },
        { id: "dead_end_states", label: "States tried for dead ends", def: 200 },
        { id: "puzzle_states", label: "Moves a puzzle's search may try", def: 1500 },
    ];

    // The options for "begin": the settings given (blank ones left out), the level, the player's options, and the
    // mode ("puzzle": the trial's puzzle alone).
    SV.options = function (settings, more) {
        const o = {};
        for (const s of SV.SETTINGS) {
            const v = settings && settings[s.id];
            if (v !== undefined && v !== null && v !== "" && isFinite(Number(v))) o[s.id] = Number(v);
        }
        if (more && more.level) o.level = more.level;
        if (more && more.mode) o.mode = more.mode;
        if (more && more.puzzle) o.puzzle = more.puzzle;
        if (more && more.options) o.options = Object.assign({}, more.options);
        return o;
    };

    // A place as the solver names it ("scene/facing<scene/facing" for a close-up over where it was opened from) as an
    // editor target: { kind: "scene", id, facing }.
    SV.placeTarget = function (at) {
        if (!at) return null;
        const here = String(at).split("<")[0];
        const [scene, facing] = here.split("/");
        if (!scene || scene === "nil") return null;
        const t = { kind: "scene", id: scene };
        if (facing && facing !== "nil") t.facing = facing;
        return t;
    };

    const plural = (n, one, many) => n + " " + (n === 1 ? one : many);

    // The report as a list of problems: { kind, level ("error" | "warning" | "note"), text, target, lines }.
    SV.problems = function (report) {
        const out = [];
        if (!report) return out;
        for (const pr of report.problems || []) {
            const e = { kind: pr.kind, level: "error", text: "", target: null, lines: pr.route || null };
            if (pr.kind === "not winnable") {
                e.text = "The game cannot be won: " + pr.why + ".";
            } else if (pr.kind === "dead end") {
                e.text = "Dead end at " + (pr.at || "?") + ": after \"" + pr.step + "\" " + pr.why.replace(/^after this step /, "") + ".";
                e.target = SV.placeTarget(pr.at);
            } else if (pr.kind === "doomed") {
                e.level = "warning";
                e.text = "At " + (pr.at || "?") + ", after \"" + pr.step + "\" only a loss can follow (Try again recovers).";
                e.target = SV.placeTarget(pr.at);
            } else if (pr.kind === "unsolved puzzle") {
                e.text = "The puzzle " + (pr.puzzle || "?") + " could not be solved: " + pr.why + ".";
                e.target = pr.puzzle ? { kind: "puzzle", id: pr.puzzle } : SV.placeTarget(pr.at);
            } else if (pr.kind === "script error") {
                e.text = "A script error" + (pr.at ? " at " + pr.at : "") + ": " + pr.why;
                e.target = SV.placeTarget(pr.at);
            } else {
                e.text = pr.kind + ": " + (pr.why || "");
            }
            out.push(e);
        }
        const u = report.unreached || {};
        const add = (list, text, target) => {
            for (const id of list || []) out.push({ kind: "unreached", level: "warning", text: text(id), target: target(id), lines: null });
        };
        add(u.scenes, (id) => "No route reaches the scene " + id + ".", (id) => ({ kind: "scene", id }));
        add(u.facings, (id) => "No route turns to " + id + ".", (id) => SV.placeTarget(id));
        add(u.places, (id) => "No route makes the place " + id + " clickable.", (id) => {
            const [scene, place] = id.split("/");
            return { kind: "scene", id: scene, place };
        });
        add(u.items, (id) => "No route gives the item " + id + ".", (id) => ({ kind: "item", id }));
        add(u.conversations, (id) => "No route starts the conversation " + id + ".", (id) => ({ kind: "conversation", id }));
        add(u.nodes, (id) => "No route reaches the conversation part " + id + ".", (id) => {
            const [conv, node] = id.split("/");
            return { kind: "conversation", id: conv, node };
        });
        add(u.replies, (id) => "No route shows the reply " + id + ".", (id) => {
            const [conv, node] = id.split("/");
            return { kind: "conversation", id: conv, node };
        });
        return out;
    };

    // A line about the whole report.
    SV.summary = function (report) {
        if (!report) return "";
        if (report.mode === "puzzle") {
            const pz = (report.puzzles || [])[0];
            if (!pz) return "No puzzle opened.";
            return pz.solved ? "Solvable: " + pz.id + " solved by " + pz.how + (pz.steps != null ? " in " + plural(pz.steps, "action", "actions") : "") + "."
                : "Not solved: " + (pz.why || "") + ".";
        }
        const parts = [];
        if (report.mode === "puzzles") parts.push("Puzzles checked");
        else if (report.winnable) parts.push("Winnable in " + plural(report.route.actions, "action", "actions"));
        else parts.push("Not winnable");
        const endings = report.endings || [];
        parts.push(plural(endings.length, "ending", "endings") + " reached");
        const solved = (report.puzzles || []).filter((p) => p.solved).length;
        parts.push(solved + " of " + plural((report.puzzles || []).length, "puzzle", "puzzles") + " solved");
        const n = SV.problems(report);
        parts.push(plural(n.filter((x) => x.level === "error").length, "problem", "problems") + ", " + plural(n.filter((x) => x.level !== "error").length, "warning", "warnings"));
        return parts.join(" · ") + ".";
    };

    // The route's steps with where each ends in the route's lines (to replay up to it).
    SV.steps = function (report) {
        if (!report || !report.route) return [];
        return (report.route.steps || []).map((st, i) => ({ index: i, at: st.at, step: st.step, upto: st.upto, actions: st.actions, target: SV.placeTarget(st.at) }));
    };

    // ── a run over the authoring link ─────────────────────────────────────────────
    // session: { request(cmd) -> Promise of the reply } (js/authoring.js's Session). progress(status) is told as it
    // goes; stop() asks it to end early. Gives { report, route, lines } or throws with why.
    SV.run = async function (session, options, progress, stopped) {
        const begun = await session.request({ cmd: "solve", action: "begin", options });
        if (!begun.ok) throw new Error(begun.error || "the solver did not begin (an authoring player is needed)");
        let status = "";
        for (;;) {
            if (stopped && stopped()) throw new Error("stopped");
            const r = await session.request({ cmd: "solve", action: "step", steps: 2 });
            if (!r.ok) throw new Error(r.error || "the solver stopped");
            status = r.status || "";
            if (progress) progress(status, r);
            if (!/^running/.test(status)) break;
        }
        if (status !== "done") throw new Error(status || "the solver stopped");
        const rep = await session.request({ cmd: "solve", action: "report" });
        const route = await session.request({ cmd: "solve", action: "route" });
        const report = JSON.parse(rep.report || "{}");
        let lines = [];
        try { lines = JSON.parse(route.lines || "[]"); } catch (e) { lines = []; }
        return { report, route: route.route || "", lines };
    };

    // The command that replays commands in the player, where the author sees them: up to a line, at a speed.
    SV.watchCommand = function (lines, upto, fast, options) {
        const cmd = { cmd: "solve", action: "watch", lines: lines || [], fast: fast || 1 };
        if (upto != null) cmd.upto = upto;
        if (options) cmd.options = options;
        return cmd;
    };

    root.NeoSolve = SV;
    if (typeof module !== "undefined" && module.exports) module.exports = SV;
})(typeof self !== "undefined" ? self : globalThis);
