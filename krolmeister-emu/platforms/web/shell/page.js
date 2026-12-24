// Part of the Krolmeister Project (2019-2026).
// The page's own side of the browser shell: it shows the pictures the worker sends, plays the sound that comes
// with them, and tells the worker of the pointer, the keys and what is typed. See worker.js for the messages.
"use strict";

const pick = document.getElementById("pick");
const fileInput = document.getElementById("file");
const why = document.getElementById("why");
const startPart = document.getElementById("start");
const playPart = document.getElementById("play");
const canvas = document.getElementById("screen");
const typing = document.getElementById("typing");
const context = canvas.getContext("2d");
const worker = new Worker(window.KROL_WORKER_URL || "worker.js");  // (inside the page itself, in the one-file build)
const pickFolder = document.getElementById("pickFolder");
const games = document.getElementById("games");
const savesNow = document.getElementById("savesNow");
const saveFile = document.getElementById("saveFile");
const saveBrowser = document.getElementById("saveBrowser");
const loadSaves = document.getElementById("loadSaves");
const downloadSaves = document.getElementById("downloadSaves");
const savesInput = document.getElementById("savesInput");
const bonusAll = document.getElementById("bonusAll");
const bonusGames = document.getElementById("bonusGames");
const textAll = document.getElementById("textAll");

let playing = false;
let audio = null;      // made at the player's first act, as browsers ask
let soundAt = 0;       // when the next piece of sound is due, on the sound clock
let buttons = { down: false, right: false };
let at = { x: -1, y: -1 };
let gameWidth = 0, gameHeight = 0;  // the game's own picture size (the canvas is larger with native-resolution text)
// (Native-resolution text: the screen without its letters at the game's own size, and one patch of letters, each
// drawn onto the canvas from here.)
const baseCanvas = document.createElement("canvas");
const patchCanvas = document.createElement("canvas");
let held = null;       // games 12 to 15 holding the pointer to a conversation's pop-up: [left, top, right, bottom]
let outside = false;   // the last place told lay outside that part
let openName = "";       // the package of the game open (or last open)
let savesChosen = null;  // saved games read from a file for the next game opened: {packageName, files}, or null
let fileChosen = false;  // whether the player has chosen a file to keep the saves in
// A game's own site: the package its page names (<meta name="krol-game">), opened at once and again from its Play.
const ownGame = (() => {
    const named = document.querySelector('meta[name="krol-game"]');
    return named && named.content ? named.content : "";
})();
const ownPlay = document.getElementById("ownPlay");
if (ownGame) {
    document.documentElement.classList.add("own");
    document.getElementById("ownTitle").textContent = document.title;
}

// Saved games: where they are kept, as the start screen says it.
function tellSaves(text) {
    savesNow.textContent = text;
}
function showSaveControls() {
    saveFile.hidden = !KrolSaves.canWrite;
    saveBrowser.hidden = !KrolSaves.canWrite || !fileChosen;
    loadSaves.hidden = KrolSaves.canWrite;
    downloadSaves.hidden = KrolSaves.canWrite;
    downloadSaves.disabled = !KrolSaves.hasSomething();
    pickFolder.hidden = !KrolSaves.canWrite;
}
showSaveControls();

function fit() {
    // The picture as large as the window allows, its shape kept.
    if (gameWidth <= 0 || gameHeight <= 0) return;
    const scale = Math.min(window.innerWidth / gameWidth, window.innerHeight / gameHeight);
    const width = Math.floor(gameWidth * scale), height = Math.floor(gameHeight * scale);
    canvas.style.width = width + "px";
    canvas.style.height = height + "px";
    // (Its size in the screen's own pixels, for native-resolution text, DD-033.)
    const ratio = window.devicePixelRatio || 1;
    worker.postMessage({ type: "view", width: Math.round(width * ratio), height: Math.round(height * ratio) });
}
window.addEventListener("resize", fit);

// (While a game is played, the keys a browser keeps for itself, Ctrl+Shift+Tab among them, are asked for where the
// browser offers that (keyboard lock, Chrome and Edge): it holds only while the page is shown full screen.)
function lockKeys(on) {
    if (!navigator.keyboard || !navigator.keyboard.lock) return;
    if (on) navigator.keyboard.lock().catch(() => {});
    else navigator.keyboard.unlock();
}

function leave(text) {
    playing = false;
    lockKeys(false);
    playPart.style.display = "none";
    startPart.style.display = "";
    why.textContent = text || "";
    pick.disabled = false;
    pickFolder.disabled = false;
    if (ownPlay) ownPlay.disabled = false;
    showSaveControls();
}

