// Built only with GRIMOIRE_JSON_CHECKS (core/CMakeLists.txt): what a failed JSON_ASSERT does there (core/io/JsonChecks.h).
#include "core/io/JsonChecks.h"

#include <cstdio>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <dbghelp.h>
#endif

namespace grimoire {

// writes and throws, naming the check and, on Windows, the functions on the way to it (the build has debug information for this)
void jsonCheckFailed(const char* check) {
    std::string message = std::string("JSON_ASSERT failed: ") + check;
#ifdef _WIN32
    const HANDLE process = GetCurrentProcess();
    static const bool symbols = SymInitialize(process, nullptr, TRUE) != FALSE;
    void* frames[16];
    const USHORT count = CaptureStackBackTrace(1, 16, frames, nullptr);
    alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO) + 256];
    auto* symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
    for (USHORT i = 0; symbols && i < count; ++i) {
        const auto address = reinterpret_cast<DWORD64>(frames[i]);
        symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
        symbol->MaxNameLen = 255;
        DWORD64 displacement = 0;
        message += "\n  at ";
        message += SymFromAddr(process, address, &displacement, symbol) ? symbol->Name : "?";
        IMAGEHLP_LINE64 line{};
        line.SizeOfStruct = sizeof(line);
        DWORD column = 0;
        if (SymGetLineFromAddr64(process, address, &column, &line)) message += std::string(" (") + line.FileName + ":" + std::to_string(line.LineNumber) + ")";
    }
#endif
    std::fputs((message + "\n").c_str(), stderr);   // seen even where a caller catches the exception and goes on
    throw std::logic_error(message);
}

}   // namespace grimoire
