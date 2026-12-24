// Part of the Krolmeister Project (2019-2026).
// The page's worker: the engine runs here, off the page's own thread. It is given the player's package file,
// which it reads in place (the file is mounted, not copied); it keeps saved games in the browser's own storage
// for this page; and each frame it sends the page the picture and the sound that go with it.
//
// A game's saved games are the files of one folder. When the page keeps them in a file of the player's, it
// sends their contents with "open" (they then replace what the browser held), and the worker sends them back
// whenever they have changed ("saves"), for the page to write to that file.
//
// From the page:  {type: "open", file, saves, bonus, textLook, hidden, awardPictures, setupDrift, libraryOriginal,
//                 clearKept}   {type: "pointer", x, y, down, right}   {type: "key", code, down, character}
//                 {type: "type", text}   {type: "pause", on}   {type: "close"}   {type: "wheel", units}
//                 {type: "clipboard", text}   {type: "view", width, height}   (the picture's size on the page in
//                 the screen's own pixels, for native-resolution text)
//                 {type: "leave"}   {type: "active", on}   {type: "box-ok"}   {type: "clear-answer", yes}
//                 (clearKept: Clear saved state, DD-035: before the game opens, "clear-ask" says what takes it back
//                 to where it was last left, and "clear-answer" removes it, or not, and opens the game)
//                 (saves: null, or {name: ArrayBuffer} for each file of the game's saves; hidden: {debugOutput,
//                 testingMode, sidecar, clockFormat})
// To the page:    {type: "ready"}   {type: "opened", width, height, soundLibrary}   {type: "failed", why}
//                 {type: "frame", width, height, picture, sound, rate, typing, hold, native}   {type: "log", text}
//                 (native: null, or, with native-resolution text, {width, height, patches}: the picture is then the
//                 screen without its letters, to be shown at width by height, and each patch {left, top, width,
//                 height, pixels} its letters at that size, laid over it)
//                 {type: "saves", files}   {type: "quit", message}   {type: "copied", text}   {type: "link", url}
//                 {type: "box", mark, caption, text}   (a game's message box over the game, with DebugOutput on:
//                 "box-ok" closes it)
//                 {type: "award-picture", name, bytes}   (an award's picture, for the page to offer as a download)
//                 {type: "clear-ask", kind, name}   (see LuaGame::KeptState: kind "" when nothing takes the game back)
// authoring:begin
// In the authoring build the NEO editor opens (KROL_AUTHORING), also:
//   from the page  {type: "author", json}   a command of the editor's authoring link
//   to the page    {type: "author", reply}  its answer (JSON text), and the reports of each frame the same way once the
//                  editor has said hello (docs/spec/neo-package-format.md, "The authoring link")
//   from the page  {type: "voice", id, json}  a line of babble the editor asks to hear, with or without a game open
//   to the page    {type: "voice", id, reply} the engine's answer (JSON text: { ok, wav, ms })
// authoring:end
"use strict";

const RATE = 22050;        // of the sound sent, a second
const FRAME = 33;          // thousandths of a second between frames
let api = null;            // the engine's functions, once it has loaded
let timer = null;
let paused = false;
let boxUp = false;  // (a program's box is up on the page: no frame until its OK)
let quiet = false;  // (the sound only paused: the game goes on unheard)
let last = 0;
let owed = 0;              // sound frames owed (the part of a frame carried over)
let sinceSave = 0;
let folder = null;         // the open game's folder of saved games
let opening = null;        // an "open" waiting for the player's answer to Clear saved state or to unrecognized content
let sent = "";             // a fingerprint of the saved games last sent to the page
let view = null;           // the picture's size on the page, {width, height}, in the screen's own pixels
// authoring:begin
// The authoring link: the engine's function for it, whether the editor has said hello to the game open, and when the
// state was last sent with a frame's reports (four times a second).
let authoring = null;
let authorOn = false;
let authorStateAt = 0;
function authorCall(json) {
    const reply = authoring ? authoring(json) : '{"ok":false,"error":"this player has no authoring link"}';
    try {
        const parsed = JSON.parse(reply);
        if (parsed.ok && /"cmd"\s*:\s*"hello"/.test(json)) authorOn = true;
        if (/"cmd"\s*:\s*"bye"/.test(json)) authorOn = false;
    } catch (e) { /* passed on as it is */ }
    postMessage({ type: "author", reply });
}
let babbleCall = null;
function voiceCall(m) {
    const reply = babbleCall ? babbleCall(m.json) : '{"ok":false,"error":"this player cannot make voices"}';
    postMessage({ type: "voice", id: m.id, reply });
}
function authorFrame() {
    if (!authorOn) return;
    const now = performance.now();
    const withState = now - authorStateAt >= 250;
    if (withState) authorStateAt = now;
    const reply = authoring(withState ? '{"cmd":"poll","state":true}' : '{"cmd":"poll"}');
    if (withState || reply.indexOf('"events":[]') < 0) postMessage({ type: "author", reply });
}
// authoring:end

