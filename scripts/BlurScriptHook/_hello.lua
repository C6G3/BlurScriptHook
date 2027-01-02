-- A small script for your first test.
--
-- This script is off, because its name starts with _. To set it to on, change its name to hello.lua.
-- Then press F8 in the game, and type  reload  in the console. Type  reload  also after each change. You do not
-- have to start the game again.

print("hello.lua is loaded")

-- Runs each time you press F6.
on_key("F6", function()
    notify("Hello from " .. script_name)
    wait(2000) -- 2000 milliseconds. The game continues during this time.
    notify("Cars in this race: " .. Amax.GetNumVehicles())
end)

-- A new command for the console. Type  hello  or  hello Anna .
command("hello", function(words)
    print("Hello " .. (words[1] or "you") .. "!") -- words[1] is the first word after  hello
end, "says hello")
