// SteinmanDemo.dll - a standalone plugin for BioShock Remastered: Dr. Steinman's model and animations
// from 1-Medical, spawned on any map and moving with the player.
//
// Loaded by any DLL plugin loader (the BioShock: Legacy Edition loader's BioPlugins folder, or an ASI loader under a
// .asi name). It hooks eventPlayerCalcView, which the engine calls once a frame on the game thread, and does its work
// there. On another build of the game it logs the mismatch and does nothing.
//
// This file is the entry point and the frame hook; input.h lists the keys and commands.

#include "engine.h"
#include "follow.h"
#include "input.h"
#include "loadsave.h"
#include "log.h"
#include "steinman.h"

#include <MinHook.h>
#include <windows.h>

#include <string>

namespace {

using CalcViewFn = void(__thiscall*)(void* playerController, void** viewActor, float* cameraLocation,
                                     int32_t* cameraRotation);
CalcViewFn g_originalCalcView = nullptr;

constexpr ULONGLONG kFrameRateLogMs = 10000;
constexpr int kMaxFaultLines = 5; // a fault can repeat every frame

void run_command(const std::string& command, void* playerPawn) {
    if (command.empty()) return;
    log_line("command: %s", command.c_str());
    if (command == "spawn") steinman::spawn(playerPawn);
    else if (command == "despawn") steinman::despawn();
    else if (command == "follow") follow::toggle();
}

void on_frame(void* playerController) {
    loadsave::run_once();
    void* playerPawn = engine::object_property(playerController, L"Pawn");
    if (!playerPawn) return;
    steinman::forget_if_level_changed(playerPawn);
    run_command(input::next_command(), playerPawn);
    follow::update(playerPawn);
}

void on_frame_guarded(void* playerController) {
    __try {
        on_frame(playerController);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static int s_faults = 0;
        if (s_faults++ < kMaxFaultLines) log_line("tick FAULTED (caught)");
    }
}

// The plugin runs once a frame, so it can say how fast the game draws.
void log_frame_rate() {
    static ULONGLONG s_since = GetTickCount64();
    static unsigned s_frames = 0;
    ++s_frames;
    const ULONGLONG now = GetTickCount64();
    if (now - s_since < kFrameRateLogMs) return;
    log_line("%.1f fps", s_frames * 1000.0 / (now - s_since));
    s_since = now;
    s_frames = 0;
}

// The engine calls this as __thiscall, which a free function cannot be: __fastcall with an unused edx matches it.
void __fastcall calc_view_detour(void* playerController, void* /*edx*/, void** viewActor, float* cameraLocation,
                                 int32_t* cameraRotation) {
    g_originalCalcView(playerController, viewActor, cameraLocation, cameraRotation);
    on_frame_guarded(playerController);
    log_frame_rate();
}

DWORD WINAPI start(void*) {
    if (!engine::is_supported_build()) return 0;
    void* target = engine::address(patterns::kPlayerCalcViewRva);
    const MH_STATUS initialized = MH_Initialize();
    const MH_STATUS created = MH_CreateHook(target, reinterpret_cast<void*>(&calc_view_detour),
                                            reinterpret_cast<void**>(&g_originalCalcView));
    const MH_STATUS enabled = created == MH_OK ? MH_EnableHook(target) : created;
    log_line("hook eventPlayerCalcView at %p: %s (init %d, create %d, enable %d). Keys: F6 spawn, F7 follow, F8 remove",
             target, enabled == MH_OK ? "on" : "FAILED", initialized, created, enabled);
    return 0;
}

// The folder of this DLL, with a trailing backslash.
std::wstring plugin_folder(HMODULE self) {
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(self, path, MAX_PATH);
    std::wstring folder = path;
    folder.resize(folder.find_last_of(L"\\/") + 1);
    return folder;
}

} // namespace

BOOL APIENTRY DllMain(HMODULE self, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(self);
    engine::init();
    const std::wstring folder = plugin_folder(self);
    log_open(folder + L"SteinmanDemo.log");
    input::set_command_file(folder + L"SteinmanDemo.cmd");
    log_line("SteinmanDemo loaded into %p", engine::address(0));
    // Loader lock: the checks and the hook run on a thread of their own.
    if (HANDLE thread = CreateThread(nullptr, 0, &start, nullptr, 0, nullptr)) CloseHandle(thread);
    return TRUE;
}
