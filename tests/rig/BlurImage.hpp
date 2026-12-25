#pragma once
// Loads the code and data of Blur.exe into this process, at the address it was built for,
// without starting the game. Its functions can then be called and tested one by one.

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace rig {

inline constexpr std::uintptr_t kImageBase = 0x00400000;
/// Of the Blur.exe of the patch to 1.2, and of the other one of that version, where some functions were moved to the
/// end of the file (tools/make_game_bytes.py). Everything else is the same in both.
inline constexpr std::size_t kPatchImageSize = 0x00E5B000;
inline constexpr std::size_t kImageSize = 0x01CCE000;

/// Windows puts data of its own at 0x00400000 while a program starts. So each rig program
/// starts itself a second time, paused, and reserves that space before anything else runs.
/// Returns false in that second copy; in the first one, `exitCode` is what the copy returned.
bool ranInFreshProcess(int& exitCode);

/// Prints where a crash happened (address in Blur.exe or in a DLL) before the program ends.
void reportCrashes();

/// Copies the headers and sections of the file to 0x00400000. Throws std::runtime_error on failure.
void mapBlur(const std::filesystem::path& exe);

/// Fills in the addresses of the Windows and C runtime functions the game imports.
/// Returns the names that could not be found; calling one of those ends the rig with a message.
std::vector<std::string> resolveImports();

/// Runs the game's own start-up code for its tuning variables (static constructors).
/// `list` is a text file with one hexadecimal address per line. Returns how many ran.
int runInitialisers(const std::filesystem::path& list);

/// Runs the constructors of all global objects in the game, not only those of tuning variables.
/// Returns how many ran.
int runAllInitialisers();

} // namespace rig
