#include "ScriptHost.hpp"

#include "Guard.hpp"
#include "Keys.hpp"
#include "Music.hpp"
#include "Text.hpp"
#include "game/Addresses.hpp"
#include "game/Race.hpp"

#include <windows.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <utility>

namespace bsh {
namespace {

constexpr const char* kRegistryName = "BlurScriptHook";
constexpr int kInstructionsBetweenChecks = 100'000;

ScriptHost* g_host = nullptr;

/// Where the interpreter is at the moment. A native function that crashes leaves it in the
/// middle of something; going back to a remembered position makes it usable again.
/// The stacks can move in memory meanwhile, so positions in them are kept as distances.
class Position {
public:
    explicit Position(const lua::State& L)
        : top_(L.top - L.stack), base_(L.base - L.stack), callInfo_(L.callInfo - L.callInfoBase), savedPc_(L.savedPc),
          nestedCalls_(L.nestedCalls), baseCalls_(L.baseCalls), allowHook_(L.allowHook), errorJump_(L.errorJump),
          errorHandler_(L.errorHandler)
    {
    }

    void restore(lua::State& L) const
    {
        L.top = L.stack + top_;
        L.base = L.stack + base_;
        L.callInfo = L.callInfoBase + callInfo_;
        L.savedPc = savedPc_;
        L.nestedCalls = nestedCalls_;
        L.baseCalls = baseCalls_;
        L.allowHook = allowHook_;
        L.errorJump = errorJump_;
        L.errorHandler = errorHandler_;
    }

private:
    std::ptrdiff_t top_;
    std::ptrdiff_t base_;
    std::ptrdiff_t callInfo_;
    const void* savedPc_;
    std::uint16_t nestedCalls_;
    std::uint16_t baseCalls_;
    std::uint8_t allowHook_;
    void* errorJump_;
    std::ptrdiff_t errorHandler_;
};

void pushText(lua::State* L, std::string_view text) { lua::pushlstring(L, text.data(), text.size()); }

/// "script.lua:12: " of the script that called, skipping the plugin's own Lua code.
void pushPlace(lua::State* L)
{
    for (int level = 1; level <= 5; ++level) {
        lua::where(L, level);
        if (!std::string_view(lua::tostring(L, -1)).starts_with("prelude:"))
            return;
        lua::pop(L, 1);
    }
    lua::pushstring(L, "");
}

/// "FFCC00" (red, green, blue) in the order the screen wants it.
std::uint32_t parseColour(std::string_view text, double opacity)
{
    if (text.starts_with('#'))
        text.remove_prefix(1);
    std::uint32_t rgb = 0xFFFFFF;
    std::from_chars(text.data(), text.data() + text.size(), rgb, 16);
    const auto alpha = static_cast<std::uint32_t>(std::clamp(opacity, 0.0, 1.0) * 255.0 + 0.5);
    return alpha << 24 | (rgb & 0xFF) << 16 | (rgb & 0xFF00) | (rgb >> 16 & 0xFF);
}

using blur::memoryAt;

} // namespace

/// The functions that prelude.lua gets as "host". Arguments are read before anything with a
/// destructor is created, because a wrong argument leaves the function at once.
struct HostFunctions {
    using Body = int (*)(lua::State*, ScriptHost&);

    /// Turns C++ exceptions into Lua errors.
    template <Body body>
    static int __cdecl wrapped(lua::State* L)
    {
        try {
            return body(L, *g_host);
        } catch (const std::exception& error) {
            pushPlace(L);
            lua::pushstring(L, error.what());
            lua::concat(L, 2);
        }
        return lua::raise(L);
    }

    static std::string_view text(lua::State* L, int argument)
    {
        std::size_t length = 0;
        const char* data = lua::checklstring(L, argument, &length);
        return {data, length};
    }

    static blur::TuningVariable& variable(lua::State* L, ScriptHost& host, int argument)
    {
        const std::string_view name = trimmed(text(L, argument));
        if (blur::TuningVariable* found = host.tuning_.find(name))
            return *found;
        throw std::invalid_argument(std::format("there is no tuning variable \"{}\". Try: find {}", name, name.substr(name.rfind('.') + 1)));
    }

    static int print(lua::State* L, ScriptHost& host)
    {
        const std::string_view message = text(L, 1);
        host.say(static_cast<Level>(std::clamp(lua::tointeger(L, 2), 0, 4)), message);
        return 0;
    }

    static int clear(lua::State*, ScriptHost&)
    {
        log().clear();
        return 0;
    }

    static int clock(lua::State* L, ScriptHost&)
    {
        lua::pushnumber(L, secondsNow());
        return 1;
    }

    static int online(lua::State* L, ScriptHost&)
    {
        lua::pushboolean(L, isOnlineSession());
        return 1;
    }

    // Natives

    /// The closure that guard() returns. Upvalues: the native, its name, why it is refused.
    static int __cdecl callNative(lua::State* L)
    {
        const auto native = reinterpret_cast<lua::CFunction>(lua::touserdata(L, lua::upvalue(1)));
        const char* name = lua::tostring(L, lua::upvalue(2));
        if (const char* refusal = lua::tostring(L, lua::upvalue(3)))
            return lua::error(L, "%s", refusal);

        const Position before(*L);
        const char* outer = std::exchange(g_host->currentNative_, name);
        int results = 0;
        auto run = [&] { results = native(L); };
        Crash crash;
        const bool survived = runGuarded(run, crash);
        g_host->currentNative_ = outer;
        if (survived)
            return results;
        before.restore(*L);
        {
            const std::string message = std::format("{} crashed ({}). Most likely it needs something that isn't there now, "
                                                    "such as a running race.", name, crash.describe());
            pushPlace(L);
            lua::pushstring(L, message.c_str());
        }
        lua::concat(L, 2);
        return lua::raise(L);
    }

    static int guard(lua::State* L, ScriptHost& host)
    {
        lua::checktype(L, 1, lua::Type::Function);
        const std::string_view name = text(L, 2);
        const lua::CFunction native = lua::tocfunction(L, 1);
        if (native == nullptr) { // replaced by a Lua function of a script: nothing to guard
            lua::pushvalue(L, 1);
            return 1;
        }
        lua::pushlightuserdata(L, reinterpret_cast<void*>(native));
        pushText(L, name);
        const NativeInfo* info = host.natives_.find(name);
        if (info != nullptr && info->has("save") && host.settings_.protectSave)
            pushText(L, std::format("{} changes your save game, so it is switched off. Write ProtectSave=0 into "
                                    "BlurScriptHook.ini if you really want it.", name));
        else
            lua::pushnil(L);
        lua::pushcclosure(L, callNative, 3);
        return 1;
    }

    /// A list of names, and how many of them have the words in the name itself.
    template <class Items>
    static int pushFound(lua::State* L, const Items& items, std::string_view words)
    {
        lua::createtable(L, 0, 0);
        int count = 0;
        int named = 0;
        for (const auto* item : items) {
            pushText(L, item->name);
            lua::rawseti(L, -2, ++count);
            named += hasWords(item->name, words) ? 1 : 0;
        }
        lua::pushinteger(L, named);
        return 2;
    }

