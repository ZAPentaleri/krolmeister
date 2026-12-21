// Part of the Krolmeister Project (2019-2026).
// Schedules in the project (docs/spec/neo-package-format.md, "Schedules"): where people (or anything) are by the game
// clock, the rules for waiting and sleeping, and the day's parts; the data model, where someone is at a day and time
// (the runtime's 54_cutscenes_and_schedules.lua answers the same), clashes, the manifest and Lua they compile to,
// their checks, steps and conditions. The page is js/schedules-page.js.
//
// In neo-project.json:
//   schedules: [{ who, note, away: { scene, facing, doing } | null,
//                 slots: [{ days ("" every day, or "2" or "2, 4"), from, to, period, scene, facing, spot, pose, frame,
//                           talk, look, doing, when (a condition) }] }]
//   waiting: { on, menu, scenes, not_when, refuse, say, countdown, choices: [{ label, minutes, until }],
//              sleep: { on, scenes, from, to, wake, too_early, say, on_wake (steps) } }
//   game.clock.periods: [[name, "HH:MM"], ...], game.clock.day_names: [name, ...]
// A click place's `who` (its one shows there by their schedule), `wait` (opens the waiting panel), `sleep`.
(function (root) {
    "use strict";
    const F = root.NeoFormat || (typeof require !== "undefined" ? require("./format.js") : null);
    const NeoLua = root.NeoLua || (typeof require !== "undefined" ? require("./lua.js") : null);
    const L = F.luaString;

    const S = {};
    const arr = (v) => (Array.isArray(v) ? v : []);
    const fill = (base, v) => Object.assign(base, v || {});
    const cond = (v) => (v && Array.isArray(v.terms) ? { any: !!v.any, terms: v.terms } : F.newCondition());
    S.STOCK_PERIODS = [["night", "00:00"], ["morning", "06:00"], ["afternoon", "12:00"], ["evening", "18:00"], ["night", "22:00"]];
    S.UNTIL = [["next_here", "until someone comes or goes here"], ["next", "until anyone's place changes"]];

    S.newSlot = () => ({ days: "", from: "09:00", to: "12:00", period: "", every: "", lasts: "", offset: "", scene: "", facing: "", spot: "", pose: "", frame: "", talk: "", look: "", doing: "", when: F.newCondition() });
    S.newSchedule = (who) => ({ who, note: "", away: null, slots: [] });
    S.newWaiting = () => ({ on: false, menu: true, scenes: "", not_when: "", refuse: "", say: "", countdown: false, choices: [],
        sleep: { on: false, scenes: "", from: "21:00", to: "06:00", wake: "07:00", too_early: "", say: "", on_wake: [] } });

    S.normalizeSchedule = function (x) {
        const out = fill(S.newSchedule(x.who || ""), x);
        out.slots = arr(out.slots).map((s) => { const y = fill(S.newSlot(), s); y.when = cond(y.when); if (Array.isArray(y.days)) y.days = y.days.join(", "); y.days = y.days == null ? "" : String(y.days); return y; });
        out.away = out.away && out.away.scene ? fill({ scene: "", facing: "", doing: "" }, out.away) : null;
        return out;
    };
    S.normalizeWaiting = function (w) {
        const out = fill(S.newWaiting(), w);
        out.choices = arr(out.choices).map((c) => fill({ label: "", minutes: "", until: "" }, c));
        out.sleep = fill(S.newWaiting().sleep, out.sleep);
        out.sleep.on_wake = arr(out.sleep.on_wake);
        return out;
    };

    // ── times ──────────────────────────────────────────────────────────────────
    S.minutes = function (t) {
        if (typeof t === "number") return t;
        const m = /^(\d+):(\d+)/.exec(String(t || ""));
        return m ? Number(m[1]) * 60 + Number(m[2]) : 0;
    };
    S.isTime = (t) => /^\d{1,2}:\d{2}$/.test(String(t || "")) && S.minutes(t) <= 1440;
    S.time = (m) => String(Math.floor(m / 60) % 24).padStart(2, "0") + ":" + String(m % 60).padStart(2, "0");
    S.periodsOf = (p) => (Array.isArray(p.game.clock.periods) && p.game.clock.periods.length ? p.game.clock.periods : S.STOCK_PERIODS);
    S.periodNames = (p) => [...new Set(S.periodsOf(p).map((x) => x[0]))];
    // A period's parts of the day: [[from, to), ...] in minutes.
    S.periodRanges = function (p, name) {
        const periods = S.periodsOf(p);
        const out = [];
        periods.forEach((x, i) => {
            if (x[0] !== name) return;
            const from = S.minutes(x[1]);
            const to = periods[i + 1] ? S.minutes(periods[i + 1][1]) : 1440;
            out.push([from, to]);
        });
        return out;
    };
    S.dayList = (days) => String(days == null ? "" : days).split(/[,\s]+/).map((x) => x.trim()).filter(Boolean).map(Number).filter((n) => Number.isFinite(n));
    const onDay = (slot, day) => { const d = S.dayList(slot.days); return d.length === 0 || d.includes(day); };
    // Whether a slot holds at a day and minute (its condition aside), as the runtime's R.slot_at.
    S.slotAt = function (p, slot, day, minute) {
        if (slot.period) {
            for (const r of S.periodRanges(p, slot.period)) if (minute >= r[0] && minute < r[1]) return onDay(slot, day);
            return false;
        }
        const a = slot.from ? S.minutes(slot.from) : 0;
        let b = slot.to ? S.minutes(slot.to) : 1440;
        if (b === 0) b = 1440;
        const every = Number(slot.every);
        if (slot.every !== "" && slot.every != null && every > 0) {
            const into = (((minute - a) % 1440) + 1440) % 1440 % every;
            const from = Number(slot.offset) || 0;
            const lasts = slot.lasts === "" || slot.lasts == null ? every : Number(slot.lasts) || 0;
            if (into < from || into >= from + lasts) return false;
        }
        if (a <= b) return onDay(slot, day) && minute >= a && minute < b;
        if (minute >= a) return onDay(slot, day);
        if (minute < b) return onDay(slot, day - 1);
        return false;
    };
    const conditional = (slot) => !!(slot.when && slot.when.terms && slot.when.terms.length > 0) || !!slot.when_handler || !!slot.flag || !!slot.not_flag;
    S.conditional = conditional;
    // The slot of `who` at a day and minute: { slot, index, away } or null. `conditions`: "skip" leaves conditional
    // slots out (the clock alone), "hold" takes them as holding.
    S.slotNow = function (p, sched, day, minute, conditions) {
        let best = null, rank = 0, index = -1;
        sched.slots.forEach((slot, i) => {
            if (best && rank === 0) return;
            if (conditional(slot) && conditions !== "hold") return;
            if (!S.slotAt(p, slot, day, minute)) return;
            const r = S.dayList(slot.days).length ? 0 : 1;
            if (!best || r < rank) { best = slot; rank = r; index = i; }
        });
        if (best) return { slot: best, index, away: false };
        if (sched.away && sched.away.scene) return { slot: sched.away, index: -1, away: true };
        return null;
    };
    S.where = function (p, who, day, time, conditions) {
        const sched = p.schedules.find((x) => x.who === who);
        if (!sched) return null;
        const r = S.slotNow(p, sched, day, S.minutes(time), conditions);
        return r ? r.slot.scene : null;
    };
    // The days the grid shows: from the clock's first day to the last named (by day names or a slot's days), at
    // least three.
    S.days = function (p) {
        const first = Number(p.game.clock.start_day) || 1;
        let last = first + 2;
        const names = arr(p.game.clock.day_names);
        if (names.length) last = Math.max(last, names.length);
        for (const sc of p.schedules) for (const s of sc.slots) for (const d of S.dayList(s.days)) last = Math.max(last, d + 1);
        const out = [];
        for (let d = first; d <= last; d++) out.push(d);
        return out;
    };
    S.dayName = (p, day) => arr(p.game.clock.day_names)[day - 1] || "Day " + day;
    // A day's runs for someone: [{ from, to, slot, index, away }] in minutes, each where the same slot holds.
    S.runs = function (p, sched, day, conditions) {
        const out = [];
        let cur = null;
        for (let m = 0; m <= 1440; m++) {
            const r = m < 1440 ? S.slotNow(p, sched, day, m, conditions) : null;
            const key = r ? r.index + (r.away ? "a" : "") : "none";
            if (!cur || cur.key !== key || m === 1440) {
                if (cur && cur.r) out.push({ from: cur.from, to: m, slot: cur.r.slot, index: cur.r.index, away: cur.r.away });
                cur = { key, from: m, r };
            }
        }
        return out;
    };

    // ── clashes ────────────────────────────────────────────────────────────────
    // [{ kind: "self" | "spot", who, other, day, from, to, a, b, text }]: two slots of one person of the same weight
    // that both hold (the later never shows), and two people in one click place at once.
    S.clashes = function (p) {
        const out = [];
        const days = S.days(p);
        for (const sc of p.schedules) {
            for (let i = 0; i < sc.slots.length; i++) for (let j = i + 1; j < sc.slots.length; j++) {
                const a = sc.slots[i], b = sc.slots[j];
                if (conditional(a) || conditional(b)) continue;
                const ra = S.dayList(a.days).length ? 0 : 1, rb = S.dayList(b.days).length ? 0 : 1;
                if (ra !== rb) continue;
                for (const d of days) {
                    let from = -1, to = -1;
                    for (let m = 0; m < 1440; m++) {
                        if (S.slotAt(p, a, d, m) && S.slotAt(p, b, d, m)) { if (from < 0) from = m; to = m + 1; }
                    }
                    if (from >= 0) {
                        out.push({ kind: "self", who: sc.who, day: d, from, to, a: i, b: j,
                            text: sc.who + ": slots " + (i + 1) + " and " + (j + 1) + " both hold on " + S.dayName(p, d) + ", " + S.time(from) + " to " + S.time(to) + " (slot " + (i + 1) + " wins)" });
                        break;
                    }
                }
            }
        }
        for (const d of days) {
            const taken = new Map();
            for (const sc of p.schedules) {
                for (const run of S.runs(p, sc, d, "skip")) {
                    if (!run.slot.spot || !run.slot.scene) continue;
                    const key = run.slot.scene + "/" + run.slot.spot;
                    for (const o of taken.get(key) || []) {
                        if (o.who !== sc.who && run.from < o.to && o.from < run.to) {
                            out.push({ kind: "spot", who: sc.who, other: o.who, day: d, from: Math.max(run.from, o.from), to: Math.min(run.to, o.to), a: run.index, b: o.index,
                                text: sc.who + " and " + o.who + " are both at " + key + " on " + S.dayName(p, d) + ", " + S.time(Math.max(run.from, o.from)) + " to " + S.time(Math.min(run.to, o.to)) });
                        }
                    }
                    if (!taken.has(key)) taken.set(key, []);
                    taken.get(key).push({ who: sc.who, from: run.from, to: run.to });
                }
            }
        }
        return out;
    };

    // ── compiling ──────────────────────────────────────────────────────────────
    const whenName = (who, i) => "schedule." + who + "." + (i + 1);
    S.whenName = whenName;
    const put = (o, k, v) => { if (v !== "" && v != null) o[k] = v; };
    S.manifestSchedules = function (p) {
        const out = {};
        for (const sc of p.schedules) {
            if (!sc.who) continue;
            const slots = sc.slots.map((s, i) => {
                const o = {};
                const days = S.dayList(s.days);
                if (days.length === 1) o.days = days[0]; else if (days.length) o.days = days;
                if (s.period) o.period = s.period; else { put(o, "from", s.from); put(o, "to", s.to); }
                for (const k of ["scene", "facing", "spot", "pose", "talk", "look", "doing"]) put(o, k, s[k]);
                if (s.frame !== "" && s.frame != null && Number.isFinite(Number(s.frame))) o.frame = Number(s.frame);
                if (!s.period && Number(s.every) > 0) {
                    o.every = Number(s.every);
                    if (s.lasts !== "" && s.lasts != null) o.lasts = Number(s.lasts) || 0;
                    if (Number(s.offset) > 0) o.offset = Number(s.offset);
                }
                if (conditional(s)) o.when = whenName(sc.who, i);
                else if (s.when_handler) o.when = s.when_handler;
                for (const k of ["flag", "not_flag"]) if (s[k]) o[k] = s[k];
                return o;
            });
            const d = { slots };
            if (sc.away && sc.away.scene) { d.away = { scene: sc.away.scene }; put(d.away, "facing", sc.away.facing); put(d.away, "doing", sc.away.doing); }
            out[sc.who] = d;
        }
        return out;
    };
    const list = (v) => String(v || "").split(",").map((x) => x.trim()).filter(Boolean);
    S.manifestWaiting = function (p) {
        const w = p.waiting;
        if (!w.on && !w.sleep.on) return null;
        const out = {};
        if (w.on) {
            if (w.menu) out.menu = true;
            if (list(w.scenes).length) out.scenes = list(w.scenes);
            if (list(w.not_when).length) out.not_when = list(w.not_when);
            put(out, "refuse", w.refuse); put(out, "say", w.say);
            if (w.countdown) out.countdown = true;
            const ch = w.choices.filter((c) => c.minutes !== "" || c.until).map((c) => {
                const o = {};
                put(o, "label", c.label);
                if (c.until === "sleep") o.sleep = true;
                else if (c.until) o.until = c.until;
                else o.minutes = Number(c.minutes) || 0;
                return o;
            });
            if (ch.length) out.choices = ch;
        } else {
            out.scenes = [];
        }
        const s = w.sleep;
        if (s.on) {
            const o = {};
            if (list(s.scenes).length) o.scenes = list(s.scenes);
            put(o, "from", s.from); put(o, "to", s.to); put(o, "wake", s.wake || "07:00");
            put(o, "too_early", s.too_early); put(o, "say", s.say);
            if (s.on_wake.length) o.on_wake = "waiting.wake";
            out.sleep = o;
        }
        return out;
    };
    S.compileManifest = function (p, m) {
        const sch = S.manifestSchedules(p);
        if (Object.keys(sch).length) m.schedules = sch;
        const w = S.manifestWaiting(p);
        if (w) m.waiting = w;
        const c = p.game.clock;
        if (m.clock && Array.isArray(c.periods) && c.periods.length) m.clock.periods = c.periods.map((x) => [x[0], x[1]]);
        if (m.clock && Array.isArray(c.day_names) && c.day_names.length) m.clock.day_names = c.day_names.slice();
    };
    S.compileLua = function (p, out) {
        const lines = [];
        for (const sc of p.schedules) sc.slots.forEach((s, i) => {
            if (sc.who && conditional(s)) lines.push("neo.on(" + L(whenName(sc.who, i)) + ", function() return " + F.conditionExpr(s.when) + " end)");
        });
        if (p.waiting.sleep.on && p.waiting.sleep.on_wake.length) lines.push("neo.on(\"waiting.wake\", " + F.stepsLua(p, p.waiting.sleep.on_wake, "", "") + ")");
        if (!lines.length) return;
        out.push("-- Schedules: the conditions of their slots, and what waking does (the manifest names them).");
        out.push(...lines, "");
    };
    S.adopt = function (m, p) {
        if (m.schedules && typeof m.schedules === "object") {
            for (const [who, d] of Object.entries(m.schedules)) {
                const raw = Array.isArray(d) ? { slots: d } : d;
                const sc = S.normalizeSchedule(Object.assign({}, raw, { who }));
                sc.slots.forEach((s, i) => {
                    const r = raw.slots[i] || {};
                    if (Array.isArray(r.days)) s.days = r.days.join(", ");
                    if (typeof r.when === "string") s.when_handler = r.when;
                    if (r.from == null) s.from = "";
                    if (r.to == null) s.to = "";
                    s.when = F.newCondition();
                });
                if (!p.schedules.some((x) => x.who === who)) p.schedules.push(sc);
            }
        }
        if (m.waiting && typeof m.waiting === "object") {
            const w = m.waiting;
            const out = S.normalizeWaiting({});
            out.on = !(Array.isArray(w.scenes) && w.scenes.length === 0 && w.sleep);
            out.menu = !!w.menu;
            out.scenes = arr(w.scenes).join(", ");
            out.not_when = (typeof w.not_when === "string" ? [w.not_when] : arr(w.not_when)).join(", ");
            out.refuse = w.refuse || ""; out.say = w.say || ""; out.countdown = !!w.countdown;
            out.choices = arr(w.choices).map((c) => ({ label: c.label || "", minutes: c.minutes == null ? "" : c.minutes, until: c.sleep ? "sleep" : (c.until || "") }));
            if (w.sleep) Object.assign(out.sleep, { on: true, scenes: arr(w.sleep.scenes).join(", "), from: w.sleep.from || "", to: w.sleep.to || "", wake: w.sleep.wake || "07:00",
                too_early: w.sleep.too_early || "", say: w.sleep.say || "" });
            p.waiting = out;
        }
        if (m.clock) {
            if (Array.isArray(m.clock.periods)) p.game.clock.periods = m.clock.periods;
            if (Array.isArray(m.clock.day_names)) p.game.clock.day_names = m.clock.day_names;
        }
    };

    // ── checks ─────────────────────────────────────────────────────────────────
    const placeList = (s) => s.places.concat(...s.facings.map((f) => f.places));
    S.whoPlaces = function (p) {
        const out = new Map();
        for (const s of p.scenes) for (const pl of placeList(s)) if (pl.who) { if (!out.has(pl.who)) out.set(pl.who, []); out.get(pl.who).push({ scene: s.id, place: pl }); }
        return out;
    };
    S.validate = function (p, files, add) {
        const lua = Object.keys(files || {}).filter((f) => /\.lua$/i.test(f) && !F.isGenerated(f) && !F.leftOut(f)).map((f) => F.text(files[f])).join("\n");
        const mentioned = new Set(NeoLua.strings(lua));
        const has = (path) => Object.keys(files || {}).some((f) => f.toLowerCase() === String(path).toLowerCase());
        const periods = new Set(S.periodNames(p));
        const whoPlaces = S.whoPlaces(p);
        const seen = new Set();
        if (p.schedules.length && !p.game.clock.on) add("warning", "The game has schedules but no clock (Game, Clock): everyone stays where day 1 at its start time puts them.", { kind: "schedules" });
        for (const sc of p.schedules) {
            const w = { kind: "schedules", id: sc.who };
            if (!sc.who) { add("error", "A schedule names no one.", w); continue; }
            if (seen.has(sc.who)) add("error", "Two schedules for " + sc.who + ".", w);
            seen.add(sc.who);
            if (!whoPlaces.has(sc.who) && !mentioned.has(sc.who)) add("warning", sc.who + " has a schedule, but no click place shows them (a place's Who).", w);
            const spot = (sid, pid, what) => {
                const s = p.scenes.find((x) => x.id === sid);
                if (!s) return;
                const pl = placeList(s).find((x) => x.id === pid);
                if (!pl) add("error", sc.who + ", " + what + ": the scene " + sid + " has no click place '" + pid + "'.", w);
                else if (pl.who !== sc.who) add("error", sc.who + ", " + what + ": the click place " + sid + "/" + pid + " is not theirs (its Who is " + (pl.who || "nobody") + ").", w);
            };
            sc.slots.forEach((s, i) => {
                const what = "slot " + (i + 1);
                if (!s.scene) add("warning", sc.who + ", " + what + ": no scene (they are nowhere then).", w);
                else if (!p.scenes.some((x) => x.id === s.scene) && !mentioned.has(s.scene)) add("error", sc.who + ", " + what + ": unknown scene '" + s.scene + "'.", w);
                if (s.facing && s.scene) { const sd = p.scenes.find((x) => x.id === s.scene); if (sd && !sd.facings.some((f) => f.id === s.facing)) add("error", sc.who + ", " + what + ": the scene " + s.scene + " has no facing '" + s.facing + "'.", w); }
                if (s.spot) spot(s.scene, s.spot, what);
                if (s.scene && !s.spot && whoPlaces.has(sc.who) && !whoPlaces.get(sc.who).some((x) => x.scene === s.scene)) add("warning", sc.who + ", " + what + ": in " + s.scene + ", but no click place there is theirs.", w);
                if (s.period && !periods.has(s.period)) add("error", sc.who + ", " + what + ": unknown part of the day '" + s.period + "'.", w);
                if (!s.period && ((s.from && !S.isTime(s.from)) || (s.to && !S.isTime(s.to)))) add("error", sc.who + ", " + what + ": times are HH:MM.", w);
                if (!s.period && s.from && s.to && S.minutes(s.from) === S.minutes(s.to)) add("warning", sc.who + ", " + what + ": it begins and ends at the same time, so it never holds.", w);
                if (s.every !== "" && s.every != null && !(Number(s.every) > 0)) add("error", sc.who + ", " + what + ": rounds come every so many minutes, a number above 0.", w);
                if (Number(s.every) > 0 && (Number(s.offset) || 0) + (s.lasts === "" || s.lasts == null ? Number(s.every) : Number(s.lasts)) > Number(s.every)) add("warning", sc.who + ", " + what + ": a round lasts past the next one's start.", w);
                if (S.dayList(s.days).length !== String(s.days || "").split(/[,\s]+/).filter(Boolean).length) add("error", sc.who + ", " + what + ": days are numbers, separated by commas.", w);
                if (s.talk && !p.conversations.some((c) => c.id === s.talk) && !mentioned.has(s.talk)) add("error", sc.who + ", " + what + ": unknown conversation '" + s.talk + "'.", w);
                if (s.pose && !p.game.sprites.some((x) => x.name === s.pose)) { if (!F.PICTURE_EXT.test(s.pose)) add("error", sc.who + ", " + what + ": the pose " + s.pose + " is not a PNG or a sprite.", w); else if (!has(s.pose)) add("warning", sc.who + ", " + what + ": the pose " + s.pose + " is missing.", w); }
            });
            if (sc.away && sc.away.scene && !p.scenes.some((x) => x.id === sc.away.scene) && !mentioned.has(sc.away.scene)) add("error", sc.who + ": unknown scene '" + sc.away.scene + "' for when no slot holds.", w);
        }
        for (const [who, places] of whoPlaces) if (!seen.has(who) && !mentioned.has(who)) add("note", "The click place " + places[0].scene + "/" + places[0].place.id + " is " + who + "'s, who has no schedule: it is always there.", { kind: "scene", id: places[0].scene, place: places[0].place.id });
        for (const c of S.clashes(p)) add("warning", "Schedule clash: " + c.text + ".", { kind: "schedules", id: c.who });
        const wt = p.waiting;
        if (wt.on || wt.sleep.on) {
            const w = { kind: "schedules", id: "" };
            if (!p.game.clock.on) add("warning", "Waiting and sleeping move the clock, but the game has no clock.", w);
            for (const sid of list(wt.scenes).concat(list(wt.sleep.scenes))) if (!p.scenes.some((x) => x.id === sid)) add("error", "Waiting names an unknown scene '" + sid + "'.", w);
            for (const c of wt.choices) {
                if (c.until && c.until !== "sleep" && c.until !== "next" && c.until !== "next_here" && !S.isTime(c.until) && !periods.has(c.until)) add("error", "A waiting choice waits until '" + c.until + "': a time HH:MM, a part of the day, or the next change.", w);
                if (!c.until && !(Number(c.minutes) > 0)) add("warning", "A waiting choice waits no time.", w);
            }
            if (wt.sleep.on && !S.isTime(wt.sleep.wake || "07:00")) add("error", "Sleep wakes at a time HH:MM.", w);
            const wakes = wt.sleep.on || wt.choices.some((c) => c.until === "sleep");
            const places = [].concat(...p.scenes.map((s) => placeList(s)));
            if (wt.on && !wt.menu && !places.some((pl) => pl.wait) && !hasStep(p, "waiting_panel")) add("warning", "Waiting is on, but nothing opens it: no menu entry, no place that waits.", w);
            if (wakes && !places.some((pl) => pl.sleep) && !hasStep(p, "sleep") && !wt.choices.some((c) => c.until === "sleep")) add("note", "Sleep is set, but nothing sleeps: no bed (a place that sleeps), step or waiting choice.", w);
        }
    };
    function hasStep(p, kind) { let found = false; F.walk(p, (st) => { if (st.some((s) => s.kind === kind)) found = true; }); return found; }

    // ── steps and conditions ───────────────────────────────────────────────────
    Object.assign(F.STEPS, {
        wait: { label: "Wait", fields: ["how", "minutes", "until"] },
        sleep: { label: "Sleep", fields: [] },
        waiting_panel: { label: "Open the waiting panel", fields: [] },
    });
    Object.assign(F.TERMS, {
        where: { label: "Someone is in a scene", fields: ["who", "scene", "is"] },
    });
    const yes = (t) => t.is !== false && t.is !== "false";

    const X = {};
    X.normalize = function (out, raw) {
        out.schedules = arr(raw.schedules).map(S.normalizeSchedule);
        out.waiting = S.normalizeWaiting(raw.waiting);
        const c = out.game.clock;
        if (!Array.isArray(c.periods)) c.periods = [];
        if (!Array.isArray(c.day_names)) c.day_names = [];
    };
    X.walk = function (p, fn, cfn) {
        for (const sc of p.schedules) sc.slots.forEach((s, i) => cfn(s.when, { kind: "schedules", id: sc.who, part: "slot " + (i + 1) }));
        fn(p.waiting.sleep.on_wake, { kind: "schedules", id: "", part: "on waking" });
    };
    X.stepLines = function (p, s) {
        if (s.kind === "wait") {
            const how = s.until ? L(s.until) : String(Number(s.minutes) || 0);
            return ["neo.wait(" + how + (s.force ? ", { force = true }" : "") + ")"];
        }
        if (s.kind === "sleep") return ["neo.sleep(" + (s.force ? "{ force = true }" : "") + ")"];
        if (s.kind === "waiting_panel") return ["neo.open_waiting()"];
        return null;
    };
    X.termLua = function (t) {
        if (t.kind === "where") return (yes(t) ? "" : "not ") + "neo.here(" + L(t.who) + ", " + L(t.scene) + ")";
        return null;
    };
    X.placePairs = function (pl, pairs) {
        if (pl.who) pairs.push(["who", L(pl.who)]);
        if (pl.wait) pairs.push(["wait", "true"]);
        if (pl.sleep) pairs.push(["sleep", "true"]);
    };
    X.placeRows = function (pl, f, redraw) {
        return [["Who", f.text(pl, "who", { list: "dl-scheduled", placeholder: "the one shown here by their schedule (Schedules)", onChange: redraw })],
            ["", f.check(pl, "wait", "A click opens the waiting panel (when nothing else is clicked)")],
            ["", f.check(pl, "sleep", "A click sleeps till morning, if sleep is allowed now")]];
    };
    X.placeDoes = (pl) => !!(pl.wait || pl.sleep);
    X.compileLua = S.compileLua;
    X.compileManifest = S.compileManifest;
    X.adopt = S.adopt;
    X.validate = S.validate;
    X.reach = function (p, follow) { follow(p.waiting.sleep.on_wake); };
    X.words = (p) => p.schedules.map((x) => x.who);
    X.lists = (p) => ({
        "dl-scheduled": [...new Set(p.schedules.map((x) => x.who).concat(p.characters.map((c) => c.id)))],
        "dl-periods": S.periodNames(p),
        "dl-wait-until": S.periodNames(p).concat(["next", "next_here"]),
    });
    X.stepFields = function (s, f) {
        if (s.kind === "wait") return [f.text(s, "minutes", { number: true, width: "80px", placeholder: "minutes" }), "or until", f.text(s, "until", { list: "dl-wait-until", width: "140px", placeholder: "HH:MM, a part of the day, next" }),
            f.check(s, "force", "even where waiting is not allowed")];
        if (s.kind === "sleep") return [f.check(s, "force", "even where sleep is not allowed now")];
        if (s.kind === "waiting_panel") return [f.h("span.hint", { text: "the player chooses how long" })];
        return null;
    };
    X.termFields = function (t, f) {
        if (t.kind === "where") return [f.text(t, "who", { list: "dl-scheduled", placeholder: "who", width: "120px" }), f.choice(t, "is", [["true", "is in"], ["false", "is not in"]], { bool: true }), f.text(t, "scene", { list: "dl-scenes", placeholder: "scene" })];
        return null;
    };
    X.tree = function (p, section) {
        section("schedules", "Schedules", null, { kind: "schedules" });
    };

    F.extend(X);
    root.NeoSchedules = S;
    if (typeof module !== "undefined" && module.exports) module.exports = S;
})(typeof self !== "undefined" ? self : globalThis);