// The web site's player (make_site_player.py puts KROL_FETCH before this script: {wasm, fonts}) fetches the engine's
// WebAssembly from its compressed copy, and the typefaces it lists only as the first game opens.

// A file of the player's, from its gzip copy (NAME.gz) where the browser can unpack one, else as it is.
async function fetchPacked(name, type) {
    if (typeof DecompressionStream !== "undefined") {
        try {
            const packed = await fetch(name + ".gz");
            if (packed.ok) {
                const bytes = await new Response(packed.body.pipeThrough(new DecompressionStream("gzip"))).arrayBuffer();
                return new Response(bytes, { headers: { "Content-Type": type } });
            }
        } catch (e) { /* the file as it is, below */ }
    }
    const plain = await fetch(name);
    if (!plain.ok) throw new Error(name + " could not be fetched");
    return plain;
}

let fontsFetched = null;  // the typefaces' fetch, once begun
function fetchFonts() {
    if (typeof KROL_FETCH === "undefined" || !KROL_FETCH.fonts) return Promise.resolve();
    if (!fontsFetched) {
        fontsFetched = Promise.all(KROL_FETCH.fonts.map(async (path) => {
            const bytes = new Uint8Array(await (await fetchPacked("fonts/" + path, "font/ttf")).arrayBuffer());
            const parts = ("/fonts/" + path).split("/").slice(1, -1);
            let at = "";
            for (const part of parts) {
                at += "/" + part;
                try { Module.FS.mkdir(at); } catch (e) { /* there already */ }
            }
            Module.FS.writeFile("/fonts/" + path, bytes);
        })).catch((e) => postMessage({ type: "log", text: "the typefaces could not all be fetched: " + e.message }));
    }
    return fontsFetched;
}

var Module = {
    instantiateWasm: typeof KROL_FETCH === "undefined" ? undefined : (imports, done) => {
        fetchPacked(KROL_FETCH.wasm, "application/wasm")
            .then((response) => response.arrayBuffer())
            .then((bytes) => WebAssembly.instantiate(bytes, imports))
            .then((made) => done(made.instance, made.module))
            .catch((e) => postMessage({ type: "log", text: "the engine could not be loaded: " + e.message }));
        return {};
    },
    // (In the one-file build the typefaces come inside the worker, as KROL_FONTS, and are written where the
    // engine looks for them before it starts.)
    preRun: [() => {
        if (typeof KROL_FONTS === "undefined") return;
        for (const [path, text] of Object.entries(KROL_FONTS)) {
            const parts = ("/fonts/" + path).split("/").slice(1, -1);
            let at = "";
            for (const part of parts) {
                at += "/" + part;
                try { Module.FS.mkdir(at); } catch (e) { /* there already */ }
            }
            const bytes = Uint8Array.from(atob(text), (c) => c.charCodeAt(0));
            Module.FS.writeFile("/fonts/" + path, bytes);
        }
    }],
    print: (text) => postMessage({ type: "log", text }),
    printErr: (text) => postMessage({ type: "log", text }),
    onRuntimeInitialized: () => {
        // authoring:begin
        authoring = Module.cwrap("krolweb_author", "string", ["string"]);
        babbleCall = Module.cwrap("krolweb_babble", "string", ["string"]);
        // authoring:end
        api = {
            open: Module.cwrap("krolweb_open", "number", ["string", "string", "string"]),
            openAnyway: Module.cwrap("krolweb_open_anyway", null, ["string"]),
            bonus: Module.cwrap("krolweb_bonus", null, ["number"]),
            textLook: Module.cwrap("krolweb_text_look", null, ["number"]),
            native: Module.cwrap("krolweb_native", "number", ["number", "number"]),
            nativeBase: Module.cwrap("krolweb_native_base", "number", []),
            nativePatch: Module.cwrap("krolweb_native_patch", "number", ["number"]),
            said: Module.cwrap("krolweb_said", "string", []),
            tick: Module.cwrap("krolweb_tick", null, ["number"]),
            pointer: Module.cwrap("krolweb_pointer", null, ["number", "number", "number", "number"]),
            key: Module.cwrap("krolweb_key", null, ["number", "number", "number"]),
            type: Module.cwrap("krolweb_type", null, ["string"]),
            screen: Module.cwrap("krolweb_screen", "number", []),
            width: Module.cwrap("krolweb_width", "number", []),
            height: Module.cwrap("krolweb_height", "number", []),
            sound: Module.cwrap("krolweb_sound", "number", ["number", "number"]),
            quitAsked: Module.cwrap("krolweb_quit_asked", "number", []),
            wantsTyping: Module.cwrap("krolweb_wants_typing", "number", []),
            close: Module.cwrap("krolweb_close", null, []),
            keep: Module.cwrap("krolweb_keep", null, []),
            wheel: Module.cwrap("krolweb_wheel", null, ["number"]),
            clipboard: Module.cwrap("krolweb_clipboard", null, ["string"]),
            copied: Module.cwrap("krolweb_copied", "string", []),
            hidden: Module.cwrap("krolweb_hidden", null, ["number", "number", "number"]),
            clock: Module.cwrap("krolweb_clock", null, ["number"]),
            pointerLeft: Module.cwrap("krolweb_pointer_left", null, []),
            windowActive: Module.cwrap("krolweb_window_active", null, ["number"]),
            hold: Module.cwrap("krolweb_hold", "number", []),
            link: Module.cwrap("krolweb_link", "string", []),
            endMessage: Module.cwrap("krolweb_end_message", "string", []),
            box: Module.cwrap("krolweb_box", "string", []),
            boxClosed: Module.cwrap("krolweb_box_closed", null, []),
            awardPictures: Module.cwrap("krolweb_award_pictures", null, ["number"]),
            librarySettings: Module.cwrap("krolweb_library_settings", null, ["number", "number"]),
            soundLibrary: Module.cwrap("krolweb_sound_library", "number", []),
            awardTake: Module.cwrap("krolweb_award_take", "string", []),
            awardData: Module.cwrap("krolweb_award_data", "number", []),
            awardSize: Module.cwrap("krolweb_award_size", "number", []),
            keptState: Module.cwrap("krolweb_kept_state", "string", ["string", "string", "number"]),
        };
        // Saved games: a folder kept in the browser's storage, read in before anything is opened.
        Module.FS.mkdir("/saves");
        Module.FS.mount(Module.IDBFS, {}, "/saves");
        Module.FS.mkdir("/pkg");
        Module.FS.syncfs(true, () => postMessage({ type: "ready" }));
    },
};
importScripts("krolweb.js");

