#include "GameCheck.hpp"

#include "Log.hpp"

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <iterator>

namespace bsh {
namespace {

struct Expected {
    std::uintptr_t address;
    unsigned char bytes[8];
    const char* what;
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
bool matches(const Expected& expected)
{
    constexpr unsigned char kJump = 0xE9;
    constexpr std::size_t kJumpSize = 5;
    const auto* found = reinterpret_cast<const unsigned char*>(expected.address);
    const std::size_t from = found[0] == kJump && expected.bytes[0] != kJump ? kJumpSize : 0;
    return std::memcmp(found + from, expected.bytes + from, sizeof(expected.bytes) - from) == 0;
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
