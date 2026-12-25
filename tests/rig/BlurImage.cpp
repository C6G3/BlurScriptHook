#include "BlurImage.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <format>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace rig {
namespace {

template <class T>
T* at(std::uintptr_t rva)
{
    return reinterpret_cast<T*>(kImageBase + rva);
}

const IMAGE_NT_HEADERS32& headers()
{
    const auto* dos = at<const IMAGE_DOS_HEADER>(0);
    return *at<const IMAGE_NT_HEADERS32>(static_cast<std::uintptr_t>(dos->e_lfanew));
}

[[noreturn]] void __cdecl missingImport()
{
    std::fputs("rig: the game called a Windows function that the rig does not provide\n", stderr);
    std::fflush(stderr);
    TerminateProcess(GetCurrentProcess(), 90);
    std::abort();
}

std::string describeAddress(const void* address)
{
    const auto value = reinterpret_cast<std::uintptr_t>(address);
    if (value >= kImageBase && value < kImageBase + kImageSize)
        return std::format("Blur.exe 0x{:08X}", value);
    HMODULE module = nullptr;
    char name[MAX_PATH] = "unknown memory";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<const char*>(address), &module))
        GetModuleFileNameA(module, name, MAX_PATH);
    return std::format("{} + 0x{:X}", std::filesystem::path(name).filename().string(),
                       value - reinterpret_cast<std::uintptr_t>(module));
}

LONG CALLBACK onException(EXCEPTION_POINTERS* info)
{
    const EXCEPTION_RECORD& record = *info->ExceptionRecord;
    if (record.ExceptionCode != EXCEPTION_ACCESS_VIOLATION && record.ExceptionCode != 0xC0000374 &&
        record.ExceptionCode != EXCEPTION_ILLEGAL_INSTRUCTION && record.ExceptionCode != EXCEPTION_PRIV_INSTRUCTION)
        return EXCEPTION_CONTINUE_SEARCH;
    std::printf("exception 0x%08lX at %s", record.ExceptionCode, describeAddress(record.ExceptionAddress).c_str());
    if (record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION)
        std::printf(" (%s 0x%08lX)", record.ExceptionInformation[0] == 1 ? "writing" : "reading",
                    static_cast<unsigned long>(record.ExceptionInformation[1]));
    std::puts("");
    const auto* stack = reinterpret_cast<const DWORD*>(info->ContextRecord->Esp);
    int shown = 0;
    for (int i = 0; i < 600 && shown < 14; ++i) {
        if (IsBadReadPtr(stack + i, 4))
            break;
        if (stack[i] >= 0x00401000 && stack[i] < 0x00E52000) {
            std::printf("   on the stack: Blur.exe 0x%08lX\n", stack[i]);
            ++shown;
        }
    }
    std::fflush(stdout);
    return EXCEPTION_CONTINUE_SEARCH;
}

bool runs(void(__cdecl* function)())
{
    __try {
        function();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

constexpr wchar_t kMarker[] = L"BLUR_RIG_CHILD";

} // namespace

void reportCrashes()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    AddVectoredExceptionHandler(1, onException);
}

