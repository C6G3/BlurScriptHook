// Plays the part of two other plugins for blur_rig. BlurTriggers.asi has a car with a left door, and that's all it has;
// BlurAddOns.asi knows car 7, which brings a script along.

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace {

char g_said[200] = "";
float g_position = 0;

/// 1: the car has it, 0: it hasn't, -1: there is no such part.
int answerFor(const char* part) { return std::strcmp(part, "Door Left") == 0 ? 1 : std::strcmp(part, "Sunroof") == 0 ? -1 : 0; }

constexpr std::string_view kScript = R"(
local allowed = game == nil and hook == nil and loadstring == nil and dofile == nil and getfenv == nil and string.dump == nil
function knob(part, event, amount, trigger)
    if allowed and Amax.GetNumVehicles() == 0 then
        car.sound(trigger .. event .. amount .. ".wav", "Door Left")
    end
end
)";

} // namespace

extern "C" __declspec(dllexport) int __cdecl BlurTriggersMove(const char* part, const char* action, float amount, float seconds, const char* sound)
{
    std::snprintf(g_said, sizeof(g_said), "%s: %s, %g, %g, %s", part, action, amount, seconds, sound != nullptr ? sound : "usual");
    if (answerFor(part) == 1)
        g_position = amount;
    return answerFor(part);
}

extern "C" __declspec(dllexport) int __cdecl BlurTriggersUse(const char* part, int isWheel, float notches)
{
    std::snprintf(g_said, sizeof(g_said), "%s: %s %g", part, isWheel != 0 ? "wheel" : "click", notches);
    return answerFor(part);
}

extern "C" __declspec(dllexport) int __cdecl BlurTriggersPosition(const char* part, float* amount, float* aim)
{
    *amount = *aim = g_position;
    return answerFor(part);
}

extern "C" __declspec(dllexport) int __cdecl BlurTriggersSound(const char* sound, const char* part, float volume)
{
    std::snprintf(g_said, sizeof(g_said), "%s: %s, %g", part, sound, volume);
    return answerFor(part);
}

/// The last thing a script wanted.
extern "C" __declspec(dllexport) const char* __cdecl LastWish() { return g_said; }

extern "C" __declspec(dllexport) int __cdecl BlurAddOnsRead(int car, const char* file, char* buffer, int room)
{
    constexpr std::string_view kProgram = "\x1BLua not a text";
    const std::string_view content = std::strcmp(file, "knob.lua") == 0 ? kScript : std::strcmp(file, "program.lua") == 0 ? kProgram : std::string_view();
    if (car != 7 || content.empty())
        return -1;
    if (buffer != nullptr)
        std::copy_n(content.data(), std::min<std::size_t>(content.size(), static_cast<std::size_t>(room)), buffer);
    return static_cast<int>(content.size());
}
