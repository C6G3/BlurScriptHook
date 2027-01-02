-- Slow motion while you hold a key.
--
-- This script is off, because its name starts with _. To set it to on, change its name to slow_motion.lua.

local KEY = "B"
local SPEED = 0.3 -- 1 is the usual speed

local slow = false

on_frame(function()
    local held = key_down(KEY)
    if held == slow then -- nothing changed since the last frame
        return
    end
    slow = held
    game_speed(slow and SPEED or 1)
end)
