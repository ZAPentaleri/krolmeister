// Part of the Krolmeister Project (2019-2026).
// Tries the browser shell in a headless browser on this computer, with nobody at it: opens the page with a
// package, waits, and carries out steps, keeping pictures of the page and whatever the page's console says.
//
//   node tests/web_try.mjs ADDRESS OUT_FOLDER STEP...
//
// ADDRESS is the page's, served by platforms/web/serve.py (for instance
// http://127.0.0.1:8765/?package=/packages/NAME.krolpkg). Steps, carried out in order:
//   wait SECONDS          shot NAME          click X Y          move X Y          choose PACKAGE_FILE
//   key CODE              type TEXT
// X and Y are in the game's own points (of its picture, whatever its size); they are mapped to where the picture lies on the page.
// The browser is Edge or Chrome, found in the usual places, run headless with a profile of its own inside
// OUT_FOLDER; it is closed at the end.
import { spawn } from "node:child_process";
import { existsSync, mkdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";

const [address, out, ...steps] = process.argv.slice(2);
if (!address || !out) {
    console.error("usage: node tests/web_try.mjs ADDRESS OUT_FOLDER STEP...");
    process.exit(2);
}
mkdirSync(out, { recursive: true });
const browser = ["C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe", "C:/Program Files/Microsoft/Edge/Application/msedge.exe",
    "C:/Program Files/Google/Chrome/Application/chrome.exe", "/usr/bin/chromium", "/usr/bin/google-chrome"].find(existsSync);
if (!browser) {
    console.error("no browser found");
    process.exit(2);
}
const port = 9300 + Math.floor(Math.random() * 400);
const child = spawn(browser, ["--headless=new", "--disable-gpu", "--no-first-run", "--mute-audio", "--autoplay-policy=no-user-gesture-required",
    "--window-size=900,700", "--remote-debugging-port=" + port, "--user-data-dir=" + join(out, "profile"), "about:blank"], { stdio: "ignore" });
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

let socket, next = 1;
const waiting = new Map();
const said = [];
function send(method, params = {}) {
    const id = next++;
    socket.send(JSON.stringify({ id, method, params }));
    return new Promise((resolve) => waiting.set(id, resolve));
}

try {
    let target = null;
    for (let i = 0; i < 50 && !target; i++) {
        await sleep(200);
        try {
            const list = await (await fetch(`http://127.0.0.1:${port}/json`)).json();
            target = list.find((t) => t.type === "page");
        } catch (e) { /* not up yet */ }
    }
    if (!target) throw new Error("the browser did not start");
    socket = new WebSocket(target.webSocketDebuggerUrl);
    await new Promise((resolve, reject) => { socket.onopen = resolve; socket.onerror = reject; });
    socket.onmessage = (event) => {
        const m = JSON.parse(event.data);
        if (m.id && waiting.has(m.id)) {
            waiting.get(m.id)(m.result || m.error);
            waiting.delete(m.id);
        } else if (m.method === "Runtime.consoleAPICalled") {
            said.push("console: " + m.params.args.map((a) => a.value ?? a.description ?? "").join(" "));
        } else if (m.method === "Runtime.exceptionThrown") {
            said.push("error: " + (m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text));
        } else if (m.method === "Log.entryAdded") {
            said.push("log: " + m.params.entry.text + " " + (m.params.entry.url || ""));
        }
    };
    await send("Runtime.enable");
    await send("Log.enable");
    await send("Page.enable");
    // (Workers' consoles are heard too.)
    await send("Target.setAutoAttach", { autoAttach: true, waitForDebuggerOnStart: false, flatten: true });
    await send("Page.navigate", { url: address });

    // Where the game's picture lies on the page, to map the game's points.
    async function at(x, y) {
        const r = await send("Runtime.evaluate", { returnByValue: true, expression:
            "(() => { const e = document.getElementById('screen'); const c = e.getBoundingClientRect(); return [c.left, c.top, c.width, c.height, e.width, e.height]; })()" });
        const [left, top, width, height, wide, tall] = r.result.value;
        return { x: left + (x + 0.5) * width / wide, y: top + (y + 0.5) * height / tall };
    }
    for (let i = 0; i < steps.length;) {
        const what = steps[i++];
        if (what === "wait") {
            await sleep(Number(steps[i++]) * 1000);
        } else if (what === "shot") {
            const r = await send("Page.captureScreenshot", { format: "png" });
            writeFileSync(join(out, steps[i++] + ".png"), Buffer.from(r.data, "base64"));
        } else if (what === "click" || what === "move") {
            const p = await at(Number(steps[i++]), Number(steps[i++]));
            await send("Input.dispatchMouseEvent", { type: "mouseMoved", x: p.x, y: p.y, pointerType: "mouse" });
            if (what === "click") {
                await send("Input.dispatchMouseEvent", { type: "mousePressed", x: p.x, y: p.y, button: "left", buttons: 1, clickCount: 1 });
                await sleep(120);
                await send("Input.dispatchMouseEvent", { type: "mouseReleased", x: p.x, y: p.y, button: "left", buttons: 0, clickCount: 1 });
            }
        } else if (what === "eval") {
            // (A line of script run in the page, its answer printed: for setting up and looking.)
            const r = await send("Runtime.evaluate", { expression: steps[i++], awaitPromise: true, returnByValue: true });
            console.log("eval:", JSON.stringify(r.result?.value ?? r.exceptionDetails?.exception?.description ?? null).slice(0, 400));
        } else if (what === "choose") {
            // (A package given to the page's own file chooser, as a player would choose it.)
            const doc = await send("DOM.getDocument", {});
            const input = await send("DOM.querySelector", { nodeId: doc.root.nodeId, selector: "#file" });
            await send("DOM.setFileInputFiles", { nodeId: input.nodeId, files: [steps[i++]] });
        } else if (what === "key") {
            const code = Number(steps[i++]);
            const name = { 8: "Backspace", 9: "Tab", 13: "Enter", 27: "Escape" }[code] || "";
            await send("Input.dispatchKeyEvent", { type: "rawKeyDown", windowsVirtualKeyCode: code, key: name });
            await sleep(80);
            await send("Input.dispatchKeyEvent", { type: "keyUp", windowsVirtualKeyCode: code, key: name });
        } else if (what === "type") {
            for (const letter of steps[i++]) {
                await send("Input.dispatchKeyEvent", { type: "keyDown", key: letter, text: letter, windowsVirtualKeyCode: letter.toUpperCase().charCodeAt(0) });
                await send("Input.dispatchKeyEvent", { type: "keyUp", key: letter, windowsVirtualKeyCode: letter.toUpperCase().charCodeAt(0) });
                await sleep(60);
            }
        } else {
            throw new Error("unknown step " + what);
        }
    }
    const state = await send("Runtime.evaluate", { returnByValue: true, expression:
        "JSON.stringify({playing: typeof playing !== 'undefined' && playing, why: document.getElementById('why').textContent, sound: typeof audio !== 'undefined' && audio ? audio.state : 'none'})" });
    console.log("page:", state.result.value);
} catch (e) {
    console.log("failed:", e.message);
} finally {
    for (const line of said.slice(0, 60)) console.log(line.slice(0, 300));
    // (The browser is asked to close itself, so that none of its own processes is left holding the profile.)
    try { await Promise.race([send("Browser.close"), sleep(3000)]); } catch (e) { /* closing anyway */ }
    try { socket?.close(); } catch (e) { /* closing anyway */ }
    await sleep(500);
    child.kill();
}