// The files of the game's saves, by name ("…part" files, half written, left out).
function savedFiles() {
    const files = {};
    if (!folder) return files;
    for (const name of Module.FS.readdir(folder)) {
        if (name === "." || name === ".." || name.endsWith(".part")) continue;
        files[name] = Module.FS.readFile(folder + "/" + name);
    }
    return files;
}

// The folder of a game's saves in the browser's storage, by its package's file name.
function folderFor(packageName) {
    return "/saves/" + packageName.replace(/[^A-Za-z0-9._-]/g, "_");
}

function fingerprint(files) {
    let h = 2166136261;
    for (const name of Object.keys(files).sort()) {
        for (let i = 0; i < name.length; i++) h = Math.imul(h ^ name.charCodeAt(i), 16777619);
        const b = files[name];
        h = Math.imul(h ^ b.length, 16777619);
        for (let i = 0; i < b.length; i++) h = Math.imul(h ^ b[i], 16777619);
    }
    return String(h >>> 0);
}

function keepSaves() {
    api.keep();  // (the progress of a game whose logic is in its data chunks, for its own menu to offer next time)
    Module.FS.syncfs(false, () => {});
    // (And to the page, if they have changed, for a file of the player's.)
    const files = savedFiles();
    const mark = fingerprint(files);
    if (mark !== sent) {
        sent = mark;
        const out = {};
        const moved = [];
        for (const [name, bytes] of Object.entries(files)) {
            out[name] = bytes.slice().buffer;
            moved.push(out[name]);
        }
        postMessage({ type: "saves", files: out }, moved);
    }
}

function stop() {
    if (timer !== null) clearInterval(timer);
    timer = null;
}

// A program's box the game showed (with DebugOutput on), sent to the page, which shows it over the game: the frames
// wait for its OK ("box-ok"), as the original's game waits for its box. Gives whether one was sent.
function sendBox() {
    const box = api.box();
    if (!box) return false;
    const [mark, caption, ...text] = box.split("\n");
    boxUp = true;
    postMessage({ type: "box", mark, caption, text: text.join("\n") });
    return true;
}

