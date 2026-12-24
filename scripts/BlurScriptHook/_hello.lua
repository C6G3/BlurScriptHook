-- The smallest script. Start here.
--
-- A name that starts with _ is switched off: rename this file to hello.lua, press F8 in the
-- game and type  reload . Do the same after every change; the game keeps running.

print("hello.lua is loaded")

-- Press F6 in the game.
on_key("F6", function()
    notify("Hello from " .. script_name)
    wait(2000) -- milliseconds. The game goes on meanwhile.
    notify("Cars in this race: " .. Amax.GetNumVehicles())
end)

-- Type  hello  or  hello Anna  in the console.
command("hello", function(words)
    print("Hello " .. (words[1] or "you") .. "!")
end, "says hello")
