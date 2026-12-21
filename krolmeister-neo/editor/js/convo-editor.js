// Part of the Krolmeister Project (2019-2026).
// The conversation editor: the conversation as a tree from its start (each part's lines, then its replies and
// where each leads), with the part picked edited beside it: its lines, what it does, its replies with their
// conditions, lines, steps, and where they lead.
(function (root) {
    "use strict";
    const F = root.NeoFormat;
    const { h, text, choice, check, form, condition, steps, lines } = root.NeoForms;
    const A = () => root.NeoApp;

    function ConvoEditor(conv) {
        this.conv = conv;
        this.node = conv.nodes.find((n) => n.id === conv.start) || conv.nodes[0] || null;
        this.tree = h("div.convo-tree");
        this.edit = h("div.convo-edit");
        this.el = h("div", null, this.head(), h("div.convo", null, h("div", null, this.tree, h("div.row", { style: "margin-top:6px" },
            h("button.small", { text: "+ part", onclick: () => this.addNode() }))), this.edit));
        this.renderTree();
        this.renderEdit();
    }
    ConvoEditor.prototype.dispose = function () {};

    ConvoEditor.prototype.head = function () {
        const c = this.conv;
        return h("div", null, h("div.card-head", null, h("h2.grow", { text: "Conversation " + c.id }),
            h("button.small.danger", { text: "Remove conversation", onclick: () => A().removeThing("conversation", c.id) })),
        form([
            ["Id", A().idField("conversation", c)],
            ["With", text(c, "with", { list: "dl-characters", placeholder: "the character talked to (says lines with no speaker)" })],
            ["Starts at", text(c, "start", { list: "dl-nodes-" + c.id, onChange: () => this.renderTree() })],
            ["Picture", text(c, "picture", { list: "dl-pictures", placeholder: "the one talked to (else sketched over a sketch scene)" })],
        ]), h("h3", { text: "When it ends" }), steps(c.on_end), h("h3", { text: "Parts" }));
    };

    ConvoEditor.prototype.nodeList = function () {
        let dl = document.getElementById("dl-nodes-" + this.conv.id);
        if (!dl) { dl = h("datalist", { id: "dl-nodes-" + this.conv.id }); document.body.append(dl); }
        dl.textContent = "";
        for (const n of this.conv.nodes) dl.append(h("option", { value: n.id }));
    };

    // The tree: from the start, each part once (a part met again shows as a link back), then parts no path reaches.
    ConvoEditor.prototype.renderTree = function () {
        this.nodeList();
        const t = this.tree;
        t.textContent = "";
        const nodes = new Map(this.conv.nodes.map((n) => [n.id, n]));
        const shown = new Set();
        const row = (depth, content, node, cls) => {
            const el = h("div.n" + (cls ? "." + cls : "") + (node && node === this.node ? ".on" : ""), { style: "padding-left:" + (8 + depth * 14) + "px" }, ...content);
            if (node) el.addEventListener("click", () => { this.node = node; this.renderTree(); this.renderEdit(); });
            t.append(el);
        };
        const firstLine = (n) => (n.say[0] ? n.say[0].text : "(no lines)");
        const walk = (id, depth) => {
            const n = nodes.get(id);
            if (!n) { row(depth, [h("span.lv-error", { text: "missing part " + id })]); return; }
            if (shown.has(id)) { row(depth, [h("span.link", { text: "↩ " + id })], n); return; }
            shown.add(id);
            row(depth, [h("strong", { text: id }), " ", h("span", { text: firstLine(n) })], n);
            n.replies.forEach((r, i) => {
                const lead = r.done ? " ■ ends" : r.go ? " → " + r.go : "";
                row(depth + 1, [h("span.r", { text: (i + 1) + ". " + (r.text || "(no text)") + (r.when.terms.length ? " [when]" : "") + (r.once ? " [once]" : "") }), h("span.link", { text: lead })], n);
                if (r.go && depth < 12) walk(r.go, depth + 2);
            });
            if (n.go) { row(depth + 1, [h("span.link", { text: "→ " + n.go })], n); walk(n.go, depth + 1); }
        };
        if (this.conv.start) walk(this.conv.start, 0);
        const orphans = this.conv.nodes.filter((n) => !shown.has(n.id));
        if (orphans.length) {
            row(0, [h("span.lv-warning", { text: "Not reached from the start:" })]);
            for (const n of orphans) walk(n.id, 1);
        }
    };

    ConvoEditor.prototype.addNode = function () {
        const id = F.freshId(this.conv.nodes.map((n) => n.id), "part");
        const n = F.newNode(id);
        this.conv.nodes.push(n);
        this.node = n;
        A().changed();
        this.renderTree(); this.renderEdit();
    };

    ConvoEditor.prototype.renderEdit = function () {
        const e = this.edit;
        e.textContent = "";
        const n = this.node;
        if (!n) { e.append(h("p.hint", { text: "No parts yet: add one." })); return; }
        const c = this.conv;
        const refresh = () => this.renderTree();
        const idBox = h("input", { type: "text", value: n.id });
        idBox.addEventListener("change", () => {
            const old = n.id, now = idBox.value.trim();
            if (!now || now === old || c.nodes.some((x) => x.id === now)) { idBox.value = old; return; }
            n.id = now;
            if (c.start === old) c.start = now;
            for (const x of c.nodes) { if (x.go === old) x.go = now; for (const r of x.replies) if (r.go === old) r.go = now; }
            A().changed();
            this.renderTree(); this.renderEdit();
        });
        e.append(h("div.card", null,
            h("div.card-head", null, h("strong.grow", { text: "Part " + n.id + (c.start === n.id ? " (the start)" : "") }),
                c.start === n.id ? null : h("button.small", { text: "Make it the start", onclick: () => { c.start = n.id; A().changed(); this.renderTree(); this.renderEdit(); } }),
                h("button.small.danger", { text: "Remove part", onclick: () => {
                    if (!confirm("Remove the part '" + n.id + "' and its replies?")) return;
                    c.nodes.splice(c.nodes.indexOf(n), 1);
                    this.node = c.nodes[0] || null;
                    A().changed(); this.renderTree(); this.renderEdit();
                } })),
            form([["Id", idBox], ["Then goes to", text(n, "go", { list: "dl-nodes-" + c.id, placeholder: "where there are no replies (optional)", onChange: refresh })]]),
            h("h3", { text: "Lines said" }), lines(n.say, { whoHint: c.with || "who" }),
            h("h3", { text: "What it does" }), steps(n.steps)));
        e.append(h("h3", { text: "Replies" }));
        const replies = h("div");
        const renderReplies = () => {
            replies.textContent = "";
            n.replies.forEach((r, i) => {
                replies.append(h("div.card", null,
                    h("div.card-head", null, h("strong", { text: (i + 1) + "." }), text(r, "text", { placeholder: "what the player says", onChange: refresh }),
                        h("button.small", { text: "↑", disabled: i === 0, onclick: () => { [n.replies[i - 1], n.replies[i]] = [n.replies[i], n.replies[i - 1]]; A().changed(); renderReplies(); refresh(); } }),
                        h("button.small.danger", { text: "✕", onclick: () => { n.replies.splice(i, 1); A().changed(); renderReplies(); refresh(); } })),
                    h("div.row", null, check(r, "once", "Once only", { onChange: refresh }), check(r, "quiet", "Not said aloud"),
                        check(r, "done", "Ends the conversation", { onChange: refresh }),
                        h("span", { text: "Leads to" }), text(r, "go", { list: "dl-nodes-" + c.id, placeholder: "back to these replies", onChange: refresh }),
                        h("button.small", { text: "New part", title: "Make a new part this reply leads to", onclick: () => {
                            const id = F.freshId(c.nodes.map((x) => x.id), "part");
                            c.nodes.push(F.newNode(id));
                            r.go = id;
                            A().changed(); this.renderTree(); this.renderEdit();
                        } })),
                    condition(r.when, "Offered when"),
                    h("div.hint", { text: "Answered with" }), lines(r.say, { whoHint: c.with || "who" }),
                    h("div.hint", { text: "Then" }), steps(r.steps)));
            });
            replies.append(h("button.small", { text: "+ reply", onclick: () => { n.replies.push(F.newReply()); A().changed(); renderReplies(); refresh(); } }));
        };
        renderReplies();
        e.append(replies, h("p.hint", { text: "A reply with neither \"leads to\" nor \"ends\" comes back to this part's replies." }));
    };

    root.ConvoEditor = ConvoEditor;
})(typeof self !== "undefined" ? self : globalThis);
