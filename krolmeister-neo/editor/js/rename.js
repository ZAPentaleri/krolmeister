// Part of the Krolmeister Project (2019-2026).
// Renames that reach the project's own Lua: when a scene, item, flag, variable, character, puzzle, conversation or
// file is renamed, its exact name references in the scripts (scripts/*.lua and the project's other own .lua files),
// in Run Lua steps and in Lua conditions are found, shown by file and line, and changed once the maker confirms.
//
// Only these forms are changed, each only where the name is exactly the one renamed:
//   scene         neo.go("x"), neo.push("x"), neo.visited("x"), neo.scene("x", ...), neo.scene_now() == "x"
//   item          neo.give("x"), neo.take("x"), neo.has("x"), neo.hand("x"), neo.item("x", ...), neo.hand() == "x"
//   character     neo.character("x", ...), neo.say("x", text ...) (the speaker, with a text after it)
//   conversation  neo.talk("x"), neo.conversation("x", ...), neo.talking() == "x"
//   puzzle        PUZZLES["x"], neo.puzzle.open_now() == "x", and the flag solved.x in the flag forms below
//   flag          neo.flag.x, neo.flag["x"]
//   variable      neo.var.x, neo.var["x"]
//   file          a string that is the file's path exactly
// A call may be written with brackets or with the string alone (neo.scene "x"); the comparison may be either way
// round, == or ~=. Comments, other strings and words that only look alike are left as they are.
// Also here: the rename of a flag, variable or file in the project's own data (the editor's forms), which the ids'
// rename (js/app.js) does not cover.
(function (root) {
    "use strict";
    const F = root.NeoFormat || (typeof require !== "undefined" ? require("./format.js") : null);
    const NL = root.NeoLua || (typeof require !== "undefined" ? require("./lua.js") : null);
    const enc = new TextEncoder();

    const RN = {};
    RN.KINDS = ["scene", "item", "flag", "var", "character", "puzzle", "conversation", "file"];
    RN.WORDS = { scene: "scene", item: "item", flag: "flag", var: "variable", character: "character", puzzle: "puzzle", conversation: "conversation", file: "file" };
    // The calls whose first argument names a thing of each kind, and the calls whose value is compared with a name.
    const CALLS = {
        scene: ["go", "push", "visited", "scene"], item: ["give", "take", "has", "hand", "item"], character: ["character", "say"],
        conversation: ["talk", "conversation"], puzzle: [],
    };
    const NOW = { scene: ["scene_now"], item: ["hand"], conversation: ["talking"], puzzle: ["puzzle.open_now"] };
    const IDENT = /^[A-Za-z_][A-Za-z0-9_]*$/;

    // A string token's value, or null (a long bracket's from its brackets, a quoted one's with its escapes read).
    function value(tok) {
        if (tok.type !== "string") return null;
        if (tok.text[0] === "[") {
            const m = /^\[(=*)\[\n?([\s\S]*)\]\1\]$/.exec(tok.text);
            return m ? m[2] : null;
        }
        const body = tok.text.slice(1, -1);
        let out = "";
        for (let i = 0; i < body.length; i++) {
            const c = body[i];
            if (c !== "\\") { out += c; continue; }
            const d = body[++i];
            const map = { n: "\n", t: "\t", r: "\r", a: "\x07", b: "\b", f: "\f", v: "\v", "\\": "\\", '"': '"', "'": "'", "\n": "\n" };
            if (d in map) out += map[d];
            else if (/[0-9]/.test(d)) {
                let digits = d;
                while (digits.length < 3 && /[0-9]/.test(body[i + 1] || "")) digits += body[++i];
                out += String.fromCharCode(Number(digits));
            } else out += d;
        }
        return out;
    }
    // A string token written again with a new value, in the same quotes where it can be.
    function literal(tok, text) {
        if (tok.text[0] === "[") {
            const level = /^\[(=*)\[/.exec(tok.text)[1];
            if (!text.includes("]" + level + "]") && !text.includes("\n")) return "[" + level + "[" + text + "]" + level + "]";
            return JSON.stringify(text);
        }
        const q = tok.text[0];
        return q + text.replace(/\\/g, "\\\\").replace(new RegExp(q, "g"), "\\" + q).replace(/\n/g, "\\n") + q;
    }

    // The edits in one piece of Lua: [{start, end, text}] (offsets into src), for a rename of kind from → to.
    RN.edits = function (src, kind, from, to) {
        const toks = NL.tokenize(src || "").filter((t) => t.type !== "space" && t.type !== "newline" && t.type !== "comment");
        const out = [];
        const at = (i) => toks[i] || { type: "", text: "" };
        const is = (i, type, text) => at(i).type === type && (text == null || at(i).text === text);
        const swapString = (i, want, now) => { if (value(toks[i]) === want) out.push({ start: toks[i].start, end: toks[i].end, text: literal(toks[i], now) }); };
        // (Where a dotted name neo.a.b... ends, from the token of "neo": the index after it and its words.)
        const dotted = (i) => {
            if (!is(i, "name")) return null;
            const words = [toks[i].text];
            let k = i + 1;
            while (is(k, "op", ".") && is(k + 1, "name")) { words.push(toks[k + 1].text); k += 2; }
            return { words, end: k };
        };
        const flagForm = (store, want, now) => {
            // neo.flag.NAME and neo.flag["NAME"]
            for (let i = 0; i < toks.length; i++) {
                if (!(is(i, "name", "neo") && is(i + 1, "op", ".") && is(i + 2, "name", store))) continue;
                if (i > 0 && is(i - 1, "op", ".")) continue;
                if (is(i + 3, "op", ".") && is(i + 4, "name", want)) {
                    if (IDENT.test(now) && !NL.KEYWORDS.has(now)) out.push({ start: toks[i + 4].start, end: toks[i + 4].end, text: now });
                    else out.push({ start: toks[i + 3].start, end: toks[i + 4].end, text: "[" + JSON.stringify(now) + "]" });
                } else if (is(i + 3, "op", "[") && is(i + 4, "string") && is(i + 5, "op", "]")) {
                    swapString(i + 4, want, now);
                }
            }
        };
        if (kind === "file") {
            for (let i = 0; i < toks.length; i++) if (toks[i].type === "string") swapString(i, from, to);
            return out;
        }
        if (kind === "flag" || kind === "var") { flagForm(kind, from, to); return out; }
        if (kind === "puzzle") flagForm("flag", "solved." + from, "solved." + to);
        const calls = CALLS[kind] || [];
        const nows = NOW[kind] || [];
        for (let i = 0; i < toks.length; i++) {
            if (kind === "puzzle" && is(i, "name", "PUZZLES") && !(i > 0 && is(i - 1, "op", ".")) && is(i + 1, "op", "[") && is(i + 2, "string") && is(i + 3, "op", "]")) {
                swapString(i + 2, from, to);
                continue;
            }
            if (!is(i, "name", "neo") || (i > 0 && is(i - 1, "op", "."))) continue;
            const d = dotted(i);
            if (!d || d.words.length < 2) continue;
            const name = d.words.slice(1).join(".");
            let k = d.end;
            // A call of one of the kind's own: its first argument.
            if (d.words.length === 2 && calls.includes(name)) {
                let arg = -1;
                if (is(k, "op", "(") && is(k + 1, "string")) arg = k + 1;
                else if (is(k, "string")) arg = k;
                if (arg >= 0) {
                    if (name !== "say" || is(arg + 1, "op", ",")) swapString(arg, from, to);   // (one text alone is the player's line, not a speaker)
                    continue;
                }
            }
            // A call whose value is compared with a name: neo.X() == "name", either way round.
            if (nows.includes(name) && is(k, "op", "(") && is(k + 1, "op", ")")) {
                if ((is(k + 2, "op", "==") || is(k + 2, "op", "~=")) && is(k + 3, "string")) swapString(k + 3, from, to);
                if (i >= 2 && (is(i - 1, "op", "==") || is(i - 1, "op", "~=")) && is(i - 2, "string")) swapString(i - 2, from, to);
            }
        }
        out.sort((a, b) => a.start - b.start);
        return out.filter((e, n) => n === 0 || e.start >= out[n - 1].end);
    };
    RN.apply = function (src, edits) {
        let out = src;
        for (const e of edits.slice().sort((a, b) => b.start - a.start)) out = out.slice(0, e.start) + e.text + out.slice(e.end);
        return out;
    };

    // Every change a rename makes in the project's Lua, by place and line:
    // [{ where: {type: "script", path} | {type: "step", place, step} | {type: "condition", place, term}, label, edits,
    //    lines: [{line, before, after}] }].
    RN.changes = function (p, files, kind, from, to) {
        const out = [];
        if (!from || !to || from === to) return out;
        const look = (src, where, label) => {
            const edits = RN.edits(src, kind, from, to);
            if (!edits.length) return;
            const after = RN.apply(src, edits).split("\n"), before = src.split("\n");
            const lines = [];
            const seen = new Set();
            for (const e of edits) {
                const line = src.slice(0, e.start).split("\n").length;
                if (seen.has(line)) continue;
                seen.add(line);
                // (An edit never adds or removes a line, so the line's number is the same after.)
                lines.push({ line, before: before[line - 1], after: after[line - 1] });
            }
            out.push({ where, label, edits, lines });
        };
        for (const path of Object.keys(files || {}).sort()) {
            if (!/\.lua$/i.test(path) || F.isGenerated(path)) continue;
            look(F.text(files[path]), { type: "script", path }, path);
        }
        F.walk(p, (steps, where) => {
            (steps || []).forEach((s, i) => { if (s.kind === "lua") look(String(s.code || ""), { type: "step", step: s }, F.whereText(where) + ", step " + (i + 1) + " (Run Lua)"); });
        }, (c, where) => {
            (c && c.terms || []).forEach((t, i) => { if (t.kind === "lua") look(String(t.code || ""), { type: "condition", term: t }, F.whereText(where) + ", condition " + (i + 1) + " (Lua)"); });
        });
        return out;
    };
    // Makes the changes found: scripts through setFile(path, text) (or into files), steps and conditions in place.
    RN.make = function (changes, files, setFile) {
        for (const c of changes) {
            if (c.where.type === "script") {
                const now = RN.apply(F.text(files[c.where.path]), c.edits);
                if (setFile) setFile(c.where.path, now); else files[c.where.path] = enc.encode(now);
            } else if (c.where.type === "step") {
                c.where.step.code = RN.apply(String(c.where.step.code || ""), c.edits);
            } else {
                c.where.term.code = RN.apply(String(c.where.term.code || ""), c.edits);
            }
        }
    };

    // ── a flag, variable or file renamed in the project's own data ─────────────
    // flag: steps and conditions naming it, its line in the list of flags, every `set` table holding it, every value
    // of a key "flag" or "not_flag"; variable: steps and conditions, its line in the list; file: every string in the
    // project that is its path, and the file itself.
    RN.renameData = function (p, files, kind, from, to) {
        const visit = (o) => {
            if (Array.isArray(o)) { o.forEach(visit); return; }
            if (!o || typeof o !== "object") return;
            if (kind === "flag" || kind === "var") {
                if (o.kind === kind && o.name === from) o.name = to;
                if (kind === "flag") {
                    for (const k of ["flag", "not_flag"]) if (o[k] === from) o[k] = to;
                    if (o.set && typeof o.set === "object" && !Array.isArray(o.set) && Object.prototype.hasOwnProperty.call(o.set, from)) {
                        const kept = {};
                        for (const [k, v] of Object.entries(o.set)) kept[k === from ? to : k] = v;
                        o.set = kept;
                    }
                }
            }
            for (const k of Object.keys(o)) {
                const v = o[k];
                if (kind === "file" && typeof v === "string" && v === from) o[k] = to;
                else if (kind === "file" && Array.isArray(v)) v.forEach((x, i) => { if (x === from) v[i] = to; });
                if (v && typeof v === "object") visit(v);
            }
        };
        visit(p);
        if (kind === "flag") for (const f of p.flags) if (f.name === from) f.name = to;
        if (kind === "var") for (const f of p.vars) if (f.name === from) f.name = to;
        if (kind === "file" && files && files[from] != null) { files[to] = files[from]; delete files[from]; }
    };

    // ── the page: the preview, and confirming ──────────────────────────────────
    // Asks how a rename goes on when it reaches the Lua: "lua" (the names in the Lua changed too), "data" (the Lua left
    // as it is) or null (no rename). With nothing in the Lua to change it goes on at once.
    RN.ask = function (kind, from, to, changes) {
        if (!changes.length || typeof document === "undefined") return Promise.resolve(changes.length ? "lua" : "data");
        const { h } = root.NeoForms;
        return new Promise((resolve) => {
            const count = changes.reduce((n, c) => n + c.lines.length, 0);
            const list = h("div.rename-list");
            for (const c of changes) {
                list.append(h("div.rename-file", null, h("strong", { text: c.label }),
                    ...c.lines.map((l) => h("div.rename-line", null, h("span.rename-at", { text: "line " + l.line }),
                        h("code.rename-before", { text: l.before.trim() }), h("code.rename-after", { text: l.after.trim() })))));
            }
            const dialog = h("dialog.rename-preview", { "aria-label": "Rename in the Lua" });
            const done = (answer) => { dialog.close(); dialog.remove(); resolve(answer); };
            dialog.append(h("h2", { text: "Rename " + RN.WORDS[kind] + " " + from + " to " + to }),
                h("p", { text: "The project's Lua names it " + count + (count === 1 ? " time" : " times") + " in " + changes.length + (changes.length === 1 ? " place" : " places") + ". These lines change:" }),
                list,
                h("div.row", null,
                    h("button.primary", { text: "Rename everywhere", onclick: () => done("lua") }),
                    h("button", { text: "Rename, leave the Lua", onclick: () => done("data") }),
                    h("span.grow"),
                    h("button", { text: "Cancel", onclick: () => done(null) })));
            dialog.addEventListener("cancel", (e) => { e.preventDefault(); done(null); });
            document.body.append(dialog);
            dialog.showModal();
        });
    };

    // A whole rename on the page: the preview where the Lua names it, then rename(answer) (the data's own rename),
    // then the Lua's changes. Gives whether it was renamed.
    RN.run = async function (kind, from, to, rename) {
        const A = root.NeoApp;
        const changes = RN.changes(A.project, A.files, kind, from, to);
        const answer = await RN.ask(kind, from, to, changes);
        if (!answer) return false;
        rename(answer);
        if (answer === "lua" && changes.length) {
            RN.make(changes, A.files, (path, text) => A.setFile(path, text));
            A.toast("Renamed, with " + changes.reduce((n, c) => n + c.lines.length, 0) + " lines of Lua changed.", 5000);
        }
        A.changed();
        if (A.current && A.current.kind === "script") A.open(A.current);
        return true;
    };

    root.NeoRename = RN;
    if (typeof module !== "undefined" && module.exports) module.exports = RN;
})(typeof self !== "undefined" ? self : globalThis);