// A game's own site: its package fetched from beside the page and opened.
function openOwnGame() {
    if (ownPlay) ownPlay.disabled = true;
    why.textContent = "";
    fetch(ownGame).then((r) => { if (!r.ok) throw new Error("not found"); return r.blob(); })
        .then((blob) => openPackage(new File([blob], ownGame.split("/").pop())))
        .catch((e) => leave("The game could not be fetched: " + e.message));
}
if (ownPlay) ownPlay.addEventListener("click", openOwnGame);

// ── Bonus Edition Content (DD-025) ──
// Kept in this browser for this page: the choice for all games ("krol.bonus", on unless "0"), each game's own choice
// ("krol.bonus@" + its package's file name: "0" as for all games, "1" on, "2" off), and the games opened before.
// (The browser's storage may be unavailable, in a private window for one: the choices then last only while the
// page is open.)
const kept = {};
function readKept(key, fallback) {
    try {
        const value = localStorage.getItem(key);
        return value === null ? (key in kept ? kept[key] : fallback) : value;
    } catch (e) {
        return key in kept ? kept[key] : fallback;
    }
}
function writeKept(key, value) {
    kept[key] = value;
    try { localStorage.setItem(key, value); } catch (e) { /* kept for this page only */ }
}
function gamesSeen() {
    try { return JSON.parse(readKept("krol.bonusGames", "[]")); } catch (e) { return []; }
}
// Whether the game in the package of this file name is begun with its Bonus Edition Content.
function bonusFor(name) {
    const own = readKept("krol.bonus@" + name, "0");
    if (own === "1") return true;
    if (own === "2") return false;
    return bonusAll.checked;
}
// How the game in the package of this file name draws its text (DD-033): 0 the original look, 1 smoothed, 2 native
// resolution. Its own choice ("krol.smooth@" + the name: "0" as for all games, "1" smoothed, "2" the original look,
// "3" native resolution), else the choice for all games ("krol.smooth": "0" the original look unless "1" or "2").
function textLookFor(name) {
    const own = readKept("krol.smooth@" + name, "0");
    if (own === "1") return 1;
    if (own === "2") return 0;
    if (own === "3") return 2;
    return Number(textAll.value) || 0;
}
function showBonusGames() {
    bonusGames.textContent = "";
    for (const name of gamesSeen()) {
        const row = document.createElement("label");
        row.className = "row";
        const choice = document.createElement("select");
        for (const [value, text] of [["0", "As for all games"], ["1", "On"], ["2", "Off"]]) {
            const option = document.createElement("option");
            option.value = value;
            option.textContent = text;
            choice.appendChild(option);
        }
        choice.value = readKept("krol.bonus@" + name, "0");
        choice.addEventListener("change", () => writeKept("krol.bonus@" + name, choice.value));
        // (Its award pictures, "krol.awardpics@" + the package's file name: "0" off, "1" as the original (the game's
        // own form, a JPEG or a BMP: not named here, where the game is not running to report it), "2" PNG, "3" PNG made
        // 4 times larger; DD-037.)
        const pictures = document.createElement("select");
        for (const [value, text] of [["0", "Award pictures: off"], ["1", "Award pictures: as the original"], ["2", "Award pictures: PNG"],
                                     ["3", "Award pictures: PNG, 4 times larger"]]) {
            const option = document.createElement("option");
            option.value = value;
            option.textContent = text;
            pictures.appendChild(option);
        }
        pictures.value = readKept("krol.awardpics@" + name, "0");
        pictures.addEventListener("change", () => writeKept("krol.awardpics@" + name, pictures.value));
        // (Its text, DD-033: "krol.smooth@" + the package's file name, see textLookFor.)
        const smooth = document.createElement("select");
        for (const [value, text] of [["0", "Text: as for all games"], ["2", "Text: original"], ["1", "Text: smoothed"],
                                     ["3", "Text: native resolution"]]) {
            const option = document.createElement("option");
            option.value = value;
            option.textContent = text;
            smooth.appendChild(option);
        }
        smooth.value = readKept("krol.smooth@" + name, "0");
        smooth.addEventListener("change", () => writeKept("krol.smooth@" + name, smooth.value));
        row.append(name + ": ", choice, " ", pictures, " ", smooth);
        // (Games 1, 2 and V01 alone, once opened here ("krol.library@" + the package's file name "1"; DD-032): the
        // set-up page's volume drift, "krol.drift@" + the name, "0" off or "1" on as the original; the audio quality,
        // "krol.audio@" + the name, "0" as the original (the sound library's own 8 bits at 22,050 a second) or "1"
        // cleaner.)
        if (readKept("krol.library@" + name, "0") === "1") {
            for (const [key, choices] of [["krol.drift@", [["0", "Volume drift: off"], ["1", "Volume drift: on, as the original"]]],
                                          ["krol.audio@", [["0", "Audio quality: as the original"], ["1", "Audio quality: cleaner"]]]]) {
                const select = document.createElement("select");
                for (const [value, text] of choices) {
                    const option = document.createElement("option");
                    option.value = value;
                    option.textContent = text;
                    select.appendChild(option);
                }
                select.value = readKept(key + name, "0");
                select.addEventListener("change", () => writeKept(key + name, select.value));
                row.append(" ", select);
            }
        }
        // (Clear saved state, DD-035: see clearSavedState.)
        const clear = document.createElement("button");
        clear.type = "button";
        clear.textContent = "Clear saved state";
        clear.addEventListener("click", (event) => {
            event.preventDefault();
            clearSavedState(name);
        });
        row.append(" ", clear);
        bonusGames.appendChild(row);
    }
}

