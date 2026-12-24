#pragma once
// Add-ons bring new things into the game, for example a car. They stand in the folder "addons" next to
// Blur.exe, each in a folder of its own:
//
//   addons\chiron\chiron.bin                      data that the game reads together with its own
//   addons\chiron\models\vehicles\chiron.model    files, in the same folders as in the game's archives
//   addons\chiron\ui\data\chiron.bpr              pictures for the menus
//   addons\chiron\loc\chiron.loc                  texts for the menus
//   addons\chiron\audio\chiron.wbl                which sound banks its sound graphs need
//
// The same as one file is addons\chiron.pak; tools/make_pak.py makes it out of the folder, and when both are
// there, the folder counts. An add-on that is nothing but data can also be a single .bin in "addons".
// tools/make_car.py makes the folder of a car.

#include <filesystem>
#include <string>
#include <vector>

namespace bsh {

/// Brings every add-on of the folder into the game. To be called right after the game has read its own
/// data, before it makes its lists of cars and so on from them.
void loadAddOns(const std::filesystem::path& folder);

/// Tells the game which sound banks the add-ons need. To be called right after it has read its own list.
void addBankLists(void* lists);

/// Adds the pictures and texts of the add-ons to the game's menus. To be called for every frame of the
/// menus: they are only there after a while, and the game forgets all texts when the language changes.
void updateMenus();

struct AddOnCar {
    int number;       ///< what the game's functions want: Amax.LoadCar(number)
    std::string pack; ///< the name of its file without .bin
};
const std::vector<AddOnCar>& addOnCars();

} // namespace bsh
