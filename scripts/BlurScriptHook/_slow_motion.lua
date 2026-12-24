-- Slow motion for as long as you hold a key. Shows key_down(), on_frame() and game_speed().
-- Take the _ off the file name to switch it on.

local KEY = "B"
local SPEED = 0.3 -- 1 is normal

local slow = false

on_frame(function()
    local held = key_down(KEY)
    if held == slow then
        return
    end
    slow = held
    game_speed(slow and SPEED or 1)
end)
