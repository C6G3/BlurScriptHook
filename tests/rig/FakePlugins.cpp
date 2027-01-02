// Plays the part of three other plugins for blur_rig. BlurTriggers.asi has a car with a left door and a clip for its roof, and that's all it has;
// BlurAddOns.asi knows car 7 and car 9, which bring some scripts along, and an add-on without a car, "hood pack"; BlurCef.asi opens windows that nobody
// sees, and the player's car has a screen called Dashboard. With WITHOUT_TREE it is a BlurAddOns from before 0.17, which has no tree with all files.

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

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
    local shared = use("shared.lua") -- one of the player's own: a copy of it runs for this car, with the rights of this script
    return { shared.twice(21), shared.rights }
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
    function() return use("shared.lua").hook_it() end,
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

/// Nobody has to ask for this one either: its add-on has no car, so it always runs.
constexpr std::string_view kHood = R"(
local pictures = 0
on_frame(function() pictures = pictures + 1 end)
function count() return pictures end
function grip(value) tune["Vehicle.TransverseGripScale"] = value end
function lift(sound) return car.animate("hood", 1, 2, sound or "metal/open.wav") end
function roof() return car.animate("roof.cycle", 1) end
function notes() return files.read("notes.txt") .. ", " .. #files.list("hood pack") .. ", " .. tostring(files.exists("nothing.txt")) end
function angle(value) return use("lib/angles.lua").half(value) end
function page() cef.open("hud.html?big") end
function rights() return hook == nil and "few" or "all" end
function called(part, event) car.sound(event, "Door Left") end
function slow() wait(20) return use("lib/angles").half(8) end
)";

/// In a folder further down, so somebody has to ask for it. It uses another script of its own add-on.
constexpr std::string_view kWheel = R"(
local helpers = use("helpers.lua")
function name() return "wheel" .. helpers.half(4) end
)";

/// These two are in a folder further down. What lies beside a script comes before what is called the same elsewhere in its add-on.
constexpr std::string_view kRim = R"(
function knob() car.sound(use("sizes.lua").rim, "Door Left") end
)";
constexpr std::string_view kParts = R"(
function name() return use("hood.lua").name end
function turn() return car.animate("turn", 1) end
)";

/// Of car 9, which uses what car 7 has.
constexpr std::string_view kBorrowing = R"(
local wheel = use("seven/parts/wheel.lua")
function knob()
    car.sound(wheel.name(), "Door Left")
end
)";

/// Everything that add-ons have in here.
struct File {
    std::string_view addOn, name, content;
};
constexpr File kFiles[] = {
    {"hood pack", "BlurCef\\hud.html", "<html>"},
    {"hood pack", "animations\\hood.cycle", "clip"},
    {"hood pack", "audio\\metal\\open.wav", "sound"},
    {"hood pack", "lua\\hood.lua", kHood},
    {"hood pack", "lua\\lib\\angles.lua", kHelpers},
    {"hood pack", "lua\\lib\\hood.lua", "name = 'beside'"},
    {"hood pack", "lua\\lib\\parts.lua", kParts},
    {"hood pack", "lua\\lib\\turn.cycle", "clip"},
    {"hood pack", "notes.txt", "hoods"},
    {"nine", "lua\\nine.lua", kBorrowing},
    {"seven", "dash.lua", "error('not this one')"},
    {"seven", "knob.lua", kScript},
    {"seven", "lua\\dash.lua", kDash},
    {"seven", "lua\\helpers.lua", kHelpers},
    {"seven", "lua\\moon.LUA", kMoon},
    {"seven", "lua\\notes.txt", "no script"},
    {"seven", "lua\\parts\\program.lua", "\x1BLua not a text"},
    {"seven", "lua\\parts\\rim.lua", kRim},
    {"seven", "lua\\parts\\sizes.lua", "rim = 'beside'"},
    {"seven", "lua\\parts\\wheel.lua", kWheel},
    {"seven", "sizes.lua", "error('not this one')"},
};

/// The add-on that brings this car, or nothing.
std::string_view addOnOf(int car) { return car == 7 ? "seven" : car == 9 ? "nine" : ""; }

/// As the functions of BlurAddOns do it: as much as there is room for, and how long all of it is.
int given(std::string_view content, char* buffer, int room)
{
    if (buffer != nullptr)
        std::copy_n(content.data(), std::min<std::size_t>(content.size(), static_cast<std::size_t>(room)), buffer);
    return static_cast<int>(content.size());
}

bool isSame(std::string_view a, std::string_view b) { return a.size() == b.size() && _strnicmp(a.data(), b.data(), a.size()) == 0; }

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