    static int findNatives(lua::State* L, ScriptHost& host)
    {
        const std::string_view words = text(L, 1);
        return pushFound(L, host.natives_.search(words), words);
    }

    static int nativeInfo(lua::State* L, ScriptHost& host)
    {
        const NativeInfo* native = host.natives_.find(text(L, 1));
        if (native == nullptr)
            return 0;
        for (const std::string_view part : {native->arguments, native->returns, native->tags, native->what, native->use})
            pushText(L, part);
        lua::createtable(L, 0, 0);
        int count = 0;
        for (const std::string_view example : native->examples) {
            pushText(L, example);
            lua::rawseti(L, -2, ++count);
        }
        return 6;
    }

    static int suggest(lua::State* L, ScriptHost& host)
    {
        const std::string_view found = host.natives_.suggestion(text(L, 1));
        if (found.empty())
            return 0;
        pushText(L, found);
        return 1;
    }

    // Tuning variables

    /// words, true to look into the descriptions as well
    static int tuneFind(lua::State* L, ScriptHost& host)
    {
        const std::string_view words = text(L, 1);
        return pushFound(L, lua::toboolean(L, 2) != 0 ? host.findVariables(words) : host.tuning_.search(words), words);
    }

    static int tuneGet(lua::State* L, ScriptHost& host)
    {
        const blur::TuningVariable& found = variable(L, host, 1);
        const TuningValue value = currentValue(found);
        switch (found.type()) {
        case blur::TuningType::Bool: lua::pushboolean(L, value.number != 0); break;
        case blur::TuningType::Int:
        case blur::TuningType::Float: lua::pushnumber(L, value.number); break;
        case blur::TuningType::Enum:
        case blur::TuningType::Text: pushText(L, describeValue(found, value)); break;
        case blur::TuningType::Action: throw std::invalid_argument(std::format("{0} is a command. Use tune.run(\"{0}\")", found.name));
        default:
            lua::createtable(L, 4, 0);
            for (int i = 0; i < vectorSize(found.type()); ++i) {
                lua::pushnumber(L, value.vector[static_cast<std::size_t>(i)]);
                lua::rawseti(L, -2, i + 1);
            }
            break;
        }
        return 1;
    }

    static int tuneSet(lua::State* L, ScriptHost& host)
    {
        blur::TuningVariable& found = variable(L, host, 1);
        const int numbers = vectorSize(found.type());
        TuningValue value;
        if (lua::type(L, 2) == lua::Type::Table && numbers > 0) {
            for (int i = 0; i < numbers; ++i) {
                lua::rawgeti(L, 2, i + 1);
                if (lua::isnumber(L, -1) == 0)
                    throw std::invalid_argument(std::format("{} needs {} numbers", found.name, numbers));
                value.vector[static_cast<std::size_t>(i)] = static_cast<float>(lua::tonumber(L, -1));
                lua::pop(L, 1);
            }
        } else if (lua::type(L, 2) == lua::Type::Boolean) {
            value = parseValue(found, lua::toboolean(L, 2) != 0 ? "true" : "false");
        } else if (lua::type(L, 2) == lua::Type::Number && (found.type() == blur::TuningType::Int || found.type() == blur::TuningType::Float)) {
            value.number = lua::tonumber(L, 2);
        } else {
            value = parseValue(found, text(L, 2));
        }
        host.tuning_.set(found, value);
        return 0;
    }

    static int tuneSetText(lua::State* L, ScriptHost& host)
    {
        const std::string_view value = text(L, 2);
        blur::TuningVariable& found = variable(L, host, 1);
        host.tuning_.set(found, parseValue(found, value));
        return 0;
    }

    static int tuneReset(lua::State* L, ScriptHost& host)
    {
        int count = 1;
        if (lua::type(L, 1) == lua::Type::String) {
            blur::TuningVariable& found = variable(L, host, 1);
            count = host.tuning_.changed(found) ? 1 : 0;
            host.tuning_.reset(found);
        } else {
            count = static_cast<int>(host.tuning_.changedCount());
            host.tuning_.resetAll();
        }
        lua::pushinteger(L, count);
        return 1;
    }

    static int tuneRun(lua::State* L, ScriptHost& host)
    {
        blur::TuningVariable& found = variable(L, host, 1);
        host.checkAllowed(found.name);
        host.tuning_.run(found);
        return 0;
    }

    static int tuneSave(lua::State* L, ScriptHost& host)
    {
        lua::pushinteger(L, host.tuning_.save(host.settings_.scripts / "tuning.ini"));
        return 1;
    }

    /// value, kind, the game's own value, range or choices, changed?, unused?, changes the save?, what it is, its use
    static int tuneInfo(lua::State* L, ScriptHost& host)
    {
        const blur::TuningVariable* found = host.tuning_.find(trimmed(text(L, 1)));
        if (found == nullptr)
            return 0;
        const bool isCommand = found->type() == blur::TuningType::Action;
        std::string range;
        if (found->type() == blur::TuningType::Enum) {
            for (const blur::TuningChoice* choice = found->choices; choice->name != nullptr; ++choice)
                range += (range.empty() ? "" : ", ") + std::string(choice->name);
        } else if (found->hasRange() && found->type() == blur::TuningType::Int) {
            range = std::format("{} to {}", found->integer.min, found->integer.max);
        } else if (found->hasRange() && found->type() == blur::TuningType::Float) {
            range = std::format("{:.6g} to {:.6g}", found->real.min, found->real.max);
        }
        const TuningNote* note = host.natives_.tuningNote(found->name);
        pushText(L, isCommand ? "" : describeValue(*found, currentValue(*found)));
        pushText(L, typeName(found->type()));
        pushText(L, isCommand ? "" : host.tuning_.originalText(*found));
        pushText(L, range);
        lua::pushboolean(L, host.tuning_.changed(*found));
        lua::pushboolean(L, note != nullptr && note->has("unused"));
        lua::pushboolean(L, note != nullptr && note->has("save"));
        pushText(L, note != nullptr ? note->what : std::string_view());
        pushText(L, note != nullptr ? note->use : std::string_view());
        return 9;
    }

    /// Changes the game's speed when there is an argument, and returns it.
    static int gameSpeed(lua::State* L, ScriptHost& host)
    {
        if (lua::type(L, 1) == lua::Type::Number)
            host.setGameSpeed(std::clamp(static_cast<float>(lua::tonumber(L, 1)), 0.05f, 4.0f));
        const char* game = memoryAt<const char*>(blur::address::kGame);
        lua::pushnumber(L, game != nullptr ? *reinterpret_cast<const float*>(game + blur::address::kGameSpeedOffset) : host.gameSpeed_);
        return 1;
    }

    // Keys and the screen

