-- Small movements in every car whose 3D model has the parts for them:
--
--   e_EngineBlock                the engine shakes on its mounts, and rocks back when you step on the throttle
--   e_PaddleShift_Right, _Left   the driver pulls one for every gear: up on the right, down on the left
--
-- The game's own cars have none of these, some add-on cars do. It needs the plugin BlurTriggers, 0.5 or newer; that one also turns the
-- steering wheel with the driver's hands, in every car. Put a _ in front of this file's name to switch it off.

-- The engine ---------------------------------------------------------------------------------------

local ENGINE = "Engine Block"
local MOUNT = { 0, 0.30, -0.90 }  -- the point it swings around, in metres of the car: right, up, forward
local swing_axis = { 1, 0, 0 }     -- the line it swings around, worked out again every frame in shake()
local LEANS = 1.8                   -- degrees, with full throttle
local SWINGS, SETTLES = 4.5, 0.22   -- how often per second it swings after a kick, and how soon that is over (1: at once)
local SHAKES, HOPS = 0.3, 0.0015    -- at idle: degrees from side to side, and metres up and down
local IDLE = 1100                   -- revs per minute

local lean, speed = 0, 0            -- where it is, in degrees, and where it is going
local turned = 0                    -- of its shaking

local function shake(now, seconds)
    -- The engine turns the wheels one way and itself the other way. Off the throttle the wheels turn the engine.
    local pull = 0
    if now.engine then
        pull = LEANS * (now.throttle - 0.25 * math.min(now.revs / 7000, 1) * (1 - now.throttle))
    end
    -- In small steps, so that it doesn't matter how many pictures per second there are.
    local stiff = 2 * math.pi * SWINGS
    local left = math.min(seconds, 0.1)
    while left > 0 do
        local step = math.min(left, 0.004)
        speed = speed + (stiff * stiff * (pull - lean) - 2 * SETTLES * stiff * speed) * step
        lean = lean + speed * step
        left = left - step
    end

    -- At idle one sees every beat; the faster it runs, the finer it gets.
    local much = now.engine and 1 / (1 + math.max(now.revs - IDLE, 0) / 1800) + 0.15 or 0
    turned = (turned + seconds * math.min(math.max(now.revs, 600) / 120, 13)) % 1000
    local beat = 2 * math.pi * turned
    local side = math.sin(beat) + 0.5 * math.sin(1.73 * beat + 1)
    local up = math.sin(1.31 * beat + 2) + 0.4 * math.sin(2.17 * beat)
    car.shift(ENGINE, 0, HOPS * much * up, 0)
    -- The throttle rocks the block about X, the line to the right: its top goes back when it pulls, as its mass lags behind,
    -- and forward again when you lift. The fine shaking at idle stays about Z, from side to side. The plugin holds one turn
    -- per part, so both small swings become one: a turn about the line that adds them up.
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

local PULLED, SECONDS = 10, 0.22    -- degrees, and for there and back
local paddles = { { name = "PaddleShift Right" }, { name = "PaddleShift Left" } }
local gear

local function pull_paddles(now, seconds)
    if gear and now.gear ~= gear then
        paddles[now.gear > gear and 1 or 2].left = SECONDS
    end
    gear = now.gear
    for _, paddle in ipairs(paddles) do
        if paddle.left then
            paddle.left = paddle.left - seconds
            local share = 1 - math.max(paddle.left, 0) / SECONDS
            car.turn(paddle.name, PULLED * math.min(1, 1.6 * math.sin(math.pi * share)))
            if paddle.left <= 0 then
                paddle.left = nil
            end
        end
    end
end

-- Both ---------------------------------------------------------------------------------------------

local has_engine, has_paddles, look_again = false, false, 0

on_frame(function(seconds)
    look_again = look_again - seconds
    if look_again <= 0 then -- it can be another car now
        look_again = 2
        local works, its_engine, its_paddle = pcall(function()
            return car.shift(ENGINE, 0, 0, 0), car.turn(paddles[1].name, 0)
        end)
        -- (Without BlurTriggers, or with an old one, nothing of this works.)
        has_engine, has_paddles = works and its_engine == true, works and its_paddle == true
        gear = has_paddles and gear or nil
    end
    local now = (has_engine or has_paddles) and car.now()
    if not now then
        return
    end
    if has_engine then
        shake(now, seconds)
    end
    if has_paddles then
        pull_paddles(now, seconds)
    end
end)