// Clear saved state (DD-035): the game is marked ("krol.clear@" + its package's file name) for the next time it is
// opened; then, before the game reads its saves, the worker says what in them takes it back to where it was last left
// ("clear-ask"), the player is asked, naming exactly that, and it is removed or kept ("clear-answer"). The mark goes
// once the game has opened.
function clearSavedState(name) {
    writeKept("krol.clear@" + name, "1");
    why.textContent = "Open " + name + " as usual: before it starts you are asked to clear its saved state, and told " +
        "exactly what is removed.";
}
// The question for what the worker found (see LuaGame::KeptState), or null when nothing takes the game back.
function clearQuestion(kind) {
    const head = "Clear the saved state of " + openName + "?\n\n";
    const use = "Use it when the game is stuck or keeps going wrong at the same place.\n\n";
    if (kind === "progress") {
        return head + "Removed: the progress Krolmeister kept when you last left the game, so it opens at its own menu " +
            "without going back to where it was. " + use +
            "Kept: the games you saved yourself in the game, and its settings.";
    }
    return null;
}
bonusAll.checked = readKept("krol.bonus", "1") !== "0";
bonusAll.addEventListener("change", () => writeKept("krol.bonus", bonusAll.checked ? "1" : "0"));
textAll.value = ["0", "1", "2"].includes(readKept("krol.smooth", "0")) ? readKept("krol.smooth", "0") : "0";
textAll.addEventListener("change", () => writeKept("krol.smooth", textAll.value));
showBonusGames();

// Opens a game; saves, if given, are its saved games from a file ({packageName, files}) and replace what the
// browser held for it. Saved games of another package are refused: the game is not opened, and the saves go back
// to the browser's storage, so that the file is not written over with this game's. (Not named "open": a page's function of that name would take the place of window.open, which
// opens the games' web links.)
function openPackage(file, saves) {
    const offered = saves || savesChosen;
    if (offered && offered.packageName && offered.packageName.toLowerCase() !== file.name.toLowerCase()) {
        savesChosen = null;
        KrolSaves.useBrowser();
        fileChosen = false;
        tellSaves("kept in this browser.");
        showSaveControls();
        why.textContent = "Those saved games are for " + offered.packageName + ", not " + file.name +
                          ". Open that game with them, or choose the saved games of this one.";
        return;
    }
    why.textContent = "";
    pick.disabled = true;
    pickFolder.disabled = true;
    if (!audio) {
        const Kind = window.AudioContext || window.webkitAudioContext;
        if (Kind) audio = new Kind();
    }
    if (audio && audio.state === "suspended") audio.resume();
    openName = file.name;
    const given = saves || savesChosen;
    savesChosen = null;
    const seen = gamesSeen();
    if (!seen.includes(file.name)) {
        seen.push(file.name);
        writeKept("krol.bonusGames", JSON.stringify(seen));
        showBonusGames();
    }
    // (The makers' hidden switches (DebugOutput's boxes shown over the game, see showBox): shown nowhere on the page,
    // off unless set by hand in this browser's storage for the page, "krol.hidden.debugoutput",
    // "krol.hidden.testingmode" or "krol.hidden.sidecar" as "1".)
    const hidden = {
        debugOutput: readKept("krol.hidden.debugoutput", "0") === "1",
        testingMode: readKept("krol.hidden.testingmode", "0") === "1",
        sidecar: readKept("krol.hidden.sidecar", "0") === "1",
        // (The games' own INI switch for their clock, set by hand as in the original: "krol.clockformat" as "24" gives
        // games 17 and 18 their twenty-four-hour clock.)
        clockFormat: readKept("krol.clockformat", "12") === "24" ? 24 : 12,
    };
    const awardPictures = Number(readKept("krol.awardpics@" + file.name, "0")) || 0;
    const setupDrift = readKept("krol.drift@" + file.name, "0") === "1";
    const libraryOriginal = readKept("krol.audio@" + file.name, "0") !== "1";
    worker.postMessage({ type: "open", file, saves: given ? given.files : null, bonus: bonusFor(file.name), textLook: textLookFor(file.name),
                         hidden, awardPictures, clearKept: readKept("krol.clear@" + file.name, "0") === "1",
                         setupDrift, libraryOriginal, trusted: openAnywayKeys() });
}

