#pragma once
// Every place in Blur.exe that the plugin touches, apart from the Lua functions (Lua.hpp) and
// the tuning variables (TuningVariable.hpp). Blur.exe is always loaded at 0x00400000, so these
// addresses never move. They belong to one build of the game: GameCheck.cpp compares the code
// at each of them before the plugin changes anything.

#include "game/Lua.hpp"

#include <cstdint>

namespace blur::address {

/// C_Ui: runs the text in the developers' (disconnected) script console. Called once per UI
/// frame with the UI object in ECX - the place where the plugin runs its own scripts.
inline constexpr std::uintptr_t kRunConsole = 0x0073C220;

/// C_Ui: reports a wrong call of a native function, e.g. "LoadCar( amax_id, [bool] ) -
/// incorrect arguments". Does nothing visible in the shipped game.
inline constexpr std::uintptr_t kScriptWarning = 0x0073CC40;

/// C_Ui: closes the Lua state when the game shuts down.
inline constexpr std::uintptr_t kCloseLua = 0x00739510;

/// The keyboard: polls DirectInput once per frame.
inline constexpr std::uintptr_t kPollKeyboard = 0x00845360;

/// Where the keyboard object keeps its IDirectInputDevice8.
inline constexpr std::uintptr_t kKeyboardDeviceOffset = 0x444;

/// Here stands the address of the object that shows the pictures, null until the game has started. It keeps the game's
/// IDirect3DDevice9.
inline constexpr std::uintptr_t kDisplay = 0x01143798;
inline constexpr std::uintptr_t kDisplayDeviceOffset = 0xC60;

/// Where the UI object keeps the Lua state.
inline constexpr std::uintptr_t kUiLuaStateOffset = 0x2790;

/// Changes a tuning variable of type Text.
inline constexpr std::uintptr_t kSetTuningText = 0x004F50E0;

/// Set to true by the game when a tuning variable is created or destroyed.
inline constexpr std::uintptr_t kTuningListChanged = 0x01136149;

/// Here stands the address of the game object, null until the game has started.
inline constexpr std::uintptr_t kGame = 0x011AA04C;

/// Game: sets how fast time goes in a race; the slow motion after a wreck uses it. Game object in
/// ECX, a float. The game counts down kGameSpeedLeftOffset and then goes back to 1.
inline constexpr std::uintptr_t kSetGameSpeed = 0x0042E3B0;
inline constexpr std::uintptr_t kGameSpeedOffset = 0xCB0;
inline constexpr std::uintptr_t kGameSpeedLeftOffset = 0xCB4;

/// The developers' camera switch: returns the switch / puts a camera in place (switch in ECX, the
/// number of a choice of Camera2.CameraChoice). Nothing in the shipped game compares the variable
/// with the last camera any more, so the plugin does it.
inline constexpr std::uintptr_t kCameraSwitch = 0x0040A740;
inline constexpr std::uintptr_t kSetCamera = 0x0040B560;
inline constexpr std::uintptr_t kLastCamera = 0x0111B318;

/// Here stands what opens the game's files (Files.hpp), and this reads from one that is open (file in ECX, where to, how many bytes) and says
/// whether it had so many.
inline constexpr std::uintptr_t kFiles = 0x011364FC;
inline constexpr std::uintptr_t kReadFile = 0x00402F50;

/// Networking: is it running at all, the race session and the party session.
inline constexpr std::uintptr_t kNetworkRunning = 0x011B4528;
inline constexpr std::uintptr_t kNetworkRace = 0x011B4550;
inline constexpr std::uintptr_t kNetworkParty = 0x011B4554;

} // namespace blur::address

namespace blur {

/// What stands at one of these addresses.
template <class T>
T& memoryAt(std::uintptr_t address)
{
    return *reinterpret_cast<T*>(address);
}

inline lua::State* uiLuaState(void* ui)
{
    return *reinterpret_cast<lua::State**>(static_cast<char*>(ui) + address::kUiLuaStateOffset);
}

} // namespace blur