function frame() {
    const now = performance.now();
    // (No more than a tenth of a second at a time: a tab left and come back to does not leap ahead.)
    const gone = Math.max(1, Math.min(100, Math.round(now - last)));
    last = now;
    if (paused || boxUp) return;
    if (api.quitAsked() !== 1) api.tick(gone);  // (a game that ended behind a box is not run on after it)
    // authoring:begin
    authorFrame();
    // authoring:end
    const width = api.width(), height = api.height();
    // (Native-resolution text, DD-033: the screen without its letters, and the letters at the page's size in patches.)
    const patchCount = view ? api.native(view.width, view.height) : -1;
    const base = patchCount >= 0 ? api.nativeBase() : api.screen();
    const picture = Module.HEAPU8.slice(base, base + width * height * 4).buffer;
    const patches = [];
    for (let i = 0; i < patchCount; ++i) {
        const facts = new Int32Array(Module.HEAPU8.buffer, api.nativePatch(i), 5);
        const [left, top, w, h, at] = facts;
        patches.push({ left, top, width: w, height: h, pixels: Module.HEAPU8.slice(at, at + w * h * 4).buffer });
    }
    owed += gone * RATE / 1000;
    const frames = Math.floor(owed);
    owed -= frames;
    const at = api.sound(frames, RATE);
    const sound = Module.HEAP16.slice(at >> 1, (at >> 1) + frames * 2).buffer;
    if (quiet) new Int16Array(sound).fill(0);
    // (Games 12 to 15 holding the pointer to a conversation's pop-up: [left, top, right, bottom], or null.)
    const at32 = api.hold() >> 2;
    const heldNow = new Int32Array(Module.HEAPU8.buffer).slice(at32, at32 + 5);
    const hold = heldNow[0] ? [heldNow[1], heldNow[2], heldNow[3], heldNow[4]] : null;
    postMessage({ type: "frame", width, height, picture, sound, rate: RATE, typing: api.wantsTyping() === 1, hold,
                  native: patchCount >= 0 ? { width: view.width, height: view.height, patches } : null },
                [picture, sound, ...patches.map((p) => p.pixels)]);
    // (A web link the game asked to open, for the page to open.)
    const link = api.link();
    if (link) postMessage({ type: "link", url: link });
    const text = api.said();
    if (text) postMessage({ type: "log", text });
    // (What a text box of the game copied, for the page to put on the system's clipboard.)
    const copied = api.copied();
    if (copied) postMessage({ type: "copied", text: copied });
    // (An award's picture waiting, where the player chose to have this game's written: to the page, as a download.)
    for (let name = api.awardTake(); name; name = api.awardTake()) {
        const bytes = Module.HEAPU8.slice(api.awardData(), api.awardData() + api.awardSize()).buffer;
        postMessage({ type: "award-picture", name, bytes }, [bytes]);
    }
    // (A box the frame showed: the game waits for its OK, and a game that ends after it ends once it is closed.)
    if (sendBox()) return;
    sinceSave += gone;
    if (sinceSave >= 5000) {
        sinceSave = 0;
        keepSaves();
    }
    if (api.quitAsked() === 1) {
        // (The message the game's program showed as it ended, if any: "caption\ntext".)
        const message = api.endMessage() || "";
        stop();
        api.close();
        keepSaves();
        postMessage({ type: "quit", message });
    }
}

// The opened package's game started, with the page's settings for it (see "open").
function openGame(m) {
    // (The player's "Bonus Edition Content" choice for this game, DD-025; on unless the page says not.)
    api.bonus(m.bonus === false ? 0 : 1);
    // (The player's text choice for this game, DD-033: 0 the original look unless the page says 1 smoothed or 2
    // native resolution.)
    api.textLook(Number(m.textLook) || 0);
    // (The game's own award pictures setting: 0 off, 1 as the original (JPEG or BMP, by the game), 2 PNG, 3 PNG made
    // larger.)
    api.awardPictures(Number(m.awardPictures) || 0);
    // (Games 1, 2 and V01, DD-032: the set-up page's volume drift, off unless the page says, and the audio quality,
    // the sound library's own output unless the page says cleaner.)
    api.librarySettings(m.setupDrift ? 1 : 0, m.libraryOriginal === false ? 0 : 1);
    // (The makers' hidden switches, off unless the page's storage turns them on: see page.js.)
    const hidden = m.hidden || {};
    api.hidden(hidden.debugOutput ? 1 : 0, hidden.testingMode ? 1 : 0, hidden.sidecar ? 1 : 0);
    // (The games' own clock switch, the INI's ClockFormat: 24 or 12, as the page says.)
    api.clock(hidden.clockFormat === 24 ? 24 : 12);
    // authoring:begin
    authorOn = false;
    // authoring:end
    // (A package with unrecognized content opens once the player has said to: at once for a key the page remembers,
    // else after the page has asked, "unrecognized-ask".)
    api.openAnyway(m.openAnyway || "");
    let result = api.open("/pkg/" + m.file.name, folder, (self.navigator && self.navigator.language) || "");
    if (result === 2 && !m.openAnyway && (m.trusted || []).includes(api.said())) {
        m.openAnyway = api.said();
        api.openAnyway(m.openAnyway);
        result = api.open("/pkg/" + m.file.name, folder, (self.navigator && self.navigator.language) || "");
    }
    if (result === 2) {
        opening = m;
        postMessage({ type: "unrecognized-ask", key: api.said() });
        return;
    }
    if (result !== 1) {
        postMessage({ type: "failed", why: api.said() });
        return;
    }
    const text = api.said();
    if (text) postMessage({ type: "log", text });
    postMessage({ type: "opened", width: api.width(), height: api.height(), soundLibrary: api.soundLibrary() === 1 });
    last = performance.now();
    paused = false;
    boxUp = false;
    timer = setInterval(frame, FRAME);
}