// The packages with unrecognized content the player chose to open anyway, by their keys (the worker's
// "unrecognized-ask"), kept in this browser as "krol.openAnyway": each is asked about once.
function openAnywayKeys() {
    try { return JSON.parse(readKept("krol.openAnyway", "[]")); } catch (e) { return []; }
}
function askUnrecognized(key) {
    const dialog = document.createElement("dialog");
    const caption = document.createElement("div");
    const text = document.createElement("div");
    const row = document.createElement("div");
    const open = document.createElement("button");
    const cancel = document.createElement("button");
    dialog.className = "box";
    caption.style.cssText = "padding: 8px 12px; font-weight: 600; background: var(--raised); border-bottom: 1px solid var(--line);";
    text.style.cssText = "padding: 14px 16px;";
    row.style.cssText = "display: flex; gap: 8px; justify-content: flex-end; padding: 0 16px 14px;";
    open.style.cssText = cancel.style.cssText = "min-width: 6em;";
    caption.textContent = "Unrecognized content";
    text.textContent = "This package contains executable content that Krolmeister does not recognize. Open it only if you trust where it came from.";
    open.textContent = "Open anyway";
    cancel.textContent = "Cancel";
    row.append(open, cancel);
    dialog.append(caption, text, row);
    document.body.appendChild(dialog);
    let yes = false;
    open.addEventListener("click", () => { yes = true; dialog.close(); });
    cancel.addEventListener("click", () => dialog.close());
    dialog.addEventListener("close", () => {
        dialog.remove();
        if (yes) {
            const keys = openAnywayKeys();
            if (!keys.includes(key)) writeKept("krol.openAnyway", JSON.stringify(keys.concat([key])));
        } else {
            leave("");
        }
        worker.postMessage({ type: "unrecognized-answer", yes, key });
    });
    dialog.showModal();
    cancel.focus();
}

// authoring:begin
// The authoring link (only in the authoring build): the editor's commands go to the worker, its answers and reports
// come back to the editor; the engine's log too, and the word that a game has opened, for the editor to say hello.
window.addEventListener("message", (event) => {
    const m = event.data;
    if (!m || m.type !== "krol-author" || !m.cmd || event.source !== window.opener) return;
    worker.postMessage({ type: "author", json: JSON.stringify(m.cmd) });
});
// The editor's Play beside a voice: a line of babble made by the engine, asked by the editor that opened this page or
// that holds it in a hidden frame (with no game open); the answer goes back to the window that asked.
const voiceAskers = new Map();
window.addEventListener("message", (event) => {
    const m = event.data;
    if (!m || m.type !== "krol-voice" || !m.ask) return;
    if (event.source !== window.opener && event.source !== window.parent) return;
    voiceAskers.set(m.id, event.source);
    worker.postMessage({ type: "voice", id: m.id, json: JSON.stringify(m.ask) });
});
function voiceFromWorker(m) {
    const asker = voiceAskers.get(m.id);
    voiceAskers.delete(m.id);
    let reply = null;
    try { reply = JSON.parse(m.reply); } catch (e) { reply = { ok: false, error: "the engine's answer could not be read" }; }
    if (asker) asker.postMessage({ type: "krol-voice-reply", id: m.id, reply }, "*");
}
function authorFromWorker(m) {
    if (m.type === "voice") { voiceFromWorker(m); return; }
    if (m.type === "ready" && window.parent !== window) window.parent.postMessage({ type: "krol-voice-ready", protocol: 1 }, "*");
    if (!window.opener) return;
    if (m.type === "author") {
        let reply = null;
        try { reply = JSON.parse(m.reply); } catch (e) { reply = { ok: false, error: "the engine's answer could not be read" }; }
        window.opener.postMessage({ type: "krol-author-reply", reply }, "*");
    } else if (m.type === "log") {
        window.opener.postMessage({ type: "krol-author-log", text: m.text }, "*");
    } else if (m.type === "opened") {
        window.opener.postMessage({ type: "krol-author-opened", protocol: 1 }, "*");
    }
}
// authoring:end

