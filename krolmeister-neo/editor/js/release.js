// Part of the Krolmeister Project (2019-2026).
// Releasing a game, as the format sees it: the credits, the achievements (and the step that awards one), the app's
// own name and id and the store's words, and the versions released with what changed since (renames and removals,
// tracked by each record's own key, become the upgrade table that carries old saves over). The pages are in
// js/release-pages.js and js/export-page.js.
(function (root) {
    "use strict";
    const F = root.NeoFormat;
    const L = F.luaString;
    const R = {};

    // ── the model ─────────────────────────────────────────────────────────────
    R.newCredits = () => ({ on: false, title: "", style: "scroll", speed: 40, page_ms: 0, music: "", background: "",
        after_ending: true, in_menu: true, closing: "", sections: [] });
    R.newSection = (kind) => ({ title: { music: "Music", art: "Art", thanks: "Thanks" }[kind] || "", kind: kind || "", picture: "", lines: [] });
    R.newLine = () => ({ role: "", names: "", note: "" });
    R.newAchievement = (id) => ({ id, name: "", description: "", icon: "", hidden: false, how: "step", when: F.newCondition(),
        count_var: "", count_goal: 1 });
    R.newRelease = () => ({
        app: { id: "", name: "", file: "", version_code: "", icon_background: "" },
        store: { summary: "", description: "", genre: "", rating: "", website: "", contact: "", keywords: "", languages: "" },
        released: [], upgrades: [], pending: { map: [], set: [], scene: "", refuse: "" }, next_key: 1,
        android: { signing: "" },
    });
    R.HOWS = [["step", "awarded by a step"], ["condition", "when a condition holds"], ["count", "when a variable reaches a number"], ["win", "when the game is won"]];
    // What the save upgrade tracks, by the project's list: the runtime's kind, and each record's id field.
    R.TRACKED = [["flags", "flags", "name"], ["vars", "vars", "name"], ["items", "items", "id"], ["scenes", "scenes", "id"],
        ["journal", "journal", "id"], ["tasks", "tasks", "id"], ["puzzles", "flags", "id"]];
    R.KIND_WORDS = { flags: "flag", vars: "variable", items: "item", scenes: "scene", journal: "journal entry", tasks: "task", puzzles: "puzzle" };

    const arr = (v) => (Array.isArray(v) ? v : []);
    const fill = (base, v) => Object.assign(base, v || {});

    // Every record the upgrade tracks gets a key of its own (`key`), kept with it in the project, so that a rename is
    // known as one; a key met twice (a copied record) is given anew on the second.
    R.giveKeys = function (p) {
        const seen = new Set();
        for (const [list] of R.TRACKED) {
            for (const rec of arr(p[list])) {
                if (!rec || typeof rec !== "object") continue;
                if (!rec.key || seen.has(rec.key)) rec.key = "k" + (p.release.next_key++);
                seen.add(rec.key);
            }
        }
    };

    function normalize(out, raw) {
        const c = fill(R.newCredits(), raw.credits);
        c.sections = arr(c.sections).map((s) => { const x = fill(R.newSection(s.kind), s); x.lines = arr(x.lines).map((l) => fill(R.newLine(), l)); return x; });
        out.credits = c;
        out.achievements = arr(raw.achievements).map((a) => {
            const x = fill(R.newAchievement(a.id || ""), a);
            x.when = x.when && Array.isArray(x.when.terms) ? { any: !!x.when.any, terms: x.when.terms } : F.newCondition();
            return x;
        });
        const r = fill(R.newRelease(), raw.release);
        r.app = fill(R.newRelease().app, r.app);
        r.store = fill(R.newRelease().store, r.store);
        r.android = fill(R.newRelease().android, r.android);
        r.released = arr(r.released);
        r.upgrades = arr(r.upgrades);
        r.pending = fill(R.newRelease().pending, r.pending);
        r.pending.map = arr(r.pending.map);
        r.pending.set = arr(r.pending.set);
        r.next_key = Math.max(1, Number(r.next_key) || 1);
        out.release = r;
        R.giveKeys(out);
    }

    // ── versions and what changed since the last release ─────────────────────
    R.compareVersions = function (a, b) {
        const pa = String(a || "0").split("."), pb = String(b || "0").split(".");
        for (let i = 0; i < Math.max(pa.length, pb.length); i++) {
            const x = pa[i] || "0", y = pb[i] || "0";
            const nx = Number(x), ny = Number(y);
            const c = Number.isFinite(nx) && Number.isFinite(ny) ? nx - ny : (x < y ? -1 : x > y ? 1 : 0);
            if (c) return c < 0 ? -1 : 1;
        }
        return 0;
    };
    R.lastRelease = (p) => { const list = p.release.released; return list.length ? list[list.length - 1] : null; };

    // The names now, by list and key: { flags: { key: name }, ... }.
    R.namesNow = function (p) {
        const out = {};
        for (const [list, , field] of R.TRACKED) {
            out[list] = {};
            for (const rec of arr(p[list])) if (rec && rec.key && rec[field]) out[list][rec.key] = rec[field];
        }
        return out;
    };

    // What changed since the last release: [{ list, kind, from, to }] (to null: removed). Empty with none released.
    R.changesSince = function (p) {
        const last = R.lastRelease(p);
        if (!last || !last.names) return [];
        R.giveKeys(p);
        const now = R.namesNow(p);
        const out = [];
        for (const [list, kind] of R.TRACKED) {
            const then = last.names[list] || {};
            const taken = new Set(Object.values(now[list] || {}));
            for (const [key, name] of Object.entries(then)) {
                const to = (now[list] || {})[key];
                if (to === name) continue;
                // (A removed name that a new record took again is the same name still: nothing to carry over.)
                if (to == null && taken.has(name)) continue;
                out.push({ list, kind, from: name, to: to == null ? null : to });
            }
        }
        return out;
    };

    // The upgrade step for saves made before the version now: the changes since the last release, and the step's
    // own additions (values mapped, values set, where a save goes whose scene was removed, a refusal). Null when
    // the version now is not after the last release, or nothing is to be done.
    R.pendingStep = function (p) {
        const last = R.lastRelease(p);
        if (!last || R.compareVersions(p.game.version, last.version) <= 0) return null;
        const step = { to: p.game.version };
        const put = (part, kind, k, v) => { step[part] = step[part] || {}; step[part][kind] = step[part][kind] || (part === "remove" ? [] : {}); if (part === "remove") step[part][kind].push(k); else step[part][kind][k] = v; };
        for (const c of R.changesSince(p)) {
            const from = c.list === "puzzles" ? "solved." + c.from : c.from;
            const to = c.to == null ? null : (c.list === "puzzles" ? "solved." + c.to : c.to);
            if (to == null) put("remove", c.kind, from); else put("rename", c.kind, from, to);
        }
        const pend = p.release.pending;
        for (const m of pend.map) if (m.name && m.from !== "" && m.from != null) put("map", m.kind || "vars", m.name, Object.assign((step.map && step.map[m.kind || "vars"] && step.map[m.kind || "vars"][m.name]) || {}, { [String(m.from)]: R.typed(m.to) }));
        for (const s of pend.set) if (s.name) put("set", s.kind || "vars", s.name, R.typed(s.value));
        if (pend.scene) step.scene = pend.scene;
        if (pend.refuse) step.refuse = pend.refuse;
        return Object.keys(step).length > 1 ? step : null;
    };
    // A value typed in a table: true, false, a number, or words.
    R.typed = function (v) {
        if (v === true || v === false || typeof v === "number") return v;
        const s = String(v == null ? "" : v).trim();
        if (s === "true") return true;
        if (s === "false") return false;
        if (/^-?(0|[1-9]\d*)(\.\d+)?$/.test(s)) return Number(s);
        return s;
    };
    // Every upgrade step the package carries: those of earlier releases, then the one for the version now.
    R.upgradeSteps = function (p) {
        const steps = p.release.upgrades.slice();
        const now = R.pendingStep(p);
        if (now) steps.push(now);
        return steps;
    };

    // The version now marked as released: its names kept, the step for it frozen into the upgrades, and the step's
    // additions cleared for the next.
    R.markReleased = function (p, date) {
        const last = R.lastRelease(p);
        if (last && R.compareVersions(p.game.version, last.version) <= 0) throw new Error("version " + p.game.version + " is not after the last one released (" + last.version + "): raise the version first");
        const step = R.pendingStep(p);
        if (step) p.release.upgrades.push(step);
        R.giveKeys(p);
        p.release.released.push({ version: p.game.version, date: date || "", names: R.namesNow(p) });
        p.release.pending = R.newRelease().pending;
        return step;
    };

    // ── the manifest and the Lua ──────────────────────────────────────────────
    R.creditsManifest = function (p) {
        const c = p.credits;
        if (!c.on || !c.sections.length) return null;
        const out = { sections: c.sections.map((s) => {
            const x = { title: s.title || "", lines: s.lines.map((l) => {
                const names = String(l.names || "").split("\n").map((n) => n.trim()).filter(Boolean);
                if (!l.role && names.length <= 1 && !l.note) return names[0] || "";
                const y = { role: l.role || "", names };
                if (l.note) y.note = l.note;
                return y;
            }).filter((l) => l !== "") };
            if (s.kind) x.kind = s.kind;
            if (s.picture) x.picture = s.picture;
            return x;
        }) };
        if (c.title) out.title = c.title;
        if (c.style === "pages") out.style = "pages";
        if (Number(c.speed) > 0 && Number(c.speed) !== 40) out.speed = Number(c.speed);
        if (Number(c.page_ms) > 0) out.page_ms = Number(c.page_ms);
        if (c.music) out.music = c.music;
        if (c.background) out.background = c.background;
        if (c.closing) out.closing = c.closing;
        if (c.after_ending === false) out.after_ending = false;
        if (c.in_menu === false) out.in_menu = false;
        return out;
    };
    R.achievementsManifest = function (p) {
        return p.achievements.filter((a) => a.id).map((a) => {
            const x = { id: a.id, name: a.name || a.id };
            if (a.description) x.description = a.description;
            if (a.icon) x.icon = a.icon;
            if (a.hidden) x.hidden = true;
            if (a.how === "count" && a.count_var) x.count = { var: a.count_var, goal: Number(a.count_goal) || 1 };
            if (a.how === "win") x.win = true;
            return x;
        });
    };
    function compileManifest(p, m, trial) {
        if (trial) return;
        const credits = R.creditsManifest(p);
        if (credits) m.credits = credits;
        const achievements = R.achievementsManifest(p);
        if (achievements.length) m.achievements = achievements;
        const upgrades = R.upgradeSteps(p);
        if (upgrades.length) m.upgrades = upgrades;
        const a = p.release.app;
        const app = {};
        if (a.id) app.id = a.id;
        if (a.name) app.name = a.name;
        if (a.file) app.file = a.file;
        if (Number(a.version_code) > 0) app.version_code = Number(a.version_code);
        if (a.icon_background) app.icon_background = a.icon_background;
        if (Object.keys(app).length) m.app = app;
        const store = {};
        for (const [k, v] of Object.entries(p.release.store)) if (v) store[k] = v;
        if (Object.keys(store).length) m.store = store;
    }
    function compileLua(p, out, trial) {
        if (trial) return;
        const lines = [];
        for (const a of p.achievements) {
            if (a.id && a.how === "condition" && a.when.terms.length) lines.push("neo.achievement(" + L(a.id) + ", { when = " + F.conditionLua(a.when) + " })");
        }
        if (lines.length) out.push(...lines, "");
    }

    // ── the step that awards an achievement ───────────────────────────────────
    F.STEPS.award = { label: "Award achievement", fields: ["achievement"] };
    function stepLines(p, s) {
        if (s.kind !== "award") return null;
        return ["neo.award(" + L(s.achievement || "") + ")"];
    }
    function stepFields(s, forms) {
        if (s.kind !== "award") return null;
        return [forms.text(s, "achievement", { list: "dl-achievements", placeholder: "achievement id" })];
    }

    // ── checks ────────────────────────────────────────────────────────────────
    function validate(p, files, add) {
        const has = (path) => Object.keys(files || {}).some((f) => f.toLowerCase() === String(path).toLowerCase());
        const ids = new Set();
        const awarded = new Set();
        F.walk(p, (st) => { for (const s of st || []) if (s.kind === "award") awarded.add(s.achievement); });
        const luaText = Object.keys(files || {}).filter((f) => /\.lua$/i.test(f) && !F.isGenerated(f)).map((f) => F.text(files[f])).join("\n");
        for (const a of p.achievements) {
            const w = { kind: "achievements", id: a.id };
            if (!a.id || !/^[A-Za-z0-9_.-]+$/.test(a.id)) add("error", "An achievement's id must be letters, digits, '_', '-' or '.' (" + (a.id || "none") + ").", w);
            else if (ids.has(a.id)) add("error", "Two achievements have the id '" + a.id + "'.", w);
            ids.add(a.id);
            if (!a.name) add("warning", "Achievement " + a.id + " has no name.", w);
            if (a.icon && !has(a.icon)) add("error", "The icon " + a.icon + " of achievement " + a.id + " is missing.", w);
            if (a.how === "step" && a.id && !awarded.has(a.id) && !luaText.includes(a.id)) add("warning", "Achievement " + a.id + " is never awarded: no Award achievement step names it.", w);
            if (a.how === "condition" && !a.when.terms.length) add("warning", "Achievement " + a.id + " has no condition, so it would be earned at once: give it one.", w);
            if (a.how === "count" && !a.count_var) add("error", "Achievement " + a.id + " counts no variable.", w);
            else if (a.how === "count" && !p.vars.some((v) => v.name === a.count_var)) add("warning", "Achievement " + a.id + " counts the variable '" + a.count_var + "', which is not in the list of variables.", w);
        }
        F.walk(p, (st, where) => { for (const s of st || []) if (s.kind === "award" && !ids.has(s.achievement)) add("error", "An Award achievement step names '" + (s.achievement || "") + "', which is not an achievement (" + F.whereText(where) + ").", where); });
        const c = p.credits;
        const cw = { kind: "credits" };
        if (c.on && !c.sections.length) add("warning", "The credits are on but have no sections.", cw);
        if (c.music && !has(c.music)) add("error", "The credits' music " + c.music + " is missing.", cw);
        if (c.background && /\.png$/i.test(c.background) && !has(c.background)) add("error", "The credits' background " + c.background + " is missing.", cw);
        for (const s of c.sections) if (s.picture && !has(s.picture)) add("error", "The credits' picture " + s.picture + " is missing.", cw);
        const app = p.release.app;
        const ew = { kind: "export" };
        if (app.id && !root.NeoExport.goodAppId(app.id)) add("error", "The app id '" + app.id + "' is not of the form com.maker.game (letters, digits and '_', parts beginning with a letter).", ew);
        if (app.version_code !== "" && app.version_code != null && !(Number(app.version_code) > 0)) add("error", "The version code must be a whole number above 0.", ew);
        const last = R.lastRelease(p);
        if (last && R.compareVersions(p.game.version, last.version) < 0) add("error", "The version " + p.game.version + " is before the last one released (" + last.version + ").", ew);
        for (const m of p.release.pending.map) if (!m.name) add("warning", "A row of the upgrade's value table names no flag or variable.", ew);
        if (p.release.pending.scene && !p.scenes.some((s) => s.id === p.release.pending.scene)) add("error", "The upgrade sends saves to the scene '" + p.release.pending.scene + "', which does not exist.", ew);
    }

    // The achievements' conditions, for the checks that read conditions (flags read, names used).
    function walk(p, fn, cfn) {
        for (const a of p.achievements) if (a.how === "condition") cfn(a.when, { kind: "achievements", id: a.id, part: "achievement " + a.id });
    }

    F.extend({
        normalize, compileManifest, compileLua, stepLines, stepFields, validate, walk,
        lists: (p) => ({ "dl-achievements": p.achievements.map((a) => a.id) }),
        words: (p) => p.achievements.map((a) => a.id),
        tree: (p, section) => {
            section("credits", "Credits", null, { kind: "credits" });
            section("achievements", "Achievements", p.achievements.map((a) => ({ kind: "achievement", id: a.id, label: a.name ? a.name + " (" + a.id + ")" : a.id, badge: a.hidden ? "hidden" : "" })),
                { kind: "achievements", add: () => R.addAchievement && R.addAchievement() });
            section("export", "Export", null, { kind: "export" });
        },
    });

    root.NeoRelease = R;
    if (typeof module !== "undefined" && module.exports) module.exports = R;
})(typeof self !== "undefined" ? self : globalThis);
