-- Part of the Krolmeister Project (2019-2026).
-- ── the scripts' Log ───────────────────────────────────────────────────────────────────────────────────────
-- Games 26 to 32: `Log:Warn(location, message)` when its second argument is a text, its caption the location; else
-- `Log:Warn(message [, level])`, its caption the caller's file and line at that stack level (1 unless given; the
-- file's path cut after its last backslash) in the original's form: the warning writer's line. Games 31 and 32:
-- `Log:Format(form, ...)` the text Lua's string.format makes, written to the log only; `Log:Stack(form, ...)` the
-- same with Lua's traceback after it; a failed format or traceback is the original's error line under its caption.
do
    local function where(level)
        local info = debug.getinfo(level + 2, "Sl")
        if info == nil then return "" end
        local file = string.match(tostring(info.short_src or ""), "[^\\]*$") or ""
        return string.format(word("log", "warn_where", ""), file, tonumber(info.currentline) or 0)
    end
    function Log.Warn(_, a, b)
        if type(b) == "string" then
            KrolBoot.warnLine(tostring(a), b)
        else
            KrolBoot.warnLine(where(tonumber(b) or 1), tostring(a))
        end
    end
    if krol.feature.logFormatAndStack then
        local function formatted(caption, ...)
            local ok, s = pcall(string.format, ...)
            if ok then return s end
            errorLine(word("log", caption, ""), string.format(word("log", "format_failed", "the log's form failed: %s"), tostring(s)))
            return nil
        end
        function Log.Format(_, ...)
            local s = formatted("format_where", ...)
            if s ~= nil then krol.log(s) end
        end
        function Log.Stack(_, ...)
            local s = formatted("stack_where", ...)
            if s == nil then return end
            local ok, t = pcall(debug.traceback, "", 2)
            if not ok then
                errorLine(word("log", "stack_where", ""), string.format(word("log", "traceback_failed", "the log's traceback failed: %s"), tostring(t)))
                return
            end
            krol.log(s)
            krol.log(t)
        end
    end
end
