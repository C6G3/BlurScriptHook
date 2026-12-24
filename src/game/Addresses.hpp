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

/// Where the UI object keeps the Lua state.
inline constexpr std::uintptr_t kUiLuaStateOffset = 0x2790;

/// Changes a tuning variable of type Text.
inline constexpr std::uintptr_t kSetTuningText = 0x004F50E0;

/// Set to true by the game when a tuning variable is created or destroyed.
inline constexpr std::uintptr_t kTuningListChanged = 0x01136149;

/// Here stands the address of the game object, null until the game has started.
inline constexpr std::uintptr_t kGame = 0x011AA04C;

/// Reads the 18 data files (gamedata\Xt\Amax.bin and so on) that were lined up before. Called once,
/// while the game starts, with the object that holds the line in ECX.
inline constexpr std::uintptr_t kLoadDataFiles = 0x00BCE070;

/// Reads one data pack: (database, data, size, messages), null when it is refused. The database of
/// records belongs to the game object.
inline constexpr std::uintptr_t kLoadPack = 0x00585C30;
inline constexpr std::uintptr_t kDatabaseOffset = 0xCA0;

/// The game's file system. It looks for a file in a list of places, the newest first: the archives in
/// cache\, and at the end the game's folder on the disk. kAddPlace puts one more on the list (file
/// system in ECX): where its files appear, what reads them, where they really are, flags, 0, a name.
inline constexpr std::uintptr_t kFileSystem = 0x0124B4B8;
inline constexpr std::uintptr_t kDisk = 0x01123F38;
inline constexpr std::uintptr_t kAddPlace = 0x00CB54C0;

/// Opens an archive (.pak), so that it can be what reads the files of a place: (disk, path, signature or
/// null, settings), null when that fails.
inline constexpr std::uintptr_t kOpenArchive = 0x00CB61B0;

/// zlib 1.2.3, which is part of the game: inflateInit2_, inflate and inflateEnd.
inline constexpr std::uintptr_t kInflateStart = 0x00ADD570;
inline constexpr std::uintptr_t kInflate = 0x00ADD770;
inline constexpr std::uintptr_t kInflateEnd = 0x00ADEAB0;

/// Makes the list of all car sounds and so on, if it isn't there yet. Records of sounds put themselves on
/// it; without it, loading one crashes the game. The game makes it only after it has loaded its data.
inline constexpr std::uintptr_t kMakeSoundList = 0x005492A0;

/// A sound graph (audio\dat\*.dat) plays sounds from banks (audio\*.baf). Which banks one needs stands in
/// audio\DatBankLists.wbl. kReadBankLists reads that file (lists in ECX, the folder), once, while the game
/// starts its sound; kReadBankList reads any such file and adds it to the lists (lists in ECX, path).
inline constexpr std::uintptr_t kReadBankLists = 0x00537930;
inline constexpr std::uintptr_t kReadBankList = 0x00537660;

/// The list of all cars: every AmaxVehicle record puts itself on it. The records' addresses, how
/// many there are, and where a record keeps its number.
inline constexpr std::uintptr_t kCars = 0x0122213C;
inline constexpr std::uintptr_t kCarCount = 0x01222144;
inline constexpr std::uintptr_t kCarNumberOffset = 0x14;

/// The pictures of the menus: a list of files, UI\Data\ui_common.bpr first. kAddPictures adds one more
/// (list in ECX; its path without .bpr) and returns its place on the list, or -1.
inline constexpr std::uintptr_t kPictures = 0x010C61B4;
inline constexpr std::uintptr_t kPicturesLengthOffset = 0x1C;
inline constexpr std::uintptr_t kAddPictures = 0x0077B690;

/// The texts of the menus: a list of tables, gamedata\xt\Loc\*.loc. kAddTexts adds one more (list in
/// ECX): path, language, 0, a number for the table; nothing happens when that number is taken. When the
/// player changes the language, the game empties the list and adds its own tables again.
inline constexpr std::uintptr_t kTexts = 0x01160B1C;
inline constexpr std::uintptr_t kTextsLengthOffset = 0x10;
inline constexpr std::uintptr_t kAddTexts = 0x00740080;

/// Returns the name of the game's language, for kAddTexts (kLanguage in ECX).
inline constexpr std::uintptr_t kLanguage = 0x0115EBE8;
inline constexpr std::uintptr_t kLanguageName = 0x00739250;

/// Finds a gadget, one of the pieces a menu consists of, by the number that the natives use (stdcall),
/// or null. Every gadget knows its layer; a shape also has the number of lines and areas to draw.
inline constexpr std::uintptr_t kFindGadget = 0x00748B90;
inline constexpr std::uintptr_t kGadgetLayerOffset = 0xA8;
inline constexpr std::uintptr_t kShapeLengthOffset = 0x1A4;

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
