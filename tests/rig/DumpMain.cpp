// blur_dump: writes what the game itself knows about its tuning variables and script
// functions to JSON files, by running the game's own set-up code in this process.
//
//   blur_dump <Blur.exe> <tuning_initialisers.txt> <tuning.json> <scripts.json>

#include "BlurImage.hpp"
#include "GameUi.hpp"

#include "game/Addresses.hpp"
#include "game/Lua.hpp"
#include "game/TuningVariable.hpp"

#include <cstdio>
#include <exception>
#include <format>
#include <fstream>
#include <string>

namespace {

std::string quoted(std::string_view text)
{
    std::string out = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\')
            out += '\\';
        if (static_cast<unsigned char>(c) < 0x20)
            out += std::format("\\u{:04x}", static_cast<unsigned char>(c));
        else
            out += c;
    }
    return out + "\"";
}

std::string number(double value)
{
    return value == value && value - value == 0.0 ? std::format("{}", value) : "null";
}

std::string floats(const float* values, int count)
{
    std::string out = "[";
    for (int i = 0; i < count; ++i)
        out += (i ? ", " : "") + number(values[i]);
    return out + "]";
}

void dumpTuning(const char* path)
{
    using namespace blur;
    std::ofstream out(path);
    out << "[\n";
    bool first = true;
    for (const TuningVariable* v = firstTuningVariable(); v != nullptr; v = nextTuningVariable(v)) {
        out << (first ? "" : ",\n") << std::format(R"({{"name": {}, "address": {}, "type": {}, "flags": {}, "callback": {})",
                                                   quoted(v->name), reinterpret_cast<std::uintptr_t>(v),
                                                   static_cast<int>(v->type()), v->flags & 0xFFu,
                                                   reinterpret_cast<std::uintptr_t>(v->onChange));
        switch (v->type()) {
        case TuningType::Bool:
            out << std::format(R"(, "default": {})", v->boolean.initial ? "true" : "false");
            break;
        case TuningType::Int:
            out << std::format(R"(, "default": {}, "min": {}, "max": {}, "step": {})", v->integer.initial,
                               v->integer.min, v->integer.max, v->integer.step);
            break;
        case TuningType::Float:
            out << std::format(R"(, "default": {}, "min": {}, "max": {}, "step": {})", number(v->real.initial),
                               number(v->real.min), number(v->real.max), number(v->real.step));
            break;
        case TuningType::Enum: {
            out << R"(, "choices": [)";
            for (const TuningChoice* choice = v->choices; choice->name != nullptr; ++choice)
                out << (choice == v->choices ? "" : ", ") << std::format("[{}, {}]", choice->value, quoted(choice->name));
            out << std::format(R"(], "default": {})", v->initialChoice());
            break;
        }
        case TuningType::Text:
            out << std::format(R"(, "default": {})", quoted(v->text.initial ? v->text.initial : ""));
            break;
        case TuningType::Action:
            out << std::format(R"(, "function": {}, "argument": {})", reinterpret_cast<std::uintptr_t>(v->action.function),
                               reinterpret_cast<std::uintptr_t>(v->action.argument));
            break;
        case TuningType::Vector2:
            out << R"(, "default": )" << floats(v->vector + 2, 2);
            break;
        case TuningType::Vector3:
            out << R"(, "default": )" << floats(v->vector + 3, 3);
            break;
        case TuningType::Vector4:
        case TuningType::Colour:
            out << R"(, "default": )" << floats(v->vector + 4, 4);
            break;
        default:
            break;
        }
        out << "}";
        first = false;
    }
    out << "\n]\n";
}

void dumpValue(std::ofstream& out, lua::State* L, int depth)
{
    switch (lua::type(L, -1)) {
    case lua::Type::Number:
        out << number(lua::tonumber(L, -1));
        break;
    case lua::Type::Boolean:
        out << (lua::toboolean(L, -1) ? "true" : "false");
        break;
    case lua::Type::String:
        out << quoted(lua::tolstring(L, -1, nullptr));
        break;
    case lua::Type::Table: {
        if (depth <= 0) {
            out << "{}";
            break;
        }
        out << "{";
        bool first = true;
        lua::pushnil(L);
        while (lua::next(L, -2) != 0) {
            // Copy the key first: converting a number key in place would confuse next().
            lua::pushvalue(L, -2);
            const char* key = lua::tolstring(L, -1, nullptr);
            out << (first ? "" : ", ") << quoted(key ? key : "?") << ": ";
            first = false;
            lua::settop(L, -2);
            dumpValue(out, L, depth - 1);
            lua::settop(L, -2);
        }
        out << "}";
        break;
    }
    case lua::Type::Function: {
        const auto address = reinterpret_cast<std::uintptr_t>(lua::tocfunction(L, -1));
        out << (address ? std::format(R"("C function 0x{:08x}")", address) : R"("Lua function")");
        break;
    }
    default:
        out << "null";
        break;
    }
}

void dumpScripts(lua::State* L, const char* path)
{
    std::ofstream out(path);
    lua::pushvalue(L, lua::kGlobals);
    // _G holds itself and package.loaded: depth 4 is enough for UIEnums.<group>.<name>.
    out << "{";
    bool first = true;
    lua::pushnil(L);
    while (lua::next(L, -2) != 0) {
        const char* key = lua::type(L, -2) == lua::Type::String ? lua::tolstring(L, -2, nullptr) : nullptr;
        if (key != nullptr && std::string_view(key) != "_G") {
            out << (first ? "\n" : ",\n") << quoted(key) << ": ";
            dumpValue(out, L, 3);
            first = false;
        }
        lua::settop(L, -2);
    }
    out << "\n}\n";
    lua::settop(L, -2);
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 5) {
        std::puts("blur_dump <Blur.exe> <tuning_initialisers.txt> <tuning.json> <scripts.json>");
        return 2;
    }
    try {
        if (int exitCode = 0; rig::ranInFreshProcess(exitCode))
            return exitCode;
        rig::reportCrashes();
        rig::mapBlur(argv[1]);
        for (const auto& name : rig::resolveImports())
            std::printf("not available here: %s\n", name.c_str());
        std::printf("tuning initialisers run: %d\n", rig::runInitialisers(argv[2]));
        dumpTuning(argv[3]);

        void* ui = rig::createGameUi();
        lua::State* L = blur::uiLuaState(ui);
        std::printf("game Lua state: %p, stack top %d\n", static_cast<void*>(L), lua::gettop(L));
        dumpScripts(L, argv[4]);
        return 0;
    } catch (const std::exception& error) {
        std::printf("error: %s\n", error.what());
        return 1;
    }
}
