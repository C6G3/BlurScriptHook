#include "RemoteConsole.hpp"

#include "Log.hpp"
#include "ScriptHost.hpp"

#include <windows.h>

#include <chrono>
#include <string>
#include <thread>

namespace bsh {
namespace {

constexpr DWORD kBufferSize = 64 * 1024;

void listen(ScriptHost& host)
{
    // Windows lets only the same user write to it, and refuses other computers.
    const std::string name = "\\\\.\\pipe\\" + host.settings().pipe;
    const HANDLE pipe = CreateNamedPipeA(name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                         PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1,
                                         kBufferSize, kBufferSize, 0, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) {
        warning("The remote console could not start (error {}).", GetLastError());
        return;
    }
    info("Remote console: other programs on this PC can send commands to {}", name);
    std::string buffer(kBufferSize, '\0');
    while (true) {
        if (!ConnectNamedPipe(pipe, nullptr) && GetLastError() != ERROR_PIPE_CONNECTED) {
            Sleep(100);
            continue;
        }
        DWORD size = 0;
        if (ReadFile(pipe, buffer.data(), kBufferSize, &size, nullptr) && size > 0) {
            const std::string answer = host.ask(buffer.substr(0, size), std::chrono::seconds(10));
            DWORD written = 0;
            WriteFile(pipe, answer.data(), static_cast<DWORD>(answer.size()), &written, nullptr);
            FlushFileBuffers(pipe);
        }
        DisconnectNamedPipe(pipe);
    }
}

} // namespace

void startRemoteConsole(ScriptHost& host) { std::thread(listen, std::ref(host)).detach(); }

} // namespace bsh
