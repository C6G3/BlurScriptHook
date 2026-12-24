#include "Overlay.hpp"

#include "Keys.hpp"
#include "Log.hpp"
#include "game/Addresses.hpp"
#include "version.h"

#include <MinHook.h>
#include <imgui.h>
#include <imgui_impl_dx9.h>
#include <imgui_impl_win32.h>

#include <algorithm>
#include <cfloat>
#include <cstring>
#include <format>
#include <iterator>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace bsh {
namespace {

Overlay* g_overlay = nullptr;
constexpr float kBigFont = 2.6f; // times the normal size

HRESULT(WINAPI* g_present)(IDirect3DDevice9*, const RECT*, const RECT*, HWND, const RGNDATA*) = nullptr;
HRESULT(WINAPI* g_presentChain)(IDirect3DSwapChain9*, const RECT*, const RECT*, HWND, const RGNDATA*, DWORD) = nullptr;
HRESULT(WINAPI* g_reset)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*) = nullptr;
void(__fastcall* g_pollKeyboard)(char*, void*) = nullptr;

/// Holds a COM object and gives it back at the end.
template <class T>
class Com {
public:
    Com() = default;
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
    ~Com()
    {
        if (object_ != nullptr)
            object_->Release();
    }
    T* get() const { return object_; }
    T* operator->() const { return object_; }
    T** put() { return &object_; }
    explicit operator bool() const { return object_ != nullptr; }

private:
    T* object_ = nullptr;
};

/// The place of a function in the table every COM object starts with.
void* virtualFunction(void* object, int index) { return (*static_cast<void***>(object))[index]; }

struct Direct3DFunctions {
    void* present = nullptr;
    void* presentChain = nullptr;
    void* reset = nullptr;
};

/// All Direct3D 9 devices share their code. A device that draws nothing tells us where it is.
Direct3DFunctions findDirect3D()
{
    Direct3DFunctions found;
    const HMODULE library = GetModuleHandleW(L"d3d9.dll") != nullptr ? GetModuleHandleW(L"d3d9.dll") : LoadLibraryW(L"d3d9.dll");
    const auto create = library != nullptr ? reinterpret_cast<decltype(&Direct3DCreate9)>(GetProcAddress(library, "Direct3DCreate9")) : nullptr;
    if (create == nullptr)
        return found;
    const HWND window = CreateWindowExW(0, L"STATIC", L"BlurScriptHook", WS_POPUP, 0, 0, 8, 8, nullptr, nullptr, nullptr, nullptr);
    {
        Com<IDirect3D9> direct3D;
        *direct3D.put() = create(D3D_SDK_VERSION);
        D3DPRESENT_PARAMETERS parameters{};
        parameters.Windowed = TRUE;
        parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
        parameters.hDeviceWindow = window;
        Com<IDirect3DDevice9> device;
        for (const D3DDEVTYPE type : {D3DDEVTYPE_NULLREF, D3DDEVTYPE_HAL})
            if (direct3D && !device)
                direct3D->CreateDevice(D3DADAPTER_DEFAULT, type, window,
                                       D3DCREATE_SOFTWARE_VERTEXPROCESSING | D3DCREATE_DISABLE_DRIVER_MANAGEMENT, &parameters, device.put());
        if (device) {
            found.reset = virtualFunction(device.get(), 16);
            found.present = virtualFunction(device.get(), 17);
            Com<IDirect3DSwapChain9> chain;
            if (SUCCEEDED(device->GetSwapChain(0, chain.put())))
                found.presentChain = virtualFunction(chain.get(), 3);
        }
    }
    DestroyWindow(window);
    return found;
}

template <class Function>
bool hook(void* target, Function* detour, Function*& original)
{
    return target != nullptr && MH_CreateHook(target, reinterpret_cast<void*>(detour), reinterpret_cast<void**>(&original)) == MH_OK &&
           MH_EnableHook(target) == MH_OK;
}

