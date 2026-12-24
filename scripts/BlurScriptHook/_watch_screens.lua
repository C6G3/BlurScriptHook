-- Writes to the console which menu screen the game opens. Shows hook(): your function runs
-- whenever the game calls one of its own, and decides what happens. Good for finding out how
-- things work: change the name below to any other native.
-- Take the _ off the file name to switch it on.

hook("UIScreen.SetNextScreen", function(original, ...)
    print("next screen:", ...)
    return original(...)
end)
