-- Part of the Krolmeister Project (2019-2026).
-- ── a record's own fields ──────────────────────────────────────────────────────────────────────────────────
-- Every record keeps localAlpha (1 at first), localEnabled, localVisible, localPaused and localTransform, and from them
-- and its parent's (the record it is attached to) the fields it shows: alpha = localAlpha x the parent's alpha,
-- transform = localTransform x the parent's transform, invTransform its inverse, localInvTransform the inverse of
-- localTransform, enabled and visible only while the parent's are too, paused while the parent is. A change is passed
-- down to every child at once. alpha, enabled, visible, paused, transform, invTransform, localInvTransform and name
-- cannot be set (each an error). keyZ orders the keys as z orders the
-- drawing; it is z unless given, and setting z sets it too.
-- (This project's words, where a package made before the packager placed the original's texts lacks them.)
local standIns = {
    stage_twice = "a record already has a stage named '%s'", stage_unknown = "a record has no stage named '%s'",
    local_transform_stages = "localTransform cannot be set while a record has stages",
    get_sin_lerp = "sinLerp cannot be read", set_sin_lerp = "sinLerp cannot be set", table_expected = "a table was expected",
    no_hs = "an 'hs' field is required", no_knob = "a 'knobOvl' field is required", no_area = "a knob area is required",
    knob_fit = "knob %s is larger than area %s", set_field = "field %s cannot be set",
    no_function = "the animator has no function %s", no_stage = "the animator has no stage %i",
    set_while_blending = "a track blending cannot be set",
    no_group = "a 'groupName' field is required", no_on_screen = "an 'onScreen' field is required",
    not_circle = "a table of a center and a radius was expected", required = "a field is missing or of the wrong kind",
    source_field = "a source's field is missing or of the wrong kind",
    add_where = "an item's place is neither of the two allowed", slave_get = "a slave record has no such method",
}
for _, name in ipairs({ "slave_clean", "slave_send", "slave_try_send", "slave_send_as_alias", "slave_try_send_as_alias",
                        "slave_register_alias", "slave_deregister_alias", "slave_detach" }) do standIns[name] = standIns.slave_get end
for _, name in ipairs({ "need_ovl", "need_sources", "need_area", "need_tile_size", "no_rgb_source", "no_alpha_source",
                        "no_on_screen", "no_rgb_ovl", "no_alpha_ovl" }) do standIns[name] = standIns.required end
for _, name in ipairs({ "source_min", "source_max", "source_source" }) do standIns[name] = standIns.source_field end
local fixedFields = { name = "set_name", enabled = "set_enabled", visible = "set_visible", paused = "set_paused",
                      alpha = "set_alpha", transform = "set_transform", invTransform = "set_inv_transform",
                      localInvTransform = "set_local_inv_transform" }
for _, name in pairs(fixedFields) do standIns[name] = "this field of a record cannot be set" end
-- (An error of the original's raised `level` calls up, its words formatted as the original formats them.)
function KrolBoot.programError(group, name, level, ...)
    error(string.format(word(group, name, standIns[name] or "this field of a record cannot be set"), ...), level)
end
local programError = KrolBoot.programError