// Play in the NEO editor: a package sent by the editor that opened this page. With a game already open, the page
// starts afresh instead, which closes that game; it then reports ready again, and the editor sends the package again.
window.addEventListener("message", (event) => {
    const m = event.data;
    if (!m || m.type !== "krol-play-package" || !m.bytes || event.source !== window.opener) return;
    if (playing) {
        location.reload();
        return;
    }
    openPackage(new File([m.bytes], m.name || "game.krolpkg"));
});

// A folder of games: its packages listed to choose from; each game's saves are kept beside it.
pickFolder.addEventListener("click", async () => {
    let chosen;
    try {
        chosen = await KrolSaves.chooseFolder();
    } catch (e) {
        return;  // (the player closed the chooser)
    }
    games.textContent = "";
    if (chosen.found.length === 0) {
        why.textContent = "There is no game package (.krolpkg) in that folder.";
        return;
    }
    for (const entry of chosen.found) {
        const button = document.createElement("button");
        button.textContent = entry.name;
        button.addEventListener("click", async () => {
            try {
                const saves = await KrolSaves.useBeside(chosen.folder, entry.name);
                fileChosen = true;
                tellSaves("kept in " + KrolSaves.label() + ", and in this browser.");
                openPackage(await entry.file.getFile(), saves);
            } catch (e) {
                leave("That game could not be opened: " + e.message);
            }
        });
        games.appendChild(button);
    }
});

// A file of the player's choosing, for the next game opened.
saveFile.addEventListener("click", async () => {
    try {
        const saves = await KrolSaves.chooseFile(openName ? KrolSaves.fileNameFor(openName) : "saves.krolsave");
        fileChosen = true;
        savesChosen = saves;
        tellSaves("kept in " + KrolSaves.label() + " (the next game opened), and in this browser.");
    } catch (e) {
        if (e && e.name !== "AbortError") why.textContent = "That file cannot be used: " + e.message;
    }
    showSaveControls();
});
saveBrowser.addEventListener("click", () => {
    KrolSaves.useBrowser();
    fileChosen = false;
    savesChosen = null;
    tellSaves("kept in this browser.");
    showSaveControls();
});
// (Where the browser cannot write files: a file of saves loaded for the next game, and the latest downloaded.)
loadSaves.addEventListener("click", () => savesInput.click());
savesInput.addEventListener("change", async () => {
    const file = savesInput.files[0];
    savesInput.value = "";
    if (!file) return;
    try {
        savesChosen = KrolSaves.unpack(await file.text());
        tellSaves("from " + file.name + " for the next game opened, then kept in this browser.");
    } catch (e) {
        why.textContent = "That file cannot be used: " + e.message;
    }
});
downloadSaves.addEventListener("click", () => KrolSaves.download(openName));

// (A game opened with no act of the player's, by its address or from the NEO editor, has its sound held by the
// browser until the player first acts on the page: the sound starts then.)
for (const kind of ["pointerdown", "keydown"]) {
    window.addEventListener(kind, () => { if (audio && audio.state === "suspended") audio.resume(); }, true);
}

function hear(buffer, rate) {
    if (!audio || buffer.byteLength === 0) return;
    const samples = new Int16Array(buffer);
    const frames = samples.length / 2;
    const piece = audio.createBuffer(2, frames, rate);
    const left = piece.getChannelData(0), right = piece.getChannelData(1);
    for (let i = 0; i < frames; i++) {
        left[i] = samples[2 * i] / 32768;
        right[i] = samples[2 * i + 1] / 32768;
    }
    const source = audio.createBufferSource();
    source.buffer = piece;
    source.connect(audio.destination);
    // Pieces are played end to end, a little behind the present so that a late frame leaves no gap; if the
    // line has run dry (the tab was away), it starts again from now.
    const now = audio.currentTime;
    if (soundAt < now + 0.02 || soundAt > now + 0.5) soundAt = now + 0.08;
    source.start(soundAt);
    soundAt += frames / rate;
}

