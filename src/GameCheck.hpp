#pragma once

namespace bsh {

/// True when the running program is the Blur.exe the plugin was made for. Compares the code at
/// every address the plugin uses; writes what doesn't match to the log.
bool isKnownGame();

} // namespace bsh
