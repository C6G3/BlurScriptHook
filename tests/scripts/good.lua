-- Used by blur_rig: every way a script can take part.
local frames, keys = 0, 0

on_frame(function()
    frames = frames + 1
    draw_text(0.80, 0.05, "frame " .. frames, { colour = "FFCC00" })
end)

on_key("F5", function()
    wait(10)
    keys = keys + 1
    notify("F5 pressed")
end)

command("good", function(words) print("good from " .. script_name .. " " .. #words) end, "answers")

-- The console asks the script for its numbers through the game's globals.
_G.good_counter = function() return frames .. " frames" end
_G.good_keys = function() return keys end

-- For others: use("good.lua").times(6, 7), and BlurCef.call("good.times", 6, 7) in a page.
function times(a, b)
    return a * b
end

while true do
    wait(100)
end
