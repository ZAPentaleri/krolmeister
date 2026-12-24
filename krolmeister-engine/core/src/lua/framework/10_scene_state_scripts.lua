-- Part of the Krolmeister Project (2019-2026).
-- ── the four scripts every scene's state runs first ────────────────────────────────────────────────────────
-- Math_SC, Fader_SC, string_SC and ScriptingShortcuts_SC, in that order, into the scene's own globals before its
-- script; if one of them fails the scene is not loaded.
local shared = {}
do
    local rawInclude = krol.include
    krol.include = function(name, archive, env)
        if type(env) == "table" and rawget(env, "_G") == env and #shared > 0 then
            if rawget(env, "__krolSharedScriptsFailed") then return true end
            if not rawget(env, "__krolSharedScriptsRun") then
                rawset(env, "__krolSharedScriptsRun", true)
                for _, script in ipairs(shared) do
                    local f, why = krol.script(script)
                    local ok = false
                    if f then
                        setfenv(f, env)
                        ok, why = pcall(f)
                    end
                    if not ok then
                        krol.log("script " .. script .. " stopped: " .. tostring(why))
                        krol.log(word("startup-scripts", "load_where", "a scene's state") .. ": " .. tostring(name) .. " not loaded")
                        rawset(env, "__krolSharedScriptsFailed", true)
                        return true
                    end
                end
            end
        end
        return rawInclude(name, archive, env)
    end
end

