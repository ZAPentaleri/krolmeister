// Part of the Krolmeister Project (2019-2026).
// Saved games in a file of the player's, for the browser client. A game's saved games are the files of one folder
// in the worker; here they are put together into one file, NAME.krolsave (one for each game), and taken apart
// again. Where the browser lets a page write files (Chrome and Edge), the file is written as the game goes:
// either beside the game's package, in a folder the player has given the page, or wherever the player has
// chosen. Where it does not (Firefox, Safari), the player can load such a file and download one.
//
// The file is text: {"krolmeister": "saves", "version": 1, "package": NAME, "files": {NAME: BASE64, ...}}.
"use strict";

const KrolSaves = (() => {
    const canWrite = typeof window.showDirectoryPicker === "function" && typeof window.showSaveFilePicker === "function";

    function base64(bytes) {
        let text = "";
        for (let i = 0; i < bytes.length; i += 0x8000) text += String.fromCharCode.apply(null, bytes.subarray(i, i + 0x8000));
        return btoa(text);
    }
    function unbase64(text) {
        const raw = atob(text);
        const bytes = new Uint8Array(raw.length);
        for (let i = 0; i < raw.length; i++) bytes[i] = raw.charCodeAt(i);
        return bytes;
    }

    // The worker's files ({name: ArrayBuffer}) as the file's text, and back.
    function pack(packageName, files) {
        const out = {};
        for (const name of Object.keys(files).sort()) out[name] = base64(new Uint8Array(files[name]));
        return JSON.stringify({ krolmeister: "saves", version: 1, package: packageName, files: out }, null, 1);
    }
    function unpack(text) {
        if (!text || !text.trim()) return null;  // (a file just made: nothing in it yet)
        const data = JSON.parse(text);
        if (!data || data.krolmeister !== "saves" || typeof data.files !== "object") throw new Error("this is not a file of saved games");
        const files = {};
        for (const [name, value] of Object.entries(data.files)) files[name] = unbase64(value).buffer;
        return { packageName: data.package || "", files };
    }

    // The name of a game's file of saves, from its package's name.
    function fileNameFor(packageName) {
        return packageName.replace(/\.krolpkg$/i, "") + ".krolsave";
    }

    // Where the open game's saves go: a file handle to write, or nothing (the browser's storage only).
    let target = null;
    let targetLabel = "";
    let writing = Promise.resolve();
    let lastText = "";

    async function read(handle) {
        const file = await handle.getFile();
        return unpack(await file.text());
    }

    return {
        canWrite,
        fileNameFor,
        pack,
        unpack,
        // The packages in a folder the player gives the page: [{name, file: FileSystemFileHandle}], and the folder.
        async chooseFolder() {
            const folder = await window.showDirectoryPicker({ id: "krolmeister-games", mode: "readwrite" });
            const found = [];
            for await (const [name, entry] of folder.entries()) {
                if (entry.kind === "file" && /\.krolpkg$/i.test(name)) found.push({ name, file: entry });
            }
            found.sort((a, b) => a.name.localeCompare(b.name));
            return { folder, found };
        },
        // Uses the file beside the package in that folder (made if there is none). Gives what it holds, or null.
        async useBeside(folder, packageName) {
            const handle = await folder.getFileHandle(fileNameFor(packageName), { create: true });
            target = handle;
            targetLabel = fileNameFor(packageName) + " beside the game";
            return read(handle);
        },
        // Asks the player where to keep a game's saves (a file they choose, new or old). Gives what it holds.
        async chooseFile(suggested) {
            const handle = await window.showSaveFilePicker({
                id: "krolmeister-saves", suggestedName: suggested || "saves.krolsave",
                types: [{ description: "Krolmeister saved games", accept: { "application/json": [".krolsave"] } }],
            });
            target = handle;
            targetLabel = handle.name;
            // (A file chosen to save over is read first: if it already holds saved games, they are used.)
            try { return await read(handle); } catch (e) { return null; }
        },
        // No file: the browser's storage only.
        useBrowser() {
            target = null;
            targetLabel = "";
        },
        label() { return targetLabel; },
        // The worker's saves have changed: written to the file, one write at a time, the latest kept.
        keep(packageName, files) {
            const text = pack(packageName, files);
            lastText = text;
            if (!target) return writing;
            const handle = target;
            writing = writing.then(async () => {
                if (text !== lastText) return;  // (a later change will write)
                const out = await handle.createWritable();
                await out.write(text);
                await out.close();
            }).catch((e) => console.log("the saved games could not be written: " + e.message));
            return writing;
        },
        // The latest saves as a file to download (for browsers that cannot write files).
        download(packageName) {
            if (!lastText) return false;
            const link = document.createElement("a");
            link.href = URL.createObjectURL(new Blob([lastText], { type: "application/json" }));
            link.download = fileNameFor(packageName);
            document.body.appendChild(link);
            link.click();
            link.remove();
            return true;
        },
        hasSomething() { return lastText !== ""; },
    };
})();