// The program's box over the game (with the hidden DebugOutput setting on): its caption, its mark (a warning's
// exclamation mark or a fatal error's stop mark) and its text, the program's own words, with OK. The worker runs no
// frame of the game until OK (or Escape, as a box with OK alone takes it) closes it; meanwhile the game takes no keys
// or pointer, as under the original's box.
let boxOpen = false;
const boxDialog = document.createElement("dialog");
const boxCaption = document.createElement("div");
const boxRow = document.createElement("div");
const boxMark = document.createElement("div");
const boxText = document.createElement("div");
const boxOk = document.createElement("button");
boxDialog.className = "box";
boxCaption.style.cssText = "padding: 8px 12px; font-weight: 600; background: var(--raised); border-bottom: 1px solid var(--line);";
boxRow.style.cssText = "display: flex; gap: 12px; align-items: flex-start; padding: 14px 16px;";
boxMark.style.cssText = "font-size: 28px; line-height: 1;";
boxText.style.cssText = "white-space: pre-wrap; overflow-wrap: anywhere; max-height: 60vh; overflow: auto;";
boxOk.style.cssText = "display: block; margin: 0 16px 14px auto; min-width: 6em;";
boxOk.textContent = "OK";
boxRow.append(boxMark, boxText);
boxDialog.append(boxCaption, boxRow, boxOk);
document.body.appendChild(boxDialog);
boxOk.addEventListener("click", () => boxDialog.close());
boxDialog.addEventListener("close", () => {
    if (!boxOpen) return;
    boxOpen = false;
    worker.postMessage({ type: "box-ok" });
});
function showBox(m) {
    boxCaption.textContent = m.caption || "";
    boxMark.textContent = m.mark === "stop" ? "⛔" : "⚠";
    boxText.textContent = (m.text || "").replace(/\r\n/g, "\n");
    boxOpen = true;
    buttons = { down: false, right: false };
    boxDialog.showModal();
    boxOk.focus();
}

worker.onmessage = (event) => {
    const m = event.data;
    // authoring:begin
    authorFromWorker(m);
    // authoring:end
    if (m.type === "ready") {
        pick.disabled = false;
        pickFolder.disabled = false;
        // (Play in the NEO editor: the page that opened this one is told it can send a game.)
        if (window.opener) window.opener.postMessage({ type: "krol-player-ready", protocol: 1 }, "*");
        // (?package=ADDRESS fetches a package from the same server and opens it: for trying the page without the
        // file chooser, and for the web site's demos. An address on another server is refused.)
        if (ownGame) {
            openOwnGame();
            return;
        }
        const asked = new URLSearchParams(location.search).get("package");
        let sameServer = false;
        try { sameServer = !!asked && new URL(asked, location.href).origin === location.origin; } catch (e) { /* not an address */ }
        if (asked && !sameServer) {
            leave("Only a package from this page's own server can be opened by its address; choose your own package instead.");
        } else if (asked) {
            why.textContent = "Fetching " + asked + " ...";
            fetch(asked).then((r) => { if (!r.ok) throw new Error("not found"); return r.blob(); })
                .then((blob) => openPackage(new File([blob], asked.split("/").pop())))
                .catch((e) => leave("That package could not be fetched: " + e.message));
        }
    } else if (m.type === "opened") {
        gameWidth = m.width;
        gameHeight = m.height;
        canvas.width = m.width;
        canvas.height = m.height;
        fit();
        startPart.style.display = "none";
        playPart.style.display = "block";
        playing = true;
        lockKeys(true);
        // (A clearing asked for, DD-035, is done once the game has opened without its kept progress.)
        if (openName && readKept("krol.clear@" + openName, "0") === "1") writeKept("krol.clear@" + openName, "0");
        // (Whether the game has the sound library's settings, kept so its row shows them from now on.)
        const library = m.soundLibrary ? "1" : "0";
        if (openName && readKept("krol.library@" + openName, "0") !== library) {
            writeKept("krol.library@" + openName, library);
            showBonusGames();
        }
    } else if (m.type === "failed") {
        leave(m.why || "The package could not be opened.");
    } else if (m.type === "frame") {
        const picture = new ImageData(new Uint8ClampedArray(m.picture), m.width, m.height);
        if (m.native) {
            // (Native-resolution text, DD-033: the screen without its letters enlarged to the canvas, smoothly, and the
            // letters drawn at that size over it.)
            if (canvas.width !== m.native.width || canvas.height !== m.native.height) {
                canvas.width = m.native.width;
                canvas.height = m.native.height;
            }
            baseCanvas.width = m.width;
            baseCanvas.height = m.height;
            baseCanvas.getContext("2d").putImageData(picture, 0, 0);
            context.imageSmoothingEnabled = true;
            context.imageSmoothingQuality = "low";
            context.drawImage(baseCanvas, 0, 0, canvas.width, canvas.height);
            for (const patch of m.native.patches) {
                patchCanvas.width = patch.width;
                patchCanvas.height = patch.height;
                patchCanvas.getContext("2d").putImageData(new ImageData(new Uint8ClampedArray(patch.pixels), patch.width, patch.height), 0, 0);
                context.drawImage(patchCanvas, patch.left, patch.top);
            }
        } else {
            if (canvas.width !== m.width || canvas.height !== m.height) {
                canvas.width = m.width;
                canvas.height = m.height;
            }
            context.putImageData(picture, 0, 0);
        }
        hear(m.sound, m.rate);
        // (A place to type into brings the keyboard up on a phone or tablet.)
        if (m.typing && document.activeElement !== typing) typing.focus({ preventScroll: true });
        if (!m.typing && document.activeElement === typing) typing.blur();
        held = m.hold || null;
        if (!ownGame) document.title = "Krolmeister";
    } else if (m.type === "unrecognized-ask") {
        askUnrecognized(m.key);
    } else if (m.type === "clear-ask") {
        const question = clearQuestion(m.kind);
        if (question === null) {
            window.alert("Nothing to clear: " + openName + " starts fresh each time it is opened, at its own start with " +
                "nobody playing. Its saved games stay as they are.");
        }
        worker.postMessage({ type: "clear-answer", yes: question !== null && window.confirm(question) });
    } else if (m.type === "box") {
        showBox(m);
    } else if (m.type === "link") {
        // (A web link the game asked to open: in a new tab, where the browser allows it; a link of another kind is not
        // opened.)
        if (/^(https?:|mailto:)/i.test(m.url)) window.open(m.url, "_blank", "noopener");
    } else if (m.type === "saves") {
        KrolSaves.keep(openName, m.files);
        downloadSaves.disabled = false;
    } else if (m.type === "award-picture") {
        // (An award's picture, where the player chose to have this game's written: offered as a download under the
        // game's package name and the picture's own.)
        const kind = /\.jpe?g$/i.test(m.name) ? "image/jpeg" : /\.bmp$/i.test(m.name) ? "image/bmp" : "image/png";
        const url = URL.createObjectURL(new Blob([m.bytes], { type: kind }));
        const link = document.createElement("a");
        link.href = url;
        link.download = openName.replace(/\.krolpkg$/i, "") + " " + m.name;
        document.body.appendChild(link);
        link.click();
        link.remove();
        setTimeout(() => URL.revokeObjectURL(url), 10000);
    } else if (m.type === "log") {
        console.log(m.text);
        // (What a package from the editor logged for it, such as a puzzle detached by the editor's kit: to the editor.)
        if (window.opener && m.text.indexOf("krol-kit-detached ") >= 0) window.opener.postMessage({ type: "krol-log", protocol: 1, text: m.text }, "*");
    } else if (m.type === "quit") {
        // (The message the game's program showed as it ended, if any, its caption first.)
        const message = m.message || "";
        leave(message ? message.replace("\n", ": ") : "");
    } else if (m.type === "copied") {
        // (A text box of the game copied or cut: onto the system's clipboard, where the browser allows it.)
        if (navigator.clipboard) navigator.clipboard.writeText(m.text).catch(() => {});
    }
};

