// blur_rig: tests BlurScriptHook.asi against the real code of Blur.exe, without starting the game.
//
// It plays the part of the game: loads the game's code, starts its script system, loads the
// plugin through the real ASI loader, shows frames with Direct3D 9 in a hidden window and
// "types" into the console. tests/run.ps1 prepares the folder it runs in.
//
//   blur_rig <Blur.exe> <tuning_initialisers.txt> <folder for pictures>

#include "BlurImage.hpp"
#include "GameUi.hpp"

#include "../../src/OnlineLock.hpp"

#include <windows.h>

#include <MinHook.h>
#include <d3d9.h>
#include <intrin.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

constexpr int kWidth = 1280;
constexpr int kHeight = 720;

int g_failures = 0;

void check(bool good, const std::string& what, const std::string& details = "")
{
    std::printf("%s  %s\n", good ? "ok  " : "FAIL", what.c_str());
    if (!good) {
        ++g_failures;
        if (!details.empty())
            std::printf("      got: %s\n", details.c_str());
    }
}

// Other mods in the folder ask Windows where the program begins, and count from there. In the game that is Blur.exe.
decltype(&GetModuleHandleA) s_getModuleHandleA = nullptr;
decltype(&GetModuleHandleW) s_getModuleHandleW = nullptr;

bool isOtherMod(const void* address)
{
    HMODULE module = nullptr;
    char file[MAX_PATH] = "";
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCSTR>(address), &module);
    if (module == nullptr || GetModuleFileNameA(module, file, MAX_PATH) == 0)
        return false;
    char folder[MAX_PATH] = "";
    GetCurrentDirectoryA(MAX_PATH, folder);
    return std::strstr(file, "\\amax\\") != nullptr || _stricmp(file, (std::string(folder) + "\\d3d9.dll").c_str()) == 0;
}

HMODULE WINAPI moduleHandleA(LPCSTR name)
{
    return name == nullptr && isOtherMod(_ReturnAddress()) ? reinterpret_cast<HMODULE>(0x00400000) : s_getModuleHandleA(name);
}

HMODULE WINAPI moduleHandleW(LPCWSTR name)
{
    return name == nullptr && isOtherMod(_ReturnAddress()) ? reinterpret_cast<HMODULE>(0x00400000) : s_getModuleHandleW(name);
}

/// To be called before resolveImports(): that loads the d3d9.dll of a mod, when there is one in this folder, and with it
/// the mod's other parts.
void welcomeOtherMods()
{
    MH_Initialize();
    MH_CreateHookApi(L"kernel32", "GetModuleHandleA", reinterpret_cast<void*>(&moduleHandleA), reinterpret_cast<void**>(&s_getModuleHandleA));
    MH_CreateHookApi(L"kernel32", "GetModuleHandleW", reinterpret_cast<void*>(&moduleHandleW), reinterpret_cast<void**>(&s_getModuleHandleW));
    MH_EnableHook(MH_ALL_HOOKS);
}

// Counts the Direct3D 9 devices that anybody makes. The d3d9.dll of the AMAX online mod ends the game at the second one,
// so the plugin must not make any.
int s_devices = 0;
HRESULT(STDMETHODCALLTYPE* s_createDevice)(IDirect3D9*, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS*, IDirect3DDevice9**) = nullptr;

HRESULT STDMETHODCALLTYPE countedCreateDevice(IDirect3D9* direct3D, UINT adapter, D3DDEVTYPE type, HWND window, DWORD behaviour,
                                              D3DPRESENT_PARAMETERS* parameters, IDirect3DDevice9** device)
{
    ++s_devices;
    return s_createDevice(direct3D, adapter, type, window, behaviour, parameters, device);
}

void countDevices()
{
    IDirect3D9* direct3D = Direct3DCreate9(D3D_SDK_VERSION);
    void** const function = *reinterpret_cast<void***>(direct3D) + 16; // CreateDevice
    DWORD protection = 0;
    VirtualProtect(function, sizeof(void*), PAGE_READWRITE, &protection);
    s_createDevice = reinterpret_cast<decltype(s_createDevice)>(*function);
    *function = reinterpret_cast<void*>(&countedCreateDevice);
    VirtualProtect(function, sizeof(void*), protection, &protection);
    direct3D->Release();
}

/// The part of the game that shows pictures and takes input.
class FakeGame {
public:
    explicit FakeGame(void* ui) : ui_(ui)
    {
        const WNDCLASSEXA windowClass{.cbSize = sizeof(WNDCLASSEXA), .lpfnWndProc = &procedure,
                                      .hInstance = GetModuleHandleA(nullptr), .lpszClassName = "BlurRig"};
        RegisterClassExA(&windowClass);
        window_ = CreateWindowExA(0, "BlurRig", "Blur rig", WS_POPUP, 0, 0, kWidth, kHeight, nullptr, nullptr, windowClass.hInstance, nullptr);
        IDirect3D9* direct3D = Direct3DCreate9(D3D_SDK_VERSION);
        parameters_.Windowed = TRUE;
        parameters_.SwapEffect = D3DSWAPEFFECT_COPY; // the picture stays readable after Present
        parameters_.BackBufferWidth = kWidth;
        parameters_.BackBufferHeight = kHeight;
        parameters_.BackBufferFormat = D3DFMT_X8R8G8B8;
        parameters_.hDeviceWindow = window_;
        if (FAILED(direct3D->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window_, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters_, &device_)))
            throw std::runtime_error("no Direct3D 9 device");
    }

    void frame()
    {
        for (MSG message; PeekMessageA(&message, nullptr, 0, 0, PM_REMOVE);) {
            if (message.message == WM_MOUSELEAVE) // the real mouse is never over this hidden window
                continue;
            TranslateMessage(&message);
            DispatchMessageA(&message);
        }
        rig::runUiFrame(ui_);
        paint();
        device_->Present(nullptr, nullptr, nullptr, nullptr);
        Sleep(4);
    }

    void frames(int count)
    {
        for (int i = 0; i < count; ++i)
            frame();
    }

    void press(int key)
    {
        PostMessageA(window_, WM_KEYDOWN, static_cast<WPARAM>(key), 1);
        PostMessageA(window_, WM_KEYUP, static_cast<WPARAM>(key), static_cast<LPARAM>(0xC0000001));
        frames(4);
    }

    void type(const std::string& text)
    {
        for (const char c : text) {
            PostMessageA(window_, WM_CHAR, static_cast<WPARAM>(c), 1);
            frame();
        }
        frames(3);
    }

    void click(int x, int y)
    {
        const LPARAM place = MAKELPARAM(x, y);
        PostMessageA(window_, WM_MOUSEMOVE, 0, place);
        frames(3);
        PostMessageA(window_, WM_LBUTTONDOWN, MK_LBUTTON, place);
        frames(2);
        PostMessageA(window_, WM_LBUTTONUP, 0, place);
        frames(4);
    }

    /// Puts the device where the game keeps it, or takes it away again: the rest of that object is empty here, and some
    /// natives would look at it.
    void offerDevice(bool offered)
    {
        static char display[0xD00] = {};
        *reinterpret_cast<IDirect3DDevice9**>(display + 0xC60) = device_;
        *reinterpret_cast<char**>(0x01143798) = offered ? display : nullptr;
    }

    void resize() { check(SUCCEEDED(device_->Reset(&parameters_)), "the screen can be reset (resolution change)"); }

    void savePicture(const std::string& file)
    {
        IDirect3DSurface9* picture = nullptr;
        IDirect3DSurface9* copy = nullptr;
        device_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &picture);
        device_->CreateOffscreenPlainSurface(kWidth, kHeight, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, nullptr);
        device_->GetRenderTargetData(picture, copy);
        D3DLOCKED_RECT bits;
        copy->LockRect(&bits, nullptr, D3DLOCK_READONLY);
        constexpr DWORD kHeaders = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
        const BITMAPFILEHEADER header{.bfType = 0x4D42, .bfSize = kHeaders + kWidth * kHeight * 4, .bfOffBits = kHeaders};
        const BITMAPINFOHEADER format{.biSize = sizeof(BITMAPINFOHEADER), .biWidth = kWidth, .biHeight = -kHeight, // from top to bottom
                                      .biPlanes = 1, .biBitCount = 32, .biCompression = BI_RGB};
        std::ofstream out(file, std::ios::binary);
        out.write(reinterpret_cast<const char*>(&header), sizeof(header));
        out.write(reinterpret_cast<const char*>(&format), sizeof(format));
        for (int y = 0; y < kHeight; ++y)
            out.write(static_cast<const char*>(bits.pBits) + y * bits.Pitch, kWidth * 4);
        copy->UnlockRect();
        copy->Release();
        picture->Release();
    }

    void* ui() const { return ui_; }
    int keysSeen() const { return s_keysSeen; }

