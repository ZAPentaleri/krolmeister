// Part of the Krolmeister Project (2019-2026).
// The pages of knowledge, documents and the clue board (their data: js/knowledge.js, js/clue-board.js).
//   Knowledge   the notebook's settings, the facts, the deductions and the wrong links' replies
//   Documents   a document's pages, each a picture or text, with the spots on it drawn and dragged on its preview
//   Clue board  cards and links on a board, the board's checks, and the writer's view
(function (root) {
    "use strict";
    const F = root.NeoFormat, K = root.NeoKnowledge, B = root.NeoBoard;
    const { h, text, choice, check, form, condition, steps, table } = root.NeoForms;
    const A = () => root.NeoApp;
    const page = (title, ...kids) => ({ el: h("div", null, h("h2", { text: title }), ...kids) });
    const P = root.NeoPanels;
    const changed = () => A().changed();

    // A comma list of ids bound to obj[key] (an array).
    function idList(obj, key, opts) {
        const el = h("input", { type: "text", value: (obj[key] || []).join(", "), placeholder: (opts && opts.placeholder) || "ids, separated by commas" });
        if (opts && opts.list) el.setAttribute("list", opts.list);
        el.addEventListener("input", () => { obj[key] = K.ids(el.value); changed(); });
        return el;
    }
    // Where each fact is learned and read, from the project's steps and conditions.
    function factUses(p) {
        const uses = new Map();
        const add = (id, how) => { if (!id) return; if (!uses.has(id)) uses.set(id, []); uses.get(id).push(how); };
        F.walk(p, (st, w) => { for (const s of st) if (s.kind === "learn") add(s.fact, "learned in " + F.whereText(w)); },
            (c, w) => { for (const t of c.terms) if (t.kind === "knows") add(t.fact, "read in " + F.whereText(w)); });
        for (const d of p.documents) d.pages.forEach((pg, i) => { for (const sp of pg.spots) for (const f of sp.learn) add(f, "learned on " + d.id + ", page " + (i + 1) + " (spot " + sp.id + ")"); });
        for (const d of p.knowledge.deductions) { for (const f of d.from) add(f, "linked by the deduction " + d.id); const c = K.conclusionOf(d); if (c) add(c, "concluded by the deduction " + d.id); }
        return uses;
    }

    // ── Knowledge ─────────────────────────────────────────────────────────────
    P.knowledge = function (id) {
        const p = A().project, k = p.knowledge;
        const deds = h("div");
        const renderDeds = () => {
            deds.textContent = "";
            k.deductions.forEach((d, i) => {
                const card = h("div.card" + (id === "deduction:" + d.id ? ".selected" : ""), { id: "deduction-" + d.id }, h("div.card-head", null, h("strong.grow", { text: "Deduction " + (d.id || i + 1) }),
                    h("button.small", { text: "↑", title: "Up", disabled: i === 0, onclick: () => { [k.deductions[i - 1], k.deductions[i]] = [k.deductions[i], k.deductions[i - 1]]; changed(); renderDeds(); } }),
                    h("button.small.danger", { text: "Remove", onclick: () => { k.deductions.splice(i, 1); changed(); renderDeds(); } })),
                    form([
                        ["Id", text(d, "id", { onCommit: () => A().refreshTree() })],
                        ["Links the facts", idList(d, "from", { list: "dl-facts", placeholder: "two or more facts, separated by commas" })],
                        ["Concludes", text(d, "text", { area: true, rows: 2, placeholder: "the conclusion, as the notebook shows it" })],
                        ["Or the fact", text(d, "learn", { list: "dl-facts", placeholder: "a fact it teaches instead (optional)" })],
                        ["Said when made", text(d, "say", { placeholder: "the player's words (else the conclusion)" })],
                        ["Near miss", text(d, "partial", { placeholder: "some of its facts, but not all (else the game's words)" })],
                        ["Wrong link", text(d, "wrong", { placeholder: "a link sharing one of its facts, but wrong" })],
                        ["Hint", text(d, "hint", { placeholder: "given by Hint once its facts are all known" })],
                        [null, check(d, "auto", "Made by itself once its facts are all known (no link needed)")],
                    ]),
                    steps(d.steps, { label: "step when it is made" }));
                deds.append(card);
            });
            deds.append(h("button.small", { text: "+ deduction", onclick: () => { k.deductions.push(K.newDeduction(F.freshId(k.deductions.map((x) => x.id), "deduction"))); changed(); renderDeds(); } }));
        };
        renderDeds();
        const uses = factUses(p);
        const usesList = h("ul");
        for (const f of k.facts) usesList.append(h("li", null, h("strong", { text: f.id }), ": " + ((uses.get(f.id) || []).join("; ") || "not learned anywhere yet")));
        const pg = page("Knowledge",
            h("p.hint", { text: "Facts the player learns, kept apart from flags: a Learn step (or a document's spot) teaches one, a \"Fact known\" condition reads one, and the notebook (a tab of the journal) shows them. Deductions are facts the player links in the notebook; a link the game does not name gives a reply." }),
            h("h3", { text: "The notebook" }),
            form([
                [null, check(k, "notebook", "A notebook in the journal")],
                ["Layout", choice(k, "layout", [["people", "people, each with their facts"], ["board", "a board of cards"]])],
                ["Title", text(k, "title", { placeholder: "Notebook" })],
                [null, check(k, "announce", "Show a note when a fact is learned")],
                ["Wrong link", text(k, "wrong", { placeholder: "the player's words for a link that does not connect" })],
                ["Categories", text(k, "categories", { area: true, rows: 3, placeholder: "one a line, in order: id | Name (else people, places, clues, motives, alibis)" })],
                ["Documents kept", choice(k, "documents_list", [["journal", "listed in the journal"], ["menu", "listed in the menu"], ["both", "in the journal and the menu"], ["none", "not listed"]])],
            ]),
            h("h3", { text: "Facts" }),
            table(k.facts, [{ key: "id", label: "Id", width: "150px" }, { key: "text", label: "Text", kind: "area" },
                { key: "category", label: "Category", width: "110px", opts: { list: "dl-fact-categories" } }, { key: "about", label: "About", width: "110px", opts: { list: "dl-speakers", placeholder: "who or what" } },
                { key: "source", label: "Learned from", width: "130px", opts: { placeholder: "words (else where)" } }, { key: "hidden", label: "Not shown", kind: "check", width: "70px" }],
            () => K.newFact(F.freshId(k.facts.map((f) => f.id), "fact")), { addLabel: "+ fact" }),
            h("h3", { text: "Deductions" }), deds,
            h("h3", { text: "Wrong links with words of their own" }),
            table(k.wrong_links, [{ key: "facts_text", label: "Facts (commas)", width: "260px" }, { key: "say", label: "The player says" }],
                () => ({ facts: [], facts_text: "", say: "" }), { addLabel: "+ wrong link", onChange: () => { for (const w of k.wrong_links) if (w.facts_text != null) w.facts = K.ids(w.facts_text); } }),
            h("h3", { text: "Where each fact is learned and read" }), usesList);
        for (const w of k.wrong_links) if (w.facts_text == null) Object.defineProperty(w, "facts_text", { value: w.facts.join(", "), writable: true, enumerable: false });
        if (id) setTimeout(() => { const el = document.getElementById(id.replace(":", "-")); if (el) el.scrollIntoView(); }, 0);
        return pg;
    };

    // ── Documents ─────────────────────────────────────────────────────────────
    function addDocument() {
        const p = A().project;
        const doc = K.newDocument(F.freshId(p.documents.map((d) => d.id), "document"));
        doc.title = "New document";
        p.documents.push(doc);
        changed();
        A().refreshTree();
        A().open({ kind: "documents", id: doc.id });
    }
    // A document's id changed everywhere it is named: steps, conditions, items, the clue board.
    function renameDocument(from, to) {
        const visit = (o) => {
            if (Array.isArray(o)) { o.forEach(visit); return; }
            if (!o || typeof o !== "object") return;
            for (const kk of Object.keys(o)) {
                if ((kk === "document" || kk === "read") && o[kk] === from) o[kk] = to;
                else if (o[kk] && typeof o[kk] === "object") visit(o[kk]);
            }
        };
        visit(A().project);
        const board = B.read(A().files);
        if (board) {
            for (const c of board.cards) for (const f of c.found.concat([c.needed_at])) if (f.kind === "document" && f.ref === from) f.ref = to;
            A().setFile(B.FILE, B.text(board));
        }
    }

    P.documents = function (id) {
        const p = A().project;
        const doc = id ? p.documents.find((d) => d.id === id) : null;
        if (!doc) {
            const ul = h("ul");
            for (const d of p.documents) ul.append(h("li", null, h("a", { href: "#", text: (d.title || d.id) + " (" + d.id + ")", onclick: (e) => { e.preventDefault(); A().open({ kind: "documents", id: d.id }); } }), " ", h("span.hint", { text: d.kind + ", " + d.pages.length + " page(s)" })));
            return page("Documents", h("p.hint", { text: "Readable things: letters, newspapers, files, books with pages, notes. A \"Read a document\" step opens one in the reader (a place's click, an item's Reads, a reply...); the player turns its pages, zooms, and reads its transcript. Spots on a page teach facts or run steps. Documents read are kept and listed in the journal." }),
                ul, h("button.small", { text: "+ document", onclick: addDocument }));
        }
        let at = 0;
        let sel = null;
        const pagesEl = h("div");
        const idBox = h("input", { type: "text", value: doc.id });
        idBox.addEventListener("change", () => {
            const now = idBox.value.trim();
            if (!now || now === doc.id) { idBox.value = doc.id; return; }
            if (p.documents.some((d) => d !== doc && d.id === now)) { A().toast("There is already a document named " + now + "."); idBox.value = doc.id; return; }
            const old = doc.id;
            doc.id = now;
            renameDocument(old, now);
            if (A().current && A().current.id === old) A().current.id = now;
            changed();
            A().refreshTree();
        });
        const size = Array.isArray(doc.size) ? doc.size : (doc.size = ["", ""]);
        const sizeRow = h("div.row", null, ...[0, 1].map((i) => { const b = h("input", { type: "number", value: size[i], placeholder: i ? "height" : "width", style: "width:90px;flex:0 0 90px" });
            b.addEventListener("input", () => { size[i] = b.value === "" ? "" : Number(b.value); changed(); draw(); }); return b; }), h("span.hint", { text: "in the page's own points; blank: the picture's size, else 850 by 1100" }));

        const canvas = h("canvas.doc-canvas", { width: 425, height: 550, title: "Drag to draw a spot; drag a spot to move it, its corner to size it" });
        const side = h("div");
        const pageSize = (pg) => {
            if (Number(size[0]) > 0 && Number(size[1]) > 0) return [Number(size[0]), Number(size[1])];
            const img = pg.picture && A().image(pg.picture, draw);
            if (img) return [img.naturalWidth, img.naturalHeight];
            return [850, 1100];
        };
        let view = { s: 0.5, ox: 0, oy: 0 };
        function draw() {
            const pg = doc.pages[at];
            if (!pg) return;
            const [pw, ph] = pageSize(pg);
            const W = 460, H = 560;
            const s = Math.min(W / pw, H / ph);
            canvas.width = Math.round(pw * s); canvas.height = Math.round(ph * s);
            view = { s, pw, ph };
            const g = canvas.getContext("2d");
            const paper = (pg.paper || doc.paper) && F.PALETTE[pg.paper || doc.paper] ? "rgb(" + F.PALETTE[pg.paper || doc.paper].join(",") + ")" : (pg.paper || doc.paper || "#f4eedc");
            g.fillStyle = paper; g.fillRect(0, 0, canvas.width, canvas.height);
            const img = pg.picture && A().image(pg.picture, draw);
            if (img) g.drawImage(img, 0, 0, canvas.width, canvas.height);
            const margin = 56 * s;
            let y = margin;
            g.fillStyle = "#1c1e26";
            const wrap = (str, size, bold) => {
                g.font = (bold ? "600 " : "") + Math.max(6, size * s) + "px Arimo, Arial, sans-serif";
                for (const para of String(str).split("\n")) {
                    let line = "";
                    for (const word of para.split(" ")) {
                        const t = line ? line + " " + word : word;
                        if (g.measureText(t).width > canvas.width - 2 * margin && line) { g.fillText(line, margin, y + size * s); y += size * s * 1.25; line = word; } else line = t;
                    }
                    g.fillText(line, margin, y + size * s); y += size * s * 1.25;
                }
            };
            if (pg.heading) { wrap(pg.heading, 30, true); y += 18 * s; }
            if (pg.text) wrap(pg.text, Number(pg.text_size) || 20, false);
            for (const sp of pg.spots) {
                const r = sp.rect;
                g.strokeStyle = sp === sel ? "#ffd75e" : "#5ee0a0"; g.lineWidth = sp === sel ? 3 : 2;
                g.strokeRect(r[0] * s, r[1] * s, r[2] * s, r[3] * s);
                g.fillStyle = "rgba(20,22,30,.78)"; g.font = "11px sans-serif";
                const tw = g.measureText(sp.id).width + 6;
                g.fillRect(r[0] * s, r[1] * s, tw, 14); g.fillStyle = "#fafafa"; g.fillText(sp.id, r[0] * s + 3, r[1] * s + 11);
            }
        }
        // (Dragging on the preview: a new spot, or moving or sizing the one under the pointer.)
        let drag = null;
        const at2 = (e) => { const b = canvas.getBoundingClientRect(); return [(e.clientX - b.left) / view.s, (e.clientY - b.top) / view.s]; };
        canvas.addEventListener("mousedown", (e) => {
            const pg = doc.pages[at];
            const [x, y] = at2(e);
            const hit = pg.spots.slice().reverse().find((sp) => x >= sp.rect[0] && y >= sp.rect[1] && x < sp.rect[0] + sp.rect[2] && y < sp.rect[1] + sp.rect[3]);
            if (hit) {
                sel = hit;
                const corner = x > hit.rect[0] + hit.rect[2] - 14 / view.s && y > hit.rect[1] + hit.rect[3] - 14 / view.s;
                drag = { spot: hit, x, y, rect: hit.rect.slice(), mode: corner ? "size" : "move" };
            } else {
                const sp = K.newSpot(F.freshId(doc.pages.flatMap((q) => q.spots.map((z) => z.id)), "spot"));
                sp.rect = [Math.round(x), Math.round(y), 1, 1];
                pg.spots.push(sp);
                sel = sp;
                drag = { spot: sp, x, y, rect: sp.rect.slice(), mode: "size", fresh: true };
            }
            renderSide(); draw();
            root.addEventListener("mousemove", onMove);
            root.addEventListener("mouseup", onUp);
        });
        function onMove(e) {
            if (!drag) return;
            const [x, y] = at2(e);
            const r = drag.spot.rect, dx = x - drag.x, dy = y - drag.y;
            if (drag.mode === "move") { r[0] = Math.round(drag.rect[0] + dx); r[1] = Math.round(drag.rect[1] + dy); }
            else { r[2] = Math.max(4, Math.round(drag.rect[2] + dx)); r[3] = Math.max(4, Math.round(drag.rect[3] + dy)); }
            draw();
        }
        function onUp() {
            root.removeEventListener("mousemove", onMove);
            root.removeEventListener("mouseup", onUp);
            if (!drag) return;
            const sp = drag.spot;
            if (drag.fresh && (sp.rect[2] < 8 || sp.rect[3] < 8)) { const pg = doc.pages[at]; pg.spots.splice(pg.spots.indexOf(sp), 1); sel = null; }
            drag = null;
            changed(); renderSide(); draw();
        }
        function renderSide() {
            side.textContent = "";
            const pg = doc.pages[at];
            if (!pg) return;
            side.append(form([
                ["Picture", text(pg, "picture", { list: "dl-pictures", placeholder: "a PNG of the page (optional)", onCommit: draw })],
                ["Heading", text(pg, "heading", { onChange: draw })],
                ["Text", text(pg, "text", { area: true, rows: 6, placeholder: "the page's words (drawn over the paper, or over the picture)", onChange: draw })],
                ["Typeface", text(pg, "font", { list: "dl-fonts", placeholder: "the document's" })],
                ["Text size", text(pg, "text_size", { number: true, placeholder: "fitted", onChange: draw })],
                ["Text color", text(pg, "color", { list: "dl-colors", placeholder: "the document's" })],
                ["Paper", text(pg, "paper", { list: "dl-colors", placeholder: "the document's", onChange: draw })],
                ["Transcript", text(pg, "read", { area: true, rows: 3, placeholder: "what Read shows (else the page's text)" })],
            ]));
            side.append(h("h3", { text: "Spots on this page" }));
            if (!pg.spots.length) side.append(h("p.hint", { text: "Drag on the page to draw one." }));
            pg.spots.forEach((sp, i) => {
                const open = sp === sel;
                const head = h("div.card-head", null, h("strong.grow", { text: sp.id + (sp.label ? " (" + sp.label + ")" : ""), style: "cursor:pointer", onclick: () => { sel = open ? null : sp; renderSide(); draw(); } }),
                    h("button.small.danger", { text: "Remove", onclick: () => { pg.spots.splice(i, 1); if (sel === sp) sel = null; changed(); renderSide(); draw(); } }));
                const card = h("div.card.nested" + (open ? ".selected" : ""), null, head);
                if (open) {
                    card.append(form([
                        ["Id", text(sp, "id", { onChange: draw })],
                        ["Label", text(sp, "label", { placeholder: "shown under the pointer (optional)" })],
                        ["Teaches", idList(sp, "learn", { list: "dl-facts", placeholder: "facts, separated by commas" })],
                        ["The player says", text(sp, "say", { placeholder: "a line (optional)" })],
                    ]), condition(sp.when, "There when"), steps(sp.steps, { label: "step on a click" }));
                }
                side.append(card);
            });
        }
        const renderPages = () => {
            pagesEl.textContent = "";
            const tabs = h("div.tabs");
            doc.pages.forEach((pg, i) => tabs.append(h("button.small" + (i === at ? ".on" : ""), { text: "Page " + (i + 1), onclick: () => { at = i; sel = null; renderPages(); } })));
            const tools = h("div.row", null, tabs,
                h("button.small", { text: "+ page", onclick: () => { doc.pages.splice(at + 1, 0, K.newPage()); at++; changed(); renderPages(); } }),
                h("button.small", { text: "↑ earlier", disabled: at === 0, onclick: () => { [doc.pages[at - 1], doc.pages[at]] = [doc.pages[at], doc.pages[at - 1]]; at--; changed(); renderPages(); } }),
                h("button.small.danger", { text: "Remove page", disabled: doc.pages.length < 2, onclick: () => { doc.pages.splice(at, 1); at = Math.max(0, at - 1); changed(); renderPages(); } }));
            pagesEl.append(tools, h("div.doc-body", null, h("div.doc-preview", null, canvas), h("div.doc-side", null, side)));
            renderSide(); draw();
        };
        renderPages();
        return page("Document " + doc.id,
            h("div.row", null, h("button.small.danger", { text: "Remove document", onclick: () => {
                if (!confirm("Remove the document '" + doc.id + "'? Steps that read it stay, and the checks will list them.")) return;
                p.documents.splice(p.documents.indexOf(doc), 1); changed(); A().refreshTree(); A().open({ kind: "documents" });
            } })),
            form([
                ["Id", idBox],
                ["Title", text(doc, "title", { onCommit: () => A().refreshTree() })],
                ["Kind", choice(doc, "kind", K.KINDS)],
                ["Typeface", text(doc, "font", { list: "dl-fonts", placeholder: "arial; or a kind the manifest's fonts name (handwriting...)" })],
                ["Paper", text(doc, "paper", { list: "dl-colors", placeholder: "paper" })],
                ["Text color", text(doc, "text_color", { list: "dl-colors", placeholder: "ink" })],
                ["Page size", sizeRow],
                [null, check(doc, "keep", "Kept once read (listed with the documents)")],
                [null, check(doc, "list", "Shown in the list of documents kept")],
                [null, check(doc, "remember_page", "Opens again at the page last read")],
            ]),
            h("h3", { text: "Pages" }), pagesEl,
            h("h3", { text: "Steps" }),
            h("div.card", null, h("div.card-head", null, h("strong", { text: "When it opens" })), steps(doc.on_open, { label: "step" })),
            h("div.card", null, h("div.card-head", null, h("strong", { text: "When it closes" })), steps(doc.on_close, { label: "step" })));
    };

    // ── the clue board ────────────────────────────────────────────────────────
    function BoardView() {
        const p = A().project;
        this.board = B.read(A().files) || Object.assign(B.newBoard(), { title: p.game.title });
        this.sel = null;
        this.linking = null;
        this.el = h("div.board-page");
        this.render();
    }
    BoardView.prototype.save = function () { A().setFile(B.FILE, B.text(this.board)); };
    BoardView.prototype.problems = function () {
        let ctx = {};
        try { ctx = B.projectContext(A().project, A().files); } catch (e) { ctx = {}; }
        return B.check(this.board, ctx);
    };
    BoardView.prototype.render = function () {
        const v = this, b = this.board;
        this.el.textContent = "";
        const add = h("select", { title: "Add a card" }, h("option", { value: "", text: "+ card" }), ...Object.entries(B.TYPES).map(([k, t]) => h("option", { value: k, text: t.label })));
        add.addEventListener("change", () => {
            if (!add.value) return;
            const c = B.newCard(F.freshId(b.cards.map((x) => x.id), add.value), add.value);
            c.title = B.TYPES[add.value].label;
            c.x = 40 + (b.cards.length % 6) * 190; c.y = 40 + Math.floor(b.cards.length / 6) * 130;
            b.cards.push(c);
            v.sel = c;
            v.save(); v.render();
        });
        const top = h("div.scene-top", null, h("strong", { text: "Clue board" }), text(b, "title", { placeholder: "the mystery's title", width: "220px", onChange: () => v.save() }), add,
            h("button.small", { text: this.linking ? "Pick the card to link to…" : "Link…", disabled: !this.sel, title: "Link the card picked to another", onclick: () => { v.linking = v.linking ? null : v.sel; v.render(); } }),
            h("button.small", { text: "Progression", onclick: () => A().open({ kind: "progress" }) }),
            h("button.small", { text: "Writer's view", title: "A printable page of the mystery, for writers", onclick: () => v.writers() }));
        const area = h("div.board-area");
        const inner = h("div.board-inner");
        const W = Math.max(1600, ...b.cards.map((c) => c.x + 240)), H = Math.max(900, ...b.cards.map((c) => c.y + 160));
        inner.style.width = W + "px"; inner.style.height = H + "px";
        const SVG = "http://www.w3.org/2000/svg";
        const svg = document.createElementNS(SVG, "svg");
        svg.setAttribute("width", W); svg.setAttribute("height", H); svg.classList.add("board-links");
        const els = new Map();
        const mid = (c) => [c.x + 85, c.y + 40];
        const drawLinks = () => {
            svg.textContent = "";
            for (const l of b.links) {
                const a = b.cards.find((c) => c.id === l.from), z = b.cards.find((c) => c.id === l.to);
                if (!a || !z) continue;
                const [x1, y1] = mid(a), [x2, y2] = mid(z);
                const line = document.createElementNS(SVG, "line");
                for (const [k, val] of Object.entries({ x1, y1, x2, y2 })) line.setAttribute(k, val);
                line.setAttribute("class", "board-link");
                svg.append(line);
                if (l.label) {
                    const t = document.createElementNS(SVG, "text");
                    t.setAttribute("x", (x1 + x2) / 2); t.setAttribute("y", (y1 + y2) / 2 - 4); t.setAttribute("class", "board-link-label");
                    t.textContent = l.label; svg.append(t);
                }
            }
        };
        drawLinks();
        inner.append(svg);
        const problems = this.problems();
        const bad = new Set(problems.filter((x) => x.card && x.level !== "note").map((x) => x.card));
        for (const c of b.cards) {
            const t = B.TYPES[c.type] || B.TYPES.note;
            const el = h("div.board-card" + (c === this.sel ? ".selected" : "") + (bad.has(c.id) ? ".bad" : ""), { style: "left:" + c.x + "px;top:" + c.y + "px;border-top-color:" + t.color, title: c.id },
                h("div.board-type", { text: t.label + (c.found.length ? " · found at " + c.found.length : "") }), h("div.board-title", { text: c.title || c.id }),
                c.text ? h("div.board-text", { text: c.text }) : null);
            el.addEventListener("mousedown", (e) => {
                e.preventDefault();
                if (v.linking && v.linking !== c) {
                    if (!b.links.some((l) => (l.from === v.linking.id && l.to === c.id) || (l.to === v.linking.id && l.from === c.id))) b.links.push({ from: v.linking.id, to: c.id, label: "" });
                    v.linking = null; v.sel = c; v.save(); v.render(); return;
                }
                const start = { x: e.clientX, y: e.clientY, cx: c.x, cy: c.y, moved: false };
                const move = (ev) => {
                    const dx = ev.clientX - start.x, dy = ev.clientY - start.y;
                    if (Math.abs(dx) + Math.abs(dy) > 3) start.moved = true;
                    c.x = Math.max(0, Math.round(start.cx + dx)); c.y = Math.max(0, Math.round(start.cy + dy));
                    el.style.left = c.x + "px"; el.style.top = c.y + "px";
                    drawLinks();
                };
                const up = () => {
                    root.removeEventListener("mousemove", move); root.removeEventListener("mouseup", up);
                    v.sel = c;
                    if (start.moved) v.save();
                    v.render();
                };
                root.addEventListener("mousemove", move); root.addEventListener("mouseup", up);
            });
            els.set(c.id, el);
            inner.append(el);
        }
        area.append(inner);
        const side = h("div.scene-side");
        this.renderSide(side, problems);
        this.el.append(top, h("div.scene-body", null, area, side));
    };
    BoardView.prototype.renderSide = function (side, problems) {
        const v = this, b = this.board, c = this.sel;
        const save = () => v.save();
        if (c && b.cards.includes(c)) {
            const oldId = c.id;
            const kinds = (list) => list.map((k) => [k, k]);
            const foundEl = h("div");
            const renderFound = () => {
                foundEl.textContent = "";
                c.found.forEach((f, i) => foundEl.append(h("div.term", null, choice(f, "kind", kinds(B.FOUND_KINDS), { onChange: () => { save(); renderFound(); } }),
                    text(f, "ref", { list: refList(f.kind), placeholder: B.REF_HINT[f.kind] || "id", onChange: save }),
                    h("button.small.danger", { text: "Remove", onclick: () => { c.found.splice(i, 1); save(); renderFound(); } }))));
                foundEl.append(h("button.small", { text: "+ found at", onclick: () => { c.found.push({ kind: "fact", ref: "" }); save(); renderFound(); } }));
            };
            renderFound();
            const links = h("ul");
            b.links.forEach((l, i) => {
                if (l.from !== c.id && l.to !== c.id) return;
                const other = b.cards.find((x) => x.id === (l.from === c.id ? l.to : l.from));
                links.append(h("li", null, (other ? other.title || other.id : "?") + " ", text(l, "label", { placeholder: "label (optional)", width: "140px", onChange: save }),
                    h("button.small.danger", { text: "Remove", onclick: () => { b.links.splice(i, 1); save(); v.render(); } })));
            });
            side.append(h("h3", { text: (B.TYPES[c.type] || { label: c.type }).label }),
                form([
                    ["Id", text(c, "id", { onCommit: (now) => { for (const l of b.links) { if (l.from === oldId) l.from = now; if (l.to === oldId) l.to = now; } save(); v.render(); } })],
                    ["Type", choice(c, "type", Object.entries(B.TYPES).map(([k, t]) => [k, t.label]), { onChange: () => { save(); v.render(); } })],
                    ["Title", text(c, "title", { onChange: save, onCommit: () => v.render() })],
                    ["Text", text(c, "text", { area: true, rows: 3, onChange: save, onCommit: () => v.render() })],
                ]),
                ["clue", "red_herring", "alibi", "motive", "means", "opportunity"].includes(c.type) ? h("div", null, h("h3", { text: "Found at" }), foundEl) : null,
                c.type === "truth" || c.type === "clue" ? h("div", null, h("h3", { text: c.type === "truth" ? "Where the solution is needed" : "Needed at (else where the solution is)" }),
                    h("div.term", null, choice(c.needed_at, "kind", B.NEEDED_KINDS.map((k) => [k, k]), { empty: c.type === "truth" ? "the win" : "the solution's", onChange: save }),
                        text(c.needed_at, "ref", { placeholder: "id", onChange: save }))) : null,
                h("h3", { text: "Links" }), links,
                h("div.row", null, h("button.small.danger", { text: "Remove card", onclick: () => { b.cards.splice(b.cards.indexOf(c), 1); b.links = b.links.filter((l) => l.from !== c.id && l.to !== c.id); v.sel = null; save(); v.render(); } })));
        } else side.append(h("p.hint", { text: "Plan the mystery: the truth, the suspects with their motives, means and opportunities, the clues and red herrings that point at them, the alibis that clear them. Link each clue to where the player finds it. Pick a card to edit it; Link… joins it to another." }));
        side.append(h("h3", { text: "The board's checks" }));
        const ul = h("ul.problems-list");
        if (!problems.length) side.append(h("p.hint", { text: "Nothing found." }));
        for (const x of problems) {
            const li = h("li", null, h("span.lv-" + x.level, { text: x.level + " " }), x.text);
            if (x.card) li.addEventListener("click", () => { v.sel = b.cards.find((k) => k.id === x.card) || null; v.render(); });
            ul.append(li);
        }
        side.append(ul);
    };
    function refList(kind) {
        return { scene: "dl-scenes", conversation: "dl-conversations", document: "dl-documents", puzzle: "dl-puzzles", item: "dl-items", fact: "dl-facts", deduction: "dl-deductions" }[kind] || "";
    }
    BoardView.prototype.writers = function () {
        const html = B.writersView(this.board, A().project, this.problems());
        const url = URL.createObjectURL(new Blob([html], { type: "text/html" }));
        const w = root.open(url, "_blank");
        if (!w) A().toast("The writer's view could not open a window: allow pop-ups for the editor.");
        setTimeout(() => URL.revokeObjectURL(url), 60000);
    };
    BoardView.prototype.dispose = function () {};
    P.board = function (id) {
        const v = new BoardView();
        if (id) { v.sel = v.board.cards.find((c) => c.id === id) || null; v.render(); }
        v.fill = true;
        return v;
    };

    root.NeoKnowledgePages = { addDocument, BoardView };
})(typeof self !== "undefined" ? self : globalThis);
