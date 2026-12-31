#include "Settings.hpp"

#include "Keys.hpp"
#include "Log.hpp"

#include <windows.h>

#include <algorithm>
#include <fstream>
#include <string>
#include <system_error>

namespace bsh {
namespace {

class IniFile {
public:
    explicit IniFile(const std::filesystem::path& file) : file_(file.wstring()) {}

    std::string text(const wchar_t* section, const wchar_t* key) const
    {
        wchar_t buffer[256];
        const DWORD length = GetPrivateProfileStringW(section, key, L"", buffer, 256, file_.c_str());
        std::string value;
        for (DWORD i = 0; i < length && buffer[i] != L';'; ++i) // allow a comment after the value
            value += static_cast<char>(buffer[i]);
        while (!value.empty() && value.back() == ' ')
            value.pop_back();
        return value;
    }

    int number(const wchar_t* section, const wchar_t* key, int fallback) const
    {
        return static_cast<int>(GetPrivateProfileIntW(section, key, fallback, file_.c_str()));
    }

private:
    std::wstring file_;
};

} // namespace

void createSettings(const std::filesystem::path& pluginFile, std::string_view text)
{
    const std::filesystem::path ini = std::filesystem::path(pluginFile).replace_extension(L".ini");
    std::error_code ignored;
    if (text.empty() || std::filesystem::exists(ini, ignored))
        return;
    if (!std::ofstream(ini, std::ios::binary).write(text.data(), static_cast<std::streamsize>(text.size())))
        warning("{} can't be written", ini.string());
}

Settings loadSettings(const std::filesystem::path& pluginFile)
{
    Settings settings;
    settings.folder = pluginFile.parent_path();
    settings.scripts = settings.folder / pluginFile.stem();

    const IniFile ini(std::filesystem::path(pluginFile).replace_extension(L".ini"));
    if (const std::string key = ini.text(L"Console", L"Key"); !key.empty()) {
        if (const int code = keyCode(key); code != 0)
            settings.consoleKey = code;
        else
            warning("BlurScriptHook.ini: \"{}\" is not a key name, the console stays on F8", key);
    }
    settings.fontSize = static_cast<float>(std::clamp(ini.number(L"Console", L"FontSize", 0), 0, 60));
    settings.greeting = ini.number(L"Console", L"Greeting", 1) != 0;
    settings.protectSave = ini.number(L"Safety", L"ProtectSave", 1) != 0;
    settings.secondsPerFrame = std::clamp(ini.number(L"Safety", L"SecondsPerFrame", 5), 1, 60);
    settings.remoteConsole = ini.number(L"Remote", L"Enabled", 0) != 0;
    if (const std::string pipe = ini.text(L"Remote", L"Pipe"); !pipe.empty())
        settings.pipe = pipe;
    return settings;
}

} // namespace bsh
