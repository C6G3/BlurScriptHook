#pragma once
// Puts a function of the plugin in the place of one of the game's.

#include <windows.h>

#include <MinHook.h>

#include <cstdint>
#include <string>

namespace bsh {

/// Several plugins step into the same functions, from different threads: into those that show the picture, as soon as there is a
/// Direct3D device. Each one stops all other threads for that moment and copies the beginning of the function. Two at the same time could
/// stop each other, or copy something half written. So those that know this mutex take turns.
class OwnTurn {
public:
    OwnTurn() : m_mutex(CreateMutexW(nullptr, FALSE, (L"Local\\Stepping into Blur " + std::to_wstring(GetCurrentProcessId())).c_str()))
    {
        constexpr DWORD kPatience = 5000; // milliseconds; then it goes on without
        if (m_mutex != nullptr)
            WaitForSingleObject(m_mutex, kPatience);
    }
    OwnTurn(const OwnTurn&) = delete;
    OwnTurn& operator=(const OwnTurn&) = delete;
    ~OwnTurn()
    {
        if (m_mutex != nullptr) {
            ReleaseMutex(m_mutex);
            CloseHandle(m_mutex);
        }
    }

private:
    const HANDLE m_mutex;
};

/// `original` then is what does the game's own work. The game's functions belong to C++ objects ("this" is in ECX);
/// __fastcall with an unused second argument is how a plain function takes their place.
template <class Function>
bool hook(std::uintptr_t address, Function* detour, Function*& original)
{
    const OwnTurn turn;
    void* target = reinterpret_cast<void*>(address);
    return MH_CreateHook(target, reinterpret_cast<void*>(detour), reinterpret_cast<void**>(&original)) == MH_OK && MH_EnableHook(target) == MH_OK;
}

} // namespace bsh
