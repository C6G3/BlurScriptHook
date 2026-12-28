// Plays the part of three other plugins for blur_rig. BlurTriggers.asi has a car with a left door and a clip for its roof, and that's all it has;
// BlurAddOns.asi knows car 7, which brings some scripts along; BlurCef.asi opens windows that nobody sees, and the player's car has a
// screen called Dashboard.

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string_view>
#include <utility>

namespace {

char g_said[200] = "";
float g_position = 0;
float g_played = 0; ///< of its clip

/// 1: the car has it, 0: it hasn't, -1: there is no such part.
int answerFor(const char* part) { return std::strcmp(part, "Door Left") == 0 ? 1 : std::strcmp(part, "Sunroof") == 0 ? -1 : 0; }

using PageListener = void(__cdecl*)(int page, int car, const char* screen, const char* script, const char* name, const char* value);
PageListener g_listener = nullptr;
bool g_isShown = false;
constexpr int kWindow = 3, kWindowOfCar = 4, kScreen = 11;

/// The scripts of the car, by the places they have in its add-on.
constexpr std::string_view kHelpers = R"(
function half(value)
    return value / 2
end
)";

constexpr std::string_view kDash = R"(
local helpers = use("helpers.lua")
local dash = cef.screen("Dashboard")
dash:on("ready", function(value)
    dash:send("trip", { km = value * 2 })
end)
local menu = cef.open("menu.html", { hidden = true })
function double(value)
    return value * 2
end
function quarter(value)
    return helpers.half(value) / 2
end
function ask_player()
    return use("good.lua").times(6, 7) -- that one isn't this car's
end
)";

/// Nobody names this one: it runs because it is in the folder "lua". It changes the game, and tries to get what it mustn't have.
constexpr std::string_view kMoon = R"(
tune["Vehicle.Gravity"] = -3
cef.open("moon.html")
local pictures = 0
on_frame(function() pictures = pictures + 1 end)
on_key("F3", function()
    car.sound(pictures > 5 and "runs.wav" or "stands.wav", "Door Left")
    pictures = 0
end)
on_key("F4", function() game_speed(0.5) end)
grab_keys({ "UP" })

local attempts = {
    function() return UISystem.LoadLuaScript end,
    function() return UIScreen.SetNextScreen end,
    function() return UIScreen.AddPopup end,
    function() return UIButtons.GetUserInputString end,
    function() return Amax.UpdateAccountDetails end,
    function() return Amax.SendMessage end,
    function() return Amax.GetSetDebugDevMode end,
    function() return Profile.StartAsyncDelete end,
    function() return GameProfile.ClearGameProfile end,
    function() return NetServices.ReadOnlineAccountDetails end,
    function() return NetRace.Delete end,
    function() return tune["System.Io.FsPerfLogger.DumpAccessPrefix"] end,
    function() tune["Cheats.GiveAchievement"] = true end,
    function() tune.run("SinglePlayer.UnlockAllCars") end,
    function() tune.save() end,
    function() Amax.GetNumVehicles = print end,
    function() return use("good.lua").times end,
    function() return game.UISystem end,
    function() return hook("UISystem.PlaySound", print) end,
    function() return loadstring("return 1")() end,
    function() return getmetatable("").__index.format end,
}
local lucky = {}
for number, attempt in ipairs(attempts) do
    if pcall(attempt) then
        lucky[#lucky + 1] = number
    end
end
print("moon: got through with " .. #lucky .. " of " .. #attempts .. ": " .. table.concat(lucky, " "))
print("moon: may count " .. tostring(pcall(Amax.GetNumVehicles)))

-- All of these are its own, whatever it does with them.
rawset(Amax, "GetNumVehicles", function() return 99 end)
car.open, cef.open, table.concat, string.format, UIEnums.SoundEffect = nil, nil, nil, nil, nil
)";

constexpr std::string_view kScript = R"(
local allowed = game == nil and hook == nil and loadstring == nil and dofile == nil and getfenv == nil and string.dump == nil
function knob(part, event, amount, trigger)
    if allowed and Amax.GetNumVehicles() == 0 then
        car.sound(trigger .. event .. amount .. ".wav", "Door Left")
    end
end
)";

} // namespace

