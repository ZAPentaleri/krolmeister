// Part of the Krolmeister Project (2019-2026).
// Babble voices in the editor: the six stock timbres as starting presets with every setting a custom timbre may
// change (the same numbers as the engine's, src/neo/babble.cpp), their checks, the voice's fields (a character's and
// the player's), and Play: the line made by the engine's own babble and played here.
//
// Where Play's sound comes from, first that answers:
//   1. the authoring link, when a game plays in the authoring player (the link's command "voice");
//   2. the quiet player: the same authoring player page, held in a hidden frame of this page with no game open, asked
//      { type: "krol-voice", id, ask } and answering { type: "krol-voice-reply", id, reply } (it says
//      { type: "krol-voice-ready" } once it can);
//   3. where neither answers (no player page reachable), a rough preview made in the browser, labeled as such.
(function (root) {
    "use strict";
    const F = root.NeoFormat || (typeof require !== "undefined" ? require("./format.js") : null);

    const V = {};
    // The settings every stock timbre shares, then each one's own.
    V.COMMON = { breath: 0, attack_ms: 6, fade_ms: 25, vowel_ms: 66, consonant_ms: 46, burst_ms: 12, burst_noise: 0.35, burst_tone: 0.5, consonant_level: 1 };
    V.PRESETS = {
        soft: { harmonics: [1, 0.25], tone: 0.85 },
        reed: { harmonics: [1, 0, 1 / 3, 0, 1 / 5, 0, 1 / 7], tone: 0.8 },
        buzz: { harmonics: [1, 1 / 2, 1 / 3, 1 / 4, 1 / 5, 1 / 6], tone: 0.6 },
        bright: { harmonics: [1, 0.5, 0.33, 0.25], tone: 0.6 },
        breathy: { harmonics: [1], tone: 0.7, breath: 0.3 },
        hollow: { harmonics: [1, 0, 0.4], tone: 0.8 },
    };
    V.HARMONICS = 16;
    // Each setting: its key in the package, label, range (kept within it by the engine), step, the group it is shown
    // in, and what it does.
    V.FIELDS = [
        { key: "tone", label: "Loudness of the tone", min: 0, max: 4, step: 0.05, group: "mix", help: "The harmonics' sum is scaled by this." },
        { key: "breath", label: "Breath", min: 0, max: 1, step: 0.05, group: "mix", help: "Noise mixed into every letter: 0 is clean, 1 all breath." },
        { key: "attack_ms", label: "Attack (ms)", min: 0, max: 200, step: 1, group: "blip", help: "How long each letter takes to rise." },
        { key: "fade_ms", label: "Fade (ms)", min: 0, max: 200, step: 1, group: "blip", help: "How long each letter takes to fall away at its end." },
        { key: "vowel_ms", label: "Vowel length (ms)", min: 10, max: 400, step: 1, group: "letters", help: "A vowel's length at speed 1." },
        { key: "consonant_ms", label: "Consonant length (ms)", min: 10, max: 400, step: 1, group: "letters", help: "A consonant's (or digit's) length at speed 1." },
        { key: "consonant_level", label: "Consonant loudness", min: 0, max: 2, step: 0.05, group: "letters", help: "A consonant's loudness beside a vowel's." },
        { key: "burst_ms", label: "Hard consonant burst (ms)", min: 0, max: 100, step: 1, group: "letters", help: "Noise at the start of k, t, p, s, c, x, z and q." },
        { key: "burst_noise", label: "Burst loudness", min: 0, max: 1, step: 0.05, group: "letters", help: "How loud that noise is." },
        { key: "burst_tone", label: "Tone under the burst", min: 0, max: 1, step: 0.05, group: "letters", help: "How much of the letter's tone is kept under the noise." },
    ];
    V.SAMPLE = "Hello there. Is this the voice you wanted?";

    // A stock timbre's every setting (soft for a name that is none).
    V.preset = function (name) {
        const p = V.PRESETS[name] || V.PRESETS.soft;
        return Object.assign({ harmonics: p.harmonics.slice(), tone: p.tone }, V.COMMON, p, { harmonics: p.harmonics.slice() });
    };
    // A voice's timbre as heard: its preset, with its custom settings over it.
    V.settings = function (voice) {
        const out = V.preset(voice && voice.timbre);
        const c = F && F.timbreCustom ? F.timbreCustom(voice && voice.custom) : null;
        if (c) for (const [k, v] of Object.entries(c)) out[k] = k === "harmonics" ? v.slice(0, V.HARMONICS) : v;
        return out;
    };
    // A custom timbre's settings the engine keeps within their ranges: [{key, value, min, max}].
    V.outOfRange = function (custom) {
        const c = F.timbreCustom(custom);
        const out = [];
        if (!c) return out;
        for (const f of V.FIELDS) if (c[f.key] != null && (c[f.key] < f.min || c[f.key] > f.max)) out.push({ key: f.key, value: c[f.key], min: f.min, max: f.max });
        for (const [i, x] of (c.harmonics || []).entries()) if (x < 0 || x > 4) out.push({ key: "harmonic " + (i + 1), value: x, min: 0, max: 4 });
        if (c.harmonics && c.harmonics.length > V.HARMONICS) out.push({ key: "harmonics", value: c.harmonics.length, min: 1, max: V.HARMONICS });
        return out;
    };
    // The engine's request for a line in a voice (the link's "voice" command and the quiet player's ask alike).
    V.ask = function (voice, who, filter, line) {
        const v = Object.assign({}, voice);
        const custom = F.timbreCustom(v.custom);
        delete v.custom;
        if (custom) v.custom = custom;
        for (const k of ["pitch", "speed", "variation", "volume"]) if (v[k] === "" || v[k] == null || !isFinite(Number(v[k]))) delete v[k]; else v[k] = Number(v[k]);
        // (What the game takes for a setting left empty: the runtime's R.voice_args.)
        const defaults = { pitch: (who || "player") === "player" ? 230 : 170, speed: 1, timbre: "soft", variation: 0.3, volume: 90 };
        for (const [k, d] of Object.entries(defaults)) if (v[k] == null || v[k] === "") v[k] = d;
        return { text: String(line || "").trim() || V.SAMPLE, who: who || "player", voice: v, filter: filter || "" };
    };

    if (F && F.extend) {
        F.extend({
            validate(p, files, add) {
                const look = (v, whose, where) => {
                    if (!v || v.on === false) return;
                    if (v.custom && !V.PRESETS[v.timbre || "soft"]) add("warning", whose + "'s custom timbre starts from '" + v.timbre + "', which is not a timbre: soft is used.", where);
                    for (const o of V.outOfRange(v.custom)) add("warning", whose + "'s custom timbre: " + o.key + " is " + o.value + ", outside " + o.min + " to " + o.max + "; the engine keeps it within.", where);
                };
                look(p.game.player.voice, "The player", { kind: "game" });
                for (const c of p.characters) look(c.voice, "Character " + c.id, { kind: "character", id: c.id });
            },
        });
    }

    // ── Play: the engine's sound ───────────────────────────────────────────────
    let audio = null;
    const context = () => (audio = audio || new (root.AudioContext || root.webkitAudioContext)());
    function bytesOf(b64) {
        const bin = root.atob(b64);
        const out = new Uint8Array(bin.length);
        for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
        return out;
    }
    async function playWave(b64, volume) {
        const ctx = context();
        const buffer = await ctx.decodeAudioData(bytesOf(b64).buffer);
        const src = ctx.createBufferSource(), gain = ctx.createGain();
        gain.gain.value = Math.max(0, Math.min(100, Number(volume) || 90)) / 100;
        src.buffer = buffer;
        src.connect(gain); gain.connect(ctx.destination);
        src.start();
    }

    // The quiet player: the authoring player page in a hidden frame, asked for voices with no game open.
    let frame = null, frameReady = null, readyNow = null, next = 1;
    const waiting = new Map();
    function quietPlayer() {
        if (frameReady) return frameReady;
        frameReady = new Promise((resolve, reject) => {
            let url;
            try { url = new URL(root.NeoPlay.playerUrl(), root.location.href); } catch (e) { reject(new Error("the player page's address cannot be read")); return; }
            url.searchParams.set("voice", "1");
            frame = document.createElement("iframe");
            frame.hidden = true;
            frame.title = "The engine's voice";
            frame.setAttribute("aria-hidden", "true");
            frame.src = url.href;
            const timer = setTimeout(() => reject(new Error("the player page did not answer")), 8000);
            readyNow = () => { clearTimeout(timer); resolve(frame.contentWindow); };
            document.body.append(frame);
        });
        frameReady.catch(() => { if (frame) frame.remove(); frame = null; frameReady = null; readyNow = null; });
        return frameReady;
    }
    if (typeof root.addEventListener === "function") {
        root.addEventListener("message", (e) => {
            const m = e.data;
            if (!m || typeof m.type !== "string" || !frame || e.source !== frame.contentWindow) return;
            if (m.type === "krol-voice-ready" && readyNow) readyNow();
            else if (m.type === "krol-voice-reply" && waiting.has(m.id)) { waiting.get(m.id)(m.reply); waiting.delete(m.id); }
        });
    }
    async function fromQuietPlayer(ask) {
        const w = await quietPlayer();
        const id = next++;
        return new Promise((resolve, reject) => {
            const timer = setTimeout(() => { waiting.delete(id); reject(new Error("the player page did not answer")); }, 8000);
            waiting.set(id, (reply) => { clearTimeout(timer); resolve(reply); });
            w.postMessage({ type: "krol-voice", id, ask: Object.assign({ text: ask.text, filter: ask.filter }, ask.voice) }, "*");
        });
    }

    // The engine's sound for a line in a voice: { wav, ms, volume, source } (source: "link" or "quiet"); null when no
    // engine answers.
    V.render = async function (ask) {
        const link = root.NeoAuthorLink;
        if (link && link.connected()) {
            const r = await link.ask(Object.assign({ cmd: "voice" }, ask));
            if (r && r.ok && r.wav) return { wav: r.wav, ms: r.ms, volume: r.volume != null ? r.volume : ask.voice.volume, source: "link" };
        }
        try {
            const r = await fromQuietPlayer(ask);
            if (r && r.ok && r.wav) return { wav: r.wav, ms: r.ms, volume: ask.voice.volume, source: "quiet" };
        } catch (e) { /* the rough preview below */ }
        return null;
    };

    V.SOURCES = { link: "the engine (the game playing)", quiet: "the engine (the authoring player, unseen)", rough: "a rough preview made in the browser: no player page answered" };
    // Plays a line in a voice; gives where the sound came from (a key of V.SOURCES), or "" for a voice that is off.
    V.play = async function (voice, who, filter, line) {
        if (!voice || voice.on === false) return "";
        const ask = V.ask(voice, who, filter, line);
        const made = await V.render(ask);
        if (made) { await playWave(made.wav, made.volume); return made.source; }
        rough(voice, filter, ask.text);
        return "rough";
    };

    // The rough preview: a blip for each letter, pitched by the letter; only where no engine answers.
    function rough(voice, filter, text) {
        const ctx = context();
        const t0 = ctx.currentTime + 0.05;
        const per = 1 / (18 * (Number(voice.speed) || 1));
        const out = ctx.createGain();
        out.gain.value = (Number(voice.volume) || 90) / 100 * 0.25;
        let node = out;
        if (filter) {
            const f = ctx.createBiquadFilter();
            f.type = filter === "muffled" ? "lowpass" : "bandpass";
            f.frequency.value = filter === "muffled" ? 600 : filter === "radio" ? 1800 : 1400;
            f.Q.value = filter === "muffled" ? 0.7 : 1.4;
            out.connect(f); node = f;
        }
        node.connect(ctx.destination);
        const wave = { soft: "sine", reed: "triangle", buzz: "sawtooth", bright: "square", breathy: "sine", hollow: "triangle" }[voice.timbre] || "sine";
        let t = t0;
        for (let i = 0; i < text.length; i++) {
            const ch = text[i];
            if (ch === " ") { t += per * 0.6; continue; }
            if (".!?,;:".includes(ch)) { t += per * 3; continue; }
            const step = ((ch.toLowerCase().charCodeAt(0) * 7) % 13 - 6) / 12 * (Number(voice.variation) || 0.3) * 2;
            const rise = i > text.length - 4 && text.trim().endsWith("?") ? 0.3 : 0;
            const o = ctx.createOscillator(), g = ctx.createGain();
            o.type = wave;
            o.frequency.value = (Number(voice.pitch) || 200) * Math.pow(2, step + rise);
            g.gain.setValueAtTime(0, t); g.gain.linearRampToValueAtTime(1, t + per * 0.15); g.gain.linearRampToValueAtTime(0, t + per * 0.9);
            o.connect(g); g.connect(out);
            o.start(t); o.stop(t + per);
            t += per;
        }
    }

    // ── the fields ─────────────────────────────────────────────────────────────
    // A voice's fields: on, pitch, speed, timbre, variation, volume; a custom timbre (its preset's settings to change,
    // shown when on); and Play with a line. opts: { who, filter() (the speaker's filter now) }.
    V.fields = function (voice, opts) {
        const { h, text, choice, check } = root.NeoForms;
        const changed = () => root.NeoApp.changed();
        opts = opts || {};
        const box = h("div.voice-fields");
        const custom = h("div.voice-custom");
        const status = h("span.hint", { role: "status" });
        const showDigits = (x) => String(Math.round(Number(x) * 1000) / 1000);
        const timbreChoice = choice(voice, "timbre", F.TIMBRES);
        timbreChoice.addEventListener("change", () => {
            if (!voice.custom) return;
            if (confirm("Start the custom timbre again from " + voice.timbre + "? Its settings are replaced by that preset's.")) { voice.custom = V.preset(voice.timbre); changed(); }
            drawCustom();
        });
        const useCustom = h("input", { type: "checkbox", checked: !!voice.custom, id: "voice-custom-" + (opts.who || "player") });
        useCustom.addEventListener("change", () => {
            if (useCustom.checked) voice.custom = V.settings(voice);
            else delete voice.custom;
            changed();
            drawCustom();
        });
        function numberField(obj, key, f, onSet) {
            const el = h("input", { type: "number", step: String(f.step), min: String(f.min), max: String(f.max), title: f.help, "aria-label": f.label, style: "width:84px;flex:0 0 84px" });
            el.value = obj[key] == null ? "" : showDigits(obj[key]);
            el.addEventListener("input", () => {
                if (el.value === "") return;
                const n = Number(el.value);
                if (!isFinite(n)) return;
                if (onSet) onSet(n); else obj[key] = n;
                el.classList.toggle("bad", n < f.min || n > f.max);
                changed();
            });
            el.classList.toggle("bad", Number(obj[key]) < f.min || Number(obj[key]) > f.max);
            return el;
        }
        function drawCustom() {
            custom.textContent = "";
            custom.hidden = !voice.custom;
            if (!voice.custom) return;
            const c = voice.custom;
            if (!Array.isArray(c.harmonics)) c.harmonics = V.preset(voice.timbre).harmonics;
            const mix = h("div.row.voice-harmonics", { role: "group", "aria-label": "Harmonic mix" });
            const shown = Math.min(V.HARMONICS, Math.max(8, c.harmonics.length));
            for (let i = 0; i < shown; i++) {
                const f = { key: "h" + (i + 1), label: "Harmonic " + (i + 1), min: 0, max: 4, step: 0.05, help: "Harmonic " + (i + 1) + "'s loudness (" + (i === 0 ? "the voice's own pitch" : (i + 1) + " times it") + ")" };
                mix.append(h("label.voice-harmonic", null, h("span.hint", { text: String(i + 1) }), numberField(c.harmonics, i, f, (n) => {
                    while (c.harmonics.length <= i) c.harmonics.push(0);
                    c.harmonics[i] = n;
                    while (c.harmonics.length > 1 && !c.harmonics[c.harmonics.length - 1]) c.harmonics.pop();
                })));
            }
            const groups = [["mix", "Harmonic mix and breath"], ["blip", "Each letter's attack and fade"], ["letters", "Vowels and consonants"]];
            for (const [g, title] of groups) {
                custom.append(h("h4.voice-group", { text: title }));
                if (g === "mix") custom.append(mix);
                const row = h("div.voice-settings");
                for (const f of V.FIELDS.filter((x) => x.group === g)) {
                    if (c[f.key] == null) c[f.key] = V.preset(voice.timbre)[f.key];
                    row.append(h("label.voice-setting", { title: f.help }, h("span", { text: f.label }), numberField(c, f.key, f)));
                }
                custom.append(row);
            }
            custom.append(h("div.row", null, h("button.small", { text: "Reset to " + (voice.timbre || "soft"), title: "Every setting back to the preset's",
                onclick: () => { voice.custom = V.preset(voice.timbre); changed(); drawCustom(); } })));
        }
        const line = h("input", { type: "text", placeholder: "a line to play (else a sample line)", "aria-label": "A line to play" });
        const play = h("button.small", { text: "Play", title: "The line in this voice, made by the engine",
            onclick: async () => {
                play.disabled = true;
                status.textContent = "Making the voice…";
                try {
                    const source = await V.play(voice, opts.who || "player", opts.filter ? opts.filter() : "", line.value);
                    status.textContent = source ? "Heard from " + V.SOURCES[source] + "." : "This voice is off.";
                } catch (e) {
                    status.textContent = "The voice could not be played: " + (e && e.message ? e.message : e);
                } finally { play.disabled = false; }
            } });
        box.append(
            h("div.row", null, check(voice, "on", "on"),
                "pitch", text(voice, "pitch", { number: true, width: "70px" }), "speed", text(voice, "speed", { number: true, width: "60px" }),
                timbreChoice, "variation", text(voice, "variation", { number: true, width: "60px" }),
                "volume", text(voice, "volume", { number: true, width: "60px" })),
            h("div.row", null, useCustom, h("label", { for: useCustom.id, text: "Custom timbre: the preset's settings changed for this voice" })),
            custom,
            h("div.row", null, line, play),
            status);
        drawCustom();
        return box;
    };

    root.NeoVoice = V;
    if (typeof module !== "undefined" && module.exports) module.exports = V;
})(typeof self !== "undefined" ? self : globalThis);
