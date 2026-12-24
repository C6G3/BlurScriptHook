#pragma once
// Starts the game's own UI script system (Lua state, natives, UIEnums) inside the rig.

#include <cstdint>

namespace rig {

/// Creates the UI system exactly as the game does at start-up. Returns the object the
/// game passes to its per-frame script function.
void* createGameUi();

/// What the game does once per frame: runs the (left-over) developer console function.
void runUiFrame(void* ui);

} // namespace rig