private:
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_KEYDOWN || message == WM_CHAR)
            ++s_keysSeen;
        return DefWindowProcA(window, message, wParam, lParam);
    }

    /// Something that looks a little like a road at night.
    void paint()
    {
        device_->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF10141E, 1.0f, 0);
        for (int i = 0; i < 24; ++i) {
            const D3DRECT strip{0, kHeight / 2 + i * 15, kWidth, kHeight / 2 + i * 15 + 15};
            device_->Clear(1, &strip, D3DCLEAR_TARGET, D3DCOLOR_XRGB(28 + i * 2, 30 + i * 2, 36 + i * 2), 1.0f, 0);
        }
        for (int i = 0; i < 9; ++i) {
            const D3DRECT light{80 + i * 140, 330 - (i % 3) * 12, 92 + i * 140, 342 - (i % 3) * 12};
            device_->Clear(1, &light, D3DCLEAR_TARGET, i % 2 ? 0xFFFF7A1A : 0xFF7FC8FF, 1.0f, 0);
        }
    }

    static inline int s_keysSeen = 0;
    void* ui_;
    HWND window_ = nullptr;
    D3DPRESENT_PARAMETERS parameters_{};
    IDirect3DDevice9* device_ = nullptr;
};

/// Sends a command through the plugin's pipe while the "game" goes on running.
std::string command(FakeGame& game, const std::string& text)
{
    std::string answer(64 * 1024, '\0');
    std::atomic<bool> done = false;
    std::thread caller([&] {
        DWORD size = 0;
        std::string line = text;
        if (!CallNamedPipeA("\\\\.\\pipe\\BlurScriptHookTest", line.data(), static_cast<DWORD>(line.size()), answer.data(),
                            static_cast<DWORD>(answer.size()), &size, 15000))
            answer = std::format("(pipe error {})", GetLastError());
        else
            answer.resize(size);
        done = true;
    });
    while (!done)
        game.frame();
    caller.join();
    return answer;
}