pick.addEventListener("click", () => fileInput.click());
fileInput.addEventListener("change", () => {
    if (fileInput.files.length > 0) openPackage(fileInput.files[0]);
    fileInput.value = "";
});

// The pointer, in the game's own points whatever the picture's size on the page.
function place(event) {
    const box = canvas.getBoundingClientRect();
    at.x = Math.max(0, Math.min(gameWidth - 1, Math.floor((event.clientX - box.left) * gameWidth / box.width)));
    at.y = Math.max(0, Math.min(gameHeight - 1, Math.floor((event.clientY - box.top) * gameHeight / box.height)));
    // (While the game holds its pointer to a part of the picture, as games 12 to 15 do in a conversation, the game's
    // pointer is kept inside it and a press outside it is not passed on: a browser cannot move the system's pointer.)
    outside = false;
    if (held) {
        const x = Math.max(held[0], Math.min(held[2], at.x)), y = Math.max(held[1], Math.min(held[3], at.y));
        outside = x !== at.x || y !== at.y;
        at.x = x;
        at.y = y;
    }
}
function tell() {
    if (playing && !boxOpen) worker.postMessage({ type: "pointer", x: at.x, y: at.y, down: buttons.down, right: buttons.right });
}
canvas.addEventListener("pointermove", (event) => { place(event); tell(); });
canvas.addEventListener("pointerdown", (event) => {
    // (Only the left and the right buttons, as the originals take them.)
    if (event.button !== 0 && event.button !== 2) {
        event.preventDefault();
        return;
    }
    canvas.setPointerCapture(event.pointerId);
    place(event);
    if (!outside) {
        if (event.button === 2) buttons.right = true; else buttons.down = true;
    }
    tell();
    event.preventDefault();
});
// (The pointer leaving the picture, a scripted game's MouseLeave; and the page gaining or losing the focus, game 32's
// "window just activated".)
canvas.addEventListener("pointerleave", () => { if (playing) worker.postMessage({ type: "leave" }); });
window.addEventListener("focus", () => { if (playing) worker.postMessage({ type: "active", on: true }); });
window.addEventListener("blur", () => { if (playing) worker.postMessage({ type: "active", on: false }); });
canvas.addEventListener("pointerup", (event) => {
    if (event.button !== 0 && event.button !== 2) return;
    place(event);
    if (event.button === 2) buttons.right = false; else buttons.down = false;
    tell();
    event.preventDefault();
});
canvas.addEventListener("pointercancel", () => { buttons.down = false; buttons.right = false; tell(); });
canvas.addEventListener("contextmenu", (event) => event.preventDefault());
// (The wheel, in the system's units of 120 a notch, more than zero turned away from the player: a scripted game
// tells its records and sliders of it. A notch taken as 100 of the browser's pixels, or 3 of its lines.)
canvas.addEventListener("wheel", (event) => {
    if (!playing || boxOpen) return;
    const per = event.deltaMode === 1 ? 40 : event.deltaMode === 2 ? 120 : 1.2;
    const units = Math.round(-event.deltaY * per);
    if (units) worker.postMessage({ type: "wheel", units });
    event.preventDefault();
}, { passive: false });

