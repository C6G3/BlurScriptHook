#include "Settings.hpp"

#include "Keys.hpp"
#include "Log.hpp"
#include "SettingsTree.hpp"

#include <format>
#include <optional>
#include <stdexcept>
#include <string>

namespace bsh {

Settings loadSettings(const std::filesystem::path& pluginFile, std::string_view first)
{
    Settings chosen;
    chosen.folder = pluginFile.parent_path();
    chosen.scripts = chosen.folder / pluginFile.stem();

    const std::filesystem::path file = std::filesystem::path(pluginFile).replace_extension(L".json");
    const settings::Complain complain = [&file](const std::string& problem) { warning("{}, {}", file.filename().string(), problem); };
    if (!first.empty() && !settings::create(file, first, complain))
        warning("{} can't be written", file.string());
    const std::optional<settings::Node> tree = settings::read(settings::contentOf(file), complain);
    settings::Group all(tree ? &*tree : nullptr, "", complain);

    settings::Group console = all.group("console");
    console.with("key", [&](const settings::Node& node) {
        const std::string name = settings::textIn(node);
        const int code = keyCode(name);
        if (code == 0)
            throw std::runtime_error(std::format("there is no key \"{}\"", name));
        chosen.consoleKey = code;
    });
    console.read("font_size", chosen.fontSize, 0, 60);
    console.read("greeting", chosen.greeting);
    console.finish();

    settings::Group safety = all.group("safety");
    safety.read("protect_save", chosen.protectSave);
    safety.read("seconds_per_frame", chosen.secondsPerFrame, 1, 60);
    safety.finish();

    settings::Group remote = all.group("remote");
    remote.read("enabled", chosen.remoteConsole);
    remote.read("pipe", chosen.pipe);
    remote.finish();
    all.finish();
    return chosen;
}

} // namespace bsh