bool ranInFreshProcess(int& exitCode)
{
    if (GetEnvironmentVariableW(kMarker, nullptr, 0) != 0)
        return false;
    SetEnvironmentVariableW(kMarker, L"1");
    std::wstring commandLine = GetCommandLineW();
    STARTUPINFOW startup{.cb = sizeof(startup)};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, commandLine.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, nullptr,
                        &startup, &process))
        throw std::runtime_error("cannot start the rig a second time");
    const void* room = VirtualAllocEx(process.hProcess, reinterpret_cast<void*>(kImageBase), kImageSize, MEM_RESERVE,
                                      PAGE_EXECUTE_READWRITE);
    if (room == nullptr) {
        TerminateProcess(process.hProcess, 91);
        throw std::runtime_error(std::format("address 0x{:08X} is taken (error {})", kImageBase, GetLastError()));
    }
    ResumeThread(process.hThread);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(process.hProcess, &code);
    exitCode = static_cast<int>(code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

void mapBlur(const std::filesystem::path& exe)
{
    std::ifstream file(exe, std::ios::binary);
    if (!file)
        throw std::runtime_error("cannot open " + exe.string());
    std::vector<char> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(bytes.data());
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(bytes.data() + dos->e_lfanew);
    const std::size_t size = nt->OptionalHeader.SizeOfImage;
    if (nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 || nt->OptionalHeader.ImageBase != kImageBase ||
        (size != kPatchImageSize && size != kImageSize))
        throw std::runtime_error("this is not the 32-bit Blur.exe the rig expects");

    void* memory = VirtualAlloc(reinterpret_cast<void*>(kImageBase), kImageSize, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (memory == nullptr)
        throw std::runtime_error(std::format("no memory at 0x{:08X} (error {})", kImageBase, GetLastError()));

    std::memcpy(memory, bytes.data(), nt->OptionalHeader.SizeOfHeaders);
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section)
        std::memcpy(at<char>(section->VirtualAddress), bytes.data() + section->PointerToRawData, section->SizeOfRawData);
}

std::vector<std::string> resolveImports()
{
    std::vector<std::string> missing;
    const auto& directory = headers().OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (auto* entry = at<IMAGE_IMPORT_DESCRIPTOR>(directory.VirtualAddress); entry->Name != 0; ++entry) {
        const char* dll = at<const char>(entry->Name);
        HMODULE module = LoadLibraryA(dll);
        const auto* names = at<const IMAGE_THUNK_DATA32>(entry->OriginalFirstThunk ? entry->OriginalFirstThunk
                                                                                  : entry->FirstThunk);
        auto* slots = at<IMAGE_THUNK_DATA32>(entry->FirstThunk);
        for (; names->u1.AddressOfData != 0; ++names, ++slots) {
            const bool byNumber = IMAGE_SNAP_BY_ORDINAL32(names->u1.Ordinal);
            const char* name = byNumber ? reinterpret_cast<const char*>(IMAGE_ORDINAL32(names->u1.Ordinal))
                                        : at<const IMAGE_IMPORT_BY_NAME>(names->u1.AddressOfData)->Name;
            FARPROC function = module ? GetProcAddress(module, name) : nullptr;
            if (function == nullptr) {
                missing.push_back(byNumber ? std::format("{}!#{}", dll, IMAGE_ORDINAL32(names->u1.Ordinal))
                                           : std::format("{}!{}", dll, name));
                function = reinterpret_cast<FARPROC>(&missingImport);
            }
            slots->u1.Function = reinterpret_cast<DWORD>(function);
        }
    }
    return missing;
}

static int runInitialisers(const std::vector<std::uintptr_t>& addresses)
{
    // atexit(): the game registers clean-up code for its exit. The rig never runs it.
    constexpr unsigned char kReturnZero[] = {0x33, 0xC0, 0xC3}; // xor eax, eax / ret
    std::memcpy(reinterpret_cast<void*>(0x00D44031), kReturnZero, sizeof(kReturnZero));

    int count = 0;
    for (const std::uintptr_t address : addresses) {
        if (runs(reinterpret_cast<void(__cdecl*)()>(address)))
            ++count;
        else
            std::printf("start-up code at 0x%08X crashed\n", static_cast<unsigned>(address));
    }
    return count;
}

int runInitialisers(const std::filesystem::path& list)
{
    std::ifstream file(list);
    if (!file)
        throw std::runtime_error("cannot open " + list.string());
    std::vector<std::uintptr_t> addresses;
    std::string line;
    while (std::getline(file, line))
        if (!line.empty())
            addresses.push_back(std::stoul(line, nullptr, 16));
    return runInitialisers(addresses);
}

int runAllInitialisers()
{
    // The table the C runtime goes through before WinMain. Before and after it are parts of the runtime itself.
    const auto* first = reinterpret_cast<const std::uintptr_t*>(0x00E5373C);
    const auto* last = reinterpret_cast<const std::uintptr_t*>(0x00E62B2C);
    std::vector<std::uintptr_t> addresses;
    std::copy_if(first, last, std::back_inserter(addresses), [](std::uintptr_t address) { return address != 0; });
    return runInitialisers(addresses);
}

} // namespace rig
