-- Moves these parts in each car that has them in its 3D model:
--
--   e_EngineBlock                the engine vibrates, and it tilts to the rear when you push the throttle
--   e_PaddleShift_Right, _Left   the driver pulls a paddle for each gear. In BlurAddOns.json of the car, "driver": { "shift": ... } tells which one
--
-- The cars of the game do not have these parts. Add-on cars can have them. BlurTriggers 0.5 or newer is necessary, and for the paddles
-- also BlurAddOns 0.18 or newer. To set this script to off, put the character _ at the start of its name.

-- The engine ---------------------------------------------------------------------------------------
-- You can change these values. For less movement, make LEANS, SHAKES and HOPS smaller. With 0, the engine does not move.

local ENGINE = "Engine Block"
local MOUNT = { 0, 0.30, -0.90 }    -- the engine turns around this point, in meters from the center of the car: right, up, forward
local swing_axis = { 1, 0, 0 }      -- the line through this point. shake() calculates it for each frame
local LEANS = 0.45                  -- the tilt at full throttle, in degrees
local SWINGS, SETTLES = 4.5, 0.22   -- the swings each second after a change of the throttle, and how fast they stop (1: immediately)
local SHAKES, HOPS = 0.1, 0.0010    -- the vibration at idle speed: degrees to each side, and meters up and down
local IDLE = 1100                   -- the idle speed of the engine, in revolutions each minute

local lean, speed = 0, 0            -- the tilt at this moment, in degrees, and how fast it changes
local turned = 0                    -- the position in the vibration

local function shake(now, seconds)
    -- The throttle tilts the engine to one side. Without the throttle, the wheels turn the engine, and it tilts to the other side.
    local pull = 0
    if now.engine then
        pull = LEANS * (now.throttle - 0.25 * math.min(now.revs / 7000, 1) * (1 - now.throttle))
    end
    -- The calculation uses small steps. Thus the result is the same with many frames each second and with few.
    local stiff = 2 * math.pi * SWINGS
    local left = math.min(seconds, 0.1)
    while left > 0 do
        local step = math.min(left, 0.004)
        speed = speed + (stiff * stiff * (pull - lean) - 2 * SETTLES * stiff * speed) * step
        lean = lean + speed * step
        left = left - step
    end

    -- The vibration is largest at idle speed. It becomes smaller when the engine runs faster.
    local much = now.engine and 1 / (1 + math.max(now.revs - IDLE, 0) / 1800) + 0.15 or 0
    turned = (turned + seconds * math.min(math.max(now.revs, 600) / 120, 13)) % 1000
    local beat = 2 * math.pi * turned
    local side = math.sin(beat) + 0.5 * math.sin(1.73 * beat + 1)
    local up = math.sin(1.31 * beat + 2) + 0.4 * math.sin(2.17 * beat)
    car.shift(ENGINE, 0, HOPS * much * up, 0)
    -- The throttle tilts the engine to the front and to the rear (pitch), and the vibration tilts it to the sides (roll).
    -- car.turn keeps only one turn for each part, thus the script adds the two turns to one turn around one line.
    local pitch, roll = -lean, SHAKES * much * side
    local angle = math.sqrt(pitch * pitch + roll * roll)
    if angle > 1e-7 then
        swing_axis[1], swing_axis[3] = pitch / angle, roll / angle
    else
        angle = 0
    end
    car.turn(ENGINE, angle, MOUNT, swing_axis)
end

-- The paddles --------------------------------------------------------------------------------------

local PULLED = 10 -- the movement of a paddle, in degrees
local paddles = {
    { name = "PaddleShift Right", value = "paddle_right", at = 0 },
    { name = "PaddleShift Left", value = "paddle_left", at = 0 },
}

-- BlurAddOns moves the fingers of the driver. electrics.values tells how far each paddle moves with them: 0 to 1.
local function pull_paddles()
    for _, paddle in ipairs(paddles) do
        local at = electrics.values[paddle.value] or 0
        if at ~= paddle.at then
            paddle.at = at
            car.turn(paddle.name, PULLED * at)
        end
    end
end

-- In each frame ------------------------------------------------------------------------------------

local has_engine, has_paddles, look_again = false, false, 0

on_frame(function(seconds)
    look_again = look_again - seconds
    if look_again <= 0 then -- each 2 seconds: the player can be in a different car
        look_again = 2
        local works, its_engine, its_right, its_left = pcall(function()
            return car.shift(ENGINE, 0, 0, 0), car.turn(paddles[1].name, 0), car.turn(paddles[2].name, 0)
        end)
        -- works is false without BlurTriggers, or with an old version of it.
        has_engine, has_paddles = works and its_engine == true, works and (its_right == true or its_left == true)
    end
    local now = has_engine and car.now()
    if now then
        shake(now, seconds)
    end
    if has_paddles then
        pull_paddles()
    end
end)