    static int keyCodeOf(lua::State* L, ScriptHost&)
    {
        const int code = keyCode(text(L, 1));
        if (code == 0)
            return 0;
        lua::pushinteger(L, code);
        return 1;
    }

    static int keyDown(lua::State* L, ScriptHost&)
    {
        const int key = lua::tointeger(L, 1);
        const bool down = (GetAsyncKeyState(key) & 0x8000) != 0;
        DWORD process = 0; // keys pressed in another program don't count
        GetWindowThreadProcessId(GetForegroundWindow(), &process);
        lua::pushboolean(L, down && process == GetCurrentProcessId() && !isForPage(key));
        return 1;
    }

    /// Whether somebody is writing into a web page (the plugin BlurCef) with this key. F1 to F24 always are for scripts.
    static bool isForPage(int key)
    {
        const auto hasKeys = functionOf<int(__cdecl*)()>(L"BlurCef.asi", "BlurCefHasKeys");
        return (key < VK_F1 || key > VK_F24) && hasKeys != nullptr && hasKeys() != 0;
    }

    static int grabKeys(lua::State* L, ScriptHost& host)
    {
        lua::checktype(L, 1, lua::Type::Table);
        std::vector<int> codes;
        for (int i = 1; i <= static_cast<int>(lua::objlen(L, 1)); ++i) {
            lua::rawgeti(L, 1, i);
            codes.push_back(lua::tointeger(L, -1));
            lua::pop(L, 1);
        }
        host.grabbedKeys_.set(codes);
        return 0;
    }

    static int notify(lua::State* L, ScriptHost& host)
    {
        const std::string_view message = text(L, 1);
        const double seconds = lua::checknumber(L, 2);
        host.display_.notify(std::string(message), std::clamp(seconds, 0.5, 60.0));
        return 0;
    }

    static float number(lua::State* L, int argument) { return static_cast<float>(lua::checknumber(L, argument)); }

    /// A list of so many numbers, or nothing for nil.
    template <std::size_t kCount>
    static std::optional<std::array<float, kCount>> numbersIn(lua::State* L, int argument)
    {
        if (lua::type(L, argument) <= lua::Type::Nil)
            return std::nullopt;
        lua::checktype(L, argument, lua::Type::Table);
        std::array<float, kCount> numbers{};
        for (std::size_t i = 0; i < kCount; ++i) {
            lua::rawgeti(L, argument, static_cast<int>(i) + 1);
            if (lua::type(L, -1) != lua::Type::Number)
                throw std::invalid_argument(std::format("a list of {} numbers belongs there", kCount));
            numbers[i] = static_cast<float>(lua::tonumber(L, -1));
            lua::settop(L, -2);
        }
        return numbers;
    }

    static void add(ScriptHost& host, Drawing drawing)
    {
        if (host.drawings_.size() < 1000) // a script that draws in an endless loop shouldn't fill the memory
            host.drawings_.push_back(std::move(drawing));
    }

    /// x, y, text, size, colour, opacity, align
    static int drawText(lua::State* L, ScriptHost& host)
    {
        const float x = number(L, 1);
        const float y = number(L, 2);
        const std::string_view message = text(L, 3);
        const float size = std::clamp(number(L, 4), 0.3f, 10.0f);
        const std::uint32_t colour = parseColour(text(L, 5), lua::checknumber(L, 6));
        const float align = std::clamp(number(L, 7), 0.0f, 1.0f);
        add(host, {.x = x, .y = y, .colour = colour, .size = size, .align = align, .text = std::string(message)});
        return 0;
    }

    /// x, y, width, height, colour, opacity
    static int drawBox(lua::State* L, ScriptHost& host)
    {
        const float x = number(L, 1);
        const float y = number(L, 2);
        const float width = number(L, 3);
        const float height = number(L, 4);
        const std::uint32_t colour = parseColour(text(L, 5), lua::checknumber(L, 6));
        if (width > 0 && height > 0)
            add(host, {.x = x, .y = y, .width = width, .height = height, .colour = colour});
        return 0;
    }

    // Other plugins

    /// A function that another plugin offers, or null when it isn't there.
    template <class Function>
    static Function functionOf(const wchar_t* plugin, const char* name)
    {
        const HMODULE module = GetModuleHandleW(plugin);
        return module != nullptr ? reinterpret_cast<Function>(GetProcAddress(module, name)) : nullptr;
    }

    // The parts of the player's car: the plugin BlurTriggers moves them

    template <class Function>
    static Function ofTriggers(const char* name)
    {
        const auto function = functionOf<Function>(L"BlurTriggers.asi", name);
        if (function == nullptr)
            throw std::runtime_error(std::format("for this you need the plugin BlurTriggers{}: https://github.com/C6G3/BlurTriggers",
                                                 GetModuleHandleW(L"BlurTriggers.asi") != nullptr ? ", a newer one than yours" : ""));
        return function;
    }

    /// `answer`: 1, or 0 when the car hasn't got the part or there is no car now, or -1 when the words make no sense.
    static int pushDone(lua::State* L, int answer, const char* part)
    {
        if (answer < 0)
            throw std::invalid_argument(std::format("\"{}\" is no part of a car, or it can't do that", part));
        lua::pushboolean(L, answer);
        return 1;
    }

    /// part, action, how far, seconds, sound or nil
    static int movePart(lua::State* L, ScriptHost&)
    {
        const char* part = lua::checklstring(L, 1, nullptr);
        const char* action = lua::checklstring(L, 2, nullptr);
        const float amount = number(L, 3), seconds = number(L, 4);
        const char* sound = lua::tostring(L, 5);
        const auto move = ofTriggers<int(__cdecl*)(const char*, const char*, float, float, const char*)>("BlurTriggersMove");
        return pushDone(L, move(part, action, amount, seconds, sound), part);
    }

    /// part, whether it was the wheel, how many notches
    static int usePart(lua::State* L, ScriptHost&)
    {
        const char* part = lua::checklstring(L, 1, nullptr);
        const int isWheel = lua::toboolean(L, 2);
        const float notches = number(L, 3);
        return pushDone(L, ofTriggers<int(__cdecl*)(const char*, int, float)>("BlurTriggersUse")(part, isWheel, notches), part);
    }

    /// Returns how far it is open, and where it is going.
    static int partPosition(lua::State* L, ScriptHost&)
    {
        const char* part = lua::checklstring(L, 1, nullptr);
        float amount = 0, aim = 0;
        const int answer = ofTriggers<int(__cdecl*)(const char*, float*, float*)>("BlurTriggersPosition")(part, &amount, &aim);
        pushDone(L, answer, part);
        if (answer == 0) {
            lua::pushnil(L);
            return 1;
        }
        lua::pushnumber(L, amount);
        lua::pushnumber(L, aim);
        return 2;
    }

    /// file, part, volume
    static int partSound(lua::State* L, ScriptHost&)
    {
        const char* file = lua::checklstring(L, 1, nullptr);
        const char* part = lua::checklstring(L, 2, nullptr);
        const float volume = number(L, 3);
        return pushDone(L, ofTriggers<int(__cdecl*)(const char*, const char*, float)>("BlurTriggersSound")(file, part, volume), part);
    }