// "open": the package mounted, its saves put in place, and the game opened (or the player asked first, see clearKept).
function openMessage(m) {
    stop();
    api.close();
    try { Module.FS.unmount("/pkg"); } catch (e) { /* nothing was mounted */ }
    Module.FS.mount(Module.WORKERFS, { files: [m.file] }, "/pkg");
    // (Each game's saves in a folder of its own, named for its package.)
    folder = folderFor(m.file.name);
    try { Module.FS.mkdir(folder); } catch (e) { /* it is there already */ }
    // Saved games from a file of the player's take the place of what the browser held for the game.
    if (m.saves) {
        for (const name of Module.FS.readdir(folder)) {
            if (name !== "." && name !== "..") Module.FS.unlink(folder + "/" + name);
        }
        for (const [name, buffer] of Object.entries(m.saves)) {
            if (/^[A-Za-z0-9._-]+$/.test(name)) Module.FS.writeFile(folder + "/" + name, new Uint8Array(buffer));
        }
    }
    sent = fingerprint(savedFiles());
    // (Clear saved state, DD-035: the page asks the player, naming what goes, before the game reads it; a change
    // goes to a file of the player's with the next saves sent, as the fingerprint above still counts it.)
    if (m.clearKept) {
        const [kind, name] = api.keptState("/pkg/" + m.file.name, folder, 0).split("\n");
        opening = m;
        postMessage({ type: "clear-ask", kind, name });
        return;
    }
    openGame(m);
}

onmessage = (event) => {
    const m = event.data;
    if (m.type === "open") {
        // (The typefaces the page lists, fetched before the first game opens; none to fetch in the other builds.)
        fetchFonts().then(() => openMessage(m));
    } else if (m.type === "unrecognized-answer" && opening) {
        const asked = opening;
        opening = null;
        if (m.yes) {
            asked.openAnyway = m.key;
            openGame(asked);
        }
    } else if (m.type === "clear-answer" && opening) {
        const asked = opening;
        opening = null;
        if (m.yes) {
            api.keptState("/pkg/" + asked.file.name, folder, 1);
            Module.FS.syncfs(false, () => {});
        }
        openGame(asked);
    } else if (!api) {
        return;
    } else if (m.type === "pointer") {
        api.pointer(m.x, m.y, m.down ? 1 : 0, m.right ? 1 : 0);
    } else if (m.type === "key") {
        api.key(m.code, m.down ? 1 : 0, m.character || 0);
    } else if (m.type === "type") {
        api.type(m.text);
    } else if (m.type === "wheel") {
        api.wheel(m.units);
    } else if (m.type === "leave") {
        api.pointerLeft();
    } else if (m.type === "active") {
        api.windowActive(m.on ? 1 : 0);
    } else if (m.type === "clipboard") {
        api.clipboard(m.text || "");
    } else if (m.type === "view") {
        view = m.width > 0 && m.height > 0 ? { width: m.width, height: m.height } : null;
    // authoring:begin
    } else if (m.type === "author") {
        authorCall(m.json);
    } else if (m.type === "voice") {
        voiceCall(m);
    // authoring:end
    } else if (m.type === "box-ok") {
        api.boxClosed();
        boxUp = false;
        last = performance.now();  // (the time the box was up is not the game's)
        sendBox();  // (the next box, if the frame showed more than one)
    } else if (m.type === "pause") {
        paused = m.on;
        quiet = !!m.quiet;
        if (paused) keepSaves();
    } else if (m.type === "close") {
        stop();
        api.close();
        keepSaves();
    }
};