extern "C" __declspec(dllexport) int __cdecl BlurTriggersMove(const char* part, const char* action, float amount, float seconds, const char* sound)
{
    std::snprintf(g_said, sizeof(g_said), "%s: %s, %g, %g, %s", part, action, amount, seconds, sound != nullptr ? sound : "usual");
    if (answerFor(part) == 1)
        g_position = amount;
    return answerFor(part);
}

extern "C" __declspec(dllexport) int __cdecl BlurTriggersUse(const char* part, int isWheel, float notches)
{
    std::snprintf(g_said, sizeof(g_said), "%s: %s %g", part, isWheel != 0 ? "wheel" : "click", notches);
    return answerFor(part);
}

extern "C" __declspec(dllexport) int __cdecl BlurTriggersPosition(const char* part, float* amount, float* aim)
{
    *amount = *aim = g_position;
    return answerFor(part);
}

extern "C" __declspec(dllexport) int __cdecl BlurTriggersSound(const char* sound, const char* part, float volume)
{
    std::snprintf(g_said, sizeof(g_said), "%s: %s, %g", part, sound, volume);
    return answerFor(part);
}

extern "C" __declspec(dllexport) int __cdecl BlurTriggersHold(const char* part, const float* degrees, const float* line, const float* shift)
{
    char turned[100] = "as it was", moved[60] = "stays";
    if (degrees != nullptr && line != nullptr)
        std::snprintf(turned, sizeof(turned), "%g around %g %g %g, %g %g %g", *degrees, line[0], line[1], line[2], line[3], line[4], line[5]);
    else if (degrees != nullptr)
        std::snprintf(turned, sizeof(turned), "%g", *degrees);
    if (shift != nullptr)
        std::snprintf(moved, sizeof(moved), "%g %g %g", shift[0], shift[1], shift[2]);
    if (answerFor(part) == 1) // (living_cars.lua asks for parts that this car hasn't got)
        std::snprintf(g_said, sizeof(g_said), "%s: %s, %s", part, turned, moved);
    return answerFor(part);
}

extern "C" __declspec(dllexport) int __cdecl BlurTriggersNumbers(float* numbers, int room)
{
    constexpr float kNumbers[] = {10, 3000, 7000, 2, 0.5f, 0, 0.25f, 40, 1, 0, 0, 0, 1, 0.1f, 0, 0.5f, 60};
    std::copy_n(kNumbers, (std::min)(room, static_cast<int>(std::size(kNumbers))), numbers);
    return static_cast<int>(std::size(kNumbers));
}

extern "C" __declspec(dllexport) int __cdecl BlurTriggersLabel(const char* trigger, const char* texts)
{
    std::snprintf(g_said, sizeof(g_said), "%s says %s", trigger, texts);
    std::replace(std::begin(g_said), std::end(g_said), '\n', '/');
    return std::strcmp(trigger, "Knob 1") == 0;
}

extern "C" __declspec(dllexport) int __cdecl BlurTriggersAnimate(const char* clip, float amount, float seconds, const char* sound)
{
    if (_stricmp(clip, "roof.cycle") != 0)
        return 0;
    std::snprintf(g_said, sizeof(g_said), "%s: %g, %g, %s", clip, amount, seconds, sound != nullptr ? sound : "silent");
    g_played = amount;
    return 1;
}

extern "C" __declspec(dllexport) int __cdecl BlurTriggersAnimation(const char* clip, float* amount, float* aim)
{
    *amount = *aim = g_played;
    return _stricmp(clip, "roof.cycle") == 0 ? 1 : 0;
}

/// The last thing a script wanted.
extern "C" __declspec(dllexport) const char* __cdecl LastWish() { return g_said; }