std::string contentOf(const std::string& file)
{
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void expect(FakeGame& game, const std::string& text, const std::string& part)
{
    const std::string answer = command(game, text);
    check(answer.find(part) != std::string::npos, std::format("{:<58} -> {}", text, part.substr(0, part.find('\n'))), answer);
}

/// The recipes and examples of the reference (natives/recipes.lua, natives/script_helpers.lua): each one runs as a script
/// of its own, in an imitation of a race, and the keys are pressed that they use.
void tryExamples(FakeGame& game, const std::string& file)
{
    const std::filesystem::path script = "scripts/BlurScriptHook/example.lua";
    std::string name, code;
    const auto tryIt = [&] {
        if (name.empty())
            return;
        std::ofstream(script, std::ios::binary) << code;
        command(game, "reload");
        for (const int key : {VK_F5, VK_F6, VK_PRIOR, VK_NEXT, VK_HOME, VK_DOWN, VK_UP, VK_RETURN, VK_F6})
            game.press(key);
        const std::string scripts = command(game, "scripts");
        const std::size_t begin = scripts.find("  example.lua");
        const std::string result = begin == std::string::npos ? scripts : scripts.substr(begin, scripts.find('\n', begin) - begin);
        // The makers' commands look at the cars, and there are none here. Neither are the other plugins.
        const auto says = [&result](const char* text) { return result.find(text) != std::string::npos; };
        check(result.ends_with(" ok") || says("It probably needs a running race") || says("you need the plugin BlurAddOns"), name, result);
        command(game, "reset");
    };
    std::istringstream lines(contentOf(file));
    for (std::string line; std::getline(lines, line);) {
        if (line.starts_with("--- ")) {
            tryIt();
            name = line.substr(4);
            code.clear();
        } else if (!line.starts_with("--@ ")) {
            code += line + "\n";
        }
    }
    tryIt();
    check(!name.empty(), "all of " + file);
    std::filesystem::remove(script);
    std::filesystem::remove("scripts/BlurScriptHook/tuning.json"); // one of them saves
    command(game, "reload");
}

using TriggerFunction = void(__cdecl*)(int car, const char* script, const char* function, const char* part, const char* event, float amount, const char* trigger,
                                       void(__cdecl* complain)(const char* text));
std::string s_complaint;
void __cdecl hearComplaint(const char* text) { s_complaint = text; }

/// The table that scripts share with pages and plugins. BlurAddOns keeps it; here it is an imitation.
void tryElectrics(FakeGame& game)
{
    expect(game, "electrics.values.kmh", "36");
    expect(game, "electrics.values.nobody", "nil");
    expect(game, "electrics.values.boost = 0.8 return electrics.values.boost", "0.8");
    expect(game, "electrics.values.boost = nil return electrics.values.boost", "nil");
    expect(game, "electrics.values.mode = 'track \\\"1\\\"' return electrics.values.mode", "track \"1\"");
    expect(game, "electrics.toggle('hazard')", "true");
    expect(game, "electrics.values.hazard", "true");
    expect(game, "electrics.toggle('hazard')", "false");
    expect(game, "electrics.toggle('never seen')", "true");
    expect(game, "electrics.values.kmh = 5", "electrics.values.kmh: only the game writes this one");
    expect(game, "electrics.values.what = print", "electrics.values: \"what\" can't be a function. Other scripts get functions with use()");
    expect(game, "electrics.values.roof = { is_open = false, parts = { 1, 2 } } return electrics.values.roof.parts[2]", "2");
    expect(game, "electrics.values.roof.parts[2] = 7 return 'changed'", "changed"); // deep inside: the others get it with the next picture
    expect(game, "electrics.all().roof.parts[2]", "7");
    expect(game, "electrics.all().kmh", "36");
}

/// What scripts do with the parts of the car, and what they hear when somebody clicks on them. The other plugins that this
/// takes are only imitations here (FakePlugins.cpp).
void tryCar(FakeGame& game)
{
    const auto lastWish = reinterpret_cast<const char*(__cdecl*)()>(GetProcAddress(GetModuleHandleA("BlurTriggers.asi"), "LastWish"));
    const auto trigger = reinterpret_cast<TriggerFunction>(GetProcAddress(GetModuleHandleA("BlurScriptHook.asi"), "BlurScriptHookTrigger"));
    check(lastWish != nullptr && trigger != nullptr, "BlurTriggers and this plugin can talk to each other");
    const auto hears = [&](const std::string& heard) { check(lastWish() == heard, "  BlurTriggers hears \"" + heard + "\"", lastWish()); };
    const auto wish = [&](const std::string& text, const std::string& answer, const std::string& heard) {
        expect(game, text, answer);
        hears(heard);
    };
    wish("car.open('Door Left', 65, 0.8, 'creak.wav')", "true", "Door Left: open 65, 1, 0.8, creak.wav");
    expect(game, "car.position('Door Left')", "1");
    wish("car.close('Door Left')", "true", "Door Left: , 0, 0, usual");
    wish("car.slide('Door Left', 0, -0.3, 0, 1.5, '')", "true", "Door Left: slide 0.000000 -0.300000 0.000000, 1, 1.5, ");
    wish("car.loosen('Door Left')", "true", "Door Left: loosen 65, 1, 0, usual");
    wish("car.toggle('Door Left')", "false", "Door Left: , 0, 0, usual");
    wish("car.toggle('Door Left')", "true", "Door Left: , 1, 0, usual");
    wish("car.usual('Door Left', 'wheel', -2)", "true", "Door Left: wheel -2");
    wish("car.usual('Door Left')", "true", "Door Left: click 1");
    wish("car.sound('horn.wav', 'Door Left', 0.5)", "true", "Door Left: horn.wav, 0.5");
    wish("car.loop('fan', 'Door Left', 0.5, 2)", "true", "Door Left: fan.wav goes on, 0.5, 2");
    wish("car.animate('roof.cycle', nil, 2.5, 'motor.wav')", "1", "roof.cycle: 1, 2.5, motor.wav");
    expect(game, "car.animation('Roof.cycle')", "1");
    wish("car.animate('roof.cycle')", "0", "roof.cycle: 0, 0, silent");
    wish("car.animate('roof.cycle', 0.25)", "0.25", "roof.cycle: 0.25, 0, silent");
    wish("car.animate('roof.cycle', 7)", "1", "roof.cycle: 1, 0, silent");
    wish("car.animate('roof', 0.5, 2, 'motor')", "0.5", "roof.cycle: 0.5, 2, motor.wav"); // the endings can be left out
    expect(game, "car.animate('wings.cycle')", "false");
    expect(game, "car.animation('wings.cycle')", "nil");
    wish("car.turn('Door Left', 30, { 1, 2, 3 }, { 0, 0, 1 })", "true", "Door Left: 30 around 1 2 3, 0 0 1, stays");
    wish("car.turn('Door Left', 5)", "true", "Door Left: 5, stays");
    wish("car.shift('Door Left', 0, 0.5)", "true", "Door Left: as it was, 0 0.5 0");
    expect(game, "car.turn('Boot', 5)", "false");
    expect(game, "car.turn('Sunroof', 5)", "\"Sunroof\" is no part of a car");
    expect(game, "car.turn('Door Left', 5, { 1, 2 })", "a list of 6 numbers belongs there");
    expect(game, "car.now().kmh", "36");
    expect(game, "car.now().gear", "2");
    expect(game, "car.now().engine", "true");
    expect(game, "car.now().handbrake", "false");
    expect(game, "car.now().g[3]", "0.5");
    wish("car.label('Knob 1', 'Fan: 3', 'Auto')", "true", "Knob 1 says Fan: 3/Auto");
    wish("car.label('Knob 1')", "true", "Knob 1 says ");
    expect(game, "car.label('Knob 9', 'x')", "false");
    expect(game, "car.light('Arc')", "nil"); // he sits in no car
    tryElectrics(game);
    expect(game, "car.open('Boot')", "false");
    expect(game, "car.position('Boot')", "nil");
    expect(game, "car.is_open('Boot')", "false");
    expect(game, "car.open('Sunroof')", "\"Sunroof\" is no part of a car");

    const auto click = [&](int car, const char* script, const char* function, const char* event, float amount) {
        s_complaint.clear();
        trigger(car, script, function, "Door Left", event, amount, "Left door", &hearComplaint);
        game.frames(3);
        return s_complaint;
    };
    expect(game, "car.position('Door Left')", "1"); // it is open
    check(click(1, "doors.lua", "door", "left", 1).empty(), "a click runs the function of a script", s_complaint);
    hears("Door Left: , 0, 0.8, door close.wav");
    click(1, "Doors.lua", "door", "left", 1);
    hears("Door Left: open 65, 1, 0.8, door open.wav");
    click(1, "doors.lua", "door", "wheel", -1);
    hears("Door Left: wheel -1");
    check(click(1, "doors.lua", "window", "left", 1).find("there is no function window in doors.lua") != std::string::npos, "a function that isn't there is missed", s_complaint);
    check(click(1, "doors.lua", "print", "left", 1).find("there is no function print") != std::string::npos, "  and one that isn't the script's own", s_complaint);
    check(click(1, "windows.lua", "window", "left", 1).find("there is no script windows.lua") != std::string::npos, "  and a script that isn't there", s_complaint);
    check(click(1, "broken.lua", "door", "left", 1).find("which has a mistake") != std::string::npos, "  and one that doesn't work", s_complaint);
    check(contentOf("scripts/BlurScriptHook.log").find("BlurTriggers: \"Left door\": there is no script windows.lua") != std::string::npos, "  and the log has it");

    check(click(7, "knob.lua", "knob", "wheel", 3).empty(), "an add-on car can bring a script, also outside its folder lua", s_complaint);
    hears("Door Left: Left doorwheel3.wav, 1");
    check(click(7, "Knob", "knob", "left", 1).empty(), "  whose name can stand there without its ending", s_complaint);
    hears("Door Left: Left doorleft1.wav, 1");
    check(click(7, "doors.lua", "door", "wheel", 1).empty(), "  and use those of the player", s_complaint);
    check(click(7, "parts/program.lua", "door", "left", 1).find("isn't a text file") != std::string::npos, "  but no ready-made code", s_complaint);
    check(click(1, "knob.lua", "knob", "left", 1).find("there is no script knob.lua in ") != std::string::npos, "  and other cars don't have it", s_complaint);
    check(click(7, "parts/rim.lua", "knob", "left", 1).empty(), "  in a folder further down a script finds what lies beside it first", s_complaint);
    hears("Door Left: beside.wav, 1");
    check(click(7, "nothing.lua", "knob", "left", 1).find("there is no script nothing.lua in the add-on seven, and none in ") != std::string::npos,
          "a script that is missing is missed in both places", s_complaint);
    expect(game, "scripts", "seven/knob.lua   waits until you drive the car");
    expect(game, "reload()", "scripts loaded, 1 with errors"); // as in Lua
}

/// What add-ons have for each other, and for the player: all of it is in one tree.
void trySharedFiles(FakeGame& game)
{
    const auto lastWish = [](const char* plugin) { return std::string(reinterpret_cast<const char*(__cdecl*)()>(GetProcAddress(GetModuleHandleA(plugin), "LastWish"))()); };
    const auto trigger = reinterpret_cast<TriggerFunction>(GetProcAddress(GetModuleHandleA("BlurScriptHook.asi"), "BlurScriptHookTrigger"));
    const auto click = [&](int car, const char* script, const char* function) {
        s_complaint.clear();
        trigger(car, script, function, "Door Left", "left", 1, "Left door", &hearComplaint);
        game.frames(3);
        return s_complaint;
    };
    const auto hears = [&](const std::string& heard) {
        const std::string wish = lastWish("BlurTriggers.asi");
        check(wish == heard, "  BlurTriggers hears \"" + heard + "\"", wish);
    };
    expect(game, "files.read('hood pack/notes.txt')", "\"hoods\"");
    expect(game, "files.find('hood pack/notes.txt')", "\"addons/hood pack/notes.txt\"");
    expect(game, "files.find('hood pack/lib/angles.lua', 'lua')", "\"lua/hood pack/lib/angles.lua\"");
    expect(game, "files.find('hood pack/lua/hood.lua')", "\"lua/hood pack/hood.lua\"");
    expect(game, "files.find('good.lua', 'lua')", "\"lua/good.lua\"");
    expect(game, "files.read('lua/garage.lua'):sub(1, 6)", "\"-- For\"");
    expect(game, "files.read('hood pack/nothing.txt')", "nil");
    expect(game, "files.exists('seven/dash.lua', 'lua')", "true");
    expect(game, "files.exists('../../Blur.exe')", "false");
    expect(game, "files.list('animations')[1]", "\"animations/hood pack/hood.cycle\"");
    expect(game, "#files.list('addons/hood pack')", "9");
    expect(game, "#files.list('hood pack')", "9");

    // An add-on without a car
    expect(game, "scripts", "hood pack/hood.lua   ok");
    expect(game, "scripts", "hood pack/lib/angles.lua   starts when something asks for it");
    expect(game, "scripts", "seven/dash.lua   starts when you drive the car");
    expect(game, "hood = use('hood pack/hood.lua')", "");
    expect(game, "hood.rights()", "\"few\"");
    expect(game, "hood.count() > 0", "true");
    expect(game, "hood.notes()", "\"hoods, 9, false\"");
    expect(game, "hood.angle(8)", "4");
    expect(game, "hood.slow()", "4"); // it waits in there, and is still itself afterwards
    expect(game, "hood.lift()", "1");
    hears("animations/hood pack/hood.cycle: 1, 2, audio/hood pack/metal/open.wav"); // its own, though the car hasn't got them
    expect(game, "hood.lift('horn.wav')", "1");
    hears("animations/hood pack/hood.cycle: 1, 2, horn.wav");
    expect(game, "hood.roof()", "1");
    hears("roof.cycle: 1, 0, silent"); // that of the car
    expect(game, "car.animate('hood pack/hood.cycle')", "false"); // (this imitation of BlurTriggers only knows whole places)
    expect(game, "hood.page()", "done");
    check(lastWish("BlurCef.asi") == "for hood pack: open 0 hud.html?big at 0 0, 0 x 0, shown", "  and opens pages of its own", lastWish("BlurCef.asi"));
    expect(game, "hood.grip(-0.5)", "done");
    expect(game, "tune['Vehicle.TransverseGripScale']", "-0.5");
    check(click(1, "hood pack/hood.lua", "called").empty(), "a trigger can name a script of another add-on", s_complaint);
    hears("Door Left: left.wav, 1");
    expect(game, "scripts", "hood pack/hood.lua for a car of the game   waits until you drive the car");

    // In a folder further down: what lies beside a script comes first.
    expect(game, "parts = use('hood pack/lib/parts.lua')", "");
    expect(game, "parts.name()", "\"beside\"");
    expect(game, "parts.turn()", "1");
    hears("lua/hood pack/lib/turn.cycle: 1, 0, silent");
    expect(game, "use('menu/menu.lua').turn()", "1");
    hears("lua/menu/turn.cycle: 1, 0, silent");

    // One of the player's own, and a copy of it for an add-on
    expect(game, "use('shared').rights", "\"all\"");
    expect(game, "use('shared.lua').hook_it() == nil", "true");

    expect(game, "use('hood.lua')", "There is \"hood pack/hood.lua\"");
    expect(game, "use('hood pack/wings.lua')", "the add-on hood pack has no script wings.lua");
    expect(game, "use('nobody/wings.lua')", "no add-on is called nobody");
    expect(game, "pcall(function() use('hood pack/hood.lua').grip() end) on_frame(function() end) return true", "true");
    expect(game, "reload ( )", "scripts loaded, 1 with errors");
    expect(game, "tune['Vehicle.TransverseGripScale']", "-1");
}

using PageSays = void(__cdecl*)(int page, int car, const char* screen, const char* script, const char* name, const char* value);

/// Windows with web pages, and screens in cars. The plugin that shows them is only an imitation here, too.
void tryPages(FakeGame& game)
{
    const HMODULE plugin = GetModuleHandleA("BlurCef.asi");
    const auto lastWish = reinterpret_cast<const char*(__cdecl*)()>(GetProcAddress(plugin, "LastWish"));
    const auto says = reinterpret_cast<PageSays>(GetProcAddress(plugin, "PageSays"));
    const auto hears = [&](const std::string& heard) { check(lastWish() == heard, "  BlurCef hears \"" + heard + "\"", lastWish()); };
    const auto wish = [&](const std::string& text, const std::string& answer, const std::string& heard) {
        expect(game, text, answer);
        hears(heard);
    };
    const auto page = [&](int number, int car, const char* screen, const char* script, const char* name, const char* value) {
        says(number, car, screen, script, name, value);
        game.frames(3);
    };
    wish("w = cef.open('menu/menu.html', { mouse = true, x = 10, width = 300 })", "", "open 0 menu/menu.html at 10 0, 300 x 0, shown, mouse");
    expect(game, "w:is_shown()", "true");
    wish("w:toggle()", "false", "show 3 0");
    wish("w:show()", "true", "show 3 1");
    wish("w:hide()", "true", "show 3 0");
    wish("w:wants{ keys = true }", "true", "wants 3 0 1");
    wish("w:send('speed', 88.5)", "true", "tell 3 speed 88.5");
    wish("w:send('car', { name = 'A \"B\"\\\\C' })", "true", R"(tell 3 car {"name":"A \"B\"\\C"})");
    wish("w:send('list', { 1, true, 'x', { 2 }, {} })", "true", R"(tell 3 list [1,true,"x",[2],[]])");
    wish("w:send('odd', { 1 / 0, 0 / 0, '\\n\\1' })", "true", R"(tell 3 odd [null,null,"\n\u0001"])");
    wish("w:send('nothing')", "true", "tell 3 nothing null");
    expect(game, "w:send('it', print)", "a page can't get a function");
    expect(game, "local t = {} t.t = t w:send('it', t)", "a table that is inside itself");
    expect(game, "w.show()", "write it with a colon");
    expect(game, "w:on('speed')", "on() needs a name and a function");
    expect(game, "cef.open()", "cef.open() needs a page");
    expect(game, "cef.open('no browser')", "BlurCef has no browser");
    expect(game, "cef.open('too many')", "can't open one more window");

    expect(game, "w:on('pressed', function(value) heard = value wait(20) waited = true end)", "done");
    page(3, 0, "", "", "pressed", R"({"name":"A \"B\"\\C\n","list":[1,-2.5e3,[],{}],"on":true,"off":false,"none":null})");
    game.frames(20);
    expect(game, "heard.name == 'A \"B\"\\\\C\\n' and #heard.list == 4 and heard.list[2] == -2500 and heard.on == true and heard.off == false and heard.none == nil and waited", "true");
    page(3, 0, "", "", "pressed", "\"text\"");
    expect(game, "heard", "\"text\"");
    page(3, 0, "", "", "pressed", "null");
    expect(game, "heard", "nil");
    expect(game, "w:on_show(function(is_shown) seen = is_shown end)", "done");
    page(3, 0, "", "", " shown", "false");
    expect(game, "seen", "false");

    // Functions of the script, called by the page.
    const auto call = [&](const std::string& what, const std::string& answer) {
        page(3, 0, "", "", " call", what.c_str());
        game.frames(20);
        hears("tell 3  answer " + answer);
    };
    expect(game, "function add(a, b) return a + b end", "");
    expect(game, "garage = { paint = function(colour, coat) wait(20) return { colour .. tostring(coat) } end }", "");
    expect(game, "function fail() error('no paint left') end", "");
    expect(game, "function secret() return print end", "");
    call(R"([1,"add",2,[2,3]])", "[1,true,5]");
    call(R"([2,"garage.paint",2,["red",null]])", R"([2,true,["rednil"]])");
    call(R"([3,"fail",0,[]])", R"([3,false,"console:1: no paint left"])");
    call(R"([4,"secret",0,[]])", R"([4,false,"secret returns something else: a page can't get a function"])");
    call(R"([5,"nobody",0,[]])", R"([5,false,"there is no function nobody in console"])");
    call(R"([6,"print",1,["x"]])", R"([6,false,"there is no function print in console"])");
    call(R"([7,"good.times",2,[6,7]])", "[7,true,42]"); // of another script
    expect(game, "use('good.lua').times(6, 8)", "48");
    expect(game, "use('Good').times(6, 9)", "54");
    expect(game, "use('good.lua').nothing", "there is no nothing in good.lua");
    expect(game, "use('good.lua').x = 1", "can only be changed in good.lua");
    expect(game, "use('nobody.lua')", "there is no script nobody.lua in ");
    expect(game, "use('../good.lua')", "there is no script ../good.lua");
    expect(game, "use(5)", "needs the name of a script");

    // What somebody writes into a page isn't meant for the scripts.
    expect(game, "keys = '' for _, key in ipairs({ 'B', 'F6' }) do on_key(key, function() keys = keys .. key end) end", "");
    wish("w:send('writing')", "true", "tell 3 writing null");
    game.press('B');
    game.press(VK_F6);
    expect(game, "keys", "\"F6\"");
    wish("w:send('done')", "true", "tell 3 done null");
    game.press('B');
    expect(game, "keys", "\"F6B\"");

    // A screen in the car.
    wish("cef.screen('dashboard'):send('mode', 'sport')", "true", R"(tell 11 mode "sport")");
    wish("cef.screen():send('mode', 2)", "true", "tell 11 mode 2");
    expect(game, "cef.screen('Radio'):send('mode', 2)", "false");
    expect(game, "cef.screen('Dashboard'):on('ready', function(value) trip = value end)", "done");
    page(11, 7, "Dashboard", "dash.lua", "", "null");
    hears("open 7 menu.html at 0 0, 0 x 0"); // the script that comes with the car opens a window of its own
    expect(game, "scripts", "seven/dash.lua   waits until you drive the car");
    page(11, 7, "Dashboard", "dash.lua", "ready", "21");
    hears(R"(tell 11 trip {"km":42})");
    expect(game, "trip", "21");
    page(11, 7, "Dashboard", "dash.lua", " call", R"([1,"double",1,[21]])");
    hears("tell 11  answer [1,true,42]");
    page(11, 7, "Dashboard", "dash.lua", " call", R"([1,"quarter",1,[84]])"); // with the help of another script of this car
    hears("tell 11  answer [1,true,21]");
    page(11, 7, "Dashboard", "dash.lua", " call", R"([1,"helpers.half",1,[84]])");
    hears("tell 11  answer [1,true,42]");
    page(11, 7, "Dashboard", "dash.lua", " call", R"([1,"ask_player",0,[]])");
    hears(R"(tell 11  answer [1,true,[42,"few"]])"); // a script of the player's as well, but it gets no more rights than this one
    expect(game, "scripts", "shared.lua for seven   waits until you drive the car");
    page(11, 7, "Dashboard", "dash.lua", " call", R"([2,"nobody.times",2,[6,7]])");
    hears(R"(tell 11  answer [2,false,"there is no function nobody.times in seven/dash.lua"])");
    page(11, 7, "Dashboard", "", " call", R"([3,"good.times",2,[6,7]])");
    hears(R"(tell 11  answer [3,false,"there is no function good.times in a script that goes with the page"])");
    page(11, 7, "Dashboard", "missing.lua", "", "null");
    check(contentOf("scripts/BlurScriptHook.log").find("BlurCef.json of seven: there is no script missing.lua in the add-on seven, and none in ") != std::string::npos,
          "a script that is missing is in the log");

    expect(game, "reload", "scripts loaded, 1 with errors");
    check(std::string(lastWish()).starts_with("close "), "reload closes the windows of the scripts", lastWish());
    expect(game, "w:send('speed', 1)", "false");
    page(3, 0, "", "", "pressed", "1");
    expect(game, "heard", "nil");
}

