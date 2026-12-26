-- Doors, lids, windows and mirrors of your car, with the plugin BlurTriggers. Take the _ away from the name of this file, change
-- what you like, and give a trigger in BlurTriggers.ini these lines, in place of  Function=open :
--
--   Script=doors.lua
--   Function=door
--   Button=left, wheel

-- Does the same as Function=open. part is what was clicked, for example "Door Left"; event is "left", "right", "middle",
-- "wheel" or "key"; amount is how far the wheel was turned, less than 0 towards you.
function door(part, event, amount)
    if event == "wheel" then
        car.usual(part, event, amount) -- bit by bit
    elseif car.is_open(part) then
        car.close(part, 0.8, "door close.wav")
    else
        car.open(part, 65, 0.8, "door open.wav")
    end
end

-- F9 opens everything, one after the other, and shuts it again.
local PARTS = { "Door Left", "Door Right", "Bonnet", "Boot", "Window Left", "Window Right", "Mirror Left", "Mirror Right" }

on_key("F9", function()
    local all_open = car.is_open("Door Left")
    for _, part in ipairs(PARTS) do
        if all_open then
            car.close(part)
        else
            car.open(part)
        end
        wait(200)
    end
end)
