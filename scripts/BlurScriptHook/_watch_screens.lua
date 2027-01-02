-- Writes the name of each menu screen into the console when the game opens it.
--
-- This script is off, because its name starts with _. To set it to on, change its name to watch_screens.lua.
--
-- hook() runs your function each time the game calls one of its functions. To see the calls of a different function,
-- change the name "UIScreen.SetNextScreen". All names are on https://c6g3.github.io/BlurScriptHook/

hook("UIScreen.SetNextScreen", function(original, ...)
    print("next screen:", ...)
    return original(...) -- the function of the game. Without this line, the screen does not open
end)
