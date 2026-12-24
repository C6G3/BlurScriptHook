-- Used by blur_rig: lets addon_cars.lua work with a small imitation of the game's menus.
-- `source` is the text of addon_cars.lua; blur_rig puts it in front of this file.

local problems = {}
local function check(good, what)
    if not good then
        problems[#problems + 1] = what
    end
end

local VIPER, FOCUS, CHIRON = 11, 12, 777
local vehicles = {
    [VIPER] = { class = "A", icon = "viper" },
    [FOCUS] = { class = "D", icon = "focus" },
    [CHIRON] = { class = "A", icon = "chiron" },
}
local kinds = { GRAPHIC = 1, STATIC_SHAPE = 2, NODE = 30, RENDER_BRANCH = 22 }

-- Gadgets: number -> what the game knows about it.
local gadgets = {}
local function add(number, gadget)
    gadgets[number] = gadget
    return number
end

local scanned = {}
local buttons = {
    GetSize = function(id) return gadgets[id].width, gadgets[id].width, 1 end,
    GetPanel = function(id) return gadgets[id].panel end,
    GetParent = function(id) return gadgets[id].parent end,
    GetType = function(id) return gadgets[id].type end,
    IsActive = function(id) return gadgets[id].active end,
    SetActive = function(id, active) gadgets[id].active = active end,
    SetParent = function(id, parent) gadgets[id].parent = parent end,
    ChangeTexture = function(texture, index, id) gadgets[id].textures[index + 1].filename = texture.filename end,
    RenderBranchScan = function(id, kind) scanned[id] = kind end,
    AddButton = function(gadget)
        gadget.active = true
        return add(#gadgets + 1, gadget)
    end,
    FindChildByName = function(parent, name)
        for id, gadget in pairs(gadgets) do
            if gadgets[parent] and gadget.parent == parent and gadget.name == name then
                return id
            end
        end
    end,
}

local function new_game(any_event)
    gadgets, scanned = {}, {}
    local game = {
        UIButtons = buttons,
        UIEnums = { ButtonTypes = kinds, Justify = { MiddleCentre = 4 } },
        UISystem = { TextureValid = function(name) return name == "chiron" end },
        GameData = { GetVehicle = function(id) return vehicles[id] end },
        SinglePlayer = {
            VehicleInfo = function()
                return { [VIPER] = { id = VIPER, unlocked = false }, [FOCUS] = { id = FOCUS, unlocked = true } }
            end,
        },
        UIShape = {
            ChangeObjectName = function(id, name)
                local known = name == "viper" or name == "focus"
                gadgets[id].drawn = known and 1 or 100
                return known
            end,
        },
    }
    local host = {
        any_event = any_event,
        addon_cars = function() return { { id = CHIRON, pack = "chiron" } } end,
        clear_shape = function(id) gadgets[id].drawn = 0 end,
        gadget_layer = function(id) return gadgets[id].layer end,
    }
    local function hook(holder, key, fn)
        local original = holder[key]
        holder[key] = function(...) return fn(original, ...) end
    end
    game.frame = assert(loadstring(source, "=addon_cars"))(game, game, host, hook)
    return game
end

-- What the game's two garages do before an event that only allows one class.
local function garage(game, class)
    function game.Sp_GarageFilterCars()
        for id in pairs(game.GUI.garage.cars) do
            if vehicles[id].class ~= class then
                game.GUI.garage.cars[id] = nil
            end
        end
        return false
    end
    function game.GarageMini_FilterCars()
        game.GUI.cars = {}
        for id in pairs(game.GUI.garage.cars) do
            if vehicles[id].class == class then
                game.GUI.cars[#game.GUI.cars + 1] = id
            end
        end
        return false
    end
    game.GUI = { garage = { cars = game.SinglePlayer.VehicleInfo() } }
    local first = game.Sp_GarageFilterCars()
    local second = game.GarageMini_FilterCars()
    check(first == false and second == false, "the filters answer as before")
    local times = 0
    for _, id in ipairs(game.GUI.cars) do
        times = times + (id == CHIRON and 1 or 0)
    end
    return game.GUI.garage.cars, times, #game.GUI.cars
end

local game = new_game(true)
local all = game.SinglePlayer.VehicleInfo()
check(all[VIPER] and all[FOCUS] and all[CHIRON], "the list has the game's cars and the add-on car")
check(all[CHIRON] and all[CHIRON].unlocked and all[CHIRON].method == "rank" and all[CHIRON].id == CHIRON, "the add-on car is unlocked")
for visit = 1, 2 do -- the second time the game has loaded its scripts again
    local cars, times, count = garage(game, "D")
    check(cars[CHIRON] and cars[FOCUS] and not cars[VIPER], "an event of class D: garage, visit " .. visit)
    check(times == 1 and count == 2, "an event of class D: small garage, visit " .. visit)
    cars, times, count = garage(game, "A")
    check(cars[CHIRON] and cars[VIPER] and not cars[FOCUS] and times == 1 and count == 2, "an event of class A, visit " .. visit)
end
local cars, times = garage(new_game(false), "D")
check(not cars[CHIRON] and times == 0, "AnyEvent=0 keeps the class of an event")

game = new_game(true)
local node = add(1, { type = kinds.NODE, name = "node" })
local frame = add(2, { type = kinds.GRAPHIC, name = "frame", parent = node })
local shape = add(3, { type = kinds.STATIC_SHAPE, name = "icon", parent = frame, width = 16, layer = 3, panel = 5, active = false })
local name = game.UIShape.ChangeObjectName
check(name(shape, "viper") == true and #gadgets == 3 and gadgets[shape].drawn == 1, "a car of the game keeps its silhouette")
check(name(shape, "chiron") == false and gadgets[shape].drawn == 0, "the silhouette of an add-on car is empty")
local picture = gadgets[4] or {}
check(#gadgets == 4 and picture.parent == shape and picture.layer == 3 and picture.panel == 5 and picture.size.x == 16, "the picture is in its place")
check(picture.active == false and picture.textures[1].filename == "chiron", "and switched off like the silhouette")
check(scanned[node] == kinds.NODE, "the entry of the list was told about it")
gadgets[shape].active = true
game.frame()
check(picture.active == true, "it is switched on together with the silhouette")
name(shape, "focus")
game.frame()
check(picture.active == false and gadgets[shape].drawn == 1, "another car in the same place takes it away")
name(shape, "chiron")
check(#gadgets == 4 and picture.active == true, "and it comes back without a second picture")
name(shape, "something new")
check(gadgets[shape].drawn == 100 and #gadgets == 4, "names that are not of an add-on car stay the game's business")
name(shape, "chiron")

-- The menu is closed, and the next one uses the same numbers for other things.
local function next_menu()
    gadgets = {}
    add(3, { type = kinds.STATIC_SHAPE, name = "class", active = false })
    add(4, { type = kinds.GRAPHIC, name = "star", active = true })
end
name(shape, "chiron")
next_menu()
name(shape, "viper")
check(gadgets[4].active == true, "a shape of the next menu leaves other gadgets alone")
add(1, { type = kinds.NODE, name = "node" })
gadgets[3].parent, gadgets[3].width = 1, 8
gadgets[4] = nil
name(shape, "chiron")
next_menu()
game.frame()
game.frame()
check(gadgets[4].active == true, "nothing follows a shape that is gone")

return #problems == 0 and "all good" or table.concat(problems, "; ")
