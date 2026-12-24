#pragma once
// Runs a function of the game and survives if it crashes.
//
// Many native functions expect a race to be running or a profile to be loaded. Called at the
// wrong moment they read from address zero, which would normally end the game.

#include <string>

namespace bsh {

struct Crash {
    unsigned long code = 0;
    const void* address = nullptr;
    unsigned long accessKind = 0;
    unsigned long accessAddress = 0;

    /// "read from address 0x00000010 at 0x00B83612"
    std::string describe() const;
};

/// Returns false when the function crashed; `crash` then says how.
bool runGuarded(void (*function)(void*), void* argument, Crash& crash);

/// The same with something that can be called without arguments (a lambda, say).
template <class Callable>
bool runGuarded(Callable& callable, Crash& crash)
{
    return runGuarded([](void* object) { (*static_cast<Callable*>(object))(); }, &callable, crash);
}

} // namespace bsh