    /// file, part, volume, pitch
    static int loopSound(lua::State* L, ScriptHost&)
    {
        const char* file = lua::checklstring(L, 1, nullptr);
        const char* part = lua::checklstring(L, 2, nullptr);
        const float volume = number(L, 3), pitch = number(L, 4);
        return pushDone(L, ofTriggers<int(__cdecl*)(const char*, const char*, float, float)>("BlurTriggersLoop")(file, part, volume, pitch), part);
    }

    /// part, degrees or nil, six numbers for the line it turns around or nil, three for how far it is moved or nil: {-0.39, 0.47, 0.79}
    static int holdPart(lua::State* L, ScriptHost&)
    {
        const char* part = lua::checklstring(L, 1, nullptr);
        const bool isTurned = lua::type(L, 2) == lua::Type::Number;
        const float degrees = isTurned ? number(L, 2) : 0;
        const std::optional<std::array<float, 6>> line = numbersIn<6>(L, 3);
        const std::optional<std::array<float, 3>> shift = numbersIn<3>(L, 4);
        const auto hold = ofTriggers<int(__cdecl*)(const char*, const float*, const float*, const float*)>("BlurTriggersHold");
        return pushDone(L, hold(part, isTurned ? &degrees : nullptr, line ? line->data() : nullptr, shift ? shift->data() : nullptr), part);
    }

    /// trigger, the texts of its bubble with line breaks in between
    static int labelTrigger(lua::State* L, ScriptHost&)
    {
        const char* trigger = lua::checklstring(L, 1, nullptr);
        const char* texts = lua::checklstring(L, 2, nullptr);
        lua::pushboolean(L, ofTriggers<int(__cdecl*)(const char*, const char*)>("BlurTriggersLabel")(trigger, texts));
        return 1;
    }

    /// Returns what the car does now, a list of numbers in the order that BlurTriggers has them. nil when there is no car.
    static int carNumbers(lua::State* L, ScriptHost&)
    {
        std::array<float, 32> numbers{};
        const int count = ofTriggers<int(__cdecl*)(float*, int)>("BlurTriggersNumbers")(numbers.data(), static_cast<int>(numbers.size()));
        if (count == 0) {
            lua::pushnil(L);
            return 1;
        }
        lua::createtable(L, count, 0);
        for (int i = 0; i < std::min(count, static_cast<int>(numbers.size())); ++i) {
            lua::pushnumber(L, numbers[static_cast<std::size_t>(i)]);
            lua::rawseti(L, -2, i + 1);
        }
        return 1;
    }

    /// clip, how far, seconds, sound or nil. Says whether the car has it.
    static int playClip(lua::State* L, ScriptHost&)
    {
        const char* clip = lua::checklstring(L, 1, nullptr);
        const float amount = number(L, 2), seconds = number(L, 3);
        const char* sound = lua::tostring(L, 4);
        lua::pushboolean(L, ofTriggers<int(__cdecl*)(const char*, float, float, const char*)>("BlurTriggersAnimate")(clip, amount, seconds, sound));
        return 1;
    }

    /// Returns how far a clip has been played, and where it is going; nil when the car hasn't got it.
    static int clipPosition(lua::State* L, ScriptHost&)
    {
        const char* clip = lua::checklstring(L, 1, nullptr);
        float amount = 0, aim = 0;
        if (ofTriggers<int(__cdecl*)(const char*, float*, float*)>("BlurTriggersAnimation")(clip, &amount, &aim) == 0) {
            lua::pushnil(L);
            return 1;
        }
        lua::pushnumber(L, amount);
        lua::pushnumber(L, aim);
        return 2;
    }

    /// car, light, 1 (on), 0 (off), 2 (the other way round) or -1 (only asks). Returns 1 or 0, or -1 when the car has no such light.
    static int switchLight(lua::State* L, ScriptHost&)
    {
        const int car = lua::tointeger(L, 1), how = lua::tointeger(L, 3);
        const char* light = lua::checklstring(L, 2, nullptr);
        const auto change = functionOf<int(__cdecl*)(int, const char*, int)>(L"BlurAddOns.asi", "BlurAddOnsLight");
        if (change == nullptr)
            throw std::runtime_error("for this you need the plugin BlurAddOns, 0.16 or newer: https://github.com/C6G3/BlurAddOns");
        lua::pushinteger(L, change(car, light, how));
        return 1;
    }

    // electrics.values: BlurAddOns keeps them, for all languages

    template <class Function>
    static Function ofElectrics(const char* name)
    {
        const Function found = functionOf<Function>(L"BlurAddOns.asi", name);
        if (found == nullptr)
            throw std::runtime_error("for electrics you need the plugin BlurAddOns, 0.17 or newer: https://github.com/C6G3/BlurAddOns");
        return found;
    }

    /// A value by its name: nil when there is none; or its JSON, and whether it is a table.
    static int electric(lua::State* L, ScriptHost&)
    {
        const char* name = lua::checklstring(L, 1, nullptr);
        const auto get = ofElectrics<int(__cdecl*)(const char*, char*, int)>("BlurElectricsGet");
        if (double number = 0; ofElectrics<int(__cdecl*)(const char*, double*)>("BlurElectricsNumber")(name, &number) == 1) {
            char first = 0;
            if (get(name, &first, 1) > 0 && (first == 't' || first == 'f'))
                lua::pushboolean(L, first == 't');
            else
                lua::pushnumber(L, number);
            return 1;
        }
        std::string json;
        for (int length = get(name, nullptr, 0); length != static_cast<int>(json.size()); length = get(name, json.data(), static_cast<int>(json.size()))) {
            if (length < 0) {
                lua::pushnil(L);
                return 1;
            }
            json.resize(static_cast<std::size_t>(length));
        }
        lua::pushlstring(L, json.data(), json.size());
        lua::pushboolean(L, true);
        return 2;
    }

    /// name, JSON. 1; 0: only the game writes this one; less than 0: it can't be.
    static int setElectric(lua::State* L, ScriptHost&)
    {
        const char* name = lua::checklstring(L, 1, nullptr);
        const char* json = lua::checklstring(L, 2, nullptr);
        lua::pushinteger(L, ofElectrics<int(__cdecl*)(const char*, const char*)>("BlurElectricsSet")(name, json));
        return 1;
    }

    /// All of them, as JSON.
    static int electrics(lua::State* L, ScriptHost&)
    {
        const auto ask = ofElectrics<int(__cdecl*)(unsigned*, char*, int)>("BlurElectricsSince");
        std::string json(0x4000, '\0');
        for (;;) {
            unsigned version = 0;
            const int length = ask(&version, json.data(), static_cast<int>(json.size()));
            if (length <= static_cast<int>(json.size())) {
                json.resize(static_cast<std::size_t>(std::max(length, 0)));
                break;
            }
            json.resize(static_cast<std::size_t>(length) + 0x400);
        }
        lua::pushlstring(L, json.data(), json.size());
        return 1;
    }

