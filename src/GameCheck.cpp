#include "GameCheck.hpp"

#include "Log.hpp"

#include <windows.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <iterator>

namespace bsh {
namespace {

/// The first bytes of a function.
using Code = std::array<unsigned char, 8>;

struct Expected {
    std::uintptr_t address;
    const char* what;
    Code code;
    /// In another Blur.exe of the same version the function is somewhere else, and this is the jump to it. All zero:
    /// it is in its place there, too.
    Code jump{};
};

constexpr Expected kExpected[] = {
#include "generated/GameBytes.inc"
};

bool readable(std::uintptr_t address)
{
    MEMORY_BASIC_INFORMATION memory{};
    return VirtualQuery(reinterpret_cast<const void*>(address), &memory, sizeof(memory)) != 0 &&
           memory.State == MEM_COMMIT && (memory.Protect & (PAGE_NOACCESS | PAGE_GUARD)) == 0;
}

/// Another plugin, such as BlurAddOns, may have stepped into the same function before. Then it begins with a jump of
/// 5 bytes, and what comes after that is still the game's own.
bool matches(std::uintptr_t address, const Code& code)
{
    constexpr unsigned char kJump = 0xE9;
    constexpr std::size_t kJumpSize = 5;
    const auto* found = reinterpret_cast<const unsigned char*>(address);
    const std::size_t from = found[0] == kJump && code[0] != kJump ? kJumpSize : 0;
    return std::memcmp(found + from, code.data() + from, code.size() - from) == 0;
}

bool matches(const Expected& expected)
{
    return matches(expected.address, expected.code) || (expected.jump != Code{} && matches(expected.address, expected.jump));
}

} // namespace

bool isKnownGame()
{
    int different = 0;
    for (const Expected& expected : kExpected) {
        if (readable(expected.address) && matches(expected))
            continue;
        if (++different <= 5)
            warning("different code at 0x{:08X} ({})", expected.address, expected.what);
    }
    if (different > 0)
        failure("This is not the Blur.exe the plugin was made for ({} of {} places differ). The plugin stays off, "
                "the game is unchanged.", different, std::size(kExpected));
    return different == 0;
}

} // namespace bsh
