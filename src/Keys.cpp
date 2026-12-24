#include "Keys.hpp"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <format>

namespace bsh {
namespace {

struct NamedKey {
    std::string_view name;
    int code;
};

constexpr NamedKey kNamedKeys[] = {
    {"BACKSPACE", VK_BACK}, {"TAB", VK_TAB}, {"ENTER", VK_RETURN}, {"SHIFT", VK_SHIFT}, {"CTRL", VK_CONTROL},
    {"ALT", VK_MENU}, {"PAUSE", VK_PAUSE}, {"CAPSLOCK", VK_CAPITAL}, {"ESCAPE", VK_ESCAPE}, {"SPACE", VK_SPACE},
    {"PAGEUP", VK_PRIOR}, {"PAGEDOWN", VK_NEXT}, {"END", VK_END}, {"HOME", VK_HOME}, {"LEFT", VK_LEFT},
    {"UP", VK_UP}, {"RIGHT", VK_RIGHT}, {"DOWN", VK_DOWN}, {"INSERT", VK_INSERT}, {"DELETE", VK_DELETE},
    {"MULTIPLY", VK_MULTIPLY}, {"ADD", VK_ADD}, {"SUBTRACT", VK_SUBTRACT}, {"DECIMAL", VK_DECIMAL},
    {"DIVIDE", VK_DIVIDE}, {"TILDE", VK_OEM_3}, {"MINUS", VK_OEM_MINUS}, {"PLUS", VK_OEM_PLUS},
    {"COMMA", VK_OEM_COMMA}, {"PERIOD", VK_OEM_PERIOD},
};

/// The number of a key on a DirectInput keyboard: its scan code, plus 0x80 for the keys that came
/// after the first PC keyboards, such as the arrows.
std::size_t directInputNumber(int virtualKey)
{
    constexpr int kLater[] = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_INSERT, VK_DELETE, VK_HOME, VK_END, VK_PRIOR, VK_NEXT, VK_DIVIDE};
    const UINT scanCode = MapVirtualKeyW(static_cast<UINT>(virtualKey), MAPVK_VK_TO_VSC) & 0x7F;
    return scanCode | (std::ranges::find(kLater, virtualKey) != std::end(kLater) ? 0x80u : 0u);
}

} // namespace

int keyCode(std::string_view name)
{
    std::string upper(name);
    std::ranges::transform(upper, upper.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    if (upper.size() == 1 && std::isalnum(static_cast<unsigned char>(upper[0])))
        return upper[0]; // letters and digits are their own code
    const auto numbered = [&](std::string_view prefix, int first, int count, int start) {
        if (!upper.starts_with(prefix) || upper.size() == prefix.size() || upper.size() > prefix.size() + 2)
            return 0;
        int number = 0;
        for (const char c : upper.substr(prefix.size())) {
            if (!std::isdigit(static_cast<unsigned char>(c)))
                return 0;
            number = number * 10 + (c - '0');
        }
        return number >= start && number < start + count ? first + number - start : 0;
    };
    if (const int code = numbered("F", VK_F1, 24, 1))
        return code;
    if (const int code = numbered("NUMPAD", VK_NUMPAD0, 10, 0))
        return code;
    const auto* found = std::ranges::find(kNamedKeys, std::string_view(upper), &NamedKey::name);
    return found != std::end(kNamedKeys) ? found->code : 0;
}

std::string keyName(int code)
{
    if ((code >= '0' && code <= '9') || (code >= 'A' && code <= 'Z'))
        return std::string(1, static_cast<char>(code));
    if (code >= VK_F1 && code <= VK_F24)
        return std::format("F{}", code - VK_F1 + 1);
    if (code >= VK_NUMPAD0 && code <= VK_NUMPAD9)
        return std::format("NUMPAD{}", code - VK_NUMPAD0);
    const auto* found = std::ranges::find(kNamedKeys, code, &NamedKey::code);
    return found != std::end(kNamedKeys) ? std::string(found->name) : std::format("key {}", code);
}

void GrabbedKeys::set(const std::vector<int>& virtualKeys)
{
    for (std::atomic<bool>& key : keys_)
        key = false;
    for (const int virtualKey : virtualKeys) {
        const std::size_t number = directInputNumber(virtualKey);
        keys_[number] = number != 0;
        if (virtualKey == VK_RETURN) // Windows makes no difference between the two Enter keys
            keys_[number | 0x80] = true;
    }
    any_ = !virtualKeys.empty();
}

void GrabbedKeys::release(unsigned char* state, std::size_t size) const
{
    for (std::size_t i = 0; i < std::min(size, keys_.size()); ++i)
        if (keys_[i])
            state[i] = 0;
}

} // namespace bsh
