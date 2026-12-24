#pragma once
// The Lua 5.1 interpreter inside Blur.exe.
//
// The game's menus, HUD and pop-ups are Lua scripts, so the whole interpreter is part of the
// game. The plugin doesn't bring its own: it calls the game's functions at the addresses below.
// They were matched one by one against the public Lua 5.1 source code, and they do what the
// manual says (lua::gettop is lua_gettop, and so on): https://www.lua.org/manual/5.1/
//
// Numbers are doubles, as in ordinary Lua. All functions use the C calling convention.

#include <cstddef>
#include <cstdint>

namespace lua {

struct State;
struct Debug;
using CFunction = int(__cdecl*)(State*);
using Hook = void(__cdecl*)(State*, Debug*);

enum class Type : int {
    None = -1,
    Nil = 0,
    Boolean = 1,
    LightUserdata = 2,
    Number = 3,
    String = 4,
    Table = 5,
    Function = 6,
    Userdata = 7,
    Thread = 8,
};

/// Special stack positions.
inline constexpr int kRegistry = -10000;
inline constexpr int kGlobals = -10002;
constexpr int upvalue(int number) { return kGlobals - number; }

inline constexpr int kAllResults = -1;
inline constexpr int kMaskCount = 1 << 3;

/// The interpreter's own record of what is running (lua_State). The plugin only looks inside
/// to put it back in order after a native function crashed, see ScriptHost.cpp.
struct State {
    std::byte header[0x08];
    char* top;              // 0x08
    char* base;             // 0x0C
    void* global;           // 0x10
    char* callInfo;         // 0x14
    const void* savedPc;    // 0x18
    char* stackLast;        // 0x1C
    char* stack;            // 0x20
    char* callInfoEnd;      // 0x24
    char* callInfoBase;     // 0x28
    int stackSize;          // 0x2C
    int callInfoSize;       // 0x30
    std::uint16_t nestedCalls; // 0x34
    std::uint16_t baseCalls;   // 0x36
    std::uint8_t hookMask;     // 0x38
    std::uint8_t allowHook;    // 0x39
    std::byte other[0x36];     // 0x3A
    void* errorJump;           // 0x70
    std::ptrdiff_t errorHandler; // 0x74
};
static_assert(offsetof(State, savedPc) == 0x18 && offsetof(State, callInfoBase) == 0x28);
static_assert(offsetof(State, nestedCalls) == 0x34 && offsetof(State, allowHook) == 0x39);
static_assert(offsetof(State, errorJump) == 0x70 && sizeof(State) == 0x78);

// Stack
inline const auto gettop = reinterpret_cast<int(__cdecl*)(State* L)>(0x00AE2510);
inline const auto settop = reinterpret_cast<void(__cdecl*)(State* L, int index)>(0x00AE2520);
inline const auto pushvalue = reinterpret_cast<void(__cdecl*)(State* L, int index)>(0x00AE26D0);
inline const auto remove = reinterpret_cast<void(__cdecl*)(State* L, int index)>(0x00AE2570);
inline const auto insert = reinterpret_cast<void(__cdecl*)(State* L, int index)>(0x00AE25C0);
inline const auto checkstack = reinterpret_cast<int(__cdecl*)(State* L, int extra)>(0x00AE23D0);
inline const auto xmove = reinterpret_cast<void(__cdecl*)(State* from, State* to, int count)>(0x00AE2440);

// Reading values
inline const auto type = reinterpret_cast<Type(__cdecl*)(State* L, int index)>(0x00AE2700);
inline const auto typename_ = reinterpret_cast<const char*(__cdecl*)(State* L, Type type)>(0x00AE2720);
inline const auto isnumber = reinterpret_cast<int(__cdecl*)(State* L, int index)>(0x00AE2770);
inline const auto isstring = reinterpret_cast<int(__cdecl*)(State* L, int index)>(0x00AE27B0);
inline const auto tonumber = reinterpret_cast<double(__cdecl*)(State* L, int index)>(0x00AE28F0);
inline const auto tointeger = reinterpret_cast<int(__cdecl*)(State* L, int index)>(0x00AE2930);
inline const auto toboolean = reinterpret_cast<int(__cdecl*)(State* L, int index)>(0x00AE2980);
inline const auto tolstring = reinterpret_cast<const char*(__cdecl*)(State* L, int index, std::size_t* length)>(0x00AE29B0);
inline const auto objlen = reinterpret_cast<std::size_t(__cdecl*)(State* L, int index)>(0x00AE2A20);
inline const auto tocfunction = reinterpret_cast<CFunction(__cdecl*)(State* L, int index)>(0x00AE2A90);
inline const auto touserdata = reinterpret_cast<void*(__cdecl*)(State* L, int index)>(0x00AE2AC0);
inline const auto tothread = reinterpret_cast<State*(__cdecl*)(State* L, int index)>(0x00AE2AF0);
inline const auto topointer = reinterpret_cast<const void*(__cdecl*)(State* L, int index)>(0x00AE2B10);

// Pushing values
inline const auto pushnil = reinterpret_cast<void(__cdecl*)(State* L)>(0x00AE2B80);
inline const auto pushnumber = reinterpret_cast<void(__cdecl*)(State* L, double value)>(0x00AE2BA0);
inline const auto pushinteger = reinterpret_cast<void(__cdecl*)(State* L, int value)>(0x00AE2BC0);
inline const auto pushlstring = reinterpret_cast<void(__cdecl*)(State* L, const char* text, std::size_t length)>(0x00AE2BE0);
inline const auto pushstring = reinterpret_cast<void(__cdecl*)(State* L, const char* text)>(0x00AE2C20);
inline const auto pushcclosure = reinterpret_cast<void(__cdecl*)(State* L, CFunction function, int upvalues)>(0x00AE2CF0);
inline const auto pushboolean = reinterpret_cast<void(__cdecl*)(State* L, int value)>(0x00AE2D90);
inline const auto pushlightuserdata = reinterpret_cast<void(__cdecl*)(State* L, void* pointer)>(0x00AE2DB0);

// Tables
inline const auto createtable = reinterpret_cast<void(__cdecl*)(State* L, int array, int record)>(0x00AE2F10);
inline const auto gettable = reinterpret_cast<void(__cdecl*)(State* L, int index)>(0x00AE2E00);
inline const auto getfield = reinterpret_cast<void(__cdecl*)(State* L, int index, const char* key)>(0x00AE2E30);
inline const auto rawget = reinterpret_cast<void(__cdecl*)(State* L, int index)>(0x00AE2E90);
inline const auto rawgeti = reinterpret_cast<void(__cdecl*)(State* L, int index, int n)>(0x00AE2ED0);
inline const auto settable = reinterpret_cast<void(__cdecl*)(State* L, int index)>(0x00AE3020);
inline const auto setfield = reinterpret_cast<void(__cdecl*)(State* L, int index, const char* key)>(0x00AE3050);
inline const auto rawset = reinterpret_cast<void(__cdecl*)(State* L, int index)>(0x00AE30B0);
inline const auto rawseti = reinterpret_cast<void(__cdecl*)(State* L, int index, int n)>(0x00AE3120);
inline const auto next = reinterpret_cast<int(__cdecl*)(State* L, int index)>(0x00AE35F0);
inline const auto setmetatable = reinterpret_cast<int(__cdecl*)(State* L, int index)>(0x00AE3190);
inline const auto setfenv = reinterpret_cast<int(__cdecl*)(State* L, int index)>(0x00AE3240);

// Running code
inline const auto call = reinterpret_cast<void(__cdecl*)(State* L, int arguments, int results)>(0x00AE32D0);
inline const auto pcall = reinterpret_cast<int(__cdecl*)(State* L, int arguments, int results, int handler)>(0x00AE3330);
inline const auto loadbuffer = reinterpret_cast<int(__cdecl*)(State* L, const char* code, std::size_t size, const char* name)>(0x00AE41F0);
inline const auto raise = reinterpret_cast<int(__cdecl*)(State* L)>(0x00AE35E0); // lua_error
inline const auto where = reinterpret_cast<void(__cdecl*)(State* L, int level)>(0x00AE38F0);
inline const auto concat = reinterpret_cast<void(__cdecl*)(State* L, int count)>(0x00AE3630);
inline const auto error = reinterpret_cast<int(__cdecl*)(State* L, const char* format, ...)>(0x00AE3960);
inline const auto sethook = reinterpret_cast<int(__cdecl*)(State* L, Hook hook, int mask, int count)>(0x00AE4CD0);
inline const auto gethook = reinterpret_cast<Hook(__cdecl*)(State* L)>(0x00AE4D00);
inline const auto gethookmask = reinterpret_cast<int(__cdecl*)(State* L)>(0x00AE4D10);
inline const auto gethookcount = reinterpret_cast<int(__cdecl*)(State* L)>(0x00AE4D20);

// Checking arguments
inline const auto checklstring = reinterpret_cast<const char*(__cdecl*)(State* L, int argument, std::size_t* length)>(0x00AE4700);
inline const auto optlstring = reinterpret_cast<const char*(__cdecl*)(State* L, int argument, const char* fallback, std::size_t* length)>(0x00AE4760);
inline const auto checknumber = reinterpret_cast<double(__cdecl*)(State* L, int argument)>(0x00AE47C0);
inline const auto optnumber = reinterpret_cast<double(__cdecl*)(State* L, int argument, double fallback)>(0x00AE4840);
inline const auto checktype = reinterpret_cast<void(__cdecl*)(State* L, int argument, Type type)>(0x00AE4680);

inline void pop(State* L, int count) { settop(L, -count - 1); }

inline const char* tostring(State* L, int index) { return tolstring(L, index, nullptr); }

} // namespace lua
