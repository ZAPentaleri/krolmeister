// Part of the Krolmeister Project (2019-2026).
// The Script and languages page (its data: js/lines.js): the game's languages, its recorded voices, and every line
// with its id, speaker, scene and context, its translation and its recording in each language, the recordings
// played and recorded, and the translators' and voice actors' files.
(function (root) {
    "use strict";
    const F = root.NeoFormat, NL = root.NeoLines, TEXTS = root.NeoInterfaceTexts || {};
    const { h, text, choice, check, form } = root.NeoForms;
    const A = () => root.NeoApp;
    const enc = new TextEncoder();
    const view = { lang: "", rec: "", show: "all", speaker: "", find: "", limit: 150 };
    const SHOWS = [["all", "Every line"], ["missing", "Not translated"], ["stale", "Out of date"], ["norec", "No recording"],
        ["wrong", "Recordings of the wrong length"], ["texts", "The interface's words"]];

    function download(textOrBytes, name, type) {
        const bytes = typeof textOrBytes === "string" ? enc.encode(textOrBytes) : textOrBytes;
        if (root.NeoProject && root.NeoProject.download) return root.NeoProject.download(bytes, name, type);
        const url = URL.createObjectURL(new Blob([bytes], { type }));
        const a = h("a", { href: url, download: name });
        document.body.append(a);
        a.click();
        a.remove();
        setTimeout(() => URL.revokeObjectURL(url), 5000);
    }
    // A choice of the page's own view (not the project's: choosing does not change the game).
    function viewChoice(key, options, opts) {
        const el = h("select");
        if (opts && opts.empty != null) el.append(h("option", { value: "", text: opts.empty }));
        for (const o of options) { const [v, l] = Array.isArray(o) ? o : [o, o]; el.append(h("option", { value: v, text: l })); }
        el.value = view[key];
        el.addEventListener("change", () => { view[key] = el.value; view.limit = 150; opts.onChange(); });
        return el;
    }
    const tableOf = (id) => NL.table(A().files, id);
    function saveTable(id, t) { A().setFile(NL.tablePath(id), NL.tableText(t)); }

    // ── a recording played, and one made from the microphone ──────────────────
    let playing = null;
    function play(path) {
        const data = A().files[path];
        if (!data) return;
        if (playing) { playing.pause(); URL.revokeObjectURL(playing.src); }
        playing = new Audio(URL.createObjectURL(new Blob([data], { type: /\.ogg$/i.test(path) ? "audio/ogg" : "audio/wav" })));
        playing.play().catch(() => A().toast("This browser cannot play " + path + "."));
    }
    const recorder = { on: false };
    async function record(path, button, done) {
        if (recorder.on) {
            recorder.on = false;
            recorder.stop();
            return;
        }
        if (!navigator.mediaDevices || !navigator.mediaDevices.getUserMedia) return A().toast("This browser does not record from a microphone here.");
        let stream;
        try { stream = await navigator.mediaDevices.getUserMedia({ audio: { channelCount: 1, echoCancellation: false, noiseSuppression: false } }); }
        catch (e) { return A().toast("The microphone is not available: " + (e.message || e)); }
        const ctx = new (root.AudioContext || root.webkitAudioContext)();
        const source = ctx.createMediaStreamSource(stream);
        const node = ctx.createScriptProcessor(4096, 1, 1);
        const chunks = [];
        node.onaudioprocess = (e) => chunks.push(new Float32Array(e.inputBuffer.getChannelData(0)));
        source.connect(node);
        node.connect(ctx.destination);
        recorder.on = true;
        button.textContent = "Stop";
        button.classList.add("danger");
        recorder.stop = () => {
            node.disconnect();
            source.disconnect();
            for (const tr of stream.getTracks()) tr.stop();
            const n = chunks.reduce((a, c) => a + c.length, 0);
            const all = new Float32Array(n);
            let at = 0;
            for (const c of chunks) { all.set(c, at); at += c.length; }
            const rate = ctx.sampleRate;
            ctx.close();
            A().setFile(path, NL.wav(all, rate));
            A().toast("Recorded: " + path + " (" + (n / rate).toFixed(1) + " s).");
            done();
        };
    }

    // ── the page ──────────────────────────────────────────────────────────────
    function pagePanel(id) {
        const p = A().project;
        const g = p.languages;
        if (id) {
            const [lang, show] = String(id).split("|");
            if (lang && g.list.some((x) => x.id === lang)) { if (show === "norec" || show === "wrong") view.rec = lang; else view.lang = lang; }
            if (show) view.show = show;
        }
        const others = NL.others(p);
        if (!others.some((x) => x.id === view.lang)) view.lang = others.length ? others[0].id : "";
        const voiced = [...new Set(g.list.map((x) => NL.voiceLanguage(p, x.id)).filter(Boolean))];
        if (!voiced.includes(view.rec)) view.rec = voiced[0] || "";
        const el = h("div.lines-page");
        const rerender = () => A().open({ kind: "lines" });

        // (The languages.)
        const langRows = h("table.list-table");
        langRows.append(h("tr", null, ...["Id", "Name", "Typeface", "Bold typeface", "Heard with", ""].map((x) => h("th", { text: x }))));
        g.list.forEach((x, i) => {
            const voices = [["", "its own recordings"], ["none", "no recordings (babble)"]].concat(g.list.filter((y) => y.id !== x.id).map((y) => [y.id, NL.name(y) + "'s recordings"]));
            const pics = h("button.small", { text: "Pictures…", title: "Pictures shown in place of others in this language (a sign with words on it)", disabled: i === 0, onclick: () => pictures(x) });
            langRows.append(h("tr", null,
                h("td", null, h("span.mono", { text: x.id }), i === 0 ? h("span.hint", { text: " written in" }) : null),
                h("td", null, text(x, "name", { placeholder: NL.name(x), onChange: () => {} })),
                h("td", null, text(x, "font", { list: "dl-fonts", placeholder: "the interface's", title: "A typeface kind (arial, courier, one of the manifest's fonts) or a font file of the project, for scripts the default cannot draw; characters it lacks come from the others" })),
                h("td", null, text(x, "font_bold", { list: "dl-fonts", placeholder: "the same" })),
                h("td", null, choice(x, "voices", voices)),
                h("td", null, pics, i === 0 ? null : h("button.small.danger", { text: "Remove", onclick: () => {
                    if (!confirm("Remove " + NL.name(x) + "? Its table (" + NL.tablePath(x.id) + ") stays in the project folder.")) return;
                    g.list.splice(i, 1); A().changed(); rerender();
                } }))));
        });
        const addLang = h("button.small", { text: "+ language", onclick: () => {
            const idText = prompt("The new language's tag (de, fr, pt-BR, ja):", "");
            if (!idText) return;
            const lid = idText.trim();
            if (g.list.some((x) => x.id === lid)) return A().toast(lid + " is listed already.");
            g.list.push(NL.newLanguage(lid));
            if (!A().files[NL.tablePath(lid)]) saveTable(lid, { language: lid, lines: {}, texts: {} });
            view.lang = lid;
            A().changed();
            rerender();
        } });
        const defaults = [["", "the system's, else the first"]].concat(g.list.map((x) => [x.id, NL.name(x)]));
        el.append(h("h2", { text: "Script and languages" }),
            h("p.hint", { text: "Every line the game says or shows has an id of its own, kept through edits and renames: translations and recordings are found by it. A line with cue marks (|) is shown in parts, at the recording's cue times or spread over its length." }),
            h("div.card", null, h("h3", { text: "Languages" }), langRows, h("div.row", { style: "margin-top: 6px" }, addLang),
                form([["At the first start", check(g, "ask", "the player chooses (with more than one language)")],
                    ["Chosen first", choice(g, "default", defaults)]])));

        // (Recorded voices.)
        const r = g.recordings;
        el.append(h("div.card", null, h("h3", { text: "Recorded voices" }),
            form([["Recordings", check(r, "on", "lines are heard from their recordings where they have one", { onChange: rerender })],
                r.on ? ["Folder", text(r, "folder", { placeholder: "voices", width: "160px" })] : null,
                r.on ? ["A line with none", choice(r, "fallback", NL.FALLBACKS)] : null,
                r.on ? ["Music", h("div.row", null, check(r, "duck", "lowered under", { onChange: rerender }), r.duck ? choice(r, "duck_under", NL.UNDER) : null,
                    r.duck ? h("span", { text: "to" }) : null, r.duck ? text(r, "duck_to", { number: true, width: "70px" }) : null, r.duck ? h("span", { text: "% over" }) : null,
                    r.duck ? text(r, "duck_ms", { number: true, width: "80px" }) : null, r.duck ? h("span", { text: "ms" }) : null)] : null]),
            r.on ? h("p.hint", { text: "A recording per line and language: " + (r.folder || "voices") + "/LANGUAGE/ID.ogg or .wav (SPEAKER/ID first, for the same words said by more than one). The speaker's filter is heard on it too, and the player sets the voices' loudness in the options." }) : null));

        // (The lines.)
        const lines = NL.lines(p, true);
        const t = view.lang ? tableOf(view.lang) : null;
        const speakers = [...new Set(lines.map((l) => l.speaker).filter(Boolean))].sort();
        const toolbar = h("div.row.lines-tools", null,
            others.length ? h("label.row", null, "Translation", viewChoice("lang", others.map((x) => [x.id, NL.name(x)]), { onChange: rerender })) : h("span.hint", { text: "Add a language to translate the game." }),
            r.on && voiced.length ? h("label.row", null, "Recordings", viewChoice("rec", voiced.map((x) => [x, NL.name(g.list.find((y) => y.id === x))]), { onChange: rerender })) : null,
            h("label.row", null, "Show", viewChoice("show", SHOWS, { onChange: rerender })),
            h("label.row", null, "Speaker", viewChoice("speaker", speakers, { empty: "anyone", onChange: rerender })),
            (() => { const f = h("input", { type: "search", placeholder: "Find…", value: view.find, style: "width: 160px" }); f.addEventListener("change", () => { view.find = f.value; rerender(); }); return f; })());
        const actions = h("div.row.lines-tools", null,
            h("button.small", { text: "Export CSV", disabled: !view.lang, title: "Every line and the interface's words, with context and notes, for a translator", onclick: () => download(NL.toCsv(NL.rows(p, A().files, view.lang)), p.game.id + "-" + view.lang + ".csv", "text/csv") }),
            h("button.small", { text: "Export XLIFF", disabled: !view.lang, onclick: () => download(NL.toXliff(p, NL.rows(p, A().files, view.lang), view.lang), p.game.id + "-" + view.lang + ".xlf", "application/xliff+xml") }),
            h("button.small", { text: "Import translation…", disabled: !view.lang, onclick: () => pick(".csv,.xlf,.xliff,.xml", false, async (files) => {
                const f = files[0];
                const body = await f.text();
                const rows = /\.csv$/i.test(f.name) ? NL.parseCsv(body) : NL.parseXliff(body);
                try {
                    const res = NL.take(p, A().files, view.lang, rows);
                    saveTable(view.lang, res.table);
                    A().toast(res.result.taken + " translations taken" + (res.result.stale ? ", " + res.result.stale + " made for an older source (out of date)" : "") +
                        (res.result.unknown.length ? "; not lines of this game: " + res.result.unknown.slice(0, 5).join(", ") : "") + ".", 7000);
                    rerender();
                } catch (e) { A().toast(e.message, 7000); }
            }) }),
            r.on ? h("button.small", { text: "Import recordings…", disabled: !view.rec, title: "Recordings named by their line's id (l12.ogg, l12.wav), for the language chosen under Recordings", onclick: () => pick(".ogg,.wav", true, async (files) => {
                const targets = NL.recordingTargets(p, view.rec, [...files].map((f) => f.name));
                let n = 0;
                const unknown = [];
                for (let i = 0; i < files.length; i++) {
                    const to = targets[i][1];
                    if (!to) { unknown.push(files[i].name); continue; }
                    A().setFile(to, new Uint8Array(await files[i].arrayBuffer()));
                    n++;
                }
                A().toast(n + " recording(s) added to " + (r.folder || "voices") + "/" + view.rec + "/." + (unknown.length ? " Not named by a line's id: " + unknown.slice(0, 6).join(", ") : ""), 7000);
                rerender();
            }) }) : null,
            h("button.small", { text: "Voice-actor scripts…", title: "A printable script for each character, in story order", onclick: () => actorScripts(p, speakers) }),
            h("button.small", { text: "Play in this language", disabled: !view.lang, title: "Play the game in the language chosen under Translation, whatever the player's choice", onclick: () => {
                NL.playIn = view.lang;
                try { A().play(); } finally { NL.playIn = null; }
            } }));

        const list = h("div.lines-list");
        el.append(h("div.card", null, h("h3", { text: "Lines (" + lines.length + ")" }), toolbar, actions, list));
        if (view.show === "texts") list.append(interfaceWords(t));
        else list.append(lineRows(p, lines, t, rerender));
        return { el };
    }

    function pick(accept, multiple, then) {
        const input = h("input", { type: "file", accept, multiple });
        input.addEventListener("change", () => { if (input.files.length) then(input.files); });
        input.click();
    }

    function lineRows(p, lines, t, rerender) {
        const g = p.languages, r = g.recordings;
        const find = view.find.trim().toLowerCase();
        const shown = lines.filter((l) => {
            if (view.speaker && l.speaker !== view.speaker) return false;
            if (find && !(l.text.toLowerCase().includes(find) || l.lid.toLowerCase() === find || l.context.toLowerCase().includes(find) ||
                (t && NL.entryText(t.lines[l.lid]).toLowerCase().includes(find)))) return false;
            if (view.show === "missing" || view.show === "stale") return t && NL.status(l, t) === view.show;
            if (view.show === "norec" || view.show === "wrong") {
                if (!r.on || !view.rec || !l.speaker) return false;
                const rec = NL.recording(p, A().files, view.rec, l);
                return view.show === "norec" ? !rec : rec && rec.status === "wrong";
            }
            return true;
        });
        const tb = h("table.list-table.lines-table");
        tb.append(h("tr", null, ...["Id", "Speaker", "Where", "Line", t ? NL.name(g.list.find((x) => x.id === view.lang)) : null, r.on ? "Recording" : null].filter((x) => x != null).map((x) => h("th", { text: x }))));
        for (const l of shown.slice(0, view.limit)) {
            const where = h("a.lines-where", { href: "#", text: l.context, title: "Open it", onclick: (e) => { e.preventDefault(); if (l.where) A().open(Object.assign({}, l.where)); } });
            const row = h("tr", null,
                h("td.mono", { text: l.lid }),
                h("td", { text: l.speaker }),
                h("td", null, where, l.scene ? h("div.hint", { text: "scene " + l.scene }) : null),
                h("td.lines-source", { text: l.text }));
            if (t) {
                const st = NL.status(l, t);
                const e = t.lines[l.lid];
                const area = h("textarea", { rows: 1, value: NL.entryText(e), placeholder: l.text });
                const chip = h("span.ln-chip.ln-" + st, { text: NL.STATUS_WORDS[st] });
                area.addEventListener("change", () => {
                    const tt = tableOf(view.lang);
                    NL.translate(tt, l, area.value);
                    saveTable(view.lang, tt);
                    const now = NL.status(l, tt);
                    chip.className = "ln-chip ln-" + now;
                    chip.textContent = NL.STATUS_WORDS[now];
                });
                const cell = h("td.lines-target", null, area, h("div.row", null, chip,
                    st === "stale" && e && e.source ? h("span.hint", { text: "made for: " + e.source }) : null,
                    h("input.lines-note", { type: "text", placeholder: "note for translators", value: (e && e.note) || "", onchange: (ev) => {
                        const tt = tableOf(view.lang);
                        const x = tt.lines[l.lid] && typeof tt.lines[l.lid] === "object" ? tt.lines[l.lid] : (tt.lines[l.lid] = {});
                        if (ev.target.value) x.note = ev.target.value; else delete x.note;
                        if (!Object.keys(x).length) delete tt.lines[l.lid];
                        saveTable(view.lang, tt);
                    } })));
                row.append(cell);
            }
            if (r.on) row.append(h("td.lines-rec", null, recordingCell(p, l, rerender)));
            tb.append(row);
        }
        const more = shown.length > view.limit ? h("button.small", { text: "Show " + Math.min(150, shown.length - view.limit) + " more", onclick: () => { view.limit += 150; rerender(); } }) : null;
        return h("div", null, h("p.hint", { text: shown.length + " shown." }), tb, more);
    }

    function recordingCell(p, l, rerender) {
        if (!l.speaker || !view.rec) return h("span.hint", { text: l.speaker ? "" : "not spoken" });
        const rec = NL.recording(p, A().files, view.rec, l);
        const st = rec ? rec.status : "missing";
        const chip = h("span.ln-chip.ln-" + (st === "present" ? "done" : st === "wrong" ? "wrong" : "missing"),
            { text: NL.REC_WORDS[st] + (rec && rec.ms != null ? " · " + (rec.ms / 1000).toFixed(1) + " s" : "") });
        const to = rec ? rec.path : NL.recordingPaths(p, view.rec, l).slice(-1)[0];
        const recBtn = h("button.small", { text: "Record", title: "Record from the microphone into " + to.replace(/\.ogg$/i, ".wav") });
        recBtn.addEventListener("click", () => {
            if (rec && /\.ogg$/i.test(rec.path) && !recorder.on) return A().toast(rec.path + " is an Ogg file: remove it from the folder to record this line anew.", 6000);
            record(to.replace(/\.ogg$/i, ".wav"), recBtn, rerender);
        });
        const cues = l.text.includes("|") ? cueField(p, l) : null;
        return h("div", null, h("div.row", null, chip, rec ? h("button.small", { text: "Play", onclick: () => play(rec.path) }) : null, recBtn), cues);
    }

    // The cue times of a line's recording in the recordings' language (ms after its start, one for each cue mark).
    function cueField(p, l) {
        const t = tableOf(view.rec);
        const e = t.lines[l.lid];
        const f = h("input.lines-cues", { type: "text", placeholder: "cue times, ms: 1200, 2600", value: e && Array.isArray(e.cues) ? e.cues.join(", ") : "", title: "Where each part after a cue mark begins in the recording" });
        f.addEventListener("change", () => {
            const tt = tableOf(view.rec);
            const x = tt.lines[l.lid] && typeof tt.lines[l.lid] === "object" ? tt.lines[l.lid] : (tt.lines[l.lid] = {});
            const ms = f.value.split(/[ ,;]+/).map(Number).filter((n) => Number.isFinite(n) && n >= 0);
            if (ms.length) x.cues = ms; else delete x.cues;
            if (!Object.keys(x).length) delete tt.lines[l.lid];
            saveTable(view.rec, tt);
        });
        return f;
    }

    function interfaceWords(t) {
        if (!t) return h("p.hint", { text: "Add a language to translate the interface's words." });
        const tb = h("table.list-table.lines-table");
        tb.append(h("tr", null, ...["Word", "The engine's", "Translation"].map((x) => h("th", { text: x }))));
        for (const k of Object.keys(TEXTS).sort()) {
            if (/^icon:/.test(TEXTS[k])) continue;
            const f = h("input", { type: "text", value: t.texts[k] || "", placeholder: TEXTS[k] });
            f.addEventListener("change", () => {
                const tt = tableOf(view.lang);
                if (f.value) tt.texts[k] = f.value; else delete tt.texts[k];
                saveTable(view.lang, tt);
            });
            tb.append(h("tr", null, h("td.mono", { text: k }), h("td", { text: TEXTS[k] }), h("td", null, f)));
        }
        return h("div", null, h("p.hint", { text: "The words of NEO's own interface: the menu, the options, the journal, saving and loading. The manifest's texts reword them for the first language." }), tb);
    }

    function pictures(lang) {
        const t = tableOf(lang.id);
        const pairs = Object.entries(t.pictures).map(([from, to]) => ({ from, to }));
        const box = h("div.card.nested");
        const save = () => {
            const tt = tableOf(lang.id);
            tt.pictures = {};
            for (const x of pairs) if (x.from && x.to) tt.pictures[x.from] = x.to;
            saveTable(lang.id, tt);
        };
        const render = () => {
            box.textContent = "";
            box.append(h("h3", { text: "Pictures in " + NL.name(lang) }),
                h("p.hint", { text: "Each picture shown in place of another while the game is in " + NL.name(lang) + ". Without one here, languages/" + lang.id + "/PICTURE is taken where the project has it." }),
                root.NeoForms.table(pairs, [{ key: "from", label: "Picture", opts: { list: "dl-pictures" } }, { key: "to", label: "Shown instead", opts: { list: "dl-pictures" } }],
                    () => ({ from: "", to: "" }), { addLabel: "+ picture", onChange: save }),
                h("div.row", null, h("button.small", { text: "Back", onclick: () => A().open({ kind: "lines" }) })));
        };
        render();
        const w = document.getElementById("work");
        w.textContent = "";
        w.append(box);
    }

    function actorScripts(p, speakers) {
        const langs = p.languages.list.map((x) => x.id);
        const lang = langs.length > 1 ? (prompt("The script in which language? (" + langs.join(", ") + ")", view.lang || langs[0]) || "").trim() : langs[0];
        if (!lang) return;
        if (!langs.includes(lang)) return A().toast(lang + " is not one of the languages.");
        const who = speakers.length > 1 ? (prompt("For which character? (" + speakers.join(", ") + "; blank: everyone)", view.speaker || "") || "").trim() : "";
        const html = NL.actorScript(p, A().files, lang, who);
        const w = window.open("", "_blank");
        if (w) { w.document.write(html); w.document.close(); }
        else download(html, p.game.id + "-voice-script-" + lang + (who ? "-" + who : "") + ".html", "text/html");
    }

    root.NeoPanels.lines = pagePanel;
    root.NeoScriptPage = { view };
})(typeof self !== "undefined" ? self : globalThis);