    // The songs of a race (Music.cpp)

    /// The song that plays, or that is about to start after a skip: its number from 1, how many there are, and its name in the game's files. Nothing when
    /// there is none.
    static int musicSong(lua::State* L, ScriptHost&)
    {
        const std::optional<music::Song> song = music::song();
        if (!song)
            return 0;
        lua::pushinteger(L, song->track + 1);
        lua::pushinteger(L, song->count);
        pushText(L, song->wave);
        return 3;
    }

    /// 1: the next song, -1: the one before. Returns whether a song of a race plays.
    static int musicSkip(lua::State* L, ScriptHost&)
    {
        const int direction = lua::tointeger(L, 1) < 0 ? -1 : 1;
        lua::pushboolean(L, music::skip(direction));
        return 1;
    }

    // Web pages: the plugin BlurCef shows them in windows over the picture, and on the screens of a car

    template <class Function>
    static Function ofPages(const char* name)
    {
        const auto function = functionOf<Function>(L"BlurCef.asi", name);
        if (function == nullptr)
            throw std::runtime_error(std::format("for this you need the plugin BlurCef{}: https://github.com/C6G3/BlurCEF",
                                                 GetModuleHandleW(L"BlurCef.asi") != nullptr ? ", a newer one than yours" : ""));
        return function;
    }

    /// car (0: the page is in the folder of the scripts) or the name of an add-on that has none, file, left, top, width, height, shown?, wants the
    /// mouse?, wants the keys?
    static int openPage(lua::State* L, ScriptHost&)
    {
        const char* addOn = lua::type(L, 1) == lua::Type::String ? lua::tostring(L, 1) : nullptr;
        const int car = addOn == nullptr ? lua::tointeger(L, 1) : 0;
        const char* file = lua::checklstring(L, 2, nullptr);
        const float left = number(L, 3), top = number(L, 4), width = number(L, 5), height = number(L, 6);
        const int isShown = lua::toboolean(L, 7), wantsMouse = lua::toboolean(L, 8), wantsKeys = lua::toboolean(L, 9);
        int window = 0;
        if (addOn == nullptr)
            window = ofPages<int(__cdecl*)(int, const char*, float, float, float, float, int, int, int)>("BlurCefOpen")(car, file, left, top, width, height, isShown,
                                                                                                                       wantsMouse, wantsKeys);
        else
            window = ofPages<int(__cdecl*)(const char*, const char*, float, float, float, float, int, int, int)>("BlurCefOpenFor")(
                addOn, file, left, top, width, height, isShown, wantsMouse, wantsKeys);
        if (window < 0)
            throw std::runtime_error("BlurCef has no browser: the folder BlurCef is missing beside BlurCef.asi. Unpack its whole zip once more");
        if (window == 0)
            throw std::runtime_error("BlurCef can't open one more window. BlurCef.log says why");
        lua::pushinteger(L, window);
        return 1;
    }

    static int closePage(lua::State* L, ScriptHost&)
    {
        lua::pushboolean(L, ofPages<int(__cdecl*)(int)>("BlurCefClose")(lua::tointeger(L, 1)));
        return 1;
    }

    static int showPage(lua::State* L, ScriptHost&)
    {
        lua::pushboolean(L, ofPages<int(__cdecl*)(int, int)>("BlurCefShow")(lua::tointeger(L, 1), lua::toboolean(L, 2)));
        return 1;
    }

    static int isPageShown(lua::State* L, ScriptHost&)
    {
        lua::pushboolean(L, ofPages<int(__cdecl*)(int)>("BlurCefIsShown")(lua::tointeger(L, 1)));
        return 1;
    }

    /// window, wants the mouse?, wants the keys?
    static int setPageWishes(lua::State* L, ScriptHost&)
    {
        lua::pushboolean(L, ofPages<int(__cdecl*)(int, int, int)>("BlurCefWants")(lua::tointeger(L, 1), lua::toboolean(L, 2), lua::toboolean(L, 3)));
        return 1;
    }

    /// The page on a screen in the player's car: its name, and the car it has to be, or 0. Returns nothing when there is none.
    static int pageOnScreen(lua::State* L, ScriptHost&)
    {
        const char* name = lua::checklstring(L, 1, nullptr);
        const int page = ofPages<int(__cdecl*)(const char*, int)>("BlurCefScreen")(name, lua::tointeger(L, 2));
        if (page == 0)
            return 0;
        lua::pushinteger(L, page);
        return 1;
    }

    /// page, name, JSON
    static int tellPage(lua::State* L, ScriptHost&)
    {
        const char* name = lua::checklstring(L, 2, nullptr);
        const char* value = lua::checklstring(L, 3, nullptr);
        ofPages<void(__cdecl*)(int, const char*, const char*)>("BlurCefTell")(lua::tointeger(L, 1), name, value);
        return 0;
    }

    static void __cdecl hearPage(int page, int car, const char* screen, const char* script, const char* name, const char* value)
    {
        if (g_host != nullptr)
            g_host->pageSaid({page, car, screen, script, name, value});
    }

    /// From now on "page" at the end of prelude.lua hears what pages say, and at once which screens there are.
    static int listenToPages(lua::State*, ScriptHost&)
    {
        if (const auto listen = functionOf<void(__cdecl*)(decltype(&hearPage))>(L"BlurCef.asi", "BlurCefListen"))
            listen(&hearPage);
        return 0;
    }

    // Script files

    static int scriptFolder(lua::State* L, ScriptHost& host)
    {
        pushText(L, host.settings_.scripts.string());
        return 1;
    }

    /// The name of an add-on, or nil: the player himself.
    static std::string addOn(lua::State* L, int argument)
    {
        const char* name = lua::tostring(L, argument);
        return name != nullptr ? name : "";
    }

    template <class Texts>
    static int pushTexts(lua::State* L, const Texts& texts)
    {
        lua::createtable(L, 0, 0);
        int count = 0;
        for (const std::string& one : texts) {
            pushText(L, one);
            lua::rawseti(L, -2, ++count);
        }
        return 1;
    }

    static int hasTree(lua::State* L, ScriptHost& host)
    {
        lua::pushboolean(L, host.files_.hasTree());
        return 1;
    }

    /// who asks, the place of a script or an add-on or nil, kind, name: the place of the file, and the add-on it belongs to ("": it is the player's own).
    static int findFile(lua::State* L, ScriptHost& host)
    {
        const std::string own = addOn(L, 1), kind(text(L, 2)), name(text(L, 3));
        const std::optional<ScriptFiles::Found> found = host.files_.find(own, kind, name);
        if (!found)
            return 0;
        pushText(L, found->place);
        pushText(L, found->addOn);
        return 2;
    }

    static int readFile(lua::State* L, ScriptHost& host)
    {
        const std::optional<std::string> content = host.files_.read(std::string(text(L, 1)));
        if (!content)
            return 0;
        pushText(L, *content);
        return 1;
    }

