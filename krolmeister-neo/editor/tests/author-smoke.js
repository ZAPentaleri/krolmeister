// Part of the Krolmeister Project (2019-2026).
// The inspector's self-test in a browser (tests/author-smoke.html): the sample project loaded, Play pressed, and a
// stand-in player in a frame answering the authoring link as the runtime does (the real runtime is driven by
// tests/author-link.js). Every tab drawn, and each control sends its command: a flag set, an item given, the clock
// set, a breakpoint added, a jump and a start point, a snapshot taken and restored, a hot reload after an edit, a
// pause shown and resumed, an error shown with its step.
(async function () {
    "use strict";
    const F = NeoFormat, A = NeoApp, AU = NeoAuthoring;
    const out = [];
    let failed = 0;
    const errors = [];
    window.addEventListener("error", (e) => errors.push(e.message));
    window.confirm = () => true;
    const ok = (cond, what) => { out.push((cond ? "ok   " : "FAIL ") + what); if (!cond) failed++; document.getElementById("smoke").textContent = out.join("\n") + "\nAUTHOR SMOKE RUNNING"; };
    const wait = (ms) => new Promise((r) => setTimeout(r, ms));
    const read = (path) => { const x = new XMLHttpRequest(); x.open("GET", path, false); x.send(); return x.responseText; };
    const button = (text) => [...document.querySelectorAll(".inspector button")].find((b) => b.textContent === text);
    const tab = async (name) => { button(name).click(); await wait(50); };

    // The sample project.
    const base = "../samples/three-rooms/";
    const project = F.normalize(JSON.parse(read(base + "neo-project.json")));
    const files = { "scripts/game.lua": new TextEncoder().encode(read(base + "scripts/game.lua")) };
    A.load({ project, files }, null);

    // The stand-in player: a frame that answers as the runtime does.
    const frame = document.createElement("iframe");
    frame.style.display = "none";
    frame.srcdoc = "<script>(" + function () {
        const state = { scene: "hall", facing: "north", flags: {}, vars: {}, keep: {}, items: [], journal: [], tasks: [], timers: {}, alarms: [], visited: { hall: 1 },
            clock: { day: 1, minute: 540, time: "09:00", text: "Day 1, 9:00 AM" }, playtime: 0 };
        const got = [];
        window.addEventListener("message", (e) => {
            const m = e.data;
            if (m.type === "open") { parent.postMessage({ type: "krol-author-opened", protocol: 1 }, "*"); return; }
            if (m.type === "emit") { parent.postMessage({ type: "krol-author-reply", reply: { ok: true, events: m.events } }, "*"); return; }
            if (m.type !== "krol-author") return;
            const c = m.cmd;
            got.push(c);
            const reply = { ok: true, re: c.id, events: [] };
            if (c.cmd === "hello") Object.assign(reply, { protocol: 1, state });
            if (c.cmd === "set" && c.what === "flag") { const old = state.flags[c.name]; state.flags[c.name] = c.value; reply.events.push({ ev: "change", what: "flag", key: "flag:" + c.name, name: c.name, old, new: c.value, cause: { kind: "editor" }, t: 0 }); }
            if (c.cmd === "give") state.items.push(c.item);
            if (c.cmd === "clock") Object.assign(state.clock, { day: c.day, time: c.time });
            if (c.cmd === "start") { state.scene = c.scene; Object.assign(state.flags, c.set.flags); reply.state = state; }
            if (c.cmd === "snapshot") Object.assign(reply, { state: "{ [\"scene\"] = \"hall\" }", about: { scene: state.scene, clock: state.clock.text } });
            if (c.cmd === "restore") Object.assign(reply, { restored: true, misfits: [] });
            if (c.cmd === "reload") Object.assign(reply, { picked_up: true, restart: [], notes: ["definitions made again"] });
            if (c.cmd === "eval") reply.value = 42;
            if (c.cmd === "poll" || c.cmd === "state") reply.state = state;
            if (c.cmd === "resume") reply.events.push({ ev: "resumed" });
            window.got = got;
            parent.postMessage({ type: "krol-author-reply", reply }, "*");
        });
    } + ")();<\/script>";
    document.body.append(frame);
    await new Promise((r) => { frame.onload = r; });
    const got = () => frame.contentWindow.got || [];
    const sent = (cmd) => got().filter((c) => c.cmd === cmd);
    NeoPlay.windowNow = () => frame.contentWindow;
    NeoPlay.play = () => frame.contentWindow.postMessage({ type: "open" }, "*");

    // Play: the inspector opens and says hello.
    A.play();
    await wait(300);
    const drawer = document.querySelector(".inspector");
    ok(drawer && !drawer.hidden, "Play opens the inspector");
    ok(sent("hello").length === 1, "the inspector says hello as the game opens");
    ok(/Playing/.test(drawer.textContent) && /hall/.test(drawer.textContent), "the status says the game plays, and where");

    // State: a flag set, an item given, the clock set.
    await tab("State");
    const newFlag = [...drawer.querySelectorAll("input")].find((i) => i.placeholder === "flag");
    newFlag.value = "smoke_flag";
    button("+ Set flag").click();
    await wait(300);
    ok(sent("set").some((c) => c.what === "flag" && c.name === "smoke_flag" && c.value === true), "+ Set flag sends the flag");
    await tab("State");
    button("+ Give").click();
    await wait(200);
    ok(sent("give").length === 1 && project.items.some((i) => i.id === sent("give")[0].item), "+ Give sends an item of the game");
    await tab("State");
    button("Set the clock").click();
    await wait(200);
    ok(sent("clock").length === 1, "Set the clock sends the clock");

    // History: the editor's flag change, with its cause.
    await tab("History");
    ok(/flag smoke_flag/.test(drawer.textContent) && /the editor/.test(drawer.textContent), "the history shows the change and its cause");

    // Watch: a Lua expression.
    await tab("Watch");
    const watchName = [...drawer.querySelectorAll("input")].find((i) => /Lua expression/.test(i.placeholder));
    drawer.querySelector("select").value = "lua";
    watchName.value = "6 * 7";
    button("+ Watch").click();
    await wait(400);
    ok(sent("eval").some((c) => c.code === "6 * 7") && /42/.test(drawer.textContent), "a Lua watch is asked of the game and shown");

    // Breakpoints: one on a flag.
    await tab("Breakpoints");
    const bp = [...drawer.querySelectorAll("input")].find((i) => /name \(none: any\)/.test(i.placeholder));
    bp.value = "study_open";
    [...drawer.querySelectorAll("button")].filter((b) => b.textContent === "+ Breakpoint").pop().click();
    await wait(300);
    ok(sent("breaks").some((c) => c.list.some((b) => b.kind === "flag" && b.name === "study_open")), "+ Breakpoint sends the breakpoints");
    // A step's breakpoint becomes its line.
    await tab("Breakpoints");
    const kinds = [...drawer.querySelectorAll("select")][0];
    kinds.value = "step";
    kinds.dispatchEvent(new Event("change"));
    await wait(50);
    [...drawer.querySelectorAll("button")].filter((b) => b.textContent === "+ Breakpoint").pop().click();
    await wait(300);
    const last = sent("breaks").pop();
    ok(last && last.list.some((b) => b.kind === "line" && b.source === "@game.lua" && b.line > 0), "a breakpoint on a step is sent as its line of game.lua");

    // Jump, and a start point.
    await tab("Jump");
    const sceneSel = drawer.querySelector("select");
    sceneSel.value = "study";
    sceneSel.dispatchEvent(new Event("change"));
    await wait(50);
    ok(/On the way:/.test(drawer.textContent) && /study_open/.test(drawer.textContent), "the jump shows the route and the flags it sets");
    [...drawer.querySelectorAll("button.primary")].find((b) => b.textContent === "Jump").click();
    await wait(300);
    ok(sent("start").some((c) => c.scene === "study" && c.set.flags.study_open === true && c.set.items.includes("key")), "Jump sends the scene with its route's state");
    await tab("Jump");
    window.prompt = () => "study, key used";
    button("Save as a start point…").click();
    await wait(200);
    ok(AU.readStarts(A.files).some((s) => s.name === "study, key used" && s.scene === "study"), "Save as a start point keeps it in " + AU.STARTS);

    // Snapshots.
    await tab("Snapshots");
    window.prompt = () => "smoke snapshot";
    button("Take a snapshot…").click();
    await wait(400);
    const snaps = AU.readSnapshots(A.files);
    ok(snaps.length === 1 && snaps[0].name === "smoke snapshot" && A.changedFiles.has(AU.snapshotPath("smoke snapshot")), "a snapshot is kept in the project, to be saved with it");
    await tab("Snapshots");
    button("Restore").click();
    await wait(300);
    ok(sent("restore").length === 1, "Restore sends the snapshot");

    // Hot reload after an edit.
    const before = sent("reload").length;
    A.project.scenes[0].title = "Hall (edited)";
    A.changed();
    await wait(1500);
    const rl = sent("reload");
    ok(rl.length === before + 1 && rl[rl.length - 1].files["game.lua"] && /Hall \(edited\)/.test(rl[rl.length - 1].files["game.lua"]), "an edit is sent as a hot reload");
    ok(/picked up the change/.test(drawer.textContent), "the reload's outcome is said");

    // A pause, shown and resumed; an error with its step.
    const map = AU.stepMap(A.project);
    const step = map.steps.find((s) => s.line);
    frame.contentWindow.postMessage({ type: "emit", events: [{ ev: "paused", reason: { kind: "flag", text: "flag study_open is true" } },
        { ev: "error", text: "game.lua:" + step.line + ": boom", source: "@game.lua", line: step.line, cause: { kind: "place", scene: "hall", place: "desk" } }] }, "*");
    await wait(300);
    ok(/Paused: flag study_open is true/.test(drawer.textContent) && button("Resume"), "a pause is shown, with Resume");
    button("Resume").click();
    await wait(300);
    ok(sent("resume").length === 1 && !/Paused:/.test(drawer.querySelector(".inspector-head").textContent), "Resume sends resume, and the game plays on");
    await tab("Log");
    ok(/boom/.test(drawer.textContent) && drawer.textContent.includes(step.label), "an error is shown with its step (" + step.label + ")");

    ok(errors.length === 0, "no script errors on the page" + (errors.length ? ": " + errors.join("; ") : ""));
    document.getElementById("smoke").textContent = out.join("\n") + "\n" + (failed ? "AUTHOR SMOKE FAIL" : "AUTHOR SMOKE PASS");
})().catch((e) => { document.getElementById("smoke").textContent += "\nAUTHOR SMOKE FAIL: " + e.message + "\n" + e.stack; });
