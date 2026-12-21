-- Part of the Krolmeister Project (2019-2026).
-- ── the authoring link (only in an authoring build, KROL_AUTHORING) ────────────────────────────────────────────
-- neo_author(command) answers the editor while its game plays (docs/spec/neo-package-format.md, "The authoring
-- link"): the command is a table (the engine reads it from the protocol's JSON), the answer JSON text. Until the
-- editor says "hello" nothing here is in the way: the game plays exactly as without it. After "hello" the runtime
-- reports what changes (flags, values, items, the journal, tasks, the clock, timers, scenes, conversations, puzzles,
-- the log and errors), each change with what caused it (the place, item, reply, conversation part, scene, handler or
-- puzzle whose steps ran, and the line of the game's Lua that made it), and takes the editor's commands: values set,
-- breakpoints, pausing and stepping, a jump to a scene with the state a route there gives, snapshots, hot reload.
do
    local A = {
        on = false, events = {}, breaks = {}, causes = {}, writes = {}, frame = 0,
        paused = nil, want_pause = nil, step = nil, last = nil, seen = {},
    }
    R.author = A
    -- (What the runtime itself defines before a game's scripts run, so that a hot reload can clear the game's.)
    A.base_d = {}
    for k, v in pairs(R.D) do
        if type(v) == "table" then
            local copy = {}
            for kk, vv in pairs(v) do copy[kk] = vv end
            A.base_d[k] = copy
        end
    end
    A.dbg = host.debug

    -- ── JSON ────────────────────────────────────────────────────────────────
    A.ARRAY = {}
    function A.list(t)
        return setmetatable(t or {}, A.ARRAY)
    end
    function A.json(v, depth)
        depth = depth or 0
        local t = type(v)
        if v == nil then return "null" end
        if t == "boolean" then return tostring(v) end
        if t == "number" then
            if v ~= v or v == math.huge or v == -math.huge then return "null" end
            if v == math.floor(v) and math.abs(v) < 1e15 then return string.format("%d", v) end
            return string.format("%.14g", v)
        end
        if t == "string" then
            return '"' .. v:gsub('[%c"\\]', function(c)
                if c == '"' then return '\\"' elseif c == "\\" then return "\\\\" elseif c == "\n" then return "\\n"
                elseif c == "\r" then return "\\r" elseif c == "\t" then return "\\t" end
                return string.format("\\u%04x", c:byte())
            end) .. '"'
        end
        if t ~= "table" or depth > 12 then return '"' .. t .. '"' end
        local n = #v
        local is_list = getmetatable(v) == A.ARRAY or n > 0
        if is_list then
            for k in pairs(v) do
                if type(k) ~= "number" then is_list = false break end
            end
        end
        local parts = {}
        if is_list then
            for i = 1, n do parts[#parts + 1] = A.json(v[i], depth + 1) end
            return "[" .. table.concat(parts, ",") .. "]"
        end
        local keys = {}
        for k in pairs(v) do
            if type(k) == "string" or type(k) == "number" then keys[#keys + 1] = tostring(k) end
        end
        table.sort(keys)
        for _, k in ipairs(keys) do
            local x = v[k]
            if x == nil then x = v[tonumber(k)] end
            parts[#parts + 1] = A.json(k) .. ":" .. A.json(x, depth + 1)
        end
        return "{" .. table.concat(parts, ",") .. "}"
    end

    -- ── what the game is at ─────────────────────────────────────────────────
    function A.talk_now() return R.talk and { conversation = R.talk.id, node = R.talk.node, phase = R.talk.phase } or nil end
    function A.puzzle_now() return R.puzzle and { puzzle = R.puzzle.def.id or R.puzzle.kind, kind = R.puzzle.kind } or nil end
    function A.state()
        local journal, tasks, timers = A.list(), A.list(), {}
        for _, e in ipairs(S.journal) do journal[#journal + 1] = { id = e.id, text = e.text, day = e.day, minute = e.minute } end
        for _, t in ipairs(S.tasks) do tasks[#tasks + 1] = { id = t.id, text = t.text, done = t.done == true } end
        for name, t in pairs(S.timers) do timers[name] = { left = t.left, every = t.every, play = t.play } end
        local alarms = A.list()
        for _, a in ipairs(S.alarms) do alarms[#alarms + 1] = { handler = a.handler, time = neo.clock.time(a.minute), day = a.day } end
        local stack = A.list()
        for _, s in ipairs(S.stack) do stack[#stack + 1] = { scene = s[1], facing = s[2] } end
        return {
            scene = S.scene, facing = S.facing, stack = stack,
            flags = S.flags, vars = S.vars, keep = S.keep or {},
            items = A.list(R.copy(S.items)), hand = S.hand, got = S.got,
            journal = journal, tasks = tasks, visited = S.visited,
            clock = { day = S.clock.day, minute = S.clock.minute, time = neo.clock.time(), text = neo.clock.text(), rate = neo.clock.rate() },
            timers = timers, alarms = alarms,
            countdown = S.countdown and { left = S.countdown.left } or nil,
            talk = A.talk_now(), puzzle = A.puzzle_now(),
            playtime = S.playtime or 0, difficulty = S.difficulty, hints_used = S.hints_used or 0,
            ending = R.ending and { kind = R.ending.kind, text = R.ending.text } or nil,
            paused = not A.step and A.paused or nil, frame = A.frame, choosing = R.choosing or nil,
        }
    end

    -- Every value a change is reported for, by key ("flag:NAME", "var:NAME", "item:ID", ...).
    function A.flat()
        local out = {}
        for k, v in pairs(S.flags) do out["flag:" .. tostring(k)] = v end
        for k, v in pairs(S.vars) do out["var:" .. tostring(k)] = v end
        for k, v in pairs(S.keep or {}) do out["keep:" .. tostring(k)] = v end
        for _, it in ipairs(S.items) do out["item:" .. it] = true end
        out.hand = S.hand
        for _, e in ipairs(S.journal) do out["journal:" .. tostring(e.id)] = e.text end
        for _, t in ipairs(S.tasks) do out["task:" .. tostring(t.id)] = t.done and "done" or "open" end
        for name in pairs(S.timers) do out["timer:" .. tostring(name)] = "running" end
        out.countdown = S.countdown and "running" or nil
        out.day = S.clock.day
        out.scene = S.scene and (S.scene .. (S.facing and ("/" .. S.facing) or "")) or nil
        local t = R.talk
        out.talk = t and (t.id .. "/" .. tostring(t.node)) or nil
        local p = R.puzzle
        out.puzzle = p and (p.def.id or p.kind) or nil
        out.ending = R.ending and R.ending.kind or nil
        return out
    end

    -- ── causes: what ran, innermost last ────────────────────────────────────
    function A.push(c) A.causes[#A.causes + 1] = c end
    function A.pop() A.causes[#A.causes] = nil end
    function A.cause()
        local named, fn
        for i = #A.causes, 1, -1 do
            local c = A.causes[i]
            if c.kind == "fn" then fn = fn or c else named = named or c end
            if named and fn then break end
        end
        return named, fn
    end
    -- The place in the game's Lua `level` calls up (a file of the game's, not the runtime's).
    function A.where(level)
        if not A.dbg then return nil end
        for l = level, level + 6 do
            local info = A.dbg.getinfo(l, "Sl")
            if not info then return nil end
            if info.source and info.source:sub(1, 1) == "@" and (info.currentline or -1) > 0 then
                return { source = info.source, line = info.currentline }
            end
        end
        return nil
    end
    function A.wrote(key, level)
        if not A.on then return end
        local named, fn = A.cause()
        A.writes[key] = { at = A.where(level + 1), cause = named, fn = fn }
    end

    function A.emit(ev)
        ev.t, ev.f = S.playtime or 0, A.frame
        A.events[#A.events + 1] = ev
        if #A.events > 2000 then table.remove(A.events, 1) end
        A.check_break(ev)
    end

    -- ── breakpoints ─────────────────────────────────────────────────────────
    -- Each: {kind = "flag"|"var"|"keep"|"item"|"scene"|"talk"|"puzzle_open"|"puzzle_solved"|"line"|"error",
    -- name/scene/conversation/puzzle/item (none: any), value (a flag's or value's new value; none: any change),
    -- op ("=", "~=", "<", "<=", ">", ">=" with value, for a value), source and line (a line)}.
    function A.compare(op, a, b)
        if op == nil or op == "=" or op == "==" then return a == b end
        if op == "~=" or op == "!=" then return a ~= b end
        a, b = tonumber(a), tonumber(b)
        if not a or not b then return false end
        if op == "<" then return a < b elseif op == "<=" then return a <= b elseif op == ">" then return a > b elseif op == ">=" then return a >= b end
        return false
    end
    function A.matches(b, ev)
        if ev.cause and ev.cause.kind == "editor" then return false end
        if ev.ev == "change" then
            if b.kind ~= ev.what then return false end
            if b.name and b.name ~= "" and b.name ~= ev.name then return false end
            if b.item and b.item ~= "" and b.item ~= ev.name then return false end
            if b.value ~= nil and b.value ~= "" then return A.compare(b.op, ev.new, b.value) end
            return true
        elseif ev.ev == "scene" then
            return b.kind == "scene" and (not b.scene or b.scene == "" or b.scene == ev.scene) and (not b.facing or b.facing == "" or b.facing == ev.facing)
        elseif ev.ev == "talk" then
            return b.kind == "talk" and (not b.conversation or b.conversation == "" or b.conversation == ev.conversation)
        elseif ev.ev == "puzzle_open" then
            return b.kind == "puzzle_open" and (not b.puzzle or b.puzzle == "" or b.puzzle == ev.puzzle)
        elseif ev.ev == "puzzle_solved" then
            return b.kind == "puzzle_solved" and (not b.puzzle or b.puzzle == "" or b.puzzle == ev.puzzle)
        elseif ev.ev == "error" then
            return b.kind == "error"
        end
        return false
    end
    function A.describe(ev)
        if ev.ev == "change" then return ev.what .. " " .. tostring(ev.name) .. " is " .. tostring(ev.new) end
        if ev.ev == "scene" then return "entered " .. tostring(ev.scene) .. (ev.facing and (" (" .. ev.facing .. ")") or "") end
        if ev.ev == "talk" then return "conversation " .. tostring(ev.conversation) .. " began" end
        if ev.ev == "puzzle_open" then return "puzzle " .. tostring(ev.puzzle) .. " opened" end
        if ev.ev == "puzzle_solved" then return "puzzle " .. tostring(ev.puzzle) .. " solved" end
        if ev.ev == "error" then return "script error: " .. tostring(ev.text) end
        return ev.ev
    end
    -- (A pause asked for: the first reason; others in the same frame are kept as `also`.)
    function A.ask_pause(reason)
        if A.want_pause then
            A.want_pause.also = A.want_pause.also or A.list()
            A.want_pause.also[#A.want_pause.also + 1] = { kind = reason.kind, text = reason.text }
        else
            A.want_pause = reason
        end
    end
    function A.check_break(ev)
        for i, b in ipairs(A.breaks) do
            if b.kind ~= "line" and b.on ~= false and A.matches(b, ev) then
                A.ask_pause({ kind = b.kind, index = i, text = A.describe(ev), event = ev })
                return
            end
        end
        if A.want_pause then return end
        if A.step and A.step.to == "change" and (ev.ev == "change" or ev.ev == "scene" or ev.ev == "talk" or ev.ev == "puzzle_open" or ev.ev == "puzzle_solved") and not (ev.cause and ev.cause.kind == "editor") then
            A.want_pause = { kind = "step", text = "stepped to: " .. A.describe(ev), event = ev }
        end
    end
    -- A line with a breakpoint reached (the engine's line hook calls this, with the running function's values).
    function neo_author_hit(source, line, locals)
        if not A.on then return end
        local named, fn = A.cause()
        local ev = { ev = "hit", source = source, line = line, locals = locals, cause = named, fn = fn }
        A.emit(ev)
        A.ask_pause({ kind = "line", source = source, line = line, text = "line " .. line .. " of " .. source:gsub("^@", ""), event = ev })
    end
    function A.set_breaks(list)
        A.breaks = {}
        local lines = A.list()
        for _, b in ipairs(list or {}) do
            if type(b) == "table" and type(b.kind) == "string" then
                A.breaks[#A.breaks + 1] = b
                if b.kind == "line" and b.on ~= false and b.source and tonumber(b.line) then
                    local source = tostring(b.source)
                    if source:sub(1, 1) ~= "@" then source = "@" .. source end
                    lines[#lines + 1] = source .. ":" .. math.floor(tonumber(b.line))
                end
            end
        end
        if host.author_breaks then host.author_breaks(lines) end
        return #A.breaks
    end

    -- ── the changes since the last look ─────────────────────────────────────
    function A.split(key)
        local what, name = key:match("^([%a_]+):(.*)$")
        return what or key, name
    end
    function A.diff()
        local now = A.flat()
        local last = A.last or {}
        local keys = {}
        for k in pairs(now) do if now[k] ~= last[k] then keys[#keys + 1] = k end end
        for k in pairs(last) do if now[k] == nil and last[k] ~= nil then keys[#keys + 1] = k end end
        table.sort(keys)
        local frame_cause = A.frame_cause
        for _, key in ipairs(keys) do
            local what, name = A.split(key)
            local w = A.writes[key] or {}
            local cause, fn = w.cause, w.fn
            if not cause then
                if what == "flag" and name and (name:match("^solved%.") or name:match("^lost%.")) then
                    cause = { kind = "puzzle", puzzle = name:match("^%a+%.(.*)$") }
                else
                    cause = frame_cause or { kind = "runtime" }
                end
            end
            if what == "scene" then
                local scene, facing = (now.scene or ""):match("^([^/]*)/?(.*)$")
                local from_scene, from_facing = (last.scene or ""):match("^([^/]*)/?(.*)$")
                if now.scene then
                    A.emit({ ev = "scene", scene = scene, facing = facing ~= "" and facing or nil,
                        from = last.scene and { scene = from_scene, facing = from_facing ~= "" and from_facing or nil } or nil, cause = cause })
                end
            elseif what == "talk" then
                if now.talk then
                    local conv, node = now.talk:match("^(.-)/(.*)$")
                    local began = not last.talk or last.talk:match("^(.-)/") ~= conv
                    A.emit({ ev = began and "talk" or "talk_node", conversation = conv, node = node, cause = cause })
                else
                    A.emit({ ev = "talk_end", conversation = (last.talk or ""):match("^(.-)/"), cause = cause })
                end
            elseif what == "puzzle" then
                if last.puzzle then A.emit({ ev = "puzzle_close", puzzle = last.puzzle, solved = now["flag:solved." .. last.puzzle] == true }) end
                if now.puzzle then A.emit({ ev = "puzzle_open", puzzle = now.puzzle, kind = R.puzzle and R.puzzle.kind, cause = cause }) end
            elseif what == "ending" then
                if now.ending then A.emit({ ev = "ending", kind = now.ending, text = R.ending and R.ending.text, cause = cause }) end
            else
                A.emit({ ev = "change", key = key, what = what, name = name, old = last[key], new = now[key], cause = cause, fn = fn, at = w.at })
                if what == "flag" and name and name:match("^solved%.") and now[key] == true then
                    A.emit({ ev = "puzzle_solved", puzzle = name:sub(8), cause = cause })
                end
            end
        end
        A.last = now
        A.writes = {}
    end

    -- ── the wrappers, put in place by "hello" ───────────────────────────────
    function A.install()
        if A.installed then return end
        A.installed = true
        local function wrap(name, make)
            local base = R[name]
            R[name] = make(base)
        end
        local function around(cause_of, base)
            return function(...)
                local c = cause_of(...)
                if c then
                    A.push(c)
                    A.frame_cause = c
                end
                local a, b = base(...)
                if c then A.pop() end
                return a, b
            end
        end
        wrap("run", function(base)
            return function(f, ...)
                local c
                if A.on and type(f) == "function" and A.dbg then
                    local info = A.dbg.getinfo(f, "S")
                    if info and info.source and info.source:sub(1, 1) == "@" then
                        c = { kind = "fn", source = info.source, line = info.linedefined }
                    end
                    -- (A puzzle's own steps: which of them, by the function's place in its definition.)
                    local p = ...
                    if type(p) == "table" and type(p.def) == "table" and p.kind then
                        local id = p.def.id or p.kind
                        for _, hook in ipairs({ "on_solve", "on_leave", "on_wrong", "enter" }) do
                            if p.def[hook] == f then
                                local pc = { kind = "puzzle", puzzle = id, part = hook }
                                A.push(pc)
                                A.frame_cause = pc
                                if c then A.push(c) end
                                local a, b = base(f, ...)
                                if c then A.pop() end
                                A.pop()
                                return a, b
                            end
                        end
                    end
                end
                if c then A.push(c) end
                local a, b = base(f, ...)
                if c then A.pop() end
                return a, b
            end
        end)
        wrap("log", function(base)
            return function(line)
                if A.on then
                    local text = tostring(line)
                    local why = text:match("^script error: (.*)$")
                    if why then
                        local named, fn = A.cause()
                        local source, at = why:match("^([^:%s]+%.lua):(%d+):")
                        A.emit({ ev = "error", text = why, source = source and ("@" .. source) or nil, line = tonumber(at), cause = named, fn = fn })
                    else
                        A.emit({ ev = "log", text = text })
                    end
                end
                return base(line)
            end
        end)
        wrap("click_place", function(base)
            return around(function(p) return { kind = "place", scene = S.scene, facing = S.facing, place = p and p.id, item = S.hand } end, base)
        end)
        wrap("click_item", function(base)
            return around(function(item) return { kind = "item", item = item, held = S.hand } end, base)
        end)
        wrap("choose_reply", function(base)
            return around(function(n)
                local t = R.talk
                if not t or t.phase ~= "replies" then return nil end
                local node = t.conv.nodes[t.node]
                local shown = node and R.visible_replies(node)[n]
                if not shown then return nil end
                local r = shown.reply
                A.emit({ ev = "reply", conversation = t.id, node = t.node, reply = shown.index - 1, text = r[1] or r.text })
                return { kind = "reply", conversation = t.id, node = t.node, reply = shown.index - 1 }
            end, base)
        end)
        wrap("talk_enter", function(base)
            return around(function(name) return R.talk and { kind = "node", conversation = R.talk.id, node = name } or nil end, base)
        end)
        wrap("talk_end", function(base)
            return around(function() return R.talk and { kind = "conversation_end", conversation = R.talk.id } or nil end, base)
        end)
        wrap("enter", function(base)
            return around(function(scene, facing) return { kind = "enter", scene = scene, facing = facing } end, base)
        end)
        wrap("handle", function(base)
            return around(function(name) return { kind = "handler", name = name } end, base)
        end)
        wrap("begin_game", function(base)
            return around(function() return { kind = "start" } end, base)
        end)
        wrap("set_flags", function(base)
            return function(t)
                if A.on and type(t) == "table" then
                    for k in pairs(t) do A.wrote("flag:" .. tostring(k), 2) end
                end
                return base(t)
            end
        end)
        for _, pair in ipairs({ { neo.flag, "flag" }, { neo.var, "var" }, { neo.keep, "keep" } }) do
            local mt = getmetatable(pair[1])
            local base, prefix = mt.__newindex, pair[2]
            mt.__newindex = function(t, k, v)
                A.wrote(prefix .. ":" .. tostring(k), 2)
                return base(t, k, v)
            end
        end
        for _, name in ipairs({ "go", "push", "pop", "turn" }) do
            local base = neo[name]
            neo[name] = function(...)
                A.wrote("scene", 2)
                return base(...)
            end
        end
        for _, name in ipairs({ "give", "take" }) do
            local base = neo[name]
            neo[name] = function(item, ...)
                A.wrote("item:" .. tostring(item), 2)
                return base(item, ...)
            end
        end
        neo.journal.add = (function(base)
            return function(id, ...)
                A.wrote("journal:" .. tostring(id), 2)
                return base(id, ...)
            end
        end)(neo.journal.add)
        for _, name in ipairs({ "add", "done" }) do
            local base = neo.tasks[name]
            neo.tasks[name] = function(id, ...)
                A.wrote("task:" .. tostring(id), 2)
                return base(id, ...)
            end
        end
        neo.timer.start = (function(base)
            return function(name, ...)
                A.wrote("timer:" .. tostring(name), 2)
                return base(name, ...)
            end
        end)(neo.timer.start)
        for _, name in ipairs({ "set", "advance" }) do
            local base = neo.clock[name]
            neo.clock[name] = function(...)
                local before = neo.clock.text()
                local r = base(...)
                if A.on and neo.clock.text() ~= before then
                    local named, fn = A.cause()
                    A.emit({ ev = "change", key = "clock", what = "clock", name = "clock", old = before, new = neo.clock.text(),
                        cause = named or A.frame_cause or { kind = "runtime" }, fn = fn, at = A.where(3) })
                end
                return r
            end
        end
        local base_frame = neo_frame
        neo_frame = function(input)
            if not A.on then return base_frame(input) end
            A.frame = A.frame + 1
            A.causes, A.frame_cause = {}, nil
            if A.paused and not A.step then
                -- (Paused: the game is drawn as it is, no time passes and no input reaches it.)
                local still = { ms = 0, x = input.x, y = input.y, pointer = input.pointer, keys = {}, keys_up = {}, held = {},
                    repeats = {}, typed = "", wheel = 0 }
                base_frame(still)
                A.draw_paused()
                return
            end
            base_frame(input)
            A.diff()
            if A.step and A.step.frames then
                A.step.frames = A.step.frames - 1
                if A.step.frames <= 0 and not A.want_pause then A.want_pause = { kind = "step", text = "stepped a frame" } end
            end
            if A.want_pause then
                A.paused, A.want_pause, A.step = A.want_pause, nil, nil
                A.emit({ ev = "paused", reason = A.paused, state = A.state() })
                A.draw_paused()
            end
        end
    end

    function A.draw_paused()
        local text = "Paused by the editor" .. (A.paused and A.paused.text and (": " .. A.paused.text) or "")
        host.clip()
        if R.ui and R.ui.notice then
            R.ui.notice(8, 8, R.W - 16, 30, text, "warning")
        else
            R.fill(0, 0, R.W, 30, { 20, 24, 36, 220 })
            R.text(text, 10, 4, R.W - 20, 22, 14, { 255, 225, 160 }, -1, 0, true, false)
        end
    end

    -- ── the editor's edits ──────────────────────────────────────────────────
    function A.as_editor(f, ...)
        local c = { kind = "editor" }
        A.push(c)
        A.frame_cause = c
        local r = { pcall(f, ...) }
        A.pop()
        A.diff()
        A.frame_cause = nil
        return unpack(r, 1, 4)
    end
    local function value_of(v)
        if v == "true" then return true elseif v == "false" then return false end
        return v
    end

    -- What a state no longer fits in the game as it is defined now (a scene, facing, item or handler gone).
    function A.misfits(state)
        local out = A.list()
        local function say(kind, id, text) out[#out + 1] = { kind = kind, id = id, text = text } end
        if type(state) ~= "table" then
            say("state", "", "the snapshot cannot be read")
            return out
        end
        local def = state.scene and R.D.scenes[state.scene]
        if state.scene and not def then
            say("scene", state.scene, "the scene " .. state.scene .. " is no longer in the game")
        elseif def and state.facing and type(def.facings) == "table" and not R.facing_def(def, state.facing) then
            say("facing", state.facing, "the scene " .. state.scene .. " no longer has the facing " .. state.facing)
        end
        for _, s in ipairs(state.stack or {}) do
            if not R.D.scenes[s[1]] then say("scene", s[1], "the scene " .. tostring(s[1]) .. " a close-up returns to is no longer in the game") end
        end
        for _, it in ipairs(state.items or {}) do
            if not R.D.items[it] then say("item", it, "the item " .. it .. " is no longer in the game (it is carried)") end
        end
        for name in pairs(state.timers or {}) do
            if not R.D.handlers[name] then say("handler", name, "the timer " .. name .. " has no handler of its name now") end
        end
        for _, a in ipairs(state.alarms or {}) do
            if not R.D.handlers[a.handler] then say("handler", a.handler, "the clock's alarm calls " .. tostring(a.handler) .. ", which is no longer a handler") end
        end
        return out
    end

    -- A new game at a scene, with the state a route there gives (A.start's `set`: flags, vars, keep, items, got,
    -- hand, journal [{id, text}], tasks [{id, text, done}], visited {scene = times}, clock {day, time}, difficulty).
    function A.start(cmd)
        local set = cmd.set or {}
        local target = cmd.scene or (R.manifest.start and (type(R.manifest.start) == "table" and R.manifest.start[1] or R.manifest.start))
        if not R.D.scenes[target] then return false, "no scene named " .. tostring(target) end
        S = R.fresh_state()
        R.choosing = nil
        R.talk, R.puzzle, R.captions, R.caption, R.panel, R.ending, R.pending = nil, nil, {}, nil, nil, nil, nil
        R.checkpoint, R.music_now = nil, nil
        host.stop()
        if set.difficulty then S.difficulty = set.difficulty end
        for _, f in ipairs(R.D.starts) do R.run(f) end
        for k, v in pairs(set.flags or {}) do S.flags[k] = value_of(v) end
        for k, v in pairs(set.vars or {}) do S.vars[k] = v end
        for k, v in pairs(set.keep or {}) do S.keep[k] = v end
        for _, it in ipairs(set.got or {}) do S.got[it] = true end
        for _, it in ipairs(set.items or {}) do
            S.got[it] = true
            local have = false
            for _, x in ipairs(S.items) do have = have or x == it end
            if not have then S.items[#S.items + 1] = it end
        end
        if set.hand then S.hand = set.hand end
        for _, e in ipairs(set.journal or {}) do
            if not neo.journal.has(e.id) then S.journal[#S.journal + 1] = { id = e.id, text = e.text or "", day = S.clock.day, minute = S.clock.minute } end
        end
        for _, t in ipairs(set.tasks or {}) do
            local found
            for _, x in ipairs(S.tasks) do if x.id == t.id then found = x end end
            if not found then
                found = { id = t.id, text = t.text or "", done = false }
                S.tasks[#S.tasks + 1] = found
            end
            found.done = t.done == true
        end
        for k, v in pairs(set.visited or {}) do S.visited[k] = tonumber(v) or 1 end
        if type(set.clock) == "table" then
            S.clock.day = tonumber(set.clock.day) or S.clock.day
            if set.clock.time then S.clock.minute = R.minutes_of(set.clock.time) end
        end
        R.enter(target, cmd.facing)
        R.apply_pending()
        neo.checkpoint("jump")
        return true
    end

    -- A hot reload: the files given take the place of the package's, the game's definitions are made again from its
    -- scripts, and the game goes on from where it is. What cannot go on so is said (restart: the reasons).
    function A.reload(cmd)
        local notes, restart = A.list(), A.list()
        for path, v in pairs(cmd.files or {}) do
            if type(v) == "string" then
                host.author_file(path, v)
            elseif type(v) == "table" and v.b64 then
                host.author_file(path, host.author_base64(v.b64))
            end
        end
        if type(cmd.manifest) == "table" then
            local m = cmd.manifest
            local function same(a, b)
                if type(a) ~= "table" or type(b) ~= "table" then return a == b end
                return a[1] == b[1] and a[2] == b[2]
            end
            if not same(m.screen, R.manifest.screen) or not same(m.scene, R.manifest.scene) then
                restart[#restart + 1] = "the screen or scene size changed"
            end
            if m.main and m.main ~= R.manifest.main then restart[#restart + 1] = "the main script's name changed" end
            if A.json(m.difficulty) ~= A.json(R.manifest.difficulty) then restart[#restart + 1] = "the difficulty levels changed" end
            for k, v in pairs(m) do
                if k ~= "screen" and k ~= "scene" and k ~= "main" and k ~= "difficulty" then R.manifest[k] = v end
            end
        end
        if #restart > 0 then return { picked_up = false, restart = restart, notes = notes } end
        for k, v in pairs(R.D) do
            if type(v) == "table" then
                for kk in pairs(v) do v[kk] = nil end
                for kk, vv in pairs(A.base_d[k] or {}) do v[kk] = vv end
            end
        end
        local main = R.manifest.main or "main.lua"
        local code = host.read(main)
        local f, why = code and loadstring(code, "@" .. main)
        if not f then
            restart[#restart + 1] = "the game's script cannot be read: " .. tostring(why or main)
            return { picked_up = false, restart = restart, notes = notes }
        end
        local ok, failed = pcall(f)
        if not ok then
            restart[#restart + 1] = "the game's script stopped: " .. tostring(failed)
            return { picked_up = false, restart = restart, notes = notes }
        end
        notes[#notes + 1] = "definitions made again; values held in the scripts' own locals began anew"
        if R.talk then
            local conv = R.D.conversations[R.talk.id]
            if conv and conv.nodes and conv.nodes[R.talk.node] then
                R.talk.conv = conv
            else
                notes[#notes + 1] = "the conversation " .. tostring(R.talk.id) .. " was ended: its part " .. tostring(R.talk.node) .. " is gone"
                R.talk, R.captions, R.caption = nil, {}, nil
            end
        end
        if R.puzzle then
            notes[#notes + 1] = "the puzzle " .. tostring(R.puzzle.def.id or R.puzzle.kind) .. " was closed: open it again to play the change"
            R.puzzle = nil
        end
        for _, m in ipairs(A.misfits(S)) do
            if m.kind == "scene" or m.kind == "facing" then restart[#restart + 1] = m.text else notes[#notes + 1] = m.text end
        end
        A.diff()
        return { picked_up = #restart == 0, restart = restart, notes = notes }
    end

    -- An expression (or statements) of Lua, run against the game's globals; its value.
    function A.eval(code)
        local f = loadstring("return " .. code, "=watch") or loadstring(code, "=watch")
        if not f then return false, "not Lua" end
        setfenv(f, setmetatable({}, { __index = _G }))
        local ok, v = pcall(f)
        if not ok then return false, tostring(v) end
        if type(v) == "table" then
            local text = R.serialize(v)
            if #text > 2000 then text = text:sub(1, 2000) .. " ..." end
            return true, text
        end
        return true, v
    end

    function A.take()
        local out = A.events
        A.events = {}
        return A.list(out)
    end

    -- ── the commands ────────────────────────────────────────────────────────
    A.commands = {}
    local C = A.commands
    function C.hello(cmd)
        A.install()
        A.on = true
        A.last = A.flat()
        A.events = {}
        return { protocol = 1, api = neo.api, game = R.manifest.id, title = R.manifest.title, version = R.manifest.version, state = A.state() }
    end
    function C.bye()
        A.on, A.paused, A.step, A.want_pause = false, nil, nil, nil
        A.set_breaks({})
        return {}
    end
    function C.poll(cmd)
        if cmd.state then return { state = A.state() } end
        return {}
    end
    function C.state() return { state = A.state() } end
    function C.set(cmd)
        local store = ({ flag = S.flags, var = S.vars, keep = S.keep })[cmd.what or "flag"]
        if not store or not cmd.name then return nil, "set needs what (flag, var or keep) and a name" end
        A.as_editor(function() store[cmd.name] = cmd.value end)
        return { value = store[cmd.name] }
    end
    function C.give(cmd)
        if not R.D.items[cmd.item] then return nil, "no item named " .. tostring(cmd.item) end
        A.as_editor(neo.give, cmd.item)
        return {}
    end
    function C.take(cmd)
        A.as_editor(neo.take, cmd.item)
        return {}
    end
    function C.hand(cmd)
        A.as_editor(neo.hand, cmd.item or false)
        return {}
    end
    function C.clock(cmd)
        A.as_editor(function()
            if cmd.advance then neo.clock.advance(tonumber(cmd.advance) or 0) else neo.clock.set(tonumber(cmd.day), cmd.time) end
            if cmd.rate ~= nil then neo.clock.rate(cmd.rate) end
        end)
        return { clock = A.state().clock }
    end
    function C.timer(cmd)
        A.as_editor(function()
            if cmd.stop then neo.timer.stop(cmd.name) else neo.timer.start(cmd.name, tonumber(cmd.ms) or 1000, tonumber(cmd.every)) end
        end)
        return {}
    end
    function C.journal(cmd)
        A.as_editor(function()
            if cmd.remove then
                for i, e in ipairs(S.journal) do if e.id == cmd.id then table.remove(S.journal, i) break end end
            else
                neo.journal.add(cmd.id, cmd.text or "")
            end
        end)
        return {}
    end
    function C.task(cmd)
        A.as_editor(function()
            if not neo.tasks.has(cmd.id) then neo.tasks.add(cmd.id, cmd.text or "") end
            for _, t in ipairs(S.tasks) do if t.id == cmd.id then t.done = cmd.done == true end end
        end)
        return {}
    end
    function C.go(cmd)
        if not R.D.scenes[cmd.scene] then return nil, "no scene named " .. tostring(cmd.scene) end
        A.as_editor(function()
            R.puzzle, R.talk, R.captions, R.caption = nil, nil, {}, nil
            neo.go(cmd.scene, cmd.facing)
            R.apply_pending()
        end)
        return { scene = S.scene, facing = S.facing }
    end
    function C.start(cmd)
        local ok, a, b = A.as_editor(A.start, cmd)
        if not ok then return nil, tostring(a) end
        if a == false then return nil, b end
        return { state = A.state() }
    end
    function C.breaks(cmd) return { count = A.set_breaks(cmd.list) } end
    function C.pause()
        if not A.paused then
            A.paused = { kind = "editor", text = "paused by the editor" }
            A.emit({ ev = "paused", reason = A.paused, state = A.state() })
        end
        return {}
    end
    function C.resume()
        if A.paused then A.emit({ ev = "resumed" }) end
        A.paused, A.step, A.want_pause = nil, nil, nil
        return {}
    end
    function C.step(cmd)
        if cmd.to == "change" then A.step = { to = "change" } else A.step = { frames = math.max(1, tonumber(cmd.frames) or 1) } end
        A.want_pause = nil
        A.emit({ ev = "resumed", step = cmd.to or "frame" })
        return {}
    end
    function C.snapshot()
        local def = R.scene_def()
        return { state = R.serialize(S), about = { scene = S.scene, facing = S.facing, title = def and (def.title or def.id) or nil,
            clock = neo.clock.text(), playtime = S.playtime or 0, items = A.list(R.copy(S.items)) } }
    end
    function C.restore(cmd)
        local state = R.unserialize(cmd.state)
        if type(state) ~= "table" then return nil, "the snapshot cannot be read" end
        local misfits = A.misfits(state)
        for _, m in ipairs(misfits) do
            if m.kind == "scene" and m.id == state.scene then return { restored = false, misfits = misfits } end
        end
        A.as_editor(function() R.restore(state) end)
        return { restored = true, misfits = misfits }
    end
    function C.misfits(cmd) return { misfits = A.misfits(R.unserialize(cmd.state)) } end
    function C.reload(cmd)
        local ok, result = A.as_editor(A.reload, cmd)
        if not ok then return { picked_up = false, restart = A.list({ tostring(result) }), notes = A.list() } end
        return result
    end
    -- A line in a voice, as the game's babble makes it, sent back to be heard in the editor: the voice given (the
    -- editor's, edits not yet sent included), else the speaker's as the game holds it; through the filter given, else
    -- the speaker's. Nothing is played in the game.
    function C.voice(cmd)
        local who = type(cmd.who) == "string" and cmd.who or "player"
        local ch = R.character(who)
        local voice = cmd.voice
        if voice == nil then voice = ch.voice end
        if voice == false or (type(voice) == "table" and voice.on == false) then return nil, "that voice is off" end
        local filter = cmd.filter
        if filter == nil then filter = ch.filter end
        local text = tostring(cmd.text or "")
        if text == "" then text = "Hello there. Is this the voice you wanted?" end
        local pitch, speed, timbre, variation, volume, custom = R.voice_args(who, voice)
        local wav, ms = host.author_babble(text, pitch, speed, timbre, variation, filter or "", custom)
        return { wav = wav, ms = ms, volume = volume }
    end
    function C.eval(cmd)
        local ok, v = A.eval(tostring(cmd.code or ""))
        if not ok then return nil, v end
        return { value = v }
    end

    function neo_author(cmd)
        if type(cmd) ~= "table" or type(cmd.cmd) ~= "string" then return A.json({ ok = false, error = "a command needs cmd" }) end
        local f = C[cmd.cmd]
        local out, why
        if not f then
            why = "unknown command " .. cmd.cmd
        elseif cmd.cmd ~= "hello" and not A.on then
            why = "say hello first"
        else
            local ok, a, b = pcall(f, cmd)
            if not ok then why = tostring(a) else out, why = a, b end
        end
        out = out or {}
        out.ok = why == nil
        out.error = why
        out.re = cmd.id
        if A.on then out.events = A.take() end
        return A.json(out)
    end
end
