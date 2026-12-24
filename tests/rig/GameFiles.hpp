#pragma once
// Lets the game's own code open archives (.pak) and read the files in them, without the game running.

namespace rig {

/// In the game one thread reads the disk and others unpack. Here every file is in memory before it is opened, and
/// unpacking happens at once. `disk` is the game's; to be called after it has made its file system.
void readFilesFromMemory(void* disk);

} // namespace rig
