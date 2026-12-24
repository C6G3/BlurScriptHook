#pragma once
// The developers' tuning variables: about 3,400 named values ("Cheats.NumEventLaps",
// "Gravity...", "Vehicle...", "Camera2...") that the game code reads while it runs.
// Bizarre changed them from an on-screen debug menu that the shipped game no longer opens,
// but the variables are all still there, in one linked list.

#include <cstddef>
#include <cstdint>

namespace blur {

enum class TuningType : std::uint32_t {
    ListEnd = 0x100,
    Bool = 0x200,
    Int = 0x300,
    Float = 0x400,
    Enum = 0x500,
    Text = 0x600,
    Action = 0x700, // not a value: a developer command
    Vector2 = 0x800,
    Vector3 = 0x900,
    Vector4 = 0xA00,
    Colour = 0xB00,
};

/// One allowed value of an Enum variable. The list ends with a null name.
struct TuningChoice {
    int value;
    const char* name;
};

struct TuningVariable {
    static constexpr std::uint32_t kHasRange = 1;
    static constexpr std::uint32_t kHasStep = 2;
    static constexpr std::uint32_t kChanged = 4;

    template <class T>
    struct Number {
        T value;
        T initial;
        T min;
        T max;
        T step;
    };

    void** virtualTable;      // 0x00
    TuningVariable* next;     // 0x04
    TuningVariable* previous; // 0x08
    const char* name;         // 0x0C
    const char* help;         // 0x10
    std::uint32_t flags;      // 0x14
    std::uint32_t unknown;    // 0x18
    void(__cdecl* onChange)(TuningVariable*, void*); // 0x1C
    void* onChangeArgument;   // 0x20
    union {                   // 0x24
        struct {
            bool value;
            bool initial;
        } boolean;
        Number<int> integer;
        Number<float> real;
        const TuningChoice* choices;
        struct {
            const char* value;
            const char* initial;
        } text;
        struct {
            void(__cdecl* function)(void*);
            void* argument;
        } action;
        float vector[9]; // the values, then the same number of initial values
    };

    TuningType type() const { return static_cast<TuningType>(flags & 0xFF00u); }
    bool hasRange() const { return (flags & kHasRange) != 0; }

    // The value of an Enum lives in a derived class; its virtual functions reach it.
    void setChoice(int value) { reinterpret_cast<void(__thiscall*)(TuningVariable*, int)>(virtualTable[6])(this, value); }
    int choice() const { return reinterpret_cast<int(__thiscall*)(const TuningVariable*)>(virtualTable[7])(this); }
    int initialChoice() const { return reinterpret_cast<int(__thiscall*)(const TuningVariable*)>(virtualTable[8])(this); }
};
static_assert(offsetof(TuningVariable, name) == 0x0C && offsetof(TuningVariable, flags) == 0x14);
static_assert(offsetof(TuningVariable, onChange) == 0x1C && offsetof(TuningVariable, boolean) == 0x24);

/// The list's first and last neighbour is this fixed node.
inline TuningVariable* tuningListEnd() { return reinterpret_cast<TuningVariable*>(0x0113644C); }

/// The game sets this byte whenever a variable was changed.
inline bool& tuningChangedFlag() { return *reinterpret_cast<bool*>(0x01136148); }

inline TuningVariable* skipListEnd(TuningVariable* variable)
{
    return variable == nullptr || variable->type() == TuningType::ListEnd ? nullptr : variable;
}
inline TuningVariable* firstTuningVariable() { return skipListEnd(tuningListEnd()->next); }
inline TuningVariable* nextTuningVariable(const TuningVariable* variable) { return skipListEnd(variable->next); }

} // namespace blur