extern "C" __declspec(dllexport) int __cdecl BlurTriggersLoop(const char* sound, const char* part, float volume, float pitch)
{
    std::snprintf(g_said, sizeof(g_said), "%s: %s goes on, %g, %g", part, sound, volume, pitch);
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

/// The roof of the car, and what others have.
static bool isClip(std::string_view name)
{
    constexpr std::string_view kClips[] = {"roof.cycle", "animations/hood pack/hood.cycle", "lua/hood pack/lib/turn.cycle", "lua/menu/turn.cycle"};
    return std::ranges::any_of(kClips, [&](std::string_view clip) { return isSame(name, clip); });
}

extern "C" __declspec(dllexport) int __cdecl BlurTriggersAnimate(const char* clip, float amount, float seconds, const char* sound)
{
    if (!isClip(clip))
        return 0;
    std::snprintf(g_said, sizeof(g_said), "%s: %g, %g, %s", clip, amount, seconds, sound != nullptr ? sound : "silent");
    g_played = amount;
    return 1;
}

extern "C" __declspec(dllexport) int __cdecl BlurTriggersAnimation(const char* clip, float* amount, float* aim)
{
    *amount = *aim = g_played;
    return isClip(clip) ? 1 : 0;
}

/// The last thing a script wanted.
extern "C" __declspec(dllexport) const char* __cdecl LastWish() { return g_said; }

extern "C" __declspec(dllexport) int __cdecl BlurAddOnsRead(int car, const char* file, char* buffer, int room)
{
    const auto found = std::ranges::find_if(kFiles, [&](const File& one) { return one.addOn == addOnOf(car) && isSame(one.name, file); });
    return found != std::end(kFiles) ? given(found->content, buffer, room) : -1;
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

// electrics.values, without looking into the JSON: the real one has tests of its own.

static std::map<std::string, std::string> g_values{{"kmh", "36"}, {"hazard", "false"}};

extern "C" __declspec(dllexport) int __cdecl BlurElectricsGet(const char* name, char* buffer, int room)
{
    const auto value = g_values.find(name);
    return value != g_values.end() ? given(value->second, buffer, room) : -1;
}

extern "C" __declspec(dllexport) int __cdecl BlurElectricsNumber(const char* name, double* number)
{
    const auto value = g_values.find(name);
    if (value == g_values.end())
        return -1;
    const std::string& json = value->second;
    char* end = nullptr;
    *number = json == "true" ? 1 : json == "false" ? 0 : std::strtod(json.c_str(), &end);
    return json == "true" || json == "false" || (end != json.c_str() && *end == '\0') ? 1 : 0;
}

extern "C" __declspec(dllexport) int __cdecl BlurElectricsSet(const char* name, const char* json)
{
    if (std::strcmp(name, "kmh") == 0)
        return 0;
    if (std::strcmp(json, "null") == 0)
        g_values.erase(name);
    else
        g_values[name] = json;
    return 1;
}

extern "C" __declspec(dllexport) int __cdecl BlurElectricsSince(unsigned* version, char* buffer, int room)
{
    std::string all = "{";
    for (const auto& [name, json] : g_values)
        all += (all.size() > 1 ? "," : "") + ("\"" + name + "\":") + json;
    *version = 1;
    return given(all + "}", buffer, room);
}

extern "C" __declspec(dllexport) int __cdecl BlurAddOnsList(int car, const char* folder, char* buffer, int room)
{
    if (addOnOf(car).empty())
        return -1;
    std::string names;
    for (const File& file : kFiles)
        if (const std::size_t end = file.name.rfind('\\'); file.addOn == addOnOf(car) && end != std::string_view::npos && isSame(file.name.substr(0, end), folder))
            names += std::string(file.name.substr(end + 1)) + '\n';
    return given(names, buffer, room);
}

#ifndef WITHOUT_TREE

// The tree with all files, as far as the tests look at it. The real one has tests of its own.

static std::filesystem::path g_scripts; ///< what this plugin has mounted as "lua"

struct Found {
    std::string place;
    const File* file = nullptr; ///< null: it is in g_scripts
};

static std::string placeOf(const File& file)
{
    const std::size_t end = file.name.find('\\');
    return end == std::string_view::npos ? std::format("addons\\{}\\{}", file.addOn, file.name)
                                         : std::format("{}\\{}{}", file.name.substr(0, end), file.addOn, file.name.substr(end));
}

static std::optional<Found> fileAt(const std::string& place)
{
    for (const File& file : kFiles)
        if (isSame(placeOf(file), place) || isSame(std::format("addons\\{}\\{}", file.addOn, file.name), place))
            return Found{placeOf(file), &file};
    std::error_code ignored;
    return !g_scripts.empty() && isSame(place.substr(0, 4), "lua\\") && std::filesystem::is_regular_file(g_scripts / place.substr(4), ignored) ? std::optional(Found{place})
                                                                                                                                            : std::nullopt;
}

static std::optional<Found> fileCalled(std::string own, const std::string& kind, std::string name)
{
    std::ranges::replace(name, '/', '\\');
    if (name.empty() || name.starts_with('\\') || name.find("..") != std::string::npos)
        return std::nullopt;
    std::vector<std::string> places;
    if (own.find('\\') != std::string::npos) { // a script asks: what lies beside it comes first
        const std::optional<Found> script = fileAt(own);
        places.push_back(own.substr(0, own.rfind('\\') + 1) + name);
        own = script && script->file != nullptr ? std::string(script->file->addOn) : "";
    }
    if (!own.empty()) {
        if (!kind.empty())
            places.push_back("addons\\" + own + "\\" + kind + "\\" + name);
        places.push_back("addons\\" + own + "\\" + name);
    }
    if (!kind.empty() && !isSame(name.substr(0, kind.size() + 1), kind + "\\"))
        places.push_back(kind + "\\" + name);
    places.push_back(name);
    places.push_back("addons\\" + name);
    for (const std::string& place : places)
        if (std::optional<Found> found = fileAt(place))
            return found;
    return std::nullopt;
}

extern "C" __declspec(dllexport) int __cdecl BlurFilesOfCar(int car, char* name, int room) { return !addOnOf(car).empty() ? given(addOnOf(car), name, room) : -1; }

extern "C" __declspec(dllexport) int __cdecl BlurFilesCars(const char* addOn, int* cars, int room)
{
    const int car = isSame(addOn, "seven") ? 7 : isSame(addOn, "nine") ? 9 : 0;
    if (car != 0 && room > 0)
        *cars = car;
    return car != 0 ? 1 : isSame(addOn, "hood pack") ? 0 : -1;
}

extern "C" __declspec(dllexport) int __cdecl BlurFilesFind(const char* own, const char* kind, const char* name, char* place, int room)
{
    const std::optional<Found> found = fileCalled(own, kind, name);
    return found ? given(found->place, place, room) : -1;
}

extern "C" __declspec(dllexport) int __cdecl BlurFilesOwner(const char* place, char* name, int room)
{
    const std::optional<Found> found = fileAt(place);
    return found ? given(found->file != nullptr ? found->file->addOn : "", name, room) : -1;
}

extern "C" __declspec(dllexport) int __cdecl BlurFilesRead(const char* place, char* buffer, int room)
{
    const std::optional<Found> found = fileAt(place);
    if (!found)
        return -1;
    if (found->file != nullptr)
        return given(found->file->content, buffer, room);
    std::ifstream file(g_scripts / std::string(place).substr(4), std::ios::binary);
    return given(std::string(std::istreambuf_iterator<char>(file), {}), buffer, room);
}

extern "C" __declspec(dllexport) int __cdecl BlurFilesList(const char* folder, char* places, int room)
{
    std::string wanted = folder, all;
    std::ranges::replace(wanted, '/', '\\');
    while (wanted.ends_with('\\'))
        wanted.pop_back();
    if (std::ranges::any_of(kFiles, [&](const File& file) { return isSame(file.addOn, wanted); }))
        wanted = "addons\\" + wanted;
    const auto add = [&](const std::string& place) {
        if (wanted.empty() || isSame(place.substr(0, wanted.size() + 1), wanted + "\\"))
            all += place + '\n';
    };
    std::error_code ignored;
    for (std::filesystem::recursive_directory_iterator entry(g_scripts, ignored), end; entry != end; entry.increment(ignored))
        if (entry->is_regular_file(ignored) && !entry->path().filename().string().starts_with('_'))
            add("lua\\" + entry->path().lexically_relative(g_scripts).string());
    for (const File& file : kFiles)
        add(isSame(wanted.substr(0, 6), "addons") ? std::format("addons\\{}\\{}", file.addOn, file.name) : placeOf(file));
    return given(all, places, room);
}

extern "C" __declspec(dllexport) int __cdecl BlurFilesMount(const char* where, const wchar_t* folder)
{
    if (std::strcmp(where, "lua") != 0)
        return 0;
    g_scripts = folder;
    return 1;
}

#endif

extern "C" __declspec(dllexport) int __cdecl BlurCefOpen(int owner, const char* page, float left, float top, float width, float height, int isShown, int wantsMouse, int wantsKeys)
{
    std::snprintf(g_said, sizeof(g_said), "open %d %s at %g %g, %g x %g%s%s%s", owner, page, left, top, width, height, isShown ? ", shown" : "", wantsMouse ? ", mouse" : "", wantsKeys ? ", keys" : "");
    g_isShown = isShown != 0;
    return std::strcmp(page, "no browser") == 0 ? -1 : std::strcmp(page, "too many") == 0 ? 0 : owner != 0 ? kWindowOfCar : kWindow;
}

/// For an add-on that has no car.
extern "C" __declspec(dllexport) int __cdecl BlurCefOpenFor(const char* addOn, const char* page, float left, float top, float width, float height, int isShown, int wantsMouse, int wantsKeys)
{
    BlurCefOpen(0, page, left, top, width, height, isShown, wantsMouse, wantsKeys);
    const std::string said = g_said;
    std::snprintf(g_said, sizeof(g_said), "for %s: %s", addOn, said.c_str());
    return kWindow;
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
