#include "Guard.hpp"

#include <windows.h>

#include <format>

namespace bsh {
namespace {

int examine(const EXCEPTION_RECORD& record, Crash& crash)
{
    switch (record.ExceptionCode) {
    case EXCEPTION_ACCESS_VIOLATION:
        crash.accessKind = static_cast<unsigned long>(record.ExceptionInformation[0]);
        crash.accessAddress = static_cast<unsigned long>(record.ExceptionInformation[1]);
        break;
    case EXCEPTION_ILLEGAL_INSTRUCTION:
    case EXCEPTION_PRIV_INSTRUCTION:
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
    case EXCEPTION_DATATYPE_MISALIGNMENT:
        break;
    default:
        return EXCEPTION_CONTINUE_SEARCH; // not ours: debugger events, C++ exceptions, stack overflow
    }
    crash.code = record.ExceptionCode;
    crash.address = record.ExceptionAddress;
    return EXCEPTION_EXECUTE_HANDLER;
}

} // namespace

// Nothing with a destructor may live in this function: __try doesn't allow it.
bool runGuarded(void (*function)(void*), void* argument, Crash& crash)
{
    __try {
        function(argument);
        return true;
    } __except (examine(*GetExceptionInformation()->ExceptionRecord, crash)) {
        return false;
    }
}

std::string Crash::describe() const
{
    const auto at = reinterpret_cast<std::uintptr_t>(address);
    if (code == EXCEPTION_ACCESS_VIOLATION)
        return std::format("{} address 0x{:08X} at 0x{:08X}", accessKind == 1 ? "wrote to" : "read from", accessAddress, at);
    if (code == EXCEPTION_INT_DIVIDE_BY_ZERO)
        return std::format("divided by zero at 0x{:08X}", at);
    return std::format("error 0x{:08X} at 0x{:08X}", code, at);
}

} // namespace bsh
