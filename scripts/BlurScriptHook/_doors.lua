-- Doors, lids, windows and mirrors of your car. The plugin BlurTriggers is necessary.
--
-- This script is off, because its name starts with _. To set it to on, change its name to doors.lua. Then write this trigger in
-- BlurTriggers.json. It runs the function "door" below:
--
--   "Left door": { "part": "Door Left", "script": "doors.lua", "function": "door", "button": ["left", "wheel"] }

-- Does the same as "function": "open" in a trigger. The values come from the trigger:
--   part     the part that the player clicked, for example "Door Left"
--   event    "left", "right", "middle", "wheel" or "key"
--   amount   the steps of the mouse wheel. They are less than 0 when the player turns it down.
function door(part, event, amount)
    if event == "wheel" then
        car.usual(part, event, amount) -- moves the part step by step
    elseif car.is_open(part) then
        car.close(part, 0.8, "door close.wav") -- in 0.8 seconds
    else
        car.open(part, 65, 0.8, "door open.wav") -- by 65 degrees, in 0.8 seconds
    end
end

-- F9 opens all parts in this list, and closes them again.
local PARTS = { "Door Left", "Door Right", "Bonnet", "Boot", "Window Left", "Window Right", "Mirror Left", "Mirror Right" }

on_key("F9", function()
    local all_open = car.is_open("Door Left")
    for _, part in ipairs(PARTS) do
        if all_open then
            car.close(part)
        else
            car.open(part)
        end
        wait(200) -- 200 milliseconds between two parts
    end
end)