extern "C" __declspec(dllexport) int __cdecl BlurAddOnsRead(int car, const char* file, char* buffer, int room)
{
    constexpr std::pair<std::string_view, std::string_view> kFiles[] = {
        {"lua\\dash.lua", kDash}, {"lua\\helpers.lua", kHelpers}, {"lua\\moon.lua", kMoon}, {"lua\\program.lua", "\x1BLua not a text"},
        {"knob.lua", kScript}, {"dash.lua", "error('not this one')"}};
    const auto found = std::ranges::find_if(kFiles, [&](const auto& one) { return _stricmp(one.first.data(), file) == 0; });
    if (car != 7 || found == std::end(kFiles))
        return -1;
    const std::string_view content = found->second;
    if (buffer != nullptr)
        std::copy_n(content.data(), std::min<std::size_t>(content.size(), static_cast<std::size_t>(room)), buffer);
    return static_cast<int>(content.size());
}

/// Car 7 has one light.
extern "C" __declspec(dllexport) int __cdecl BlurAddOnsLight(int car, const char* light, int how)
{
    static bool isOn = false;
    if (car != 7 || _stricmp(light, "Arc") != 0)
        return -1;
    isOn = how == -1 ? isOn : how == 2 ? !isOn : how == 1;
    return isOn;
}

extern "C" __declspec(dllexport) int __cdecl BlurAddOnsList(int car, const char* folder, char* buffer, int room)
{
    constexpr std::string_view kNames = "dash.lua\nhelpers.lua\nmoon.LUA\nnotes.txt\n";
    if (car != 7)
        return -1;
    if (std::strcmp(folder, "lua") != 0)
        return 0;
    if (buffer != nullptr)
        std::copy_n(kNames.data(), std::min<std::size_t>(kNames.size(), static_cast<std::size_t>(room)), buffer);
    return static_cast<int>(kNames.size());
}

extern "C" __declspec(dllexport) int __cdecl BlurCefOpen(int owner, const char* page, float left, float top, float width, float height, int isShown, int wantsMouse, int wantsKeys)
{
    std::snprintf(g_said, sizeof(g_said), "open %d %s at %g %g, %g x %g%s%s%s", owner, page, left, top, width, height, isShown ? ", shown" : "", wantsMouse ? ", mouse" : "", wantsKeys ? ", keys" : "");
    g_isShown = isShown != 0;
    return std::strcmp(page, "no browser") == 0 ? -1 : std::strcmp(page, "too many") == 0 ? 0 : owner != 0 ? kWindowOfCar : kWindow;
}

extern "C" __declspec(dllexport) int __cdecl BlurCefClose(int window)
{
    std::snprintf(g_said, sizeof(g_said), "close %d", window);
    return window == kWindow;
}

extern "C" __declspec(dllexport) int __cdecl BlurCefShow(int window, int isShown)
{
    std::snprintf(g_said, sizeof(g_said), "show %d %d", window, isShown);
    g_isShown = isShown != 0;
    return window == kWindow;
}

extern "C" __declspec(dllexport) int __cdecl BlurCefWants(int window, int mouse, int keys)
{
    std::snprintf(g_said, sizeof(g_said), "wants %d %d %d", window, mouse, keys);
    return window == kWindow;
}

extern "C" __declspec(dllexport) int __cdecl BlurCefIsShown(int window) { return window == kWindow && g_isShown; }

/// Somebody writes into the page for as long as the last wish says "writing".
extern "C" __declspec(dllexport) int __cdecl BlurCefHasKeys() { return std::strstr(g_said, "writing") != nullptr; }

/// He drives car 7.
extern "C" __declspec(dllexport) int __cdecl BlurCefScreen(const char* name, int car)
{
    return (car == 0 || car == 7) && (*name == 0 || _stricmp(name, "Dashboard") == 0) ? kScreen : 0;
}

extern "C" __declspec(dllexport) void __cdecl BlurCefTell(int page, const char* name, const char* value) { std::snprintf(g_said, sizeof(g_said), "tell %d %s %s", page, name, value); }

extern "C" __declspec(dllexport) void __cdecl BlurCefListen(PageListener listener) { g_listener = listener; }

/// What a page says.
extern "C" __declspec(dllexport) void __cdecl PageSays(int page, int car, const char* screen, const char* script, const char* name, const char* value)
{
    if (g_listener != nullptr)
        g_listener(page, car, screen, script, name, value);
}
