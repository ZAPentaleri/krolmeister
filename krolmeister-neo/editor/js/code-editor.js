// Part of the Krolmeister Project (2019-2026).
// The Lua editor: a textarea over a highlighted copy of its text (the overlay technique), with line numbers, the
// quick structural check as one types, find and replace, and completion of the NEO API and the project's names.
(function (root) {
    "use strict";
    const { h } = root.NeoForms;
    const NeoLua = root.NeoLua, F = root.NeoFormat;

    function esc(s) { return s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;"); }

    function highlight(src) {
        let out = "";
        const toks = NeoLua.tokenize(src);
        for (let i = 0; i < toks.length; i++) {
            const t = toks[i];
            let cls = null;
            if (t.type === "keyword" || t.type === "string" || t.type === "number" || t.type === "comment") cls = t.type;
            else if (t.type === "bad") cls = "bad";
            else if (t.type === "name" && t.text === "neo") cls = "neo";
            else if (t.type === "name" && i >= 2 && toks[i - 1].text === "." && (toks[i - 2].text === "neo" || toks[i - 2].cls === "neo")) { cls = "neo"; }
            t.cls = cls;
            out += cls ? '<span class="t-' + cls + '">' + esc(t.text) + "</span>" : esc(t.text);
        }
        return out + "\n ";
    }

    // new CodeEditor({value, onChange(text), words: () => [names], fill}) — .el is the element to place.
    function CodeEditor(opts) {
        this.opts = opts || {};
        const ta = this.ta = h("textarea.code-input", { spellcheck: false, autocapitalize: "off", autocomplete: "off", wrap: "off" });
        ta.setAttribute("aria-label", "Lua code");
        this.hl = h("pre.code-hl", { "aria-hidden": "true" });
        this.gutter = h("pre.code-gutter", { "aria-hidden": "true" });
        this.status = h("div.code-status");
        this.pop = h("ul.code-complete", { hidden: true });
        this.findIn = h("input", { type: "text", placeholder: "Find" });
        this.replIn = h("input", { type: "text", placeholder: "Replace with" });
        this.caseBox = h("input", { type: "checkbox" });
        this.findBar = h("div.code-find", { hidden: true }, this.findIn,
            h("button.small", { text: "Next", onclick: () => this.find(1) }), h("button.small", { text: "Previous", onclick: () => this.find(-1) }),
            this.replIn, h("button.small", { text: "Replace", onclick: () => this.replace() }), h("button.small", { text: "Replace all", onclick: () => this.replaceAll() }),
            h("label.row", null, this.caseBox, "Match case"), h("span.hint", { text: "" }), h("button.small", { text: "✕", title: "Close (Escape)", onclick: () => this.closeFind() }));
        this.findNote = this.findBar.querySelector("span.hint");
        this.el = h("div.code" + (opts.fill ? ".fill" : ""), null, this.findBar,
            h("div.code-body", null, this.gutter, h("div.code-area", null, this.hl, ta)), this.status, this.pop);
        if (!opts.fill) this.el.querySelector(".code-body").style.height = (opts.height || 320) + "px";
        ta.value = opts.value || "";
        ta.addEventListener("input", () => { this.refresh(); if (this.opts.onChange) this.opts.onChange(ta.value); this.suggest(false); });
        ta.addEventListener("scroll", () => this.sync());
        ta.addEventListener("keydown", (e) => this.key(e));
        ta.addEventListener("click", () => { this.closePop(); this.showPos(); });
        ta.addEventListener("keyup", (e) => { if (!["ArrowUp", "ArrowDown"].includes(e.key) || this.pop.hidden) this.showPos(); });
        ta.addEventListener("blur", () => setTimeout(() => this.closePop(), 150));
        this.findIn.addEventListener("keydown", (e) => {
            if (e.key === "Enter") { e.preventDefault(); this.find(e.shiftKey ? -1 : 1); }
            if (e.key === "Escape") this.closeFind();
        });
        this.replIn.addEventListener("keydown", (e) => { if (e.key === "Enter") { e.preventDefault(); this.replace(); } if (e.key === "Escape") this.closeFind(); });
        this.refresh();
    }

    CodeEditor.prototype.value = function () { return this.ta.value; };
    CodeEditor.prototype.setValue = function (v) { this.ta.value = v; this.refresh(); };
    CodeEditor.prototype.focus = function () { this.ta.focus(); };

    CodeEditor.prototype.refresh = function () {
        const src = this.ta.value;
        this.hl.innerHTML = highlight(src);
        const problems = NeoLua.check(src);
        this.problems = problems;
        const bad = new Set(problems.map((p) => p.line));
        const n = src.split("\n").length;
        let g = "";
        for (let i = 1; i <= n; i++) g += (bad.has(i) ? '<span class="err">' + i + "</span>" : i) + "\n";
        this.gutter.innerHTML = g + " ";
        this.showPos();
        this.sync();
    };

    CodeEditor.prototype.showPos = function () {
        const before = this.ta.value.slice(0, this.ta.selectionStart);
        const line = before.split("\n").length, col = before.length - before.lastIndexOf("\n");
        this.status.textContent = "";
        this.status.append(h("span", { text: "Line " + line + ", column " + col }));
        if (this.problems && this.problems.length) {
            const p = this.problems[0];
            this.status.append(h("span.err", { text: "Line " + p.line + ": " + p.text + (this.problems.length > 1 ? " (and " + (this.problems.length - 1) + " more)" : "") }));
        } else this.status.append(h("span", { text: "No slips found" }));
        this.status.append(h("span", { text: "Ctrl+Space completes, Ctrl+F finds" }));
    };

    CodeEditor.prototype.sync = function () {
        this.hl.scrollTop = this.ta.scrollTop;
        this.hl.scrollLeft = this.ta.scrollLeft;
        this.gutter.scrollTop = this.ta.scrollTop;
    };

    // Text typed in, keeping the browser's own undo where it can.
    CodeEditor.prototype.insert = function (text, from, to) {
        const ta = this.ta;
        if (from != null) ta.setSelectionRange(from, to);
        ta.focus();
        if (!(document.execCommand && document.execCommand("insertText", false, text))) {
            ta.setRangeText(text, ta.selectionStart, ta.selectionEnd, "end");
            ta.dispatchEvent(new Event("input"));
        }
    };

    CodeEditor.prototype.key = function (e) {
        const ta = this.ta;
        if (!this.pop.hidden) {
            const items = [...this.pop.children];
            const on = items.findIndex((li) => li.classList.contains("on"));
            if (e.key === "ArrowDown" || e.key === "ArrowUp") {
                e.preventDefault();
                const next = (on + (e.key === "ArrowDown" ? 1 : -1) + items.length) % items.length;
                items.forEach((li, i) => li.classList.toggle("on", i === next));
                items[next].scrollIntoView({ block: "nearest" });
                return;
            }
            if (e.key === "Enter" || e.key === "Tab") { e.preventDefault(); this.accept(items[Math.max(0, on)]); return; }
            if (e.key === "Escape") { e.preventDefault(); this.closePop(); return; }
        }
        if ((e.ctrlKey || e.metaKey) && e.key === " ") { e.preventDefault(); this.suggest(true); return; }
        if ((e.ctrlKey || e.metaKey) && (e.key === "f" || e.key === "h")) { e.preventDefault(); this.openFind(e.key === "h"); return; }
        if (e.key === "Escape" && !this.findBar.hidden) { this.closeFind(); return; }
        if (e.key === "Tab") {
            e.preventDefault();
            const s = ta.selectionStart, en = ta.selectionEnd, v = ta.value;
            if (s === en && !e.shiftKey) { this.insert("    "); return; }
            // (Several lines: indented or outdented together.)
            const ls = v.lastIndexOf("\n", s - 1) + 1;
            const le = v.indexOf("\n", en - 1) < 0 ? v.length : (v[en - 1] === "\n" ? en - 1 : (v.indexOf("\n", en) < 0 ? v.length : v.indexOf("\n", en)));
            const block = v.slice(ls, le);
            const changedBlock = block.split("\n").map((l) => (e.shiftKey ? l.replace(/^ {1,4}|^\t/, "") : "    " + l)).join("\n");
            this.insert(changedBlock, ls, le);
            ta.setSelectionRange(ls, ls + changedBlock.length);
            return;
        }
        if (e.key === "Enter" && !e.shiftKey && !e.ctrlKey) {
            e.preventDefault();
            const v = ta.value, s = ta.selectionStart;
            const line = v.slice(v.lastIndexOf("\n", s - 1) + 1, s);
            let ind = (/^[ \t]*/.exec(line) || [""])[0];
            const code = line.replace(/--.*$/, "").trim();
            if (/(\bthen|\bdo|\belse|\brepeat|\bfunction\b.*\)|[{(])$/.test(code) && !/\bend$/.test(code)) ind += "    ";
            this.insert("\n" + ind);
            return;
        }
    };

    // ── completion ────────────────────────────────────────────────────────────
    CodeEditor.prototype.suggest = function (forced) {
        const ta = this.ta, v = ta.value, s = ta.selectionStart;
        if (s !== ta.selectionEnd) return this.closePop();
        const lineStart = v.lastIndexOf("\n", s - 1) + 1;
        const before = v.slice(lineStart, s);
        // (Inside a string: the project's names; elsewhere: the API and Lua's words.)
        const quotes = (before.match(/(?<!\\)["']/g) || []).length;
        let prefix, cands;
        if (quotes % 2 === 1) {
            prefix = (/[A-Za-z0-9_./-]*$/.exec(before) || [""])[0];
            if (!forced && prefix.length < 1) return this.closePop();
            cands = (this.opts.words ? this.opts.words() : []).map((w) => ({ name: w, args: "", doc: "" }));
        } else {
            prefix = (/[A-Za-z_][A-Za-z0-9_.]*$/.exec(before) || [""])[0];
            if (!forced && (prefix.length < 2 || /^\d/.test(prefix))) return this.closePop();
            cands = F.LUA_API.concat([...NeoLua.KEYWORDS].map((k) => ({ name: k, args: "", doc: "" })));
        }
        const low = prefix.toLowerCase();
        const seen = new Set();
        const found = cands.filter((c) => {
            if (seen.has(c.name) || c.name === prefix) return false;
            seen.add(c.name);
            return c.name.toLowerCase().startsWith(low) || (low.length >= 2 && c.name.toLowerCase().includes("." + low));
        }).slice(0, 40);
        if (found.length === 0) return this.closePop();
        this.pop.textContent = "";
        found.forEach((c, i) => {
            const li = h("li" + (i === 0 ? ".on" : ""), null, c.name + (c.args && c.args[0] === "(" ? "()" : ""), c.args || c.doc ? h("span.doc", { text: (c.args || "") + (c.doc ? "  " + c.doc : "") }) : null);
            li.dataset.name = c.name;
            li.dataset.call = c.args && c.args[0] === "(" ? "1" : "";
            li.addEventListener("mousedown", (e) => { e.preventDefault(); this.accept(li); });
            this.pop.append(li);
        });
        this.popPrefix = prefix;
        // (Placed under the caret: the editor's font is monospaced.)
        const lineNo = v.slice(0, s).split("\n").length - 1;
        const col = before.replace(/\t/g, "    ").length;
        const cw = this.charWidth();
        const area = this.ta.getBoundingClientRect(), outer = this.el.getBoundingClientRect();
        const x = area.left - outer.left + 8 + col * cw - this.ta.scrollLeft;
        const y = area.top - outer.top + 6 + (lineNo + 1) * 19 - this.ta.scrollTop;
        this.pop.style.left = Math.max(0, Math.min(x, outer.width - 280)) + "px";
        this.pop.style.top = Math.min(y, outer.height - 40) + "px";
        this.pop.hidden = false;
    };
    CodeEditor.prototype.charWidth = function () {
        if (!this._cw) {
            const probe = h("span", { text: "0".repeat(40), style: "position:absolute;visibility:hidden;white-space:pre;font:13px ui-monospace,'Cascadia Mono',Consolas,monospace" });
            this.el.append(probe);
            this._cw = probe.getBoundingClientRect().width / 40 || 7.8;
            probe.remove();
        }
        return this._cw;
    };
    CodeEditor.prototype.accept = function (li) {
        if (!li) return;
        const s = this.ta.selectionStart;
        const name = li.dataset.name;
        this.closePop();
        this.insert(name + (li.dataset.call ? "(" : ""), s - this.popPrefix.length, s);
    };
    CodeEditor.prototype.closePop = function () { this.pop.hidden = true; };

    // ── find and replace ──────────────────────────────────────────────────────
    CodeEditor.prototype.openFind = function (replace) {
        this.findBar.hidden = false;
        const sel = this.ta.value.slice(this.ta.selectionStart, this.ta.selectionEnd);
        if (sel && !sel.includes("\n")) this.findIn.value = sel;
        (replace ? this.replIn : this.findIn).focus();
        this.findIn.select();
    };
    CodeEditor.prototype.closeFind = function () { this.findBar.hidden = true; this.ta.focus(); };
    CodeEditor.prototype.norm = function (s) { return this.caseBox.checked ? s : s.toLowerCase(); };
    CodeEditor.prototype.find = function (dir) {
        const q = this.findIn.value;
        if (!q) return false;
        const v = this.norm(this.ta.value), nq = this.norm(q);
        let at;
        if (dir > 0) {
            at = v.indexOf(nq, this.ta.selectionEnd);
            if (at < 0) at = v.indexOf(nq);
        } else {
            at = v.lastIndexOf(nq, Math.max(0, this.ta.selectionStart - 1));
            if (at < 0 || at >= this.ta.selectionStart) at = v.lastIndexOf(nq);
        }
        const count = v.split(nq).length - 1;
        this.findNote.textContent = count ? count + " found" : "not found";
        if (at < 0) return false;
        this.ta.focus();
        this.ta.setSelectionRange(at, at + q.length);
        // (The match scrolled into view: by line, as the font is monospaced.)
        const line = this.ta.value.slice(0, at).split("\n").length - 1;
        const top = line * 19;
        if (top < this.ta.scrollTop || top > this.ta.scrollTop + this.ta.clientHeight - 40) this.ta.scrollTop = Math.max(0, top - this.ta.clientHeight / 2);
        this.sync();
        this.findIn.focus();
        return true;
    };
    CodeEditor.prototype.replace = function () {
        const q = this.findIn.value;
        const sel = this.ta.value.slice(this.ta.selectionStart, this.ta.selectionEnd);
        if (q && this.norm(sel) === this.norm(q)) this.insert(this.replIn.value);
        this.find(1);
    };
    CodeEditor.prototype.replaceAll = function () {
        const q = this.findIn.value;
        if (!q) return;
        const re = new RegExp(q.replace(/[.*+?^${}()|[\]\\]/g, "\\$&"), this.caseBox.checked ? "g" : "gi");
        const v = this.ta.value;
        const n = (v.match(re) || []).length;
        if (n === 0) { this.findNote.textContent = "not found"; return; }
        const r = this.replIn.value;
        this.insert(v.replace(re, () => r), 0, v.length);
        this.findNote.textContent = n + " replaced";
    };

    // Goes to a line (from the problems list).
    CodeEditor.prototype.goLine = function (line) {
        const v = this.ta.value;
        let at = 0;
        for (let i = 1; i < line && at >= 0; i++) at = v.indexOf("\n", at) + 1;
        this.ta.focus();
        this.ta.setSelectionRange(at, at);
        this.ta.scrollTop = Math.max(0, (line - 5) * 19);
        this.sync();
    };

    root.CodeEditor = CodeEditor;
})(typeof self !== "undefined" ? self : globalThis);
