-- In a folder further down. What lies beside it comes first: there is another shared.lua in the folder of all scripts.
function colour() return use("shared.lua").colour end
function notes() return files.read("notes.txt") end
function page() cef.open("menu.html?big") end
function turn() return car.animate("turn", 1) end