void setOnline(bool online)
{
    static unsigned char race[0x500] = {};
    *reinterpret_cast<unsigned char**>(0x011B4550) = race;
    *reinterpret_cast<unsigned char*>(0x011B4528) = online ? 1 : 0;
    race[0x411] = race[0x412] = online ? 1 : 0;
}

/// The scripts in the folder "lua" of a car: they run while the player drives it, and only then.
void tryCarScripts(FakeGame& game, bool hasTree)
{
    // A race with three cars, in which the player sits in the last one, as the game has it in its memory.
    static char object[0xD00] = {}, race[0x40] = {}, owner[0xA20] = {}, cars[0x300] = {}, vehicle[0x2E0] = {};
    const auto put = [](char* place, auto value) { std::memcpy(place, &value, sizeof(value)); };
    put(object + 0xC90, race);
    put(race + 0x30, owner);
    put(owner + 0xA10, cars);
    put(cars + 0x1A0, 3);
    put(cars + 0x2EC, char{2});
    put(cars + 0x2F4, 1);
    put(cars + 0x68 + 2 * 16, vehicle);
    float& speed = *reinterpret_cast<float*>(object + 0xCB0);
    speed = 1;
    const float& gravity = *reinterpret_cast<const float*>(0x01126CC0 + 0x24);
    const auto lastWish = [](const char* plugin) { return std::string(reinterpret_cast<const char*(__cdecl*)()>(GetProcAddress(GetModuleHandleA(plugin), "LastWish"))()); };
    const auto pass = [&](DWORD milliseconds) {
        for (const ULONGLONG end = GetTickCount64() + milliseconds; GetTickCount64() < end;)
            game.frame();
    };
    const auto drive = [&](int car) {
        put(vehicle + 0x2D0, car);
        pass(300);
    };
    *reinterpret_cast<char**>(0x011AA04C) = object;
    put(vehicle + 0x2D0, 7);
    expect(game, "names = 0 for _ in pairs(UIEnums) do names = names + 1 end", "");
    pass(300);
    expect(game, "scripts", "test_dear_imgui_menu.lua   ok");
    check(gravity < -9.7f, "in the menus he drives no car");
    expect(game, "rawset(UIScreen, 'GetCurrentScreen', function() return 'Ingame/Hud.lua' end)", "");

    drive(7);
    expect(game, "scripts", "seven/moon.LUA   ok");
    check(gravity == -3, "a script in the folder lua runs without anybody naming it", std::to_string(gravity));
    check(lastWish("BlurCef.asi") == "open 7 moon.html at 0 0, 0 x 0, shown", "  and opens its window", lastWish("BlurCef.asi"));
    const std::string log = contentOf("scripts/BlurScriptHook.log");
    check(log.find("moon: got through with 0 of 21: ") != std::string::npos, "  it gets nothing that it mustn't have", log.substr(std::min(log.rfind("moon: got"), log.size())));
    check(log.find("moon: may count true") != std::string::npos, "  but may look at the race");
    check(log.find("notes.txt") == std::string::npos, "  and what is no script isn't one");
    if (hasTree)
        expect(game, "scripts", "seven/parts/wheel.lua   starts when something asks for it"); // it is in a folder further down
    expect(game, "Amax.GetNumVehicles() == 99", "false");
    expect(game, "car.open('Door Left')", "true");
    expect(game, "car.is_lit('Arc')", "false");
    expect(game, "car.light('Arc')", "true");
    expect(game, "car.light('arc', true) and car.is_lit('Arc')", "true");
    expect(game, "car.light('Arc')", "false");
    expect(game, "car.light('Moon')", "nil");
    expect(game, "table.concat({ string.format('%d', 5), type(cef.open) })", "5function");
    expect(game, "now = 0 for _ in pairs(UIEnums) do now = now + 1 end return now == names", "true");
    game.press(VK_F3);
    check(lastWish("BlurTriggers.asi") == "Door Left: runs.wav, 1", "it runs with every picture, and hears keys", lastWish("BlurTriggers.asi"));
    game.press(VK_F4);
    check(speed == 0.5f, "it can slow the game down");

    drive(8);
    expect(game, "scripts", "seven/moon.LUA   waits until you drive the car");
    check(gravity < -9.7f && speed == 1, "in another car everything is as it was", std::format("{} {}", gravity, speed));
    check(lastWish("BlurCef.asi") == "show 4 0", "  its window is gone", lastWish("BlurCef.asi"));
    expect(game, "car.close('Door Left')", "true");
    game.press(VK_F3);
    game.press(VK_F4);
    check(lastWish("BlurTriggers.asi") == "Door Left: , 0, 0, usual" && speed == 1, "  and it hears no keys", lastWish("BlurTriggers.asi"));

    if (hasTree) { // Another car whose script uses one of car 7, and that one another of its own add-on.
        drive(9);
        expect(game, "scripts", "seven/parts/wheel.lua for nine   ok");
        expect(game, "scripts", "seven/helpers.lua for nine   ok");
        reinterpret_cast<TriggerFunction>(GetProcAddress(GetModuleHandleA("BlurScriptHook.asi"), "BlurScriptHookTrigger"))(9, "nine.lua", "knob", "", "left", 1, "Knob", &hearComplaint);
        game.frames(3);
        check(lastWish("BlurTriggers.asi") == "Door Left: wheel2.wav, 1", "one add-on uses the script of another one", lastWish("BlurTriggers.asi"));
        drive(8);
    }

    drive(7);
    check(gravity == -3 && lastWish("BlurCef.asi") == "show 4 1", "back in the car it goes on", std::format("{} {}", gravity, lastWish("BlurCef.asi")));
    game.press(VK_F3);
    check(lastWish("BlurTriggers.asi") == "Door Left: runs.wav, 1", "  with all it does", lastWish("BlurTriggers.asi"));
    reinterpret_cast<PageSays>(GetProcAddress(GetModuleHandleA("BlurCef.asi"), "PageSays"))(4, 7, "", "", " shown", "false");
    game.frames(3);
    expect(game, "cef.screen():send('mark', 1)", "true");
    drive(8);
    drive(7);
    check(lastWish("BlurCef.asi") == "tell 11 mark 1", "a window that the player has closed stays closed", lastWish("BlurCef.asi"));
    expect(game, "tune['Vehicle.Gravity'] = -5", "");
    drive(8);
    check(gravity == -5, "what the player himself has changed meanwhile stays", std::to_string(gravity));
    expect(game, "tune.reset('Vehicle.Gravity')", "1");

    // An online session begins while the car's script has slowed the game down, and the player's own had done so before.
    expect(game, "game_speed(0.25)", "0.25");
    drive(7);
    game.press(VK_F4);
    check(gravity == -3 && speed == 0.5f, "the script changes the game again", std::format("{} {}", gravity, speed));
    setOnline(true);
    pass(300);
    check(gravity < -9.7f && speed == 1, "in an online session nothing of it is left", std::format("{} {}", gravity, speed));
    setOnline(false);
    pass(300);
    check(gravity == -3 && speed == 1, "afterwards the car has its script again", std::format("{} {}", gravity, speed));
    expect(game, "reload", "scripts loaded, 1 with errors");
    expect(game, "scripts", "seven/moon.LUA   ok");
    check(gravity == -3, "after reload the scripts of the car run at once", std::to_string(gravity));

    *reinterpret_cast<char**>(0x011AA04C) = nullptr;
    expect(game, "rawset(UIScreen, 'GetCurrentScreen', nil)", "");
    pass(300);
    check(gravity < -9.7f, "after the race everything is as it was", std::to_string(gravity));
    expect(game, "reload", "scripts loaded, 1 with errors");
    expect(game, "reset", "reset");
}

