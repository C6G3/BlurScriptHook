#pragma once
// Lets other programs on this PC send console commands and read the answer, over the pipe
// \\.\pipe\BlurScriptHook. Off unless BlurScriptHook.json switches it on.

namespace bsh {

class ScriptHost;

/// Starts the thread that listens. It ends with the game.
void startRemoteConsole(ScriptHost& host);

} // namespace bsh
