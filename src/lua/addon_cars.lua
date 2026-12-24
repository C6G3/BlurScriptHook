-- Add-on cars in the game's own menus: in the garage, in the choice of a car before a race, and
-- wherever else the game shows a car. Runs once, from prelude.lua.
--
-- game     everything the game's own scripts see
-- natives  the game's functions the way scripts of the plugin see them: a crash is only an error
-- host     functions of the plugin, written in C++ (see ScriptHost.cpp)
-- hook     hook(holder, key, fn): from now on fn(original, ...) runs instead of holder[key]
--
-- Returns the function that wants to run for every frame.

local game, natives, host, hook = ...
local ipairs, next, pairs, type = ipairs, next, pairs, type


-- The lists of cars ----------------------------------------------------------------------------

-- An event can allow only one class, or only some cars. These two functions of the game then take all
-- others off the list. With AnyEvent=1 in BlurScriptHook.ini the add-on cars stay on it.
local filters = {}

function filters.Sp_GarageFilterCars(original, ...)
    local cars, ours = game.GUI.garage.cars, {}
    for _, car in ipairs(host.addon_cars()) do
        ours[car.id] = cars[car.id]
    end
    local only_some_cars = original(...)
    for id, car in pairs(ours) do
        cars[id] = car
    end
    return only_some_cars
end

-- The small garage before a race keeps the numbers of the allowed cars in a list of its own.
function filters.GarageMini_FilterCars(original, ...)
    local only_some_cars = original(...)
    local menu, listed = game.GUI, {}
    for _, id in ipairs(menu.cars) do
        listed[id] = true
    end
    for _, car in ipairs(host.addon_cars()) do
        if menu.garage.cars[car.id] and not listed[car.id] then
            menu.cars[#menu.cars + 1] = car.id
        end
    end
    return only_some_cars
end

-- The game defines them again whenever it loads the script of a menu, and that takes a hook away.
local hooked = {}
local function hook_filters()
    for name, filter in pairs(filters) do
        if type(game[name]) == "function" and game[name] ~= hooked[name] then
            hook(game, name, filter)
            hooked[name] = game[name]
        end
    end
end

-- Every menu with a choice of cars starts by asking for this list.
hook(game.SinglePlayer, "VehicleInfo", function(original, ...)
    local cars = original(...)
    if type(cars) ~= "table" then -- no player is there yet
        return cars
    end
    for place, car in ipairs(host.addon_cars()) do
        if cars[car.id] == nil then
            cars[car.id] = { id = car.id, unlocked = true, new = false, method = "rank", rank = 0, order = place, fans = 0 }
        end
    end
    if host.any_event then
        hook_filters()
    end
    return cars
end)


-- Pictures instead of silhouettes --------------------------------------------------------------

-- The menus show a car as a silhouette, a "shape" with the name of the car's icon. For an add-on car there
-- is no such shape, but there is a picture with that name. It becomes a part of the empty shape: so it
-- moves, grows and fades together with it.
local PICTURE = "_addon_picture"
local FOLLOW = 2 + 4 + 8 + 16 + 32 -- the shape's opacity, brightness, rotation, scale and position

local shown = {} -- the shapes that show a picture now: number of the shape -> number of the picture
local icons      -- the icon names of all add-on cars

local function is_addon_icon(name)
    if not icons then
        icons = {}
        for _, car in ipairs(host.addon_cars()) do
            local icon = natives.GameData.GetVehicle(car.id).icon
            if icon then
                icons[icon] = true
            end
        end
    end
    return icons[name]
end

-- The numbers of gadgets are used again when a menu is closed, so this asks the game every time.
local function picture_in(shape)
    return natives.UIButtons.FindChildByName(shape, PICTURE)
end

local function add_picture(shape, name)
    local buttons, enums = natives.UIButtons, game.UIEnums
    local kinds, middle = enums.ButtonTypes, enums.Justify.MiddleCentre
    local width, height = buttons.GetSize(shape)
    local picture = buttons.AddButton({
        type = kinds.GRAPHIC,
        name = PICTURE,
        layer = host.gadget_layer(shape),
        panel = buttons.GetPanel(shape),
        pos = { x = 0, y = 0, z = 0 },
        size = { x = width, y = height },
        justify = middle,
        colour_style = "NonBloomWhite", -- as for the makers' logos; full white would glow
        flags = FOLLOW,
        textures = { { filename = name, pos = { u = 0, v = 0 }, size = { u = 1, v = 1 } } },
    })
    buttons.SetParent(picture, shape, middle)
    -- An entry of a list draws all gadgets in it by itself, but has to be told to look for new ones.
    local entry = buttons.GetParent(shape)
    while entry and buttons.GetType(entry) ~= kinds.NODE and buttons.GetType(entry) ~= kinds.RENDER_BRANCH do
        entry = buttons.GetParent(entry)
    end
    if entry then
        buttons.RenderBranchScan(entry, buttons.GetType(entry))
    end
    return picture
end

hook(game.UIShape, "ChangeObjectName", function(original, shape, name, ...)
    local found = original(shape, name, ...)
    if found == false and is_addon_icon(name) then
        host.clear_shape(shape) -- the game shows all silhouettes at once when it doesn't know the name
        if natives.UISystem.TextureValid(name) then
            local picture = picture_in(shape) or add_picture(shape, name)
            natives.UIButtons.ChangeTexture({ filename = name }, 0, picture)
            natives.UIButtons.SetActive(picture, natives.UIButtons.IsActive(shape))
            shown[shape] = picture
        end
    elseif shown[shape] then -- now it shows one of the game's cars
        shown[shape] = nil
        local picture = picture_in(shape)
        if picture then
            natives.UIButtons.SetActive(picture, false)
        end
    end
    return found
end)

-- A gadget is only switched on and off by itself, not together with the one it belongs to.
return function()
    if not next(shown) then
        return
    end
    for shape, picture in pairs(shown) do
        if picture_in(shape) ~= picture then
            shown[shape] = nil -- the menu was closed
        else
            local active = natives.UIButtons.IsActive(shape)
            if active ~= natives.UIButtons.IsActive(picture) then
                natives.UIButtons.SetActive(picture, active)
            end
        end
    end
end
