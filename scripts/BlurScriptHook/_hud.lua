-- Shows your position in the race, and a bar for the engine speed.
--
-- This script is off, because its name starts with _. To set it to on, change its name to hud.lua.
--
-- 0, 0 is the top left corner of the screen, and 1, 1 is the bottom right corner. A text or a box stays for
-- one frame. Thus the script makes them again in each frame, with on_frame().

on_frame(function()
    local cars = Amax.GetNumVehicles()
    if cars == 0 or Amax.IsGamePaused() then
        return
    end

    if Amax.SP_IsStreetRace() then
        local _, position = Amax.SP_StreetRaceState() -- the second value is your position
        if position then
            draw_text(0.5, 0.03, position .. " / " .. cars, { size = 2.2, align = "centre" })
        end
    end

    local revs = Amax.GetRevs01(1) -- the engine speed of player 1, from 0 to 1
    if revs then
        revs = math.max(0, math.min(1, revs))
        draw_box(0.40, 0.95, 0.20, 0.014, { colour = "000000", opacity = 0.5 })
        draw_box(0.40, 0.95, 0.20 * revs, 0.014, { colour = revs > 0.9 and "FF4020" or "FFA030" })
    end
end)
