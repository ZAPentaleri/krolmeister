// Part of the Krolmeister Project (2019-2026).
// The Look page: the theme of NEO's default in-game interface (its data: js/look.js), with a preview drawn from the
// theme as the player draws it: a caption, the replies, the menu and the bar over a sketch of a scene.
(function (root) {
    "use strict";
    const F = root.NeoFormat, L = root.NeoLook, T = root.NeoTheme;
    const { h, choice, form } = root.NeoForms;
    const A = () => root.NeoApp;

    const GROUPS = [
        ["Surfaces", ["ground", "surface", "raised", "line"]],
        ["Text", ["text", "muted", "mark"]],
        ["Actions", ["accent", "accent_text", "selected", "control", "control_hover", "control_line", "control_text", "disabled", "disabled_text"]],
        ["Over the scene", ["veil", "veil_text", "scrim", "scene_text", "scene_title"]],
        ["Meanings", ["danger", "warning", "success", "note"]],
        ["Paper (the journal, documents)", ["page", "page_text", "page_muted", "page_line", "page_tab"]],
        ["Working", ["graybox"]],
    ];
    const SIZES = [["radius_control", "Button corners"], ["radius_panel", "Panel corners"], ["line_thin", "Thin lines"], ["line_thick", "Thick lines"],
        ["focus_width", "Focus ring"], ["text_small", "Small text"], ["text_body", "Body text"], ["text_reply", "Replies and prompts"],
        ["text_title", "Titles"], ["text_display", "Endings and the countdown"]];
    const words = (k) => k.replace(/_/g, " ").replace(/^./, (c) => c.toUpperCase());

    // A color as CSS, from "#rrggbb" or "#rrggbbaa".
    function css(v) {
        if (!L.HEX.test(v || "")) return "#888";
        if (v.length === 7) return v;
        return "rgba(" + parseInt(v.slice(1, 3), 16) + "," + parseInt(v.slice(3, 5), 16) + "," + parseInt(v.slice(5, 7), 16) + "," + (parseInt(v.slice(7, 9), 16) / 255).toFixed(3) + ")";
    }

    // The preview: the in-game interface drawn with the theme, at the game's own size, scaled to fit.
    function drawPreview(canvas, th, g) {
        const W = Number(g.screen[0]) || 1280, H = Number(g.screen[1]) || 800, SH = Number(g.scene[1]) || H - 80;
        canvas.width = W; canvas.height = H;
        const c = canvas.getContext("2d");
        const font = (size, bold) => (bold ? "bold " : "") + size + "px Arimo, Arial, sans-serif";
        const box = (x, y, w, hh, r, face, edge, t) => {
            c.beginPath(); c.roundRect(x, y, w, hh, r);
            if (face) { c.fillStyle = css(face); c.fill(); }
            if (edge) { c.lineWidth = t || 1; c.strokeStyle = css(edge); c.beginPath(); c.roundRect(x + (t || 1) / 2, y + (t || 1) / 2, w - (t || 1), hh - (t || 1), r); c.stroke(); }
        };
        const text = (s, x, y, size, color, bold, align) => { c.font = font(size, bold); c.fillStyle = css(color); c.textAlign = align || "left"; c.textBaseline = "middle"; c.fillText(s, x, y); };
        const button = (x, y, w, hh, label, state) => {
            let face = th.control, edge = th.control_line, ink = th.control_text;
            if (state === "hover") { face = th.control_hover; edge = th.accent; }
            if (state === "disabled") { face = th.disabled; edge = th.line; ink = th.disabled_text; }
            box(x, y, w, hh, th.radius_control, face, edge, th.line_thin);
            if (state === "focus") box(x - 3, y - 3, w + 6, hh + 6, th.radius_control + 3, null, th.accent, th.focus_width);
            text(label, x + w / 2, y + hh / 2 + 1, th.text_body, ink, true, "center");
        };
        // (A sketch of a scene: wall, floor, a door.)
        c.fillStyle = "#4a5568"; c.fillRect(0, 0, W, SH);
        c.fillStyle = "#3a4252"; c.fillRect(0, SH * 0.68, W, SH * 0.32);
        c.fillStyle = "#805838"; c.fillRect(W * 0.12, SH * 0.18, W * 0.14, SH * 0.6);
        // (The bar.)
        c.fillStyle = css(th.surface); c.fillRect(0, SH, W, H - SH);
        c.fillStyle = css(th.line); c.fillRect(0, SH, W, th.line_thick);
        const size = Math.min(56, H - SH - 16);
        box(30, SH + (H - SH - size) / 2, size, size, th.radius_control, th.raised, th.mark, th.line_thick + 1);
        const bw = 84;
        ["Hint", "Journal", "Menu"].forEach((l, i) => button(W - 3 * (bw + 8) - 4 + i * (bw + 8), H - 40, bw, 32, l, i === 0 ? "hover" : ""));
        c.fillStyle = css(th.note); c.beginPath(); c.arc(W - 2 * (bw + 8) - 4 + bw - 6, H - 34, 5, 0, 7); c.fill();
        text("Day 1, 9:00 AM", W - 12, SH + 16, th.text_small + 1, th.muted, true, "right");
        // (The countdown.)
        box(W / 2 - 55, 6, 110, 34, th.radius_panel, th.veil);
        text("12:30", W / 2, 24, th.text_display - 2, th.veil_text, true, "center");
        // (A caption, and the replies.)
        const cw = W * 0.5 - 40;
        box(20, SH - 190, cw, 70, th.radius_panel, th.veil);
        text("Mr. Pell", 32, SH - 172, th.text_reply, "#d6ac40", true);
        text("The study is locked, I'm afraid.", 32, SH - 148, th.text_body, th.veil_text);
        box(20, SH - 110, cw, 96, th.radius_panel, th.veil);
        box(30, SH - 102, cw - 20, 26, th.radius_control, th.selected);
        c.fillStyle = css(th.accent); c.fillRect(30, SH - 100, 3, 22);
        text("Where might the key be?", 40, SH - 89, th.text_reply, th.text);
        text("Who else has a key?", 40, SH - 59, th.text_reply, th.veil_text);
        text("Goodbye.", 40, SH - 31, th.text_reply, th.veil_text);
        // (The menu over the scrim.)
        const mx = W * 0.58, mw = Math.min(300, W * 0.36), my = 50;
        c.fillStyle = css(th.scrim); c.fillRect(mx - 20, 0, W - mx + 20, SH);
        box(mx, my, mw, 300, th.radius_panel, th.surface, th.control_line, th.line_thick);
        text(g.title || "Menu", mx + mw / 2, my + 25, th.text_title, th.mark, true, "center");
        ["Resume", "Save", "Load", "Options", "Quit"].forEach((l, i) => button(mx + 20, my + 46 + i * 48, mw - 40, 40, l, i === 1 ? "focus" : i === 2 ? "disabled" : ""));
    }

    function pagePanel() {
        const g = A().project.game;
        g.theme = L.normalize(g.theme);
        const t = g.theme;
        const canvas = h("canvas.look-preview", { "aria-label": "The in-game interface with this look" });
        const redraw = () => drawPreview(canvas, L.resolve(t), g);
        const changed = () => { A().changed(); redraw(); };
        const colorRow = (role) => {
            const base = T.SCHEMES[t.scheme][role];
            const swatch = h("input", { type: "color", value: (t.colors[role] || base).slice(0, 7), title: "Choose " + words(role).toLowerCase() });
            const field = h("input.mono", { type: "text", value: t.colors[role] || "", placeholder: base, style: "flex: 0 0 120px; width: 120px" });
            const set = (v) => { if (v) t.colors[role] = v; else delete t.colors[role]; field.classList.toggle("bad", !!v && !L.HEX.test(v)); changed(); };
            swatch.addEventListener("input", () => { const a = (t.colors[role] || base).slice(7); field.value = swatch.value + a; set(field.value); });
            field.addEventListener("input", () => { if (L.HEX.test(field.value)) swatch.value = field.value.slice(0, 7); set(field.value.trim()); });
            const reset = h("button.small", { text: "Reset", title: "Back to the scheme's color", onclick: () => { field.value = ""; swatch.value = base.slice(0, 7); set(""); } });
            return [words(role), h("div.row", null, swatch, field, reset)];
        };
        const sizeRow = ([key, label]) => {
            const field = h("input", { type: "number", min: 0, value: t.sizes[key] == null ? "" : t.sizes[key], placeholder: String(T.SIZES[key]), style: "flex: 0 0 90px; width: 90px" });
            field.addEventListener("input", () => { if (field.value === "") delete t.sizes[key]; else t.sizes[key] = Number(field.value); changed(); });
            return [label, field];
        };
        const fontField = (key, label) => {
            const field = h("input", { type: "text", value: t[key] || "", placeholder: T.SIZES[key], list: "dl-fonts", style: "flex: 0 0 200px; width: 200px" });
            field.addEventListener("input", () => { t[key] = field.value.trim(); changed(); });
            return [label, field];
        };
        const schemeChoice = choice(t, "scheme", [["dark", "Dark"], ["light", "Light"]]);
        schemeChoice.addEventListener("change", () => { A().changed(); A().open({ kind: "look" }); });
        const el = h("div.look-page", null,
            h("h2", { text: "Look" }),
            h("p.hint", { text: "How NEO's own interface looks in this game: the menu, captions, replies, the journal, the bar, puzzle buttons and endings. Start from a scheme and change any color or size; what is left blank keeps the scheme's. The places a player clicks stay where they are whatever the look." }),
            h("div.look-body", null,
                h("div.look-form", null,
                    form([["Scheme", schemeChoice]]),
                    ...GROUPS.map(([title, roles]) => h("div", null, h("h3", { text: title }), form(roles.map(colorRow)))),
                    h("h3", { text: "Sizes" }), form(SIZES.map(sizeRow)),
                    h("h3", { text: "Typefaces" }),
                    h("p.hint", { text: "A typeface kind: arial and arial-bold are the interface's own; a game's own are named in the manifest's fonts (Extra manifest on the Game page)." }),
                    form([fontField("font", "Text"), fontField("font_bold", "Bold text")])),
                h("div.look-side", null, canvas,
                    h("p.hint", { text: "The preview: a caption, the replies (the first in focus), the menu (Save in focus, Load not available) and the bar." }))));
        redraw();
        return { el };
    }

    root.NeoPanels.look = pagePanel;
    F.extend({ tree(p, section) { section("look", "Look", null, { kind: "look" }); } });
})(typeof self !== "undefined" ? self : globalThis);
