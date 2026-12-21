-- Part of the Krolmeister Project (2019-2026).
-- ── each record's frame (games 26 to 32) ───────────────────────────────────────────────────────────────────
function KrolBoot.recordFrame(u, r, dt)
    countKeys()
    if r.kind == "Movie" and krol.feature.filmFrameRate and r.movieId then KrolBoot.filmRateTick(r, dt) end
    if krol.feature.recordStages and r.kind ~= "Transformer" and r.steps and #r.steps > 0 then inner.work.Transformer(u, r, dt) end
    if r.krolAnimator then animatorStep(r, dt / 1000) end
    if r.kind == "Button" or r.kind == "CheckBox" or r.kind == "RadioButton" then ui.overlays(r)
    elseif r.kind == "Slider" then sliderFrame(u, r)
    elseif r.kind == "EditBox" then
        -- (Games 26 and 27: the caret's clock's first step 0.016 s; see `KrolBoot.clockStep`.)
    if ui.keys.focus == r.uniqueAlias then r.krolBlink = (r.krolBlink or 0) + KrolBoot.clockStep(r.krolBlink, dt) / 1000 end
        ui.editShown(r)
    end
end

