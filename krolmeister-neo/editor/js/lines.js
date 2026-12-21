// Part of the Krolmeister Project (2019-2026).
// Lines, languages and voices in the project (docs/spec/neo-package-format.md, "Languages and voices"): every line
// the game says or shows, each with an id of its own that the editor gives it once and keeps through renames and
// edits; the languages (the first the one the game is written in); each language's table of translations
// (languages/ID.json, a file of the project); recordings by line id (voices/LANGUAGE/ID.ogg or .wav); their checks,
// the Lua and manifest they compile to, and the translators' and voice actors' files. The page is js/script-page.js.
//
// In neo-project.json:
//   languages: { list: [{ id, name, font, font_bold, voices }], ask, default, next_line,
//                recordings: { on, folder, fallback ("babble" | "silence"), duck, duck_to, duck_ms, duck_under } }
//   every record holding text: lids: { field: "l12", ... } (a say step's, a reply's and a line's under "text")
(function (root) {
    "use strict";
    const F = root.NeoFormat || (typeof require !== "undefined" ? require("./format.js") : null);
    const TEXTS = root.NeoInterfaceTexts || (typeof require !== "undefined" ? require("./interface-texts.js") : {});
    const L = F.luaString;
    const NL = {};
    const arr = (v) => (Array.isArray(v) ? v : []);
    const fill = (base, v) => Object.assign(base, v || {});
    const dec = typeof TextDecoder !== "undefined" ? new TextDecoder() : null;
    const enc = typeof TextEncoder !== "undefined" ? new TextEncoder() : null;

    NL.NAMES = {
        en: "English", de: "Deutsch", fr: "Français", es: "Español", it: "Italiano", nl: "Nederlands", pt: "Português", sv: "Svenska",
        nb: "Norsk", da: "Dansk", fi: "Suomi", pl: "Polski", cs: "Čeština", hu: "Magyar", ro: "Română", el: "Ελληνικά", tr: "Türkçe",
        ru: "Русский", uk: "Українська", ja: "日本語", zh: "中文", ko: "한국어", he: "עברית", ar: "العربية", ca: "Català",
    };
    NL.STATUS_WORDS = { done: "translated", missing: "missing", stale: "out of date" };
    NL.REC_WORDS = { present: "present", missing: "missing", wrong: "wrong length" };
    NL.FALLBACKS = [["babble", "babble"], ["silence", "silence"]];
    NL.UNDER = [["recordings", "recorded lines"], ["voices", "every voice, babble too"]];

    // ── the model ─────────────────────────────────────────────────────────────
    NL.newLanguage = (id) => ({ id, name: "", font: "", font_bold: "", voices: "" });
    NL.newLanguages = () => ({ list: [NL.newLanguage("en")], ask: true, default: "", next_line: 1,
        recordings: { on: false, folder: "voices", fallback: "babble", duck: true, duck_to: 40, duck_ms: 250, duck_under: "recordings" } });
    NL.source = (p) => p.languages.list[0].id;
    // (The language Play hands the game over in, while the page's Play in this language writes its package.)
    NL.playIn = null;
    NL.others = (p) => p.languages.list.slice(1);
    NL.name = (lang) => lang.name || NL.NAMES[lang.id] || NL.NAMES[String(lang.id).split("-")[0]] || lang.id;

    function normalize(out, raw) {
        const l = fill(NL.newLanguages(), raw.languages);
        l.list = arr(l.list).map((x) => fill(NL.newLanguage(x.id || ""), typeof x === "string" ? { id: x } : x)).filter((x) => x.id);
        if (!l.list.length) l.list = [NL.newLanguage("en")];
        l.recordings = fill(NL.newLanguages().recordings, l.recordings);
        l.next_line = Math.max(1, Number(l.next_line) || 1);
        out.languages = l;
        NL.lines(out, true);
    }

    // ── every line: [{ lid, text, kind, speaker, scene, where, context, owner, field }] ──────────────────────────
    // With give, a record's line without an id (or with one met already: a copied record) is given one.
    // Sources of lines added by other parts of the editor: fn(p, add), add(owner, field, info).
    NL.sources = [];
    NL.lines = function (p, give) {
        const out = [], seen = new Set();
        const L0 = p.languages || NL.newLanguages();
        // (owner[field] is the text; its id is kept in owner.lids[field], or under key in holder.lids for a text in a
        // list of texts.)
        const add = (owner, field, info, holder, key) => {
            if (!owner || typeof owner !== "object") return;
            const text = owner[field];
            if (typeof text !== "string" || !text.trim()) return;
            holder = holder || owner;
            key = key || field;
            holder.lids = holder.lids && typeof holder.lids === "object" && !Array.isArray(holder.lids) ? holder.lids : {};
            let lid = holder.lids[key];
            if (give && (!lid || seen.has(lid))) {
                lid = "l" + (L0.next_line++);
                holder.lids[key] = lid;
            }
            if (!lid) lid = "x" + NL.textId(text);
            seen.add(lid);
            out.push(Object.assign({ lid, text, owner, field, kind: "", speaker: "", scene: "", where: null, context: "" }, info));
        };
        const steps = (list, base) => {
            for (const s of arr(list)) {
                if (!s || typeof s !== "object") continue;
                if (s.kind === "say") add(s, "text", Object.assign({}, base, { kind: "say", speaker: s.who || "player" }));
                if (s.kind === "win" || s.kind === "lose") add(s, "text", Object.assign({}, base, { kind: s.kind === "win" ? "win" : "loss" }));
                if (s.kind === "if") steps(s.then, base);
            }
        };
        const g = p.game || {};
        add(g, "title", { kind: "title", where: { kind: "game" }, context: "The game's title" });
        if (g.player) add(g.player, "name", { kind: "name", where: { kind: "game" }, context: "The player's name" });
        for (const sc of arr(p.scenes)) {
            const w = { kind: "scene", id: sc.id };
            add(sc, "title", { kind: "title", scene: sc.id, where: w, context: "Scene " + sc.id + ": title" });
            add(sc, "description", { kind: "description", scene: sc.id, where: w, context: "Scene " + sc.id + ": description" });
            steps(sc.on_enter, { scene: sc.id, where: w, context: "Scene " + sc.id + ", on enter" });
            steps(sc.on_leave, { scene: sc.id, where: w, context: "Scene " + sc.id + ", on leave" });
            const views = [{ f: null, places: sc.places }].concat(arr(sc.facings).map((f) => ({ f, places: f.places })));
            for (const v of views) {
                if (v.f) add(v.f, "description", { kind: "description", scene: sc.id, where: Object.assign({ facing: v.f.id }, w), context: "Scene " + sc.id + ", facing " + v.f.id + ": description" });
                for (const pl of arr(v.places)) {
                    const pw = Object.assign({ facing: v.f ? v.f.id : "", place: pl.id }, w);
                    const at = "Scene " + sc.id + ", place " + (pl.label || pl.id);
                    add(pl, "label", { kind: "label", scene: sc.id, where: pw, context: at + ": label" });
                    add(pl, "look", { kind: "look", speaker: "player", scene: sc.id, where: pw, context: at + ": look" });
                    steps(pl.click, { scene: sc.id, where: pw, context: at + ", click" });
                    for (const u of arr(pl.uses)) steps(u.steps, { scene: sc.id, where: pw, context: at + ", " + u.item + " used on it" });
                }
            }
        }
        for (const it of arr(p.items)) {
            const w = { kind: "item", id: it.id };
            add(it, "name", { kind: "name", where: w, context: "Item " + it.id + ": name" });
            add(it, "look", { kind: "look", speaker: "player", where: w, context: "Item " + it.id + ": look" });
            for (const c of arr(it.combine)) steps(c.steps, { where: w, context: "Item " + it.id + " with " + c.with });
        }
        for (const ch of arr(p.characters)) add(ch, "name", { kind: "name", where: { kind: "character", id: ch.id }, context: "Character " + ch.id + ": name" });
        for (const cv of arr(p.conversations)) {
            const w = { kind: "conversation", id: cv.id };
            for (const n of arr(cv.nodes)) {
                const nw = Object.assign({ node: n.id }, w);
                for (const l of arr(n.say)) add(l, "text", { kind: "line", speaker: l.who || cv.with || "player", where: nw, context: "Conversation " + cv.id + ", part " + n.id });
                steps(n.steps, { where: nw, context: "Conversation " + cv.id + ", part " + n.id });
                arr(n.replies).forEach((r, i) => {
                    const at = "Conversation " + cv.id + ", part " + n.id + ", reply " + (i + 1);
                    add(r, "text", { kind: "reply", speaker: "player", where: nw, context: at });
                    for (const l of arr(r.say)) add(l, "text", { kind: "line", speaker: l.who || cv.with || "player", where: nw, context: at + ", answer" });
                    steps(r.steps, { where: nw, context: at });
                });
            }
            steps(cv.on_end, { where: w, context: "Conversation " + cv.id + ", on end" });
        }
        for (const z of arr(p.puzzles)) {
            const w = { kind: "puzzle", id: z.id };
            for (const f of ["title", "prompt", "wrong_text", "solved_text", "late_text"]) add(z, f, { kind: "puzzle", where: w, context: "Puzzle " + z.id + ": " + f.replace("_", " ") });
            arr(z.hints).forEach((x, i) => add(z.hints, i, { kind: "hint", where: w, context: "Puzzle " + z.id + ", hint " + (i + 1) }, z, "hint" + (i + 1)));
            for (const [id, lay] of Object.entries(z.layout || {})) if (lay && typeof lay === "object") add(lay, "label", { kind: "label", where: w, context: "Puzzle " + z.id + ", part " + id + ": label" });
            for (const f of ["on_solve", "on_leave", "on_wrong"]) steps(z[f], { where: w, context: "Puzzle " + z.id + ", " + f.replace("_", " ") });
            for (const sp of arr(z.spots)) steps(sp.steps, { where: w, context: "Puzzle " + z.id + ", spot " + sp.id });
        }
        for (const j of arr(p.journal)) add(j, "text", { kind: "journal", where: { kind: "journal" }, context: "Journal entry " + j.id });
        for (const t of arr(p.tasks)) add(t, "text", { kind: "task", where: { kind: "journal" }, context: "Task " + t.id });
        arr(p.hints).forEach((hn, i) => add(hn, "text", { kind: "hint", where: { kind: "hints" }, context: "Hint " + (i + 1) }));
        for (const hd of arr(p.handlers)) steps(hd.steps, { where: { kind: "handlers" }, context: "Handler " + hd.name });
        steps(g.on_start, { where: { kind: "game" }, context: "The game's start" });
        // (Knowledge and documents, credits and achievements.)
        const k = p.knowledge;
        if (k) {
            add(k, "title", { kind: "title", where: { kind: "knowledge" }, context: "The notebook's title" });
            add(k, "wrong", { kind: "line", speaker: "player", where: { kind: "knowledge" }, context: "A link the game does not name" });
            for (const f of arr(k.facts)) add(f, "text", { kind: "fact", where: { kind: "knowledge" }, context: "Fact " + f.id });
            for (const d of arr(k.deductions)) {
                for (const fld of ["text", "say", "partial", "wrong", "hint"]) add(d, fld, { kind: "deduction", speaker: fld === "text" ? "" : "player", where: { kind: "knowledge" }, context: "Deduction " + d.id + ": " + fld });
                steps(d.steps, { where: { kind: "knowledge" }, context: "Deduction " + d.id });
            }
            arr(k.wrong_links).forEach((wl, i) => add(wl, "say", { kind: "line", speaker: "player", where: { kind: "knowledge" }, context: "Wrong link " + (i + 1) }));
        }
        for (const d of arr(p.documents)) {
            const w = { kind: "document", id: d.id };
            add(d, "title", { kind: "document", where: w, context: "Document " + d.id + ": title" });
            arr(d.pages).forEach((pg, i) => {
                for (const fld of ["heading", "text", "read"]) add(pg, fld, { kind: "document", where: w, context: "Document " + d.id + ", page " + (i + 1) + ": " + fld });
                for (const sp of arr(pg.spots)) {
                    add(sp, "label", { kind: "document", where: w, context: "Document " + d.id + ", page " + (i + 1) + ", spot " + sp.id + ": label" });
                    add(sp, "say", { kind: "line", speaker: "player", where: w, context: "Document " + d.id + ", page " + (i + 1) + ", spot " + sp.id });
                    steps(sp.steps, { where: w, context: "Document " + d.id + ", spot " + sp.id });
                }
            });
            steps(d.on_open, { where: w, context: "Document " + d.id + ", on open" });
            steps(d.on_close, { where: w, context: "Document " + d.id + ", on close" });
        }
        const c = p.credits;
        if (c) {
            add(c, "title", { kind: "credits", where: { kind: "credits" }, context: "The credits' title" });
            add(c, "closing", { kind: "credits", where: { kind: "credits" }, context: "The credits' closing line" });
            arr(c.sections).forEach((s, i) => {
                add(s, "title", { kind: "credits", where: { kind: "credits" }, context: "Credits, section " + (i + 1) });
                for (const l of arr(s.lines)) for (const fld of ["role", "names", "note"]) add(l, fld, { kind: "credits", where: { kind: "credits" }, context: "Credits, section " + (i + 1) + ": " + fld });
            });
        }
        for (const a of arr(p.achievements)) for (const fld of ["name", "description"]) add(a, fld, { kind: "achievement", where: { kind: "achievements" }, context: "Achievement " + a.id + ": " + fld });
        for (const fn of NL.sources) fn(p, add, steps);
        return out;
    };

    // A text's own id when it has none (the engine's host.text_id): the FNV-1a hash of its UTF-8 bytes.
    NL.textId = function (text) {
        const bytes = enc ? enc.encode(text) : Buffer.from(text, "utf8");
        let h = 0x811c9dc5;
        for (const b of bytes) h = Math.imul(h ^ b, 0x01000193) >>> 0;
        return h.toString(16).padStart(8, "0");
    };

    // ── the tables of translations (languages/ID.json) ────────────────────────
    NL.tablePath = (id) => "languages/" + id + ".json";
    const asText = (v) => (v == null ? "" : typeof v === "string" ? v : dec ? dec.decode(v) : Buffer.from(v).toString("utf8"));
    // A language's table: { lines: {lid: {text, source, note, cues}}, texts: {key: text}, pictures: {from: to} }; a bad
    // one as { bad: why }.
    NL.table = function (files, id) {
        const raw = files[NL.tablePath(id)];
        if (raw == null) return { lines: {}, texts: {}, pictures: {} };
        try {
            const t = JSON.parse(asText(raw));
            if (!t || typeof t !== "object" || Array.isArray(t)) return { bad: "it is not a JSON object" };
            t.lines = t.lines && typeof t.lines === "object" ? t.lines : {};
            t.texts = t.texts && typeof t.texts === "object" ? t.texts : {};
            t.pictures = t.pictures && typeof t.pictures === "object" ? t.pictures : {};
            return t;
        } catch (e) { return { bad: String(e.message || e) }; }
    };
    NL.tableText = (t) => JSON.stringify(t, null, 1) + "\n";
    const entryText = (e) => (typeof e === "string" ? e : e && typeof e.text === "string" ? e.text : "");
    NL.entryText = entryText;
    // A line's state in a table: "done", "missing" or "stale" (its source changed since it was translated).
    NL.status = function (line, t) {
        const e = t && t.lines ? t.lines[line.lid] : null;
        if (!entryText(e)) return "missing";
        if (e && typeof e === "object" && e.source != null && e.source !== line.text) return "stale";
        return "done";
    };
    // Sets a line's translation in a table (its source as it is now, so that a later change shows it out of date).
    NL.translate = function (t, line, text) {
        const e = t.lines[line.lid] && typeof t.lines[line.lid] === "object" ? t.lines[line.lid] : {};
        if (text === "" || text == null) { delete e.text; } else { e.text = text; e.source = line.text; }
        if (Object.keys(e).length) t.lines[line.lid] = e; else delete t.lines[line.lid];
        return t;
    };
    NL.counts = function (lines, t) {
        const c = { done: 0, missing: 0, stale: 0 };
        for (const l of lines) c[NL.status(l, t)]++;
        return c;
    };

    // ── recordings (voices/LANGUAGE/[SPEAKER/]ID.ogg or .wav) ─────────────────
    // The language whose recordings a language is heard with: its own, another's, or none.
    NL.voiceLanguage = function (p, id) {
        const lang = p.languages.list.find((x) => x.id === id);
        if (!lang) return null;
        if (lang.voices === "none") return null;
        if (lang.voices && p.languages.list.some((x) => x.id === lang.voices)) return lang.voices;
        return id;
    };
    NL.recordingPaths = function (p, lang, line) {
        const folder = (p.languages.recordings.folder || "voices") + "/" + lang + "/";
        const out = [];
        if (line.speaker) out.push(folder + line.speaker + "/" + line.lid + ".ogg", folder + line.speaker + "/" + line.lid + ".wav");
        out.push(folder + line.lid + ".ogg", folder + line.lid + ".wav");
        return out;
    };
    // A line's recording in a language: { path, ms, status } (status "present" or "wrong"), or null for none.
    NL.recording = function (p, files, lang, line) {
        for (const path of NL.recordingPaths(p, lang, line)) {
            const data = files[path];
            if (data == null) continue;
            const ms = NL.soundMs(data);
            return { path, ms, status: NL.lengthFits(line.text, ms) ? "present" : "wrong" };
        }
        return null;
    };
    // Whether a recording's length fits its line: from 40% to 250% of the time the line takes to say (about 60 ms a
    // letter and 600 more), and not under a fifth of a second.
    NL.expectedMs = (text) => 600 + 60 * String(text).replace(/\|/g, "").length;
    NL.lengthFits = (text, ms) => ms != null && ms >= 200 && ms >= 0.4 * NL.expectedMs(text) && ms <= 2.5 * NL.expectedMs(text);

    // A sound file's length in milliseconds: a WAVE file's from its header, an Ogg Vorbis stream's from its last
    // page's position and its rate; null when it is neither.
    NL.soundMs = function (b) {
        if (!b || b.length < 12) return null;
        const u32 = (i) => (b[i] | (b[i + 1] << 8) | (b[i + 2] << 16) | (b[i + 3] << 24)) >>> 0;
        const tag = (i) => String.fromCharCode(b[i], b[i + 1], b[i + 2], b[i + 3]);
        if (tag(0) === "RIFF" && tag(8) === "WAVE") {
            let rate = 0, align = 0, data = 0;
            for (let i = 12; i + 8 <= b.length;) {
                const id = tag(i), size = u32(i + 4);
                if (id === "fmt ") { rate = u32(i + 12); align = b[i + 20] | (b[i + 21] << 8); }
                if (id === "data") { data = Math.min(size, b.length - i - 8); break; }
                i += 8 + size + (size & 1);
            }
            return rate && align ? Math.round(data / align / rate * 1000) : null;
        }
        if (tag(0) === "OggS") {
            let rate = 0;
            for (let i = 0; i + 16 < b.length && !rate; i++) {
                if (b[i] === 1 && tag(i + 1) === "vorb" && b[i + 5] === 0x69 && b[i + 6] === 0x73) rate = u32(i + 12);
            }
            let last = -1;
            for (let i = b.length - 27; i >= 0; i--) if (b[i] === 0x4f && tag(i) === "OggS") { last = i; break; }
            if (!rate || last < 0) return null;
            const granule = u32(last + 6) + u32(last + 10) * 4294967296;
            return Math.round(granule / rate * 1000);
        }
        return null;
    };

    // ── the Lua and the manifest ──────────────────────────────────────────────
    // The lines by id for the engine (neo.lines): what is shown or said is known by its id wherever it appears.
    function compileLua(p, out) {
        const lines = NL.lines(p, true).filter((l) => l.lid.startsWith("l"));
        if (!lines.length) return;
        const seen = new Set();
        const rows = [];
        for (const l of lines) {
            if (seen.has(l.lid)) continue;
            seen.add(l.lid);
            rows.push("    " + l.lid + " = " + L(l.text) + ",");
        }
        out.push("neo.lines({", ...rows, "})", "");
    }
    function compileManifest(p, m) {
        const g = p.languages;
        if (g.list.length > 1) {
            m.languages = { list: g.list.map((x) => {
                const e = { id: x.id };
                if (x.name) e.name = x.name;
                if (x.font) e.font = x.font;
                if (x.font_bold) e.font_bold = x.font_bold;
                if (x.voices === "none") e.voices = false; else if (x.voices) e.voices = x.voices;
                return e;
            }) };
            if (!g.ask) m.languages.ask = false;
            if (NL.playIn && g.list.some((x) => x.id === NL.playIn)) m.languages.start = NL.playIn;
            if (g.default && g.list.some((x) => x.id === g.default)) m.languages.default = g.default;
        } else if (g.list[0].id !== "en") {
            m.language = g.list[0].id;
        }
        const r = g.recordings;
        if (r.on) {
            m.recordings = {};
            if (r.folder && r.folder !== "voices") m.recordings.folder = r.folder;
            if (r.fallback === "silence") m.recordings.fallback = "silence";
            m.recordings.duck = r.duck ? { to: Number(r.duck_to) || 40, ms: Number(r.duck_ms) || 250, under: r.duck_under === "voices" ? "voices" : "recordings" } : false;
        }
    }

    // ── checks ────────────────────────────────────────────────────────────────
    function validate(p, files, add) {
        const g = p.languages;
        const ids = new Set();
        for (const x of g.list) {
            if (!/^[A-Za-z]{2,3}(-[A-Za-z0-9]{2,8})*$/.test(x.id)) add("error", "The language id '" + x.id + "' is not a language tag (en, de, pt-BR).", { kind: "lines" });
            if (ids.has(x.id)) add("error", "The language " + x.id + " is listed twice.", { kind: "lines" });
            ids.add(x.id);
            for (const f of ["font", "font_bold"]) if (x[f] && /[./]/.test(x[f]) && files[x[f]] == null) add("error", NL.name(x) + ": the typeface " + x[f] + " is not in the project.", { kind: "lines" });
            if (x.voices && x.voices !== "none" && !g.list.some((y) => y.id === x.voices)) add("error", NL.name(x) + " is heard with the recordings of " + x.voices + ", which is not one of the languages.", { kind: "lines" });
        }
        if (g.default && !ids.has(g.default)) add("error", "The default language " + g.default + " is not one of the languages.", { kind: "lines" });
        const lines = NL.lines(p, false);
        for (const x of NL.others(p)) {
            const t = NL.table(files, x.id);
            if (t.bad) { add("error", NL.name(x) + ": " + NL.tablePath(x.id) + " cannot be read (" + t.bad + ").", { kind: "lines" }); continue; }
            const c = NL.counts(lines, t);
            if (c.missing) add("warning", NL.name(x) + ": " + c.missing + " of " + lines.length + " lines have no translation.", { kind: "lines", lang: x.id, show: "missing" });
            if (c.stale) add("warning", NL.name(x) + ": " + c.stale + " translations are out of date (their source changed).", { kind: "lines", lang: x.id, show: "stale" });
            const words = Object.keys(TEXTS).filter((k) => !/^icon:/.test(TEXTS[k]) && !t.texts[k]).length;
            if (words) add("note", NL.name(x) + ": " + words + " of the interface's words are not translated (they show as the engine's own).", { kind: "lines", lang: x.id, show: "texts" });
            for (const [from, to] of Object.entries(t.pictures)) {
                if (files[from] == null) add("warning", NL.name(x) + ": a picture swapped, " + from + ", is not in the project.", { kind: "lines", lang: x.id });
                if (files[to] == null) add("error", NL.name(x) + ": " + from + " is swapped for " + to + ", which is not in the project.", { kind: "lines", lang: x.id });
            }
        }
        if (g.recordings.on) {
            const spoken = lines.filter((l) => l.speaker);
            const voiced = new Set(g.list.map((x) => NL.voiceLanguage(p, x.id)).filter(Boolean));
            for (const lang of voiced) {
                let missing = 0, wrong = 0;
                for (const l of spoken) {
                    const r = NL.recording(p, files, lang, l);
                    if (!r) missing++; else if (r.status === "wrong") wrong++;
                }
                const nm = NL.name(g.list.find((x) => x.id === lang));
                if (missing) add("warning", nm + ": " + missing + " of " + spoken.length + " spoken lines have no recording (they are heard as " + (g.recordings.fallback === "silence" ? "silence" : "babble") + ").", { kind: "lines", rec: lang, show: "norec" });
                if (wrong) add("warning", nm + ": " + wrong + " recordings are far longer or shorter than their lines.", { kind: "lines", rec: lang, show: "wrong" });
            }
        }
    }

    // ── for translators: CSV and XLIFF, each a language ───────────────────────
    // Rows: every line, then the interface's words ("text:KEY").
    NL.rows = function (p, files, lang) {
        const t = NL.table(files, lang);
        const rows = NL.lines(p, false).map((l) => {
            const e = t.lines ? t.lines[l.lid] : null;
            return { id: l.lid, kind: l.kind, speaker: l.speaker, scene: l.scene, context: l.context, note: (e && e.note) || "",
                source: l.text, target: entryText(e), status: NL.status(l, t) };
        });
        for (const k of Object.keys(TEXTS).sort()) {
            if (/^icon:/.test(TEXTS[k])) continue;
            const v = t.texts ? t.texts[k] : "";
            rows.push({ id: "text:" + k, kind: "interface", speaker: "", scene: "", context: "The interface's word " + k, note: "",
                source: TEXTS[k], target: v || "", status: v ? "done" : "missing" });
        }
        return rows;
    };
    const CSV_COLUMNS = ["id", "kind", "speaker", "scene", "context", "note", "source", "target", "status"];
    const csvCell = (v) => { const s = String(v == null ? "" : v); return /[",\n\r]/.test(s) ? '"' + s.replace(/"/g, '""') + '"' : s; };
    NL.toCsv = (rows) => CSV_COLUMNS.join(",") + "\r\n" + rows.map((r) => CSV_COLUMNS.map((c) => csvCell(c === "status" ? NL.STATUS_WORDS[r.status] || r.status : r[c])).join(",")).join("\r\n") + "\r\n";
    NL.parseCsv = function (text) {
        const rows = [];
        let row = [], cell = "", q = false;
        text = String(text).replace(/^﻿/, "");
        for (let i = 0; i < text.length; i++) {
            const ch = text[i];
            if (q) {
                if (ch === '"' && text[i + 1] === '"') { cell += '"'; i++; } else if (ch === '"') q = false; else cell += ch;
            } else if (ch === '"') q = true;
            else if (ch === ",") { row.push(cell); cell = ""; }
            else if (ch === "\n" || ch === "\r") { if (ch === "\r" && text[i + 1] === "\n") i++; row.push(cell); rows.push(row); row = []; cell = ""; }
            else cell += ch;
        }
        if (cell !== "" || row.length) { row.push(cell); rows.push(row); }
        const head = rows.shift() || [];
        const col = (name) => head.indexOf(name);
        return rows.filter((r) => r.length > 1).map((r) => ({ id: r[col("id")], source: col("source") >= 0 ? r[col("source")] : null,
            target: col("target") >= 0 ? r[col("target")] : (col("translation") >= 0 ? r[col("translation")] : ""), note: col("note") >= 0 ? r[col("note")] : null }));
    };
    const xml = (s) => String(s == null ? "" : s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");
    const unxml = (s) => String(s).replace(/&lt;/g, "<").replace(/&gt;/g, ">").replace(/&quot;/g, '"').replace(/&apos;/g, "'").replace(/&#(\d+);/g, (m, n) => String.fromCodePoint(Number(n))).replace(/&amp;/g, "&");
    NL.toXliff = function (p, rows, lang) {
        const state = { done: "translated", missing: "new", stale: "needs-review-translation" };
        const units = rows.map((r) => "      <trans-unit id=\"" + xml(r.id) + "\" resname=\"" + xml(r.kind) + "\">\n" +
            "        <source>" + xml(r.source) + "</source>\n" +
            "        <target state=\"" + state[r.status] + "\">" + xml(r.target) + "</target>\n" +
            (r.context ? "        <note from=\"context\">" + xml(r.context + (r.speaker ? " (" + r.speaker + ")" : "")) + "</note>\n" : "") +
            (r.note ? "        <note from=\"translator\">" + xml(r.note) + "</note>\n" : "") + "      </trans-unit>").join("\n");
        return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xliff version=\"1.2\" xmlns=\"urn:oasis:names:tc:xliff:document:1.2\">\n" +
            "  <file original=\"" + xml(p.game.id) + "\" source-language=\"" + xml(NL.source(p)) + "\" target-language=\"" + xml(lang) + "\" datatype=\"plaintext\">\n" +
            "    <body>\n" + units + "\n    </body>\n  </file>\n</xliff>\n";
    };
    NL.parseXliff = function (text) {
        const out = [];
        const re = /<trans-unit\b([^>]*)>([\s\S]*?)<\/trans-unit>/g;
        let m;
        while ((m = re.exec(text))) {
            const id = (/\bid="([^"]*)"/.exec(m[1]) || [])[1];
            const src = /<source[^>]*>([\s\S]*?)<\/source>/.exec(m[2]);
            const tgt = /<target[^>]*>([\s\S]*?)<\/target>/.exec(m[2]) || /<target[^>]*\/>/.exec(m[2]);
            const note = /<note\s+from="translator"[^>]*>([\s\S]*?)<\/note>/.exec(m[2]);
            if (id != null) out.push({ id: unxml(id), source: src ? unxml(src[1]) : null, target: tgt && tgt[1] != null ? unxml(tgt[1]) : "", note: note ? unxml(note[1]) : null });
        }
        return out;
    };
    // Takes a translator's rows into a language's table: { taken, stale, unknown }. A row whose source is not the
    // line's text now is taken but kept out of date.
    NL.take = function (p, files, lang, rows) {
        const t = NL.table(files, lang);
        if (t.bad) throw new Error(NL.tablePath(lang) + " cannot be read: " + t.bad);
        const byId = new Map(NL.lines(p, false).map((l) => [l.lid, l]));
        const res = { taken: 0, stale: 0, unknown: [] };
        for (const r of rows) {
            if (!r.id) continue;
            if (r.id.startsWith("text:")) {
                const k = r.id.slice(5);
                if (!(k in TEXTS)) { res.unknown.push(r.id); continue; }
                if (r.target) { t.texts[k] = r.target; res.taken++; } else delete t.texts[k];
                continue;
            }
            const l = byId.get(r.id);
            if (!l) { res.unknown.push(r.id); continue; }
            if (!r.target) continue;
            NL.translate(t, l, r.target);
            if (r.source != null && r.source !== l.text) { t.lines[l.lid].source = r.source; res.stale++; }
            if (r.note) t.lines[l.lid].note = r.note;
            res.taken++;
        }
        return { table: t, result: res };
    };

    // ── for voice actors: a script a character, in story order, printable ─────
    NL.actorScript = function (p, files, lang, speaker) {
        const t = lang === NL.source(p) ? null : NL.table(files, lang);
        const lines = NL.lines(p, false).filter((l) => l.speaker && (!speaker || l.speaker === speaker));
        const who = (id) => { if (id === "player") return (p.game.player && p.game.player.name) || "The player"; const c = arr(p.characters).find((x) => x.id === id); return (c && c.name) || id; };
        const speakers = [...new Set(lines.map((l) => l.speaker))];
        const body = speakers.map((sp) => {
            const mine = lines.filter((l) => l.speaker === sp);
            const rows = mine.map((l) => {
                const text = t ? entryText(t.lines[l.lid]) || "(not translated) " + l.text : l.text;
                const note = t && t.lines[l.lid] && t.lines[l.lid].note;
                return "<tr><td class=\"id\">" + xml(l.lid) + "</td><td class=\"ctx\">" + xml(l.context) + (note ? "<br><em>" + xml(note) + "</em>" : "") + "</td><td class=\"line\">" +
                    xml(text).replace(/\|/g, " <span class=\"cue\">|</span> ") + "</td></tr>";
            }).join("\n");
            return "<section><h2>" + xml(who(sp)) + " <small>(" + xml(sp) + ", " + mine.length + " lines)</small></h2>\n<table>\n" + rows + "\n</table></section>";
        }).join("\n");
        const L1 = p.languages.list.find((x) => x.id === lang) || { id: lang };
        return "<!doctype html>\n<html lang=\"" + xml(lang) + "\"><head><meta charset=\"utf-8\"><title>" + xml((p.game.title || p.game.id) + ": voice script, " + NL.name(L1)) + "</title>\n" +
            "<style>body{font:14px/1.5 system-ui,sans-serif;margin:24px;color:#1c1e26}h1{font-size:20px}h2{font-size:17px;margin-top:28px;border-bottom:1px solid #999}" +
            "small{color:#666;font-weight:normal}table{border-collapse:collapse;width:100%}td{padding:4px 6px;vertical-align:top;border-bottom:1px solid #ddd}" +
            ".id{font-family:monospace;color:#666;width:5em}.ctx{color:#555;width:30%;font-size:12px}.line{font-size:15px}.cue{color:#b3362b;font-weight:bold}" +
            "section{break-inside:auto}h2{break-after:avoid}@media print{body{margin:0}}</style></head><body>\n" +
            "<h1>" + xml(p.game.title || p.game.id) + ": voice script, " + xml(NL.name(L1)) + "</h1>\n<p>Each line's recording is named by its id: " +
            xml((p.languages.recordings.folder || "voices") + "/" + (NL.voiceLanguage(p, lang) || lang) + "/ID.ogg") + ". A | marks where the caption turns to its next part.</p>\n" +
            body + "\n</body></html>\n";
    };

    // ── bulk import of recordings: files named by line id ─────────────────────
    // [[file name, path or null]] for a list of names: each whose name (before .ogg or .wav) is a line id or
    // SPEAKER/ID goes to that line's recording in the language.
    NL.recordingTargets = function (p, lang, names) {
        const ids = new Set(NL.lines(p, false).map((l) => l.lid));
        const folder = (p.languages.recordings.folder || "voices") + "/" + lang + "/";
        return names.map((n) => {
            const m = /^(?:.*[\\/])?([A-Za-z0-9_-]+)\.(ogg|wav)$/i.exec(n);
            if (!m || !ids.has(m[1])) return [n, null];
            return [n, folder + m[1] + "." + m[2].toLowerCase()];
        });
    };

    // A WAVE file of 16-bit mono samples (floats from -1 to 1) at a rate: a recording made in the browser.
    NL.wav = function (samples, rate) {
        const n = samples.length, out = new Uint8Array(44 + n * 2);
        const v = new DataView(out.buffer);
        const s4 = (i, s) => { for (let k = 0; k < 4; k++) out[i + k] = s.charCodeAt(k); };
        s4(0, "RIFF"); v.setUint32(4, 36 + n * 2, true); s4(8, "WAVE"); s4(12, "fmt "); v.setUint32(16, 16, true); v.setUint16(20, 1, true);
        v.setUint16(22, 1, true); v.setUint32(24, rate, true); v.setUint32(28, rate * 2, true); v.setUint16(32, 2, true); v.setUint16(34, 16, true);
        s4(36, "data"); v.setUint32(40, n * 2, true);
        for (let i = 0; i < n; i++) v.setInt16(44 + i * 2, Math.max(-1, Math.min(1, samples[i])) * 32767, true);
        return out;
    };

    if (Array.isArray(F.LUA_API)) {
        F.LUA_API.push(...[["neo.text", "(text[, values])", "A text in the language now, {name} filled from values"],
            ["neo.lines", "{ id = text, ... }", "The game's lines by id"], ["neo.line_id", "(text)", "A text's line id"],
            ["neo.language", "([id])", "The language now; with an id, sets it"], ["neo.languages", "()", "The languages, {id, name} each"]]
            .map(([name, args, doc]) => ({ name, args, doc })));
    }

    F.extend({
        normalize,
        compileLua,
        compileManifest,
        validate,
        tree(p, section) { section("lines", "Script and languages", null, { kind: "lines" }); },
        // (Every line's id, for parts that name a line by it: a cutscene's caption.)
        lineIds(p) { return NL.lines(p, false).map((l) => l.lid); },
    });
    root.NeoLines = NL;
    if (typeof module !== "undefined") module.exports = NL;
})(typeof self !== "undefined" ? self : globalThis);
