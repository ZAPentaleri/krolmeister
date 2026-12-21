// Part of the Krolmeister Project (2019-2026).
// The pages for the credits and the achievements (the release's own model is in js/release.js).
(function (root) {
    "use strict";
    const F = root.NeoFormat, R = root.NeoRelease;
    const { h, text, choice, check, form, condition, table } = root.NeoForms;
    const A = () => root.NeoApp;
    const page = (title, ...kids) => ({ el: h("div.release-page", null, h("h2", { text: title }), ...kids) });
    const P = root.NeoPanels;

    // ── the credits ───────────────────────────────────────────────────────────
    P.credits = function () {
        const p = A().project;
        const c = p.credits;
        const list = h("div.credit-sections");
        const render = () => {
            list.textContent = "";
            c.sections.forEach((s, i) => {
                const head = h("div.row", null,
                    h("strong", { text: "Section " + (i + 1) }),
                    text(s, "title", { placeholder: "its heading, as Story or Music", width: "260px" }),
                    choice(s, "kind", [["", "people and roles"], ["music", "music"], ["art", "art"], ["thanks", "thanks"]], { title: "What the section credits: for the music and art, a row is a piece and who made it" }),
                    text(s, "picture", { list: "dl-pictures", placeholder: "a picture above it (optional)", width: "220px" }),
                    h("span.tools", null,
                        h("button.small", { text: "↑", title: "Up", disabled: i === 0, onclick: () => { [c.sections[i - 1], c.sections[i]] = [c.sections[i], c.sections[i - 1]]; A().changed(); render(); } }),
                        h("button.small", { text: "↓", title: "Down", disabled: i === c.sections.length - 1, onclick: () => { [c.sections[i + 1], c.sections[i]] = [c.sections[i], c.sections[i + 1]]; A().changed(); render(); } }),
                        h("button.small.danger", { text: "✕", title: "Remove the section", onclick: () => { c.sections.splice(i, 1); A().changed(); render(); } })));
                const piece = s.kind === "music" || s.kind === "art";
                const rows = table(s.lines, [
                    { key: "role", label: piece ? (s.kind === "music" ? "Piece" : "Work") : "Role", width: "220px", opts: { placeholder: piece ? "its title" : "as Writer" } },
                    { key: "names", label: piece ? "By (one a line)" : "Names (one a line)", kind: "area" },
                    { key: "note", label: piece ? "License or source" : "Note", width: "220px" },
                ], () => R.newLine(), { addLabel: "+ row" });
                list.append(h("div.card.credit-section", null, head, rows));
            });
            list.append(h("div.row", null,
                h("button.small", { text: "+ section", onclick: () => { c.sections.push(R.newSection("")); A().changed(); render(); } }),
                h("button.small", { text: "+ music credits", onclick: () => { c.sections.push(R.newSection("music")); A().changed(); render(); } }),
                h("button.small", { text: "+ art credits", onclick: () => { c.sections.push(R.newSection("art")); A().changed(); render(); } }),
                h("button.small", { text: "+ thanks", onclick: () => { c.sections.push(R.newSection("thanks")); A().changed(); render(); } })));
        };
        render();
        return page("Credits",
            h("p.hint", { text: "The credits are shown after the game is won, before its ending box, and from the menu's Credits. Each section is a heading and its rows: a role and the names under it, or (for music and art) a piece and who made it." }),
            form([
                [null, check(c, "on", "The game has credits")],
                ["Heading", text(c, "title", { placeholder: "Credits" })],
                ["Shown as", h("div.row", null, choice(c, "style", [["scroll", "scrolling up the screen"], ["pages", "a page for each section"]]),
                    "speed", text(c, "speed", { number: true, width: "70px", title: "points a second, as it scrolls" }),
                    "page time", text(c, "page_ms", { number: true, width: "90px", title: "milliseconds before the next page; 0: a click" }), h("span.hint", { text: "ms (0: Next)" }))],
                ["Music", text(c, "music", { list: "dl-sounds", placeholder: "the credits' own music (optional)" })],
                ["Background", text(c, "background", { list: "dl-pictures", placeholder: "a color, as #101418, or a picture" })],
                ["Last line", text(c, "closing", { placeholder: "as Thank you for playing." })],
                [null, check(c, "after_ending", "Shown when the game is won")],
                [null, check(c, "in_menu", "Credits in the menu")],
            ]),
            h("h3", { text: "Sections" }), list);
    };

    // ── the achievements ──────────────────────────────────────────────────────
    R.addAchievement = function () {
        const p = A().project;
        const id = F.freshId(p.achievements.map((a) => a.id), "achievement");
        p.achievements.push(Object.assign(R.newAchievement(id), { name: "New achievement" }));
        A().changed();
        A().refreshTree();
        A().open({ kind: "achievement", id });
    };
    P.achievements = function () {
        const p = A().project;
        const ul = h("ul.release-list");
        for (const a of p.achievements) {
            const how = (R.HOWS.find((x) => x[0] === a.how) || ["", a.how])[1];
            ul.append(h("li", null, h("a", { href: "#", text: (a.name || a.id) + " (" + a.id + ")", onclick: (e) => { e.preventDefault(); A().open({ kind: "achievement", id: a.id }); } }),
                " " + how + (a.hidden ? ", hidden" : "")));
        }
        return page("Achievements",
            h("p.hint", { text: "Achievements are the player's: kept across saves and new games, listed from the menu's Achievements, and announced in a notice when earned. A hidden one shows only as Hidden achievement until earned. The Export page writes a table of them for a store to map." }),
            p.achievements.length ? ul : h("p.hint", { text: "None yet." }),
            h("div.row", null, h("button", { text: "+ achievement", onclick: () => R.addAchievement() })));
    };
    P.achievement = function (id) {
        const p = A().project;
        const a = p.achievements.find((x) => x.id === id);
        if (!a) return P.achievements();
        const how = h("div");
        const renderHow = () => {
            how.textContent = "";
            if (a.how === "condition") how.append(condition(a.when, "Earned when"));
            else if (a.how === "count") how.append(h("div.row", null, "earned when the variable", text(a, "count_var", { list: "dl-vars", placeholder: "variable", width: "160px" }),
                "reaches", text(a, "count_goal", { number: true, width: "80px" }), h("span.hint", { text: "(the list shows how far the player has got)" })));
            else if (a.how === "win") how.append(h("p.hint", { text: "Earned as the game is won." }));
            else how.append(h("p.hint", { text: "Earned by an Award achievement step: put one where it is earned (a click, a reply, a puzzle solved…)." }));
        };
        renderHow();
        const idBox = h("input", { type: "text", value: a.id });
        idBox.addEventListener("change", () => {
            const now = idBox.value.trim();
            if (!now || now === a.id) { idBox.value = a.id; return; }
            if (p.achievements.some((x) => x !== a && x.id === now)) { A().toast("There is already an achievement named " + now + "."); idBox.value = a.id; return; }
            const old = a.id;
            a.id = now;
            F.walk(p, (st) => { for (const s of st || []) if (s.kind === "award" && s.achievement === old) s.achievement = now; });
            A().current.id = now;
            A().changed();
            A().refreshTree();
        });
        return page("Achievement",
            form([
                ["Id", idBox],
                ["Name", text(a, "name", { onChange: () => A().refreshTree() })],
                ["Description", text(a, "description", { area: true, rows: 2, placeholder: "what it is for, as the list shows it" })],
                ["Icon", text(a, "icon", { list: "dl-pictures", placeholder: "a square PNG (optional: a medal is drawn)" })],
                [null, check(a, "hidden", "Hidden until earned")],
                ["Earned", choice(a, "how", R.HOWS, { onChange: renderHow })],
            ]),
            how,
            h("div.row", null, h("button.danger", { text: "Remove this achievement", onclick: () => {
                if (!confirm("Remove the achievement '" + a.id + "'?")) return;
                p.achievements.splice(p.achievements.indexOf(a), 1);
                A().changed(); A().refreshTree(); A().open({ kind: "achievements" });
            } })));
    };
})(typeof self !== "undefined" ? self : globalThis);