// A keyboard on which no key is pressed. The game polls it instead of the real one while the
// console is open; it only ever uses these two functions of IDirectInputDevice8.
struct IdleKeyboard {
    void** virtualTable;
};
HRESULT __stdcall idleAcquire(IdleKeyboard*) { return S_OK; }
HRESULT __stdcall idleState(IdleKeyboard*, DWORD size, void* data)
{
    std::memset(data, 0, size);
    return S_OK;
}
IdleKeyboard& idleKeyboard()
{
    static void* functions[32] = {};
    functions[7] = reinterpret_cast<void*>(&idleAcquire);
    functions[9] = reinterpret_cast<void*>(&idleState);
    static IdleKeyboard keyboard{functions};
    return keyboard;
}

// The real keyboard without the keys that scripts have grabbed.
struct FilteredKeyboard {
    void** virtualTable;
    void* real;
    const GrabbedKeys* grabbed;
};
HRESULT __stdcall filteredAcquire(FilteredKeyboard* self)
{
    return reinterpret_cast<HRESULT(__stdcall*)(void*)>(virtualFunction(self->real, 7))(self->real);
}
HRESULT __stdcall filteredState(FilteredKeyboard* self, DWORD size, void* data)
{
    const HRESULT result = reinterpret_cast<HRESULT(__stdcall*)(void*, DWORD, void*)>(virtualFunction(self->real, 9))(self->real, size, data);
    if (SUCCEEDED(result))
        self->grabbed->release(static_cast<unsigned char*>(data), size);
    return result;
}
FilteredKeyboard filteredKeyboard(void* real, const GrabbedKeys& grabbed)
{
    static void* functions[32] = {};
    functions[7] = reinterpret_cast<void*>(&filteredAcquire);
    functions[9] = reinterpret_cast<void*>(&filteredState);
    return {functions, real, &grabbed};
}

bool isInput(UINT message)
{
    return (message >= WM_KEYFIRST && message <= WM_KEYLAST) || (message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) || message == WM_INPUT;
}

} // namespace

Overlay::Overlay(ScriptHost& host, const NativeList& natives, Display& display)
    : host_(host), display_(display), console_(host, natives)
{
    g_overlay = this;
}

Overlay::~Overlay() { g_overlay = nullptr; }

bool Overlay::install()
{
    const Direct3DFunctions functions = findDirect3D();
    const bool drawing = hook(functions.present, &presentHook, g_present) && hook(functions.reset, &resetHook, g_reset);
    if (functions.presentChain != nullptr)
        hook(functions.presentChain, &presentChainHook, g_presentChain);
    if (!drawing)
        failure("Direct3D 9 could not be hooked: no console on the screen.");
    if (!hook(reinterpret_cast<void*>(blur::address::kPollKeyboard), &keyboardHook, g_pollKeyboard))
        warning("The keyboard could not be hooked: what you type into the console also reaches the game.");
    return drawing;
}

HRESULT WINAPI Overlay::presentHook(IDirect3DDevice9* device, const RECT* source, const RECT* target, HWND window, const RGNDATA* dirty)
{
    if (g_overlay != nullptr)
        g_overlay->onPresent(device);
    return g_present(device, source, target, window, dirty);
}

HRESULT WINAPI Overlay::presentChainHook(IDirect3DSwapChain9* chain, const RECT* source, const RECT* target, HWND window, const RGNDATA* dirty, DWORD flags)
{
    Com<IDirect3DDevice9> device;
    if (g_overlay != nullptr && SUCCEEDED(chain->GetDevice(device.put())))
        g_overlay->onPresent(device.get());
    return g_presentChain(chain, source, target, window, dirty, flags);
}

HRESULT WINAPI Overlay::resetHook(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS* parameters)
{
    if (g_overlay != nullptr) {
        // Everything drawn with has to go before the screen size can change; it comes back by itself.
        const std::scoped_lock lock(g_overlay->mutex_);
        if (g_overlay->device_ == device)
            ImGui_ImplDX9_InvalidateDeviceObjects();
    }
    return g_reset(device, parameters);
}