// A keyboard object as the game has it, with a DirectInput device on which W is held down.
bool s_arrowHeld = false; // and the arrow up as well
struct HeldKeyboard {
    void** virtualTable;
};
HRESULT __stdcall heldAcquire(HeldKeyboard*) { return S_OK; }
HRESULT __stdcall heldState(HeldKeyboard*, DWORD size, void* data)
{
    std::memset(data, 0, size);
    static_cast<unsigned char*>(data)[0x11] = 0x80; // W
    static_cast<unsigned char*>(data)[0xC8] = s_arrowHeld ? 0x80 : 0;
    return S_OK;
}

/// How many keys the game's own keyboard code finds pressed.
int keysPressed()
{
    static void* functions[32] = {};
    functions[7] = reinterpret_cast<void*>(&heldAcquire);
    functions[9] = reinterpret_cast<void*>(&heldState);
    static HeldKeyboard device{functions};
    static float values[256] = {};
    static char keyboard[0x500] = {};
    *reinterpret_cast<float**>(keyboard + 0x10) = values;
    *reinterpret_cast<int*>(keyboard + 0x18) = 0x90;
    *reinterpret_cast<void**>(keyboard + 0x444) = &device;
    reinterpret_cast<void(__thiscall*)(void*)>(0x00845360)(keyboard);
    int count = 0;
    for (const float value : values)
        count += value > 0 ? 1 : 0;
    return count;
}

/// The music of a race as it lies in the game's memory (Music.cpp): what the game's thread has of it, and the sound graph with the parts that the
/// plugin looks at.
struct FakeMusic {
    enum Part { Song0, Song1, Song2, Selector, Other, Next, Play, Stop, Count };
    static constexpr DWORD kSong = 0x00E86CF8, kSelector = 0x00E88288, kScript = 0x00E87FD0;
    static constexpr DWORD kOther = 0x00E880F8; // of another kind: the plugin walks past it
    static constexpr std::size_t kValuesOfPart = 0x50;

