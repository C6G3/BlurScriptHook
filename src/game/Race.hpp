#pragma once
// The race that runs, as far as the plugin looks at it. Everything is where the game's own Lua functions find it: Amax.GetPlayerVehicleIndex
// (0x00C31F30, 0x0049B310) and Amax.RepairVehicle (0x00B85710, 0x0049B130).

#include "game/Addresses.hpp"

#include <cstdint>
#include <optional>

namespace blur {

/// The number of the car that a player on this PC (counted from 0) sits in, as GameData.GetVehicle knows it. Nothing without a race; in the
/// menus it can be the car in the background.
inline std::optional<int> carOfPlayer(int player)
{
    const auto next = [](std::uintptr_t object, std::uintptr_t offset) { return object != 0 ? memoryAt<std::uintptr_t>(object + offset) : 0; };
    const std::uintptr_t cars = next(next(next(memoryAt<std::uintptr_t>(address::kGame), 0xC90), 0x30), 0xA10);
    if (cars == 0 || player < 0 || player >= memoryAt<int>(cars + 0x2F4))
        return std::nullopt;
    const int index = memoryAt<std::uint8_t>(cars + 0x2EC + 2 * static_cast<std::uintptr_t>(player));
    const std::uintptr_t car = index < memoryAt<int>(cars + 0x1A0) ? memoryAt<std::uintptr_t>(cars + 0x68 + 16 * static_cast<std::uintptr_t>(index)) : 0;
    return car != 0 ? std::optional(memoryAt<int>(car + 0x2D0)) : std::nullopt;
}

} // namespace blur