// Keys: each by the number Windows gives it (the browser's own number for a key is that number), with the
// character it types if any; the engine's shared keyboard (core/src/input/keyboard) makes of them what each
// game takes. (A key held down is told as going down again with each of the system's repeats, as Windows tells a
// program, and types again; the engine knows a repeat by the key being held already. A paste key's repeats paste
// nothing more.)
// (A paste, Ctrl+V or Shift+Insert, is held back until the browser hands the page the clipboard's text, which
// the game is told first; with no text coming, it is let go on as the key comes up.)
let pasteHeld = null;
window.addEventListener("paste", (event) => {
    if (!playing) return;
    worker.postMessage({ type: "clipboard", text: event.clipboardData ? event.clipboardData.getData("text") : "" });
    if (pasteHeld) worker.postMessage(pasteHeld);
    pasteHeld = null;
});
window.addEventListener("keydown", (event) => {
    if (!playing || boxOpen) return;
    const character = event.key.length === 1 && !event.ctrlKey && !event.metaKey && document.activeElement !== typing ? event.key.codePointAt(0) : 0;
    const paste = !event.repeat && ((event.ctrlKey && event.keyCode === 86) || (event.shiftKey && event.keyCode === 45));
    if (paste) pasteHeld = { type: "key", code: event.keyCode, down: true, character };
    else if (!event.repeat || !((event.ctrlKey && event.keyCode === 86) || (event.shiftKey && event.keyCode === 45))) worker.postMessage({ type: "key", code: event.keyCode, down: true, character });
    // (Keys the browser would act on itself are kept for the game while it is played.)
    if (["Tab", "Backspace", " ", "F1", "F2", "F3", "F5", "F6", "F7", "F8", "F10"].includes(event.key) || event.key.startsWith("Arrow")) event.preventDefault();
});
window.addEventListener("keyup", (event) => {
    if (playing && pasteHeld && pasteHeld.code === event.keyCode) worker.postMessage(pasteHeld);
    if (pasteHeld && pasteHeld.code === event.keyCode) pasteHeld = null;
    if (playing) worker.postMessage({ type: "key", code: event.keyCode, down: false });
});
// (An on-screen keyboard sends no key numbers that can be trusted, only what it put into the box.)
typing.addEventListener("input", () => {
    if (playing && typing.value) worker.postMessage({ type: "type", text: typing.value });
    typing.value = "";
});

// In the background (the page out of sight, or the browser not the window in front), as the setting says: the game
// stands still, or only its sound does, or nothing.
const background = document.getElementById("background");
background.value = readKept("krol.background", "all");
background.addEventListener("change", () => { writeKept("krol.background", background.value); tellBackground(); });
function tellBackground() {
    if (!playing) return;
    const away = document.hidden || !document.hasFocus();
    worker.postMessage({ type: "pause", on: away && background.value === "all", quiet: away && background.value === "sound" });
}
document.addEventListener("visibilitychange", tellBackground);
window.addEventListener("blur", tellBackground);
window.addEventListener("focus", tellBackground);
window.addEventListener("pagehide", () => worker.postMessage({ type: "close" }));