    /// `hasOrder`: the play script also says which song comes after each: first the third, then the first and the second. Without it the game draws them.
    explicit FakeMusic(bool hasOrder)
    {
        const struct {
            DWORD functions;
            const char* name;
            const char* wave;
        } parts[Count] = {{kSong, "InGameMusic00", "AtomicMoog"}, {kSong, "InGameMusic01", "BLUR_track2"}, {kSong, "InGameMusic02", "MyOwn_song"},
                          {kSelector, "InGameMusicSelectorIndex", ""}, {kOther, "InGameMusicVolume", ""},
                          {kScript, "InGameLicensedMusicNextTrackScript", ""}, {kScript, "InGameLicensedMusicPlayScript", ""},
                          {kScript, "InGameLicensedMusicStopScript", ""}};
        constexpr DWORD kSize = 0x40; // of a part, in here
        m_parts[0] = Count;
        for (DWORD i = 0; i < Count; ++i) {
            m_parts[1 + i] = kSize * i;
            DWORD* const part = m_parts + 1 + Count + kSize / 4 * i;
            part[0] = parts[i].functions;
            part[0x10 / 4] = 12 * i;
            part[0x14 / 4] = static_cast<DWORD>(kValuesOfPart * i);
            m_records[3 * i] = text(parts[i].name);
            m_records[3 * i + 1] = text("InGameMusic");
            m_records[3 * i + 2] = text(parts[i].wave);
        }
        // The orders of the play script: "compare with 0, and if it is that, go to...", and there "play" to a song, and "the number is 1 now".
        DWORD* const code = m_records + 3 * Count;
        const DWORD order[] = {hasOrder ? 2u : 0u, hasOrder ? 0u : 1u, hasOrder ? 1u : 2u};
        const auto number = [](DWORD value) { return std::bit_cast<DWORD>(static_cast<float>(value)); };
        for (DWORD i = 0; i < 3; ++i) {
            const DWORD to = 16 + 8 * i;
            const DWORD compare[] = {0x1317, Selector << 16, number(i), 0x1101, to}, play[] = {0x1000, order[i] << 16, 0, 0x1202},
                        playAndCount[] = {0x1000, order[i] << 16, 0, 0x1004, number((i + 1) % 3), 0x1002, Selector << 16, 0x1202};
            std::ranges::copy(compare, code + 5 * i);
            if (hasOrder)
                std::ranges::copy(playAndCount, code + to);
            else
                std::ranges::copy(play, code + to);
        }
        code[15] = 0x1202;
        m_records[3 * Play + 1] = kCode;
        m_parts[1 + Count + kSize / 4 * Play + 0x18 / 4] = 4 * 3 * Count;
        at(m_kind, 0x00) = address(m_texts);
        at(m_kind, 0x10) = address(m_records);
        at(m_kind, 0x4C) = Count;
        at(m_kind, 0x50) = address(m_parts);
        at(m_graph, 0x48) = address(m_kind);
        at(m_graph, 0x54) = address(m_values);
        constexpr DWORD kPlace = 5, kTables = 0x1C;
        at(m_engine, kTables + 0xA034 + 4 * kPlace) = address(m_graph);
        at(m_engine, kTables + 0x12034) = kPlace + 1;
        m_engine[kTables + 0x12038 + kPlace] = 4;

        m_numbers[0] = 7 << 16 | kPlace;
        at(m_shell, 0x14) = address(m_numbers);
        at(m_shell, 0x1C) = 1;
        m_shells[0] = address(m_shell);
        m_shells[1] = 9;
        m_name[0] = 9 << 16;
        m_name[1] = 3;
        at(m_music, 0x000) = 0x00EF75CC;
        at(m_music, 0x40C) = address(m_shells);
        *reinterpret_cast<WORD*>(m_music + 0x412) = 1;
        at(m_music, 0x820) = address(m_name);
        m_audio[3] = address(m_music);
        *reinterpret_cast<DWORD*>(0x0111D1E8) = address(m_audio);
        *reinterpret_cast<DWORD*>(0x0113FBDC) = address(m_engine);
    }
    FakeMusic(const FakeMusic&) = delete;
    FakeMusic& operator=(const FakeMusic&) = delete;
    ~FakeMusic()
    {
        *reinterpret_cast<DWORD*>(0x0111D1E8) = 0;
        *reinterpret_cast<DWORD*>(0x0113FBDC) = 0;
    }

    float& number(Part part) { return *reinterpret_cast<float*>(m_values + kValuesOfPart * part); }
    void play(int song)
    {
        for (int i = 0; i < 3; ++i)
            at(m_values, kValuesOfPart * i + 0x18) = i == song;
    }
    /// Whether the script has been asked to run since the last time.
    bool runs(Part script) { return std::exchange(m_values[kValuesOfPart * script + 0x48], '\0') != 0; }

private:
    static DWORD address(const void* thing) { return reinterpret_cast<DWORD>(thing); }
    static DWORD& at(char* thing, std::size_t offset) { return *reinterpret_cast<DWORD*>(thing + offset); }
    DWORD text(const std::string& text)
    {
        const std::size_t place = m_textLength;
        std::memcpy(m_texts + place, text.c_str(), text.size() + 1);
        m_textLength += text.size() + 1;
        return static_cast<DWORD>(place);
    }

    char m_texts[1000] = {}, m_kind[0x60] = {}, m_graph[0x60] = {}, m_values[kValuesOfPart * Count] = {}, m_engine[0x13000] = {}, m_shell[0x20] = {}, m_music[0x830] = {};
    std::size_t m_textLength = 0;
    static constexpr DWORD kCode = 40; // words
    DWORD m_records[3 * Count + kCode] = {}, m_parts[1 + Count + 0x10 * Count] = {}, m_numbers[1] = {}, m_shells[2] = {}, m_name[2] = {}, m_audio[4] = {};
};

/// The sound thread: it carries out at once what the game's thread sends.
void __fastcall fireAtOnce(char* engine, void*, DWORD number)
{
    reinterpret_cast<void(__fastcall*)(char*, void*, DWORD)>(0x0054EE10)(engine + 0x1C, nullptr, number);
}

void tryMusic(FakeGame& game)
{
    expect(game, "music.track()", "nil");
    expect(game, "music.skip(1)", "false");
    void* original = nullptr;
    check(MH_CreateHook(reinterpret_cast<void*>(0x00550990), reinterpret_cast<void*>(&fireAtOnce), &original) == MH_OK && MH_EnableHook(reinterpret_cast<void*>(0x00550990)) == MH_OK,
          "there is somebody who plays the part of the sound thread");
    const auto waitFor = [&](FakeMusic& music, FakeMusic::Part script) {
        for (int i = 0; i < 100 && !music.runs(script); ++i) {
            if (i == 99)
                return false;
            Sleep(2);
            game.frame();
        }
        return true;
    };
    {
        const auto music = std::make_unique<FakeMusic>(false);
        expect(game, "music.track()", "nil"); // the race is still loading
        music->play(0);
        expect(game, "local s = music.track() return s.title .. ', ' .. s.artist .. ', ' .. s.track .. ' of ' .. s.count",
               "Atomic Moog (The Qemists Remix), Coldcut, 1 of 3");
        expect(game, "music.skip(1)", "true");
        check(music->runs(FakeMusic::Stop), "first the songs stop");
        game.frames(3);
        check(!music->runs(FakeMusic::Next), "nothing starts as long as one is still heard");
        music->play(-1);
        check(waitFor(*music, FakeMusic::Next), "then the game draws the next one");
        music->play(1);
        expect(game, "local s = music.track() return s.title .. ', ' .. s.artist", "Score 2, Blur");
        expect(game, "music.skip(-1)", "true");
        music->play(-1);
        check(waitFor(*music, FakeMusic::Play) && music->number(FakeMusic::Selector) == 0, "back goes to the one before", std::to_string(music->number(FakeMusic::Selector)));
        music->play(2);
        expect(game, "music.track().title", "My Own song");
    }
    {
        const auto music = std::make_unique<FakeMusic>(true);
        music->play(2);
        music->number(FakeMusic::Selector) = 1; // the one after this
        expect(game, "music.skip(-1)", "true");
        check(music->runs(FakeMusic::Stop), "songs with an order stop, too");
        expect(game, "music.track().title", "Score 2"); // from the first to the last: known at once, though the old one can still be heard
        expect(game, "music.skip(-1)", "true");
        expect(game, "music.track().title", "Atomic Moog");
        check(!music->runs(FakeMusic::Stop) && !music->runs(FakeMusic::Play), "whoever goes on clicking hears nothing yet");
        music->play(-1);
        check(waitFor(*music, FakeMusic::Play) && music->number(FakeMusic::Selector) == 1, "then only the last one starts", std::to_string(music->number(FakeMusic::Selector)));
        music->play(0);
        music->number(FakeMusic::Selector) = 2;
        expect(game, "music.skip(1)", "true");
        check(music->runs(FakeMusic::Stop), "forward it goes in the same order");
        expect(game, "music.track().title", "Score 2");
        music->play(-1);
        check(waitFor(*music, FakeMusic::Play) && music->number(FakeMusic::Selector) == 2, "and the right one starts", std::to_string(music->number(FakeMusic::Selector)));
        music->play(1);
    }
    MH_RemoveHook(reinterpret_cast<void*>(0x00550990));
    expect(game, "music.track()", "nil");
}

