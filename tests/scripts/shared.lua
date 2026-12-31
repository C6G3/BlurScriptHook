-- Used by blur_rig: one of the player's own scripts, which the script of an add-on uses as well.
rights = hook == nil and "few" or "all"

function twice(value)
    return value * 2
end

function hook_it()
    return hook("UISystem.PlaySound", print)
end
