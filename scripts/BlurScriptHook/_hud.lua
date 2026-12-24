-- Your place in the race and a rev counter. Shows how to draw on the screen.
-- Take the _ off the file name to switch it on.
--
-- 0, 0 is the top left corner of the screen and 1, 1 the bottom right one. A drawing stays for
-- one frame, so it has to happen again and again in on_frame().

on_frame(function()
    local cars = Amax.GetNumVehicles()
    if cars == 0 or Amax.IsGamePaused() then
        return
    end

    if Amax.SP_IsStreetRace() then
        local _, position = Amax.SP_StreetRaceState()
        if position then
            draw_text(0.5, 0.03, position .. " / " .. cars, { size = 2.2, align = "centre" })
        end
    end

    local revs = Amax.GetRevs01(1) -- player 1, from 0 to 1
    if revs then
        revs = math.max(0, math.min(1, revs))
        draw_box(0.40, 0.95, 0.20, 0.014, { colour = "000000", opacity = 0.5 })
        draw_box(0.40, 0.95, 0.20 * revs, 0.014, { colour = revs > 0.9 and "FF4020" or "FFA030" })
    end
end)
