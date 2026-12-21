// Part of the Krolmeister Project (2019-2026).
// Lua 5.1 text: a tokenizer (for highlighting and completion) and a quick structural check (unclosed strings,
// comments, brackets and blocks). The check is not a full parser: it finds the common slips as one types.
(function (root) {
    "use strict";

    const KEYWORDS = new Set(["and", "break", "do", "else", "elseif", "end", "false", "for", "function", "if", "in",
        "local", "nil", "not", "or", "repeat", "return", "then", "true", "until", "while"]);

    // Tokens: {type, text, start, end, line}. Types: space, newline, comment, string, number, keyword, name, op,
    // bad (an unclosed string or comment).
    function tokenize(src) {
        const out = [];
        let i = 0, line = 1;
        const n = src.length;
        function push(type, start) {
            const text = src.slice(start, i);
            out.push({ type, text, start, end: i, line });
            for (let k = 0; k < text.length; k++) if (text.charCodeAt(k) === 10) line++;
        }
        function longBracket(at) {
            // "[[", "[=[", ...: the number of "=" signs, or -1 when not a long bracket.
            if (src[at] !== "[") return -1;
            let j = at + 1, level = 0;
            while (src[j] === "=") { level++; j++; }
            return src[j] === "[" ? level : -1;
        }
        function closeLong(from, level) {
            const close = "]" + "=".repeat(level) + "]";
            const k = src.indexOf(close, from);
            return k < 0 ? -1 : k + close.length;
        }
        while (i < n) {
            const c = src[i];
            const start = i;
            if (c === "\n") { i++; push("newline", start); continue; }
            if (c === " " || c === "\t" || c === "\r") {
                while (i < n && (src[i] === " " || src[i] === "\t" || src[i] === "\r")) i++;
                push("space", start);
                continue;
            }
            if (c === "-" && src[i + 1] === "-") {
                const level = longBracket(i + 2);
                if (level >= 0) {
                    const e = closeLong(i + 4 + level, level);
                    if (e < 0) { i = n; push("bad", start); out[out.length - 1].why = "comment not closed"; continue; }
                    i = e;
                } else {
                    while (i < n && src[i] !== "\n") i++;
                }
                push("comment", start);
                continue;
            }
            if (c === "[") {
                const level = longBracket(i);
                if (level >= 0) {
                    const e = closeLong(i + 2 + level, level);
                    if (e < 0) { i = n; push("bad", start); out[out.length - 1].why = "long string not closed"; continue; }
                    i = e;
                    push("string", start);
                    continue;
                }
            }
            if (c === '"' || c === "'") {
                i++;
                let closed = false;
                while (i < n) {
                    const d = src[i];
                    if (d === "\\") { i += 2; continue; }
                    if (d === "\n") break;
                    i++;
                    if (d === c) { closed = true; break; }
                }
                push(closed ? "string" : "bad", start);
                if (!closed) out[out.length - 1].why = "string not closed";
                continue;
            }
            if (/[0-9]/.test(c) || (c === "." && /[0-9]/.test(src[i + 1] || ""))) {
                if (c === "0" && (src[i + 1] === "x" || src[i + 1] === "X")) {
                    i += 2;
                    while (i < n && /[0-9a-fA-F]/.test(src[i])) i++;
                } else {
                    while (i < n && /[0-9.]/.test(src[i])) i++;
                    if (src[i] === "e" || src[i] === "E") {
                        i++;
                        if (src[i] === "+" || src[i] === "-") i++;
                        while (i < n && /[0-9]/.test(src[i])) i++;
                    }
                }
                push("number", start);
                continue;
            }
            if (/[A-Za-z_]/.test(c)) {
                while (i < n && /[A-Za-z0-9_]/.test(src[i])) i++;
                push(KEYWORDS.has(src.slice(start, i)) ? "keyword" : "name", start);
                continue;
            }
            const three = src.substr(i, 3), two = src.substr(i, 2);
            if (three === "...") i += 3;
            else if (["==", "~=", "<=", ">=", ".."].includes(two)) i += 2;
            else i++;
            push("op", start);
        }
        return out;
    }

    // Problems found: [{line, text}]. Blocks: function/if/for/while/do ... end, repeat ... until; brackets.
    function check(src) {
        const problems = [];
        const stack = [];
        const toks = tokenize(src).filter((t) => t.type !== "space" && t.type !== "newline" && t.type !== "comment");
        const opens = { "(": ")", "[": "]", "{": "}" };
        for (let k = 0; k < toks.length; k++) {
            const t = toks[k];
            if (t.type === "bad") { problems.push({ line: t.line, text: t.why }); continue; }
            if (t.type === "keyword") {
                const w = t.text;
                if (w === "function" || w === "if" || w === "repeat") stack.push({ w, line: t.line });
                else if (w === "do") {
                    // (A "do" closing the head of a "for" or "while" belongs to that block.)
                    const top = stack[stack.length - 1];
                    if (top && (top.w === "for" || top.w === "while") && !top.body) top.body = true;
                    else stack.push({ w, line: t.line });
                } else if (w === "for" || w === "while") stack.push({ w, line: t.line });
                else if (w === "end") {
                    const top = stack.pop();
                    if (!top) problems.push({ line: t.line, text: "'end' with no block to close" });
                    else if (top.w === "repeat" || opens[top.w]) {
                        problems.push({ line: t.line, text: "'end' where '" + (top.w === "repeat" ? "until" : opens[top.w]) + "' was expected (opened on line " + top.line + ")" });
                    }
                } else if (w === "until") {
                    const top = stack.pop();
                    if (!top || top.w !== "repeat") problems.push({ line: t.line, text: "'until' with no 'repeat'" });
                }
            } else if (t.type === "op") {
                if (opens[t.text]) stack.push({ w: t.text, line: t.line });
                else if (t.text === ")" || t.text === "]" || t.text === "}") {
                    const top = stack.pop();
                    if (!top || opens[top.w] !== t.text) {
                        problems.push({ line: t.line, text: "'" + t.text + "' does not match" + (top ? " '" + top.w + "' on line " + top.line : " anything") });
                        if (top && !opens[top.w]) stack.push(top);
                    }
                }
            }
        }
        for (const s of stack) {
            const want = s.w === "repeat" ? "until" : (s.w.length === 1 ? s.w + " ... " + ({ "(": ")", "[": "]", "{": "}" })[s.w] : "end");
            problems.push({ line: s.line, text: "'" + s.w + "' is not closed (" + want + ")" });
        }
        return problems;
    }

    // Every string literal's contents in a piece of Lua (for finding names a script mentions).
    function strings(src) {
        const out = [];
        for (const t of tokenize(src || "")) {
            if (t.type !== "string") continue;
            if (t.text[0] === "[") {
                const m = /^\[(=*)\[([\s\S]*)\]\1\]$/.exec(t.text);
                if (m) out.push(m[2]);
            } else {
                out.push(t.text.slice(1, -1).replace(/\\(.)/g, "$1"));
            }
        }
        return out;
    }

    const NeoLua = { KEYWORDS, tokenize, check, strings };
    root.NeoLua = NeoLua;
    if (typeof module !== "undefined" && module.exports) module.exports = NeoLua;
})(typeof self !== "undefined" ? self : globalThis);
