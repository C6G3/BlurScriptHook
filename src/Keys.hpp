#pragma once
// Names of keys ("F5", "W", "NUMPAD3") and their Windows virtual key codes.

#include <array>
#include <atomic>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace bsh {

/// 0 when there is no such key. Upper and lower case are the same.
int keyCode(std::string_view name);

std::string keyName(int code);

/// Keys that a script keeps from the game, for example while its menu is open.
class GrabbedKeys {
public:
    /// Virtual key codes; replaces the ones before.
    void set(const std::vector<int>& virtualKeys);
    bool any() const { return any_; }

    /// Releases them in what DirectInput says about the keyboard: one byte per key.
    void release(unsigned char* state, std::size_t size) const;

private:
    std::array<std::atomic<bool>, 256> keys_{}; ///< by DirectInput's numbers
    std::atomic<bool> any_ = false;
};

} // namespace bsh