/// Whoever chooses online play hears that there is none with plugins. The menu itself is in the game's files, which are not loaded here.
void onlinePlay(FakeGame& game)
{
    std::puts("\nOnline play");
    expect(game, "steps = {} game.UIEnums.GameMode = { Online = 5, SystemLink = 7 } "
                 "game.SetupCustomPopup = function(kind) steps[#steps + 1] = 'box ' .. kind .. ' ' .. game.CustomPopup.Data[kind].message_text_ID end "
                 "game.CustomPopup = { Data = { [game.UIEnums.CustomPopups.NoLanGames] = { next_text_ID = 7 } } } "
                 "game.net_MpEnter = function(mode) steps[#steps + 1] = 'enter ' .. mode end "
                 "game.net_StartServiceConnection = function(online) steps[#steps + 1] = 'connect ' .. tostring(online) end "
                 "game.net_StartStorageDownload = function() steps[#steps + 1] = 'profile' end", "");
    game.frames(2);
    const std::string message = std::to_string(onlinelock::kMessage), show = " local all = table.concat(steps, ', ') steps = {} return all";
    expect(game, "game.net_MpEnter(game.UIEnums.GameMode.SystemLink) game.net_StartServiceConnection(false)" + show, "enter 7, connect false");
    expect(game, "game.net_MpEnter(game.UIEnums.GameMode.Online) game.net_StartServiceConnection(true)" + show, "box 16972 " + message);
    expect(game, "game.net_MpEnter(game.UIEnums.GameMode.Online) game.net_StartStorageDownload()" + show, "box 16972 " + message);
    expect(game, "game.net_StartServiceConnection(true) game.net_StartStorageDownload()" + show, "connect true, profile");
    const auto textOf = reinterpret_cast<const wchar_t*(__thiscall*)(std::uintptr_t, std::uint32_t)>(onlinelock::game::kTextOf);
    constexpr std::uintptr_t kTexts = 0x01160B1C;
    const std::wstring says = textOf(kTexts, onlinelock::kMessage);
    check(says == onlinelock::messageFor({L"winmm.dll"}) && says.find(L"rename winmm.dll to winmm.dll.bak.") != std::wstring::npos, "the box names the file to rename");
    check(onlinelock::messageFor({L"dinput8.dll", L"winmm.dll"}).find(L"rename dinput8.dll to dinput8.dll.bak and winmm.dll to winmm.dll.bak.") != std::wstring::npos, "... all of them");
    expect(game, "for _, name in ipairs({ 'SetupCustomPopup', 'CustomPopup', 'net_MpEnter', 'net_StartServiceConnection', 'net_StartStorageDownload' }) do game[name] = nil end game.UIEnums.GameMode = nil", "");
}

