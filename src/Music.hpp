#pragma once
// The songs of a race: which one plays, and another one instead. See Music.cpp.

#include <optional>
#include <string>

namespace bsh::music {

struct Song {
    int track = 0;    ///< from 0, in the order of the game's files
    int count = 0;    ///< how many there are
    std::string wave; ///< what the game's files call it: "AtomicMoog"
};

/// Once, at the start. Without it, or in another Blur.exe, all others say "nothing".
void start();

/// The one that plays, or that is about to start after skip(). Nothing while no song of a race plays. Only on the game's main thread, like all the
/// others.
std::optional<Song> song();

/// 1: the next song, as when one ends. -1: the one before. False when none plays now. With several wishes in a row only the last song starts.
bool skip(int direction);

/// Once per picture: between two songs something has to wait for a moment.
void update();

} // namespace bsh::music
