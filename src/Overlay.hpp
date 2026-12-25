#pragma once
// Draws on top of the game and takes the keyboard and mouse while the console is open.

#include "ConsoleWindow.hpp"
#include "Display.hpp"
#include "ScriptHost.hpp"

#include <windows.h>

#include <d3d9.h>

#include <atomic>
#include <mutex>

struct ImFont;

namespace bsh {

class Overlay {
public:
    Overlay(ScriptHost& host, const NativeList& natives, Display& display);
    ~Overlay();

    /// Keeps what is typed into the console from the game.
    void hookKeyboard();

    /// Called once per frame: steps into the drawing as soon as the game has a Direct3D 9 device. The game's window is
    /// found when it shows the next picture.
    void hookDrawing();

    bool isOpen() const { return console_.isOpen(); }

private:
    static HRESULT WINAPI presentHook(IDirect3DDevice9*, const RECT*, const RECT*, HWND, const RGNDATA*);
    static HRESULT WINAPI presentChainHook(IDirect3DSwapChain9*, const RECT*, const RECT*, HWND, const RGNDATA*, DWORD);
    static HRESULT WINAPI resetHook(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
    static LRESULT CALLBACK windowHook(HWND, UINT, WPARAM, LPARAM);
    static void __fastcall keyboardHook(char* keyboard, void*);

    void onPresent(IDirect3DDevice9* device);
    void attach(IDirect3DDevice9* device);
    void draw(IDirect3DDevice9* device);
    void drawNotices();
    void drawDrawings();
    bool handleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

    ScriptHost& host_;
    Display& display_;
    ConsoleWindow console_;

    std::recursive_mutex mutex_; // the picture and the window's messages can be on two threads
    IDirect3DDevice9* device_ = nullptr;
    HWND window_ = nullptr;
    WNDPROC windowProcedure_ = nullptr;
    float scale_ = 1.0f;
    ImFont* bigFont_ = nullptr; ///< for large texts of scripts
    bool presenting_ = false;
    std::atomic<bool> drawingHooked_ = false;
    std::atomic<int> framesWithoutDevice_ = 0;
};

} // namespace bsh