void run(const std::string& pictures, void* ui)
{
    countDevices();
    // The loader loads the plugins when the program next calls one of a few Windows functions.
    check(LoadLibraryW(std::filesystem::absolute("winmm.dll").c_str()) != nullptr, "the ASI loader (winmm.dll) loads");
    GetModuleHandleA("kernel32.dll");
    GetStartupInfoA(std::make_unique<STARTUPINFOA>().get());
    GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "Sleep");
    check(GetModuleHandleA("BlurScriptHook.asi") != nullptr, "the loader loads BlurScriptHook.asi");

    FakeGame game(ui);
    game.frames(5); // the first frames of the menus come without a device
    game.offerDevice(true);
    game.frames(30);
    game.offerDevice(false);
    check(s_devices == 1, "only the game itself makes a Direct3D 9 device", std::to_string(s_devices));
    game.savePicture(pictures + "/1-greeting.bmp");

    std::puts("\nLua and natives");
    expect(game, "1 + 2", "3");
    expect(game, "x = 5", "");
    expect(game, "x * 2", "10");
    expect(game, "_VERSION", "Lua 5.1");
    expect(game, "Amax.GetDebugHudSettings()", "ShowLapTime = false");
    expect(game, "Amax.ShowRevs()", "false");
    expect(game, "Amax.EnableAIControl()", "EnableAIControl( bool ) - incorrect arguments");
    expect(game, "Amax.RepairVehicl(1)", "Did you mean Amax.RepairVehicle?");
    expect(game, "Amax.GetNumVehicles()", "0");
    expect(game, "Amax.GetGameMode()", "crashed (read from address");
    expect(game, "1 + 1", "2");
    expect(game, "SinglePlayer.NewSaveGame()", "changes your save game");
    expect(game, "UIEnums.ScoringType.Shunt", "1");
    expect(game, "this is not lua", "'=' expected near");

    onlinePlay(game);

    std::puts("\nCommands");
    expect(game, "help", "natives [words]");
    expect(game, "help Amax.SpectateVehicle", "Only works while a race is running");
    expect(game, "help Amax.LoadCar", "Amax.LoadCar(amax_id, [bool], [boolean]");
    expect(game, "help Amax.RepairVehicle", "Use: ");
    expect(game, "natives repair", "Amax.RepairVehicle");
    expect(game, "natives rev counter", "0 natives with \"rev counter\", and ");
    expect(game, "find vehicle.gravity", "Vehicle.Gravity = -9.8");
    expect(game, "find drifting", "Vehicle.TransverseGripScale = -1");
    expect(game, "help Vehicle.Gravity", "How hard cars are pulled down");
    expect(game, "enums ScoringType", "Shunt = 1");

    std::puts("\nTuning variables");
    const std::string kept = "scripts/BlurScriptHook/tuning.json";
    expect(game, "tune['Game.SlowDownTimeScale']", "0.25"); // run.ps1 has put it into that file
    check(contentOf("scripts/BlurScriptHook.log").find("tuning.json, line 3: the game has no variable \"Nobody.Knows\"") != std::string::npos, "what the game hasn't got is told");
    expect(game, "tune['Perks.Gift.Any.Type'] = 'Shunt'", "");
    expect(game, "save", "2 variables written to tuning.json");
    check(contentOf(kept).find("    \"Game.SlowDownTimeScale\": 0.25, // 0.1\n    \"Perks.Gift.Any.Type\": \"Shunt\" // ") != std::string::npos, "all that is changed is kept for the next start");
    expect(game, "reset", "2 reset");
    expect(game, "get Vehicle.Gravity", "-20 to 20");
    expect(game, "set Vehicle.Gravity -3.5", "Vehicle.Gravity = -3.5   (changed)");
    check(*reinterpret_cast<float*>(0x01126CC0 + 0x24) == -3.5f, "the game's own memory has the new gravity");
    expect(game, "tune['vehicle.gravity']", "-3.5");
    expect(game, "tune['Vehicle.Gravity'] = -1", "");
    expect(game, "reset Vehicle.Gravity", "1 reset");
    expect(game, "tune['Vehicle.Gravity']", "-9.8");
    expect(game, "tune['Perks.Gift.Any.Type'] = 'Shunt'", "");
    expect(game, "tune['Perks.Gift.Any.Type']", "Shunt");
    expect(game, "tune['Perks.Gift.Any.Type'] = 'Banana'", "can be: Nitrous");
    expect(game, "set Vehicle.Gravity heavy", "is not a number");
    expect(game, "tune['Game.DevMode'] = false", "");
    expect(game, "tune['Game.DevMode']", "false");
    expect(game, "tune['GameSys.FileMonitor.Benchmark.File'] = 'a/b.pak'", "");
    expect(game, "tune['GameSys.FileMonitor.Benchmark.File']", "a/b.pak");
    expect(game, "reset", "3 reset");
    expect(game, "run Perks.Gift.Any.GrantPerk", "It probably needs a running race");
    expect(game, "run RLC.EnableAllVehicles", "takes no notice");
    expect(game, "find rlc.enableall", "does nothing any more");
    expect(game, "run SinglePlayer.UnlockAllCars", "changes your save game");
    expect(game, "tune['Gravity.Nonsense']", "there is no tuning variable");

    std::puts("\nScripts");
    expect(game, "scripts", "good.lua   ok");
    expect(game, "scripts", "broken.lua   ERROR");
    expect(game, "good_counter()", "frames");
    expect(game, "good 1 2 3", "good from good.lua 3");
    expect(game, "command('find', print)", "has its own command");
    expect(game, "wait(50) return 'waited'", "waited");
    expect(game, "while true do end", "needs wait(0) in it");
    expect(game, "2 + 2", "4");
    game.press(VK_F5);
    expect(game, "good_keys()", "1");
    expect(game, "hook('UISystem.GetStringLength', function(original, ...) return 42 end)", "done");
    expect(game, "game.UISystem.GetStringLength('abc')", "42");
    expect(game, "UISystem.GetStringLength('abc')", "42");
    expect(game, "command('temporary', print, 'for a moment')", "done");
    expect(game, "help temporary", "for a moment");
    expect(game, "reload", "scripts loaded, 1 with errors");
    expect(game, "help temporary", "nothing is called");
    for (const std::string call : {"game.UISystem.GetStringLength('abc')", "UISystem.GetStringLength('abc')"}) {
        const std::string unhooked = command(game, call);
        check(unhooked.find("42") == std::string::npos, "reload takes hooks away again: " + call, unhooked);
    }

    std::puts("\nThe scripts that come with the plugin");
    for (const std::string name : {"test_dear_imgui_menu", "hello", "hud", "slow_motion", "watch_screens", "doors"})
        expect(game, "scripts", name + ".lua   ok");
    check(contentOf("scripts/BlurScriptHook.log").find("Type reload() after you changed a script") != std::string::npos, "the console says how to load them again");
    const bool hasTree = GetProcAddress(GetModuleHandleA("BlurAddOns.asi"), "BlurFilesRead") != nullptr;
    if (!hasTree) // that one can't say what it calls its add-ons
        expect(game, "game.addon_cars = function() return { { id = 7, pack = 'seven' }, { id = 9, pack = 'nine.pak' } } end", "");
    expect(game, "menu = use('menu/menu.lua')", ""); // it lies in a folder further down, and so does what it uses
    expect(game, "menu.colour()", "\"red\"");
    expect(game, "menu.notes()", "\"beside the menu\"");
    expect(game, "menu.page()", "done");
    const auto openedPage = reinterpret_cast<const char*(__cdecl*)()>(GetProcAddress(GetModuleHandleA("BlurCef.asi"), "LastWish"))();
    check(std::string(openedPage) == "open 0 menu/menu.html?big at 0 0, 0 x 0, shown", "  and its page", openedPage);
    expect(game, "reload", "scripts loaded, 1 with errors");
    tryCar(game);
    tryPages(game);
    tryCarScripts(game, hasTree);
    if (!hasTree) {
        expect(game, "use('hood pack/hood.lua')", "you need the plugin BlurAddOns, 0.17 or newer");
        return;
    }
    trySharedFiles(game);
    expect(game, "hello Anna", "Hello Anna!");
    game.press(VK_RIGHT);
    s_arrowHeld = true;
    check(keysPressed() == 2, "the arrows belong to the game while the menu is closed");
    game.press(VK_F7);
    check(keysPressed() == 1, "the arrows belong to the menu while it is open");
    for (int i = 0; i < 6; ++i)
        game.press(VK_DOWN);
    game.press(VK_LEFT);
    expect(game, "speed", "speed 0.75");
    game.press(VK_NUMPAD2);
    game.press(VK_NUMPAD6);
    expect(game, "tune['Vehicle.Gravity']", "-5");
    for (int i = 0; i < 3; ++i)
        game.press(VK_DOWN);
    game.press(VK_RETURN);
    expect(game, "tune['Camera2.CameraChoice']", "FlyCamera");
    for (int i = 0; i < 10; ++i)
        game.press(VK_UP);
    game.press(VK_RETURN); // "give me a power-up": there is no race
    expect(game, "scripts", "test_dear_imgui_menu.lua   ok");
    // Now it looks to scripts as if there was one.
    expect(game, "for name, results in pairs({ GetNumVehicles = { 20 }, IsGamePaused = { false }, SP_IsStreetRace = { true }, "
                 "SP_StreetRaceState = { 'lights', 3 }, GetRevs01 = { 0.95 } }) do rawset(Amax, name, function() return unpack(results) end) end", "");
    game.frames(5);
    game.savePicture(pictures + "/6-test_dear_imgui_menu.bmp");
    expect(game, "scripts", "hud.lua   ok");
    game.press(VK_F7);
    check(keysPressed() == 2, "and to the game again after closing it");
    s_arrowHeld = false;
    expect(game, "reset", "2 reset");

    std::puts("\nThe recipes and examples of the reference");
    expect(game, "for name, results in pairs({ GetPlayerVehicleIndex = { 0 }, SpectateVehicle = {}, StartPhotoCam = {}, EndPhotoCam = {}, "
                 "GetLevelData = { { Laps = 3 } } }) do rawset(Amax, name, function() return unpack(results) end) end "
                 "rawset(UISystem, 'PlaySound', function() end) rawset(UIScreen, 'GetCurrentScreen', function() return 'Ingame/Hud.lua' end)", "");
    expect(game, "game.UIEnums.SoundEffect = { RankUp = 1 }", ""); // comes from the game's files, which are not loaded here
    for (const std::string file : {"examples/recipes.lua", "examples/script_helpers.lua"})
        tryExamples(game, file);
    expect(game, "rawset(UIScreen, 'GetCurrentScreen', nil) rawset(UISystem, 'PlaySound', nil)", "");

    std::puts("\nGame speed and cameras");
    static char gameObject[0xD00] = {};
    float& speed = *reinterpret_cast<float*>(gameObject + 0xCB0);
    const int& camera = *reinterpret_cast<const int*>(0x0111B318);
    speed = 1.0f;
    *reinterpret_cast<char**>(0x011AA04C) = gameObject;
    expect(game, "game_speed()", "1");
    expect(game, "game_speed(0.25)", "0.25");
    check(speed == 0.25f && *reinterpret_cast<float*>(0x010C4470) == 0.25f, "the game's own function took the speed");
    speed = 1.0f;
    game.frames(2);
    check(speed == 0.25f, "slow motion comes back after the game's own");
    expect(game, "speed 0.5", "speed 0.5");
    expect(game, "reset", "0 reset");
    check(speed == 1.0f, "reset also brings the speed back");
    expect(game, "tune['Camera2.CameraChoice'] = 'FlyCamera'", "");
    game.frames(2);
    check(camera == 806, "the camera switch has the fly camera", std::to_string(camera));
    expect(game, "reset", "1 reset");
    game.frames(2);
    check(camera == 1, "and the normal one again", std::to_string(camera));
    expect(game, "in_race()", "false");
    expect(game, "#addon_cars()", "0");
    expect(game, "speed fast", "like this");
    *reinterpret_cast<char**>(0x011AA04C) = nullptr;

    std::puts("\nMusic");
    tryMusic(game);

    std::puts("\nWindow, keyboard and mouse");
    check(keysPressed() == 1, "the game sees a pressed key while the console is closed");
    s_arrowHeld = true;
    const int both = keysPressed();
    expect(game, "grab_keys({ 'UP', 'ENTER' })", "done");
    check(both == 2 && keysPressed() == 1, "a key that a script grabbed is hidden from the game", std::format("{} and {}", both, keysPressed()));
    expect(game, "grab_keys()", "done");
    check(keysPressed() == 2, "and given back");
    s_arrowHeld = false;
    const int before = game.keysSeen();
    game.press(VK_F8);
    check(game.keysSeen() == before, "the game doesn't see the console key");
    check(keysPressed() == 0, "the game sees no pressed keys while the console is open");
    game.type("natives vehicle");
    game.press(VK_RETURN);
    game.type("help Amax.LoadCar");
    game.press(VK_RETURN);
    game.type("Amax.GetDebugHudSettings()");
    game.press(VK_RETURN);
    game.type("Amax.RepairVeh");
    check(game.keysSeen() == before, "the game doesn't see what is typed into the console");
    game.frames(5);
    game.savePicture(pictures + "/2-console.bmp");
    game.resize();
    game.frames(5);
    game.click(188, 141);
    game.click(300, 173);
    game.type("spectate");
    game.click(200, 212);
    game.savePicture(pictures + "/3-natives.bmp");
    game.click(254, 141);
    game.click(300, 173);
    game.type("vehicle gravity");
    game.savePicture(pictures + "/4-tuning.bmp");
    game.click(320, 141);
    game.savePicture(pictures + "/5-scripts.bmp");
    game.press(VK_F8);
    check(keysPressed() == 1, "keys reach the game again after closing it");
    game.frames(3);
    game.savePicture(pictures + "/7-closed.bmp");

    LARGE_INTEGER start, end, frequency;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&start);
    constexpr int kFrames = 2000;
    for (int i = 0; i < kFrames; ++i)
        rig::runUiFrame(game.ui());
    QueryPerformanceCounter(&end);
    const double cost = static_cast<double>(end.QuadPart - start.QuadPart) * 1e6 / static_cast<double>(frequency.QuadPart) / kFrames;
    check(cost < 150, std::format("the plugin costs little: {:.1f} millionths of a second per frame", cost));

    std::puts("\nLoading screens and online play");
    std::atomic<bool> finished = false;
    std::thread loading([&] { // the game's loading screen runs the same scripts on its own thread
        for (int i = 0; i < 20; ++i)
            rig::runUiFrame(game.ui());
        finished = true;
    });
    loading.join();
    check(finished, "frames on the loading screen's thread do no harm");
    expect(game, "set Vehicle.Gravity -2", "-2");
    setOnline(true);
    game.frames(3);
    check(*reinterpret_cast<float*>(0x01126CC0 + 0x24) < -9.7f, "going online gives the game its own gravity back");
    expect(game, "1 + 1", "off while an online session is running");
    reinterpret_cast<TriggerFunction>(GetProcAddress(GetModuleHandleA("BlurScriptHook.asi"), "BlurScriptHookTrigger"))(1, "doors.lua", "door", "", "left", 1, "Left door", &hearComplaint);
    game.frames(3);
    check(s_complaint.find("scripts pause in an online session") != std::string::npos, "  and whoever clicks something in the car hears why nothing happens", s_complaint);
    setOnline(false);
    game.frames(3);
    expect(game, "1 + 1", "2");

    // BLUR_RIG_STAY=60 keeps it open for a minute, to try things by hand with tools/blur.ps1.
    if (const char* seconds = std::getenv("BLUR_RIG_STAY")) {
        std::puts("\nstaying open");
        for (const ULONGLONG last = GetTickCount64() + std::strtoul(seconds, nullptr, 10) * 1000ull; GetTickCount64() < last;)
            game.frame();
    }
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 4) {
        std::puts("blur_rig <Blur.exe> <tuning_initialisers.txt> <folder for pictures>");
        return 2;
    }
    try {
        if (int exitCode = 0; rig::ranInFreshProcess(exitCode))
            return exitCode;
        std::setvbuf(stdout, nullptr, _IONBF, 0);
        rig::mapBlur(argv[1]);
        welcomeOtherMods();
        rig::resolveImports();
        rig::runInitialisers(argv[2]);
        run(argv[3], rig::createGameUi());
        std::printf("\n%s: %d failed\n", g_failures == 0 ? "PASSED" : "FAILED", g_failures);
        TerminateProcess(GetCurrentProcess(), g_failures == 0 ? 0 : 1); // the game's code has no orderly end here
    } catch (const std::exception& error) {
        std::printf("error: %s\n", error.what());
    }
    return 1;
}
