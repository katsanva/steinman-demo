#include "loadsave.h"

#include "engine.h"
#include "log.h"

#include <windows.h>
#include <shellapi.h>

#include <cwchar>
#include <string>

namespace loadsave {
namespace {

constexpr const wchar_t* kSwitch = L"-loadsave=";

// UGameEngine::Exec, the engine's console: above 0 when the command was handled, 0 when it was not.
using ExecFn = int(__fastcall*)(void* self, void* edx, const wchar_t* command, void* output);
constexpr int kNoEngine = -1;
constexpr int kFaulted = -2;

// Stands in for the console's output device: every virtual function takes two arguments and returns 0, which makes the
// engine's log helper skip it.
int __stdcall ignore_output(const void*, int) { return 0; }
void* g_outputVtable[24];
struct {
    void** vtable;
} g_output{g_outputVtable};

int run_console_command(const wchar_t* command) {
    __try {
        auto* gameEngine = *reinterpret_cast<uint8_t**>(engine::address(patterns::kGameEnginePtrRva));
        if (!gameEngine || *reinterpret_cast<uint8_t**>(gameEngine) != engine::address(patterns::kEngineVtableRva))
            return kNoEngine;
        for (void*& slot : g_outputVtable) slot = reinterpret_cast<void*>(&ignore_output);
        const auto exec = engine::function_at<ExecFn>(patterns::kEngineExecRva);
        return exec(gameEngine + patterns::kEngineExecThisOffset, nullptr, command, &g_output);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kFaulted;
    }
}

std::wstring save_name_from_command_line() {
    std::wstring name;
    const size_t switchLength = wcslen(kSwitch);
    int count = 0;
    LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    for (int i = 1; arguments && i < count; ++i)
        if (!_wcsnicmp(arguments[i], kSwitch, switchLength) && arguments[i][switchLength])
            name = arguments[i] + switchLength;
    LocalFree(arguments);
    return name;
}

const char* describe(int result) {
    if (result > 0) return "handled";
    if (result == 0) return "unhandled";
    return result == kNoEngine ? "no engine" : "FAULTED (caught)";
}

} // namespace

void run_once() {
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    const std::wstring name = save_name_from_command_line();
    if (name.empty()) return;
    const std::wstring command = L"LOADGAME " + name;
    const int result = run_console_command(command.c_str());
    log_line("%ls: %s", command.c_str(), describe(result));
}

} // namespace loadsave