void __fastcall Overlay::keyboardHook(char* keyboard, void* unused)
{
    void*& device = *reinterpret_cast<void**>(keyboard + blur::address::kKeyboardDeviceOffset);
    const bool filtered = g_overlay != nullptr && g_overlay->host_.grabbedKeys().any() && !isOnlineSession();
    if (g_overlay == nullptr || device == nullptr || (!g_overlay->isOpen() && !filtered)) {
        g_pollKeyboard(keyboard, unused);
        return;
    }
    void* const real = device;
    FilteredKeyboard rest = filteredKeyboard(real, g_overlay->host_.grabbedKeys());
    device = g_overlay->isOpen() ? static_cast<void*>(&idleKeyboard()) : &rest;
    g_pollKeyboard(keyboard, unused);
    device = real;
}

LRESULT CALLBACK Overlay::windowHook(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (g_overlay == nullptr)
        return DefWindowProcA(window, message, wParam, lParam);
    if (g_overlay->handleMessage(window, message, wParam, lParam))
        return message == WM_INPUT ? DefWindowProcA(window, message, wParam, lParam) : 0;
    return CallWindowProcA(g_overlay->windowProcedure_, window, message, wParam, lParam);
}

/// True when the game must not see the message.
bool Overlay::handleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    const std::scoped_lock lock(mutex_);
    const bool isKey = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
    const bool isRepeat = (lParam & (1 << 30)) != 0;
    if (isKey && static_cast<int>(wParam) == host_.settings().consoleKey) {
        if (!isRepeat)
            console_.toggle();
        return true;
    }
    if (!console_.isOpen()) {
        if (isKey && !isRepeat)
            host_.keyPressed(static_cast<int>(wParam));
        return false;
    }
    if (message == WM_SYSKEYDOWN && wParam == VK_F4) // Alt+F4 always closes the game
        return false;
    ImGui_ImplWin32_WndProcHandler(window, message, wParam, lParam);
    return isInput(message);
}

void Overlay::attach(IDirect3DDevice9* device)
{
    D3DDEVICE_CREATION_PARAMETERS creation{};
    device->GetCreationParameters(&creation);
    HWND window = creation.hFocusWindow;
    Com<IDirect3DSwapChain9> chain;
    D3DPRESENT_PARAMETERS parameters{};
    if (SUCCEEDED(device->GetSwapChain(0, chain.put())) && SUCCEEDED(chain->GetPresentParameters(&parameters)) && parameters.hDeviceWindow != nullptr)
        window = parameters.hDeviceWindow;
    if (window == nullptr)
        return;

    if (device_ != nullptr) { // the game made itself a new device
        ImGui_ImplDX9_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
    }
    device_ = device;
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr; // no imgui.ini in the game's folder
    io.LogFilename = nullptr;

    // Letters that can be read on any screen: 17 pixels at 1080 lines, more on bigger ones.
    const float lines = static_cast<float>(parameters.BackBufferHeight != 0 ? parameters.BackBufferHeight : 1080);
    const float fontSize = host_.settings().fontSize > 0 ? host_.settings().fontSize : std::clamp(lines / 1080.0f * 17.0f, 14.0f, 40.0f);
    scale_ = fontSize / 17.0f;
    char fontFile[MAX_PATH] = "";
    GetWindowsDirectoryA(fontFile, MAX_PATH);
    std::strcat(fontFile, "\\Fonts\\consola.ttf");
    if (GetFileAttributesA(fontFile) == INVALID_FILE_ATTRIBUTES || io.Fonts->AddFontFromFileTTF(fontFile, fontSize) == nullptr)
        bigFont_ = io.Fonts->AddFontDefault();
    else
        bigFont_ = io.Fonts->AddFontFromFileTTF(fontFile, fontSize * kBigFont);
    ConsoleWindow::applyStyle(scale_);

    ImGui_ImplWin32_Init(window);
    ImGui_ImplDX9_Init(device);

    if (window != window_) {
        window_ = window;
        windowProcedure_ = reinterpret_cast<WNDPROC>(SetWindowLongPtrA(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&windowHook)));
        host_.setMainThread(GetWindowThreadProcessId(window, nullptr));
        info("Drawing on the game's window, {} x {}. {} opens the console.", parameters.BackBufferWidth, parameters.BackBufferHeight,
             keyName(host_.settings().consoleKey));
        if (host_.settings().greeting)
            display_.notify(std::format("BlurScriptHook {}  -  {} opens the console", BSH_VERSION, keyName(host_.settings().consoleKey)), 9);
    }
}