    static int listFiles(lua::State* L, ScriptHost& host) { return pushTexts(L, host.files_.list(std::string(text(L, 1)))); }

    /// add-on or nil: the places of the scripts that nobody has to ask for.
    static int startingScripts(lua::State* L, ScriptHost& host)
    {
        std::vector<std::string> places;
        for (ScriptFiles::Found& found : host.files_.thatStart(addOn(L, 1)))
            places.push_back(std::move(found.place));
        return pushTexts(L, places);
    }

    /// car: what the add-on that brings it is called; nothing when none does.
    static int addOnOfCar(lua::State* L, ScriptHost& host)
    {
        const std::optional<std::string> name = host.files_.ofCar(lua::tointeger(L, 1));
        if (!name)
            return 0;
        pushText(L, *name);
        return 1;
    }

    /// add-on: the numbers of the cars it brings.
    static int carsOf(lua::State* L, ScriptHost& host)
    {
        const std::vector<int> cars = host.files_.carsOf(addOn(L, 1));
        lua::createtable(L, static_cast<int>(cars.size()), 0);
        for (std::size_t i = 0; i < cars.size(); ++i) {
            lua::pushinteger(L, cars[i]);
            lua::rawseti(L, -2, static_cast<int>(i) + 1);
        }
        return 1;
    }

    /// place, what it is called in messages: the script as a function, or nil and what is wrong with it.
    static int loadScript(lua::State* L, ScriptHost& host)
    {
        const std::string place(text(L, 1)), name(text(L, 2));
        const std::optional<std::string> content = host.files_.read(place);
        std::string_view code = content ? std::string_view(*content) : std::string_view();
        if (code.starts_with("\xEF\xBB\xBF")) // the mark some editors put in front of UTF-8 text
            code.remove_prefix(3);
        const bool isText = content && !code.starts_with('\x1B'); // ready-made code of the interpreter could do anything
        if (isText && lua::loadbuffer(L, code.data(), code.size(), ("=" + name).c_str()) == 0)
            return 1;
        if (!isText)
            pushText(L, name + (content ? " isn't a text file" : " can't be opened"));
        lua::pushnil(L);
        lua::insert(L, -2); // nil, message
        return 2;
    }

    /// Which car the player sits in, by its number; nothing without one. In the menus it can be the car in the background.
    static int drivenCar(lua::State* L, ScriptHost&)
    {
        std::optional<int> car;
        auto look = [&car] { car = blur::carOfPlayer(0); };
        if (Crash crash; !runGuarded(look, crash) || !car)
            return 0;
        lua::pushinteger(L, *car);
        return 1;
    }

    static int triggerFailed(lua::State* L, ScriptHost& host)
    {
        const std::string message(text(L, 1));
        host.say(Level::Error, "BlurTriggers: " + message);
        if (host.currentClick_ != nullptr && host.currentClick_->complain != nullptr)
            host.currentClick_->complain(message.c_str());
        return 0;
    }

    /// The loaded scripts, and the words of the console for completing them with the Tab key.
    static int scriptsChanged(lua::State* L, ScriptHost& host)
    {
        lua::checktype(L, 1, lua::Type::Table);
        lua::checktype(L, 2, lua::Type::Table);
        std::vector<ScriptHost::ScriptInfo> scripts;
        for (int i = 1; i <= static_cast<int>(lua::objlen(L, 1)); ++i) {
            lua::rawgeti(L, 1, i);
            const auto field = [L](const char* name) {
                lua::getfield(L, -1, name);
                const char* value = lua::tostring(L, -1);
                std::string copy(value != nullptr ? value : "");
                lua::pop(L, 1);
                return copy;
            };
            scripts.push_back({field("name"), field("error"), field("note")});
            lua::pop(L, 1);
        }
        std::vector<std::string> words;
        for (int i = 1; i <= static_cast<int>(lua::objlen(L, 2)); ++i) {
            lua::rawgeti(L, 2, i);
            words.emplace_back(lua::tostring(L, -1));
            lua::pop(L, 1);
        }
        const std::scoped_lock lock(host.mutex_);
        host.scripts_ = std::move(scripts);
        host.words_ = std::move(words);
        return 0;
    }

    // Answers for other programs

    static int answerTo(lua::State* L, ScriptHost& host)
    {
        host.answerTo_ = lua::tointeger(L, 1); // nil: 0
        return 0;
    }

    static int answered(lua::State* L, ScriptHost& host)
    {
        const int remote = lua::tointeger(L, 1);
        {
            const std::scoped_lock lock(host.mutex_);
            if (const auto answer = host.answers_.find(remote); answer != host.answers_.end())
                answer->second.done = true;
        }
        host.answered_.notify_all();
        return 0;
    }

    static void push(lua::State* L)
    {
        const std::pair<const char*, lua::CFunction> functions[] = {
            {"print", wrapped<print>}, {"clear", wrapped<clear>}, {"clock", wrapped<clock>}, {"online", wrapped<online>},
            {"guard", wrapped<guard>}, {"find_natives", wrapped<findNatives>}, {"native_info", wrapped<nativeInfo>},
            {"suggest", wrapped<suggest>}, {"tune_find", wrapped<tuneFind>}, {"tune_get", wrapped<tuneGet>},
            {"tune_set", wrapped<tuneSet>}, {"tune_set_text", wrapped<tuneSetText>}, {"tune_reset", wrapped<tuneReset>},
            {"tune_run", wrapped<tuneRun>}, {"tune_save", wrapped<tuneSave>}, {"tune_info", wrapped<tuneInfo>},
            {"game_speed", wrapped<gameSpeed>},
            {"key_code", wrapped<keyCodeOf>}, {"key_down", wrapped<keyDown>}, {"grab_keys", wrapped<grabKeys>}, {"notify", wrapped<notify>},
            {"draw_text", wrapped<drawText>}, {"draw_box", wrapped<drawBox>},
            {"move_part", wrapped<movePart>}, {"use_part", wrapped<usePart>}, {"part_position", wrapped<partPosition>}, {"part_sound", wrapped<partSound>},
            {"loop_sound", wrapped<loopSound>}, {"switch_light", wrapped<switchLight>},
            {"electric", wrapped<electric>}, {"set_electric", wrapped<setElectric>}, {"electrics", wrapped<electrics>},
            {"music_song", wrapped<musicSong>}, {"music_skip", wrapped<musicSkip>},
            {"play_clip", wrapped<playClip>}, {"clip_position", wrapped<clipPosition>}, {"hold_part", wrapped<holdPart>}, {"car_numbers", wrapped<carNumbers>},
            {"label_trigger", wrapped<labelTrigger>},
            {"open_page", wrapped<openPage>}, {"close_page", wrapped<closePage>}, {"show_page", wrapped<showPage>}, {"is_page_shown", wrapped<isPageShown>},
            {"set_page_wishes", wrapped<setPageWishes>}, {"page_on_screen", wrapped<pageOnScreen>}, {"tell_page", wrapped<tellPage>},
            {"listen_to_pages", wrapped<listenToPages>},
            {"has_tree", wrapped<hasTree>}, {"find_file", wrapped<findFile>}, {"read_file", wrapped<readFile>}, {"list_files", wrapped<listFiles>},
            {"starting_scripts", wrapped<startingScripts>}, {"add_on_of_car", wrapped<addOnOfCar>}, {"cars_of", wrapped<carsOf>},
            {"load_script", wrapped<loadScript>},
            {"driven_car", wrapped<drivenCar>}, {"trigger_failed", wrapped<triggerFailed>}, {"script_folder", wrapped<scriptFolder>},
            {"scripts_changed", wrapped<scriptsChanged>}, {"answer_to", wrapped<answerTo>}, {"answered", wrapped<answered>},
        };
        lua::createtable(L, 0, static_cast<int>(std::size(functions)));
        for (const auto& [name, function] : functions) {
            lua::pushcclosure(L, function, 0);
            lua::setfield(L, -2, name);
        }
    }