void Overlay::onPresent(IDirect3DDevice9* device)
{
    const std::scoped_lock lock(mutex_);
    if (presenting_)
        return;
    presenting_ = true;
    try {
        if (device != device_)
            attach(device);
        if (device == device_)
            draw(device);
    } catch (const std::exception& error) {
        failure("The console can't be drawn: {}", error.what());
        device_ = device; // don't try the same thing again every frame
    }
    presenting_ = false;
}

void Overlay::draw(IDirect3DDevice9* device)
{
    if (!console_.isOpen() && display_.notices().empty() && display_.drawings().empty())
        return;
    if (device->TestCooperativeLevel() != D3D_OK)
        return;

    ImGui::GetIO().MouseDrawCursor = console_.isOpen();
    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    drawDrawings();
    drawNotices();
    console_.draw(scale_);
    ImGui::Render();

    // Draw on the finished picture, whatever the game was drawing on last, and put all back.
    Com<IDirect3DSurface9> picture;
    Com<IDirect3DSurface9> oldTarget;
    Com<IDirect3DSurface9> oldDepth;
    if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, picture.put())))
        return;
    D3DVIEWPORT9 viewport{};
    DWORD gamma = FALSE;
    device->GetViewport(&viewport);
    device->GetRenderState(D3DRS_SRGBWRITEENABLE, &gamma);
    device->GetRenderTarget(0, oldTarget.put());
    device->GetDepthStencilSurface(oldDepth.put());
    device->SetRenderTarget(0, picture.get());
    device->SetDepthStencilSurface(nullptr);
    device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    const bool ownScene = SUCCEEDED(device->BeginScene());
    ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
    if (ownScene)
        device->EndScene();
    device->SetRenderState(D3DRS_SRGBWRITEENABLE, gamma);
    device->SetRenderTarget(0, oldTarget.get());
    device->SetDepthStencilSurface(oldDepth.get());
    device->SetViewport(&viewport);
}

void Overlay::drawDrawings()
{
    ImDrawList* list = ImGui::GetBackgroundDrawList();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    for (const Drawing& drawing : display_.drawings()) {
        ImVec2 place(drawing.x * screen.x, drawing.y * screen.y);
        if (drawing.width > 0) {
            list->AddRectFilled(place, ImVec2(place.x + drawing.width * screen.x, place.y + drawing.height * screen.y), drawing.colour);
            continue;
        }
        ImFont* font = drawing.size > kBigFont / 2 ? bigFont_ : ImGui::GetFont();
        const float size = ImGui::GetFontSize() * drawing.size;
        const char* text = drawing.text.c_str();
        if (drawing.align > 0)
            place.x -= drawing.align * font->CalcTextSizeA(size, FLT_MAX, 0.0f, text).x;
        const float shadow = std::max(1.0f, size / 14.0f);
        list->AddText(font, size, ImVec2(place.x + shadow, place.y + shadow), 0xC0000000u, text);
        list->AddText(font, size, place, drawing.colour, text);
    }
}

void Overlay::drawNotices()
{
    float y = 24.0f * scale_;
    const auto now = std::chrono::steady_clock::now();
    int number = 0;
    for (const Notice& notice : display_.notices()) {
        const float left = std::chrono::duration<float>(notice.until - now).count();
        ImGui::SetNextWindowPos(ImVec2(24.0f * scale_, y));
        ImGui::SetNextWindowBgAlpha(0.82f);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::clamp(left * 2.0f, 0.05f, 1.0f)); // fades out
        ImGui::Begin(std::format("##notice{}", number++).c_str(), nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                         ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextUnformatted(notice.text.c_str());
        y += ImGui::GetWindowHeight() + 6.0f * scale_;
        ImGui::End();
        ImGui::PopStyleVar();
    }
}

} // namespace bsh