    /// Called by the interpreter from time to time while one of our scripts runs.
    static void __cdecl checkTime(lua::State* L, lua::Debug*)
    {
        if (g_host->deadline_ > 0 && secondsNow() > g_host->deadline_)
            lua::error(L, "stopped after %d seconds. A loop that keeps going needs wait(0) in it", g_host->settings_.secondsPerFrame);
    }
};

double secondsNow()
{
    static const auto start = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

bool isOnlineSession()
{
    // The same bytes that NetRace.IsRunning, NetRace.IsOnlineMode and NetParty.IsRunning look at.
    if (memoryAt<std::uint8_t>(blur::address::kNetworkRunning) == 0)
        return false;
    const auto* race = memoryAt<const std::uint8_t*>(blur::address::kNetworkRace);
    const auto* party = memoryAt<const std::uint8_t*>(blur::address::kNetworkParty);
    return (race != nullptr && race[0x412] != 0 && race[0x411] != 0) || (party != nullptr && party[0x411] != 0);
}

ScriptHost::ScriptHost(const Settings& settings, std::string_view prelude, const NativeList& natives, Display& display)
    : settings_(settings), files_(settings.scripts), prelude_(prelude), natives_(natives), display_(display)
{
    g_host = this;
}

ScriptHost::~ScriptHost() { g_host = nullptr; }

void ScriptHost::start(lua::State* L)
{
    state_ = L;
    lua::checkstack(L, 32);
    const int height = lua::gettop(L);
    if (lua::loadbuffer(L, prelude_.data(), prelude_.size(), "=prelude") != 0) {
        failure("The plugin's own script doesn't load: {}", lua::tostring(L, -1));
        lua::settop(L, height);
        failed_ = true;
        return;
    }
    HostFunctions::push(L);
    lua::createtable(L, 0, 0);
    int count = 0;
    for (const std::string& library : natives_.libraries()) {
        lua::pushstring(L, library.c_str());
        lua::rawseti(L, -2, ++count);
    }
    if (lua::pcall(L, 2, 1, 0) != 0) { // it gets the host functions and the libraries
        failure("The plugin's own script doesn't start: {}", lua::tostring(L, -1));
        lua::pop(L, 1);
        failed_ = true;
        return;
    }
    lua::setfield(L, lua::kRegistry, kRegistryName);

    info("Ready: {} natives, {} tuning variables. Type help.", natives_.all().size(), tuning_.all().size());
    if (!wasOnline_)
        loadTuningFile();
    files_.mount();
    invoke(L, "load", 0);
    info("Type reload() after you changed a script: it loads all of them again.");
    ready_ = true;
}

void ScriptHost::loadTuningFile()
{
    const auto file = settings_.scripts / "tuning.ini";
    if (std::error_code ignored; std::filesystem::exists(file, ignored))
        if (const int count = tuning_.load(file); count > 0)
            info("{} variables set from tuning.ini", count);
}

bool ScriptHost::invoke(lua::State* L, const char* entry, int arguments)
{
    lua::getfield(L, lua::kRegistry, kRegistryName);
    lua::getfield(L, -1, entry);
    lua::remove(L, -2);
    lua::insert(L, -1 - arguments);

    const int height = lua::gettop(L) - arguments - 1;
    const Position before(*L);
    deadline_ = secondsNow() + settings_.secondsPerFrame;
    lua::sethook(L, HostFunctions::checkTime, lua::kMaskCount, kInstructionsBetweenChecks);
    int status = 0;
    auto run = [&] { status = lua::pcall(L, arguments, 0, 0); };
    Crash crash;
    const bool survived = runGuarded(run, crash);
    if (!survived)
        before.restore(*L);
    lua::sethook(L, nullptr, 0, 0);
    deadline_ = 0;
    currentNative_ = nullptr;
    answerTo_ = 0;

    if (!survived)
        failure("The game's code crashed ({}) and was stopped. It may be unstable now; restart it when something is odd.", crash.describe());
    else if (status != 0)
        failure("{}", lua::tostring(L, -1) != nullptr ? lua::tostring(L, -1) : "unknown error");
    lua::settop(L, height);
    return survived && status == 0;
}

void ScriptHost::setGameSpeed(float speed)
{
    gameSpeed_ = speed;
    char* game = memoryAt<char*>(blur::address::kGame);
    if (game == nullptr)
        return;
    reinterpret_cast<void(__thiscall*)(void*, float)>(blur::address::kSetGameSpeed)(game, speed);
    *reinterpret_cast<float*>(game + blur::address::kGameSpeedLeftOffset) = 1000.0f; // seconds, the game's own longest time
}

/// The game goes back to normal speed by itself, for example after a wreck.
void ScriptHost::keepGameSpeed()
{
    const char* game = memoryAt<const char*>(blur::address::kGame);
    if (gameSpeed_ != 1.0f && game != nullptr && *reinterpret_cast<const float*>(game + blur::address::kGameSpeedOffset) == 1.0f)
        setGameSpeed(gameSpeed_);
}

/// Makes a change of Camera2.CameraChoice count, as the developers' version of the game did.
void ScriptHost::switchCamera()
{
    blur::TuningVariable* choice = tuning_.find("Camera2.CameraChoice");
    if (choice == nullptr || memoryAt<char*>(blur::address::kGame) == nullptr || choice->choice() == memoryAt<int>(blur::address::kLastCamera))
        return;
    const int wanted = choice->choice();
    auto set = [wanted] {
        void* cameraSwitch = reinterpret_cast<void*(__cdecl*)()>(blur::address::kCameraSwitch)();
        reinterpret_cast<void(__thiscall*)(void*, int)>(blur::address::kSetCamera)(cameraSwitch, wanted);
    };
    if (Crash crash; !runGuarded(set, crash)) {
        choice->setChoice(memoryAt<int>(blur::address::kLastCamera));
        failure("The camera can't be switched now ({}).", crash.describe());
    }
}

void ScriptHost::onFrame(void* ui) noexcept
{
    // An exception that left the plugin would end the game.
    try {
        frame(ui);
    } catch (const std::exception& error) {
        failure("{}", error.what());
        if (++problems_ >= 20) {
            failure("That happened too often. Scripts and commands are off until the game is started again.");
            failed_ = true;
            ready_ = false;
        }
    }
}

void ScriptHost::frame(void* ui)
{
    lua::State* L = blur::uiLuaState(ui);
    const unsigned long thread = GetCurrentThreadId();
    if (L == nullptr || failed_ || mainThread_ == 0 || thread != mainThread_) {
        scriptThread_ = 0;
        return;
    }
    scriptThread_ = thread;

    const bool online = isOnlineSession(), hasChanged = online != wasOnline_;
    if (hasChanged) {
        wasOnline_ = online;
        if (online) {
            tuning_.resetAll();
            if (gameSpeed_ != 1.0f)
                setGameSpeed(1.0f);
            drawings_.clear();
            display_.setDrawings({});
            warning("Online session: scripts and commands pause, and all tuning variables have the game's own values.");
            display_.notify("BlurScriptHook pauses while you are online", 6);
        } else {
            info("Online session over: scripts and commands work again.");
            loadTuningFile();
        }
    }
    if (L != state_)
        start(L);
    if (failed_)
        return;
    if (hasChanged) {
        lua::pushboolean(L, online);
        invoke(L, "online", 1);
    }

    std::vector<Line> lines;
    std::vector<int> keys;
    std::vector<Click> clicks;
    std::vector<PageNews> pageNews;
    {
        const std::scoped_lock lock(mutex_);
        lines.swap(lines_);
        keys.swap(keys_);
        clicks.swap(clicks_);
        pageNews.swap(pageNews_);
    }
    const double now = secondsNow();
    const double passed = lastFrame_ > 0 ? std::min(now - lastFrame_, 0.25) : 0.0;
    lastFrame_ = now;

    for (const Line& line : lines) {
        pushText(L, line.text);
        if (line.remote != 0)
            lua::pushinteger(L, line.remote);
        else
            lua::pushnil(L);
        invoke(L, "line", 2);
    }
    if (online) {
        for (const Click& click : clicks)
            if (click.complain != nullptr)
                click.complain(std::format("\"{}\": scripts pause in an online session", click.trigger).c_str());
        return;
    }
    for (const int key : keys) {
        lua::pushinteger(L, key);
        invoke(L, "key", 1);
    }
    for (const Click& click : clicks) {
        lua::pushinteger(L, click.car);
        pushText(L, click.script);
        pushText(L, click.function);
        pushText(L, click.part);
        pushText(L, click.event);
        lua::pushnumber(L, click.amount);
        pushText(L, click.trigger);
        currentClick_ = &click;
        invoke(L, "trigger", 7);
        currentClick_ = nullptr;
    }
    for (const PageNews& news : pageNews) {
        lua::pushinteger(L, news.page);
        lua::pushinteger(L, news.car);
        for (const std::string& text : {news.screen, news.script, news.name, news.value})
            pushText(L, text);
        invoke(L, "page", 6);
    }
    drawings_.clear();
    lua::pushnumber(L, passed);
    invoke(L, "frame", 1);
    display_.setDrawings(drawings_);
    keepGameSpeed();
    switchCamera();
}

void ScriptHost::onLuaClosing(void* ui)
{
    if (blur::uiLuaState(ui) != state_)
        return;
    info("The game closes its scripts.");
    state_ = nullptr;
    ready_ = false;
    failed_ = true; // the game only does this when it ends
}

void ScriptHost::onScriptWarning(std::string_view message)
{
    // The game's own scripts make such mistakes too; only ours are of interest.
    if (currentNative_ != nullptr && GetCurrentThreadId() == scriptThread_)
        say(Level::Warning, trimmed(message));
}

void ScriptHost::say(Level level, std::string_view text)
{
    log().add(level, text);
    if (answerTo_ != 0 && level != Level::Input) {
        const std::scoped_lock lock(mutex_);
        if (const auto answer = answers_.find(answerTo_); answer != answers_.end())
            answer->second.text += std::format("{}{}\n", level == Level::Error ? "ERROR " : "", text);
    }
}

void ScriptHost::submit(std::string line)
{
    const std::scoped_lock lock(mutex_);
    lines_.push_back({std::move(line), 0});
}

std::string ScriptHost::ask(std::string line, std::chrono::milliseconds patience)
{
    std::unique_lock lock(mutex_);
    const int remote = ++lastRemote_;
    answers_[remote];
    lines_.push_back({std::move(line), remote});
    const bool done = answered_.wait_for(lock, patience, [&] { return answers_[remote].done; });
    std::string text = std::move(answers_[remote].text);
    answers_.erase(remote);
    if (!done)
        text += "(no more answer yet: the game is loading, paused in the background, or the command is still waiting)\n";
    return text;
}

void ScriptHost::keyPressed(int code)
{
    if (HostFunctions::isForPage(code))
        return;
    const std::scoped_lock lock(mutex_);
    if (ready_ && keys_.size() < 32)
        keys_.push_back(code);
}

void ScriptHost::clicked(Click click)
{
    const std::scoped_lock lock(mutex_);
    if (ready_ && clicks_.size() < 32)
        clicks_.push_back(std::move(click));
}

void ScriptHost::pageSaid(PageNews news)
{
    constexpr std::size_t kMost = 1000; // scripts may be waiting for the game to load
    const std::scoped_lock lock(mutex_);
    if (pageNews_.size() < kMost)
        pageNews_.push_back(std::move(news));
}

std::vector<ScriptHost::ScriptInfo> ScriptHost::scripts() const
{
    const std::scoped_lock lock(mutex_);
    return scripts_;
}

std::vector<std::string> ScriptHost::commandWords() const
{
    const std::scoped_lock lock(mutex_);
    return words_;
}

bool ScriptHost::isScriptThread() const { return scriptThread_ != 0 && scriptThread_ == GetCurrentThreadId(); }

std::vector<blur::TuningVariable*> ScriptHost::findVariables(std::string_view words)
{
    std::vector<blur::TuningVariable*> found = tuning_.search(words);
    if (trimmed(words).empty())
        return found; // that was all of them
    for (blur::TuningVariable* variable : tuning_.all())
        if (const TuningNote* note = natives_.tuningNote(variable->name);
            note != nullptr && hasWords(note->line, words) && !hasWords(variable->name, words))
            found.push_back(variable);
    return found;
}

void ScriptHost::checkAllowed(std::string_view tuningName) const
{
    const TuningNote* note = natives_.tuningNote(tuningName);
    if (settings_.protectSave && note != nullptr && note->has("save"))
        throw std::runtime_error(std::format("{} changes your save game, so it is switched off. Write ProtectSave=0 into "
                                             "BlurScriptHook.ini if you really want it.", tuningName));
}

} // namespace bsh
