// SteinmanDemo.dll - a standalone plugin for BioShock Remastered: Dr. Steinman's model and animations
// from 1-Medical, spawned on any map and moving with the player.
//
// Loaded by any DLL plugin loader (the BioShock: Legacy Edition loader's BioPlugins folder, or an ASI loader under a
// .asi name). It hooks eventPlayerCalcView, which the engine calls once a frame on the game thread, and does its work
// there. Every engine address comes from patterns.h and is checked against its bytes before use; on another build of
// the game the plugin logs the mismatch and does nothing.
//
// Keys (game window in front): F6 load the model if needed and spawn him, F7 follow the player on/off, F8 remove him.
// The same as lines "spawn", "follow" and "despawn" in SteinmanDemo.cmd beside the DLL (read and deleted).
// -loadsave=<name> on the game's command line loads that saved game on the first frame.
// Log: SteinmanDemo.log beside the DLL.

#define _CRT_SECURE_NO_WARNINGS
#include "patterns.h"

#include <MinHook.h>
#include <windows.h>
#include <shellapi.h>

#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>

namespace {

uint8_t* g_base = nullptr;
std::wstring g_dir; // the folder of this DLL, with a trailing backslash
FILE* g_log = nullptr;

void logf(const char* fmt, ...) {
    if (!g_log) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    fprintf(g_log, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list a;
    va_start(a, fmt);
    vfprintf(g_log, fmt, a);
    va_end(a);
    fputc('\n', g_log);
    fflush(g_log);
}

bool bytes_match(uint32_t rva, const uint8_t* want, size_t n, size_t at = 0) {
    __try {
        return memcmp(g_base + rva + at, want, n) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::wstring widen(const char* s) {
    std::wstring w;
    for (; *s; ++s) w.push_back(static_cast<wchar_t>(static_cast<unsigned char>(*s)));
    return w;
}

// ---- The engine's script interface: names, functions, properties, objects -----------------------------------------

using FNameCtorFn = void*(__thiscall*)(int32_t*, const wchar_t*, int, int);
using FindFunctionFn = void*(__thiscall*)(void* obj, int32_t nameIndex, int32_t nameNumber, int32_t global);
using ProcessEventFn = void(__thiscall*)(void* obj, void* fn, void* parms, void* result);
using FindFieldFn = void*(__fastcall*)(void* strct, const wchar_t* name);
using FindObjectFn = void*(__cdecl*)(void* cls, void* outer, const wchar_t* name, int32_t exactClass);
using StaticLoadObjectFn = void*(__cdecl*)(void* cls, void* outer, const wchar_t* name, const wchar_t* file,
                                           uint32_t flags, void* sandbox, uint32_t unknown);
using EndLoadFn = void(__cdecl*)();
using SpawnFn = void*(__thiscall*)(void*, void*, void*, const float*, const int32_t*, int, int32_t, int32_t, int32_t,
                                    int32_t);
using CalcViewFn = void(__thiscall*)(void* pc, void** viewActor, float* camLoc, int32_t* camRot);

FNameCtorFn g_fname = nullptr;
FindFunctionFn g_findFunction = nullptr;
FindFieldFn g_findField = nullptr;
FindObjectFn g_findObject = nullptr;
StaticLoadObjectFn g_staticLoad = nullptr;
SpawnFn g_spawnFn = nullptr;
CalcViewFn g_calcViewOrig = nullptr;

std::map<std::string, int32_t> g_names;
std::map<std::pair<void*, int32_t>, void*> g_functions;

int32_t fname_guarded(const wchar_t* text) {
    int32_t name[2] = {-1, 0};
    __try {
        g_fname(name, text, 1, 1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return name[0];
}

// The FName index of `text`, added to GNames when absent; -1 when the constructor faulted.
int32_t name_of(const char* text) {
    const auto it = g_names.find(text);
    if (it != g_names.end()) return it->second;
    return g_names[text] = fname_guarded(widen(text).c_str());
}

void* read_ptr(const void* at) {
    __try {
        return *static_cast<void* const*>(at);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* find_function_guarded(void* obj, int32_t name) {
    __try {
        return g_findFunction(obj, name, 0, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* function_of(void* obj, const char* fname) {
    void* cls = read_ptr(static_cast<uint8_t*>(obj) + patterns::kUObjectClassOffset);
    const int32_t name = name_of(fname);
    if (!cls || name < 0) return nullptr;
    const auto key = std::make_pair(cls, name);
    const auto it = g_functions.find(key);
    if (it != g_functions.end()) return it->second;
    void* fn = find_function_guarded(obj, name);
    if (!fn) logf("%s: not on this object's class", fname);
    return g_functions[key] = fn;
}

bool process_guarded(void* obj, void* fn, void* parms) {
    __try {
        (*static_cast<ProcessEventFn**>(obj))[patterns::kProcessEventVtableSlot](obj, fn, parms, nullptr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Runs script function `fname` on `obj` with a zero-filled parameter block of at least its ParmsSize.
bool call(void* obj, const char* fname, void* parms) {
    void* fn = obj ? function_of(obj, fname) : nullptr;
    if (!fn) return false;
    if (process_guarded(obj, fn, parms)) return true;
    logf("%s FAULTED (caught)", fname);
    return false;
}

void* find_field_guarded(void* strct, const wchar_t* name) {
    __try {
        return g_findField(strct, name);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

int32_t field_offset(void* strct, const wchar_t* name, int32_t limit) {
    void* prop = strct ? find_field_guarded(strct, name) : nullptr;
    const int32_t off = prop ? static_cast<int32_t>(reinterpret_cast<intptr_t>(
                                   read_ptr(static_cast<uint8_t*>(prop) + patterns::kPropertyOffsetOffset)))
                             : -1;
    return off >= 0 && off < limit ? off : -1;
}

// Cached per (class, name): the tick asks for the same few every frame.
int32_t property_offset(void* obj, const wchar_t* name) {
    static std::map<std::pair<void*, const wchar_t*>, int32_t> s_cache;
    void* cls = obj ? read_ptr(static_cast<uint8_t*>(obj) + patterns::kUObjectClassOffset) : nullptr;
    if (!cls) return -1;
    const auto key = std::make_pair(cls, name);
    const auto it = s_cache.find(key);
    return it != s_cache.end() ? it->second : s_cache[key] = field_offset(cls, name, 0x10000);
}

int32_t param_offset(void* obj, const char* fname, const wchar_t* param) {
    void* fn = obj ? function_of(obj, fname) : nullptr;
    return fn ? field_offset(fn, param, 64) : -1;
}

void* object_at(void* obj, const wchar_t* prop) {
    const int32_t off = property_offset(obj, prop);
    return off >= 0 ? read_ptr(static_cast<uint8_t*>(obj) + off) : nullptr;
}

void* find_object(const wchar_t* path) {
    __try {
        void* o = g_findObject(nullptr, nullptr, path, 0);
        return o ? o : g_findObject(nullptr, reinterpret_cast<void*>(-1), path, 0); // ANY_PACKAGE
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// ---- Loading the model from 1-Medical -----------------------------------------------------------------------------

constexpr const wchar_t* kMesh = L"1-Medical.AggressorBabyJane.Agg_Doctor_Mesh";
constexpr const wchar_t* kAnims = L"1-Medical.AggressorBabyJane.UAPW_AggressorBabyJane";

// The file of 1-Medical's open linker (GObjLoaders): the second object needs the name the first one opened.
const wchar_t* medical_file() {
    __try {
        const auto* loaders = *reinterpret_cast<const uint8_t* const* const*>(g_base + patterns::kObjLoadersRva);
        const int32_t num = *reinterpret_cast<const int32_t*>(g_base + patterns::kObjLoadersRva + 4);
        for (int32_t i = 0; loaders && i < num && i < 4096; ++i) {
            const uint8_t* l = loaders[i];
            if (*reinterpret_cast<const int32_t*>(l + patterns::kLinkerFilenameOffset + 4) <= 0) continue;
            const wchar_t* f = *reinterpret_cast<const wchar_t* const*>(l + patterns::kLinkerFilenameOffset);
            const size_t n = wcslen(f), m = wcslen(L"1-Medical.bsm");
            if (n > m && (f[n - m - 1] == L'\\' || f[n - m - 1] == L'/') && !_wcsicmp(f + n - m, L"1-Medical.bsm"))
                return f;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return nullptr;
}

void* load_guarded(void* cls, const wchar_t* name, const wchar_t* file, bool* faulted) {
    __try {
        return g_staticLoad(cls, nullptr, name, file, 0x82002, nullptr, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *faulted = true;
        return nullptr;
    }
}

bool end_load_guarded() {
    __try {
        reinterpret_cast<EndLoadFn>(g_base + patterns::kEndLoadRva)();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Steinman's mesh: the one already loaded (a map that has him), or loaded with its animation package as single objects
// (StaticLoadObject, seek-free flags 0x82002) inside one BeginLoad/EndLoad - never the whole map, whose loading faults
// in Havok. A loaded object is found by its short name: StaticFindObject does not resolve the full path afterwards.
void* load_model() {
    if (void* mesh = find_object(L"Agg_Doctor_Mesh")) return mesh;
    void* cls = find_object(L"Core.Object");
    if (!cls) return nullptr;
    void* mesh = nullptr;
    auto* depth = reinterpret_cast<volatile int32_t*>(g_base + patterns::kLoadDepthRva);
    const int32_t depthWas = *depth;
    const ULONGLONG t0 = GetTickCount64();
    *depth = depthWas + 1; // BeginLoad
    for (const wchar_t* path : {kMesh, kAnims}) {
        bool faulted = false;
        void* obj = load_guarded(cls, path, medical_file(), &faulted);
        if (faulted) *depth = depthWas + 1; // a fault unwinds past StaticLoadObject's own EndLoad
        logf("load %ls: %s %p", path, faulted ? "FAULTED (caught)" : (obj ? "object" : "null"), obj);
        if (path == kMesh && !faulted) mesh = obj;
    }
    if (!end_load_guarded()) *depth = depthWas;
    logf("load done in %llu ms", static_cast<unsigned long long>(GetTickCount64() - t0));
    return mesh ? mesh : find_object(L"Agg_Doctor_Mesh");
}

// ---- The spawned actor --------------------------------------------------------------------------------------------

void* g_actor = nullptr; // the spawned Steinman
void* g_level = nullptr; // the level he was made in: a load destroys him
bool g_follow = false;
std::string g_clip;
constexpr float kUp = 90.0f;      // over the pawn's origin: feet on the floor
constexpr float kAhead = 150.0f;  // follow distance in front of the player
constexpr float kSpawnAt = 200.0f;

void* spawn_guarded(void* pawn, void* cls, const float* loc, const int32_t* rot) {
    __try {
        return g_spawnFn(pawn, cls, nullptr, loc, rot, 1, 0, 0, 0, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void play(const char* clip) {
    const int32_t nmAt = param_offset(g_actor, "PlayAnimationOnChannel", L"AnimationName");
    const int32_t flAt = param_offset(g_actor, "PlayAnimationOnChannel", L"Flags");
    const int32_t rvAt = param_offset(g_actor, "PlayAnimationOnChannel", L"ReturnValue");
    const int32_t name[2] = {name_of(clip), 0};
    if (nmAt < 0 || flAt < 0 || rvAt < 0 || name[0] < 0) {
        logf("play %s: refused (offsets %d %d %d, name %d)", clip, nmAt, flAt, rvAt, name[0]);
        return;
    }
    uint8_t parms[64] = {};
    const int32_t loop = 8; // Actor.uc kCAIF_EndBehaviorLoop; channel 0
    memcpy(parms + nmAt, name, 8);
    memcpy(parms + flAt, &loop, 4);
    const bool ok = call(g_actor, "PlayAnimationOnChannel", parms);
    int32_t handle = 0;
    memcpy(&handle, parms + rvAt, 4);
    logf("play %s: %s, handle %d%s", clip, ok ? "ran" : "FAILED", handle,
         handle > 0 ? "" : " (this map's AggressorBabyJane package lacks the clip)");
}

bool pawn_pose(void* pawn, float* loc, int32_t* yaw, float* vel) {
    const int32_t rotAt = property_offset(pawn, L"Rotation"), velAt = property_offset(pawn, L"Velocity");
    if (rotAt < 0 || velAt < 0) return false;
    __try {
        memcpy(loc, static_cast<uint8_t*>(pawn) + patterns::kActorLocOffset, 12);
        *yaw = *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(pawn) + rotAt + 4) & 0xFFFF;
        memcpy(vel, static_cast<uint8_t*>(pawn) + velAt, 12);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void despawn() {
    if (!g_actor) return;
    uint8_t parms[64] = {};
    logf("despawn %p: Destroy %s", g_actor, call(g_actor, "Destroy", parms) ? "ran" : "FAILED");
    g_actor = nullptr, g_follow = false, g_clip.clear();
}

// A new VengeanceShared.ReactiveAnimatedMesh (engine class, no AI) 200 uu ahead through AActor::Spawn, without
// collision, in Steinman's mesh with its own materials, its animation members rebuilt for that skeleton, idling.
void spawn(void* pawn) {
    void* mesh = load_model();
    if (!mesh) {
        logf("spawn: the model did not load from 1-Medical - refused");
        return;
    }
    despawn();
    void* cls = find_object(L"VengeanceShared.ReactiveAnimatedMesh");
    if (!cls) cls = find_object(L"ReactiveAnimatedMesh");
    float loc[3], vel[3];
    int32_t yaw = 0;
    if (!cls || !mesh || !pawn_pose(pawn, loc, &yaw, vel)) {
        logf("spawn: class %p, mesh %p - refused", cls, mesh);
        return;
    }
    const float r = yaw * (6.2831853f / 65536.0f);
    loc[0] += cosf(r) * kSpawnAt, loc[1] += sinf(r) * kSpawnAt, loc[2] += kUp;
    const int32_t rot[3] = {0, (yaw + 0x8000) & 0xFFFF, 0};
    g_actor = spawn_guarded(pawn, cls, loc, rot);
    logf("spawn at (%.0f %.0f %.0f): actor %p", loc[0], loc[1], loc[2], g_actor);
    if (!g_actor) return;
    g_level = object_at(pawn, L"Level");
    struct {
        uint32_t colActors, blockActors, blockPlayers;
        int32_t pad[3];
    } sc{0, 0, 0, {}};
    call(g_actor, "SetCollision", &sc); // ReactiveActor blocks players
    // SetSkeletalMesh changes what is drawn (LinkMesh alone only the property); empty Skins draws the mesh's materials.
    uint8_t sp[64] = {};
    const int32_t skelAt = param_offset(g_actor, "SetSkeletalMesh", L"NewSkeletalMesh");
    if (skelAt >= 0) memcpy(sp + skelAt, &mesh, 4);
    const bool skel = skelAt >= 0 && call(g_actor, "SetSkeletalMesh", sp);
    const int32_t skinsAt = property_offset(g_actor, L"Skins");
    if (skinsAt >= 0) *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(g_actor) + skinsAt + 4) = 0;
    const int32_t capAt = param_offset(g_actor, "GetDesiredAnimationCapabilities", L"ReturnValue");
    const int32_t recAt = param_offset(g_actor, "RecreateActorAnimationMembers", L"capabilities");
    int32_t caps = -1;
    bool rebuilt = false;
    if (capAt >= 0 && recAt >= 0) {
        uint8_t cp[64] = {}, rp[64] = {};
        if (call(g_actor, "GetDesiredAnimationCapabilities", cp)) memcpy(&caps, cp + capAt, 4);
        memcpy(rp + recAt, &caps, 4);
        rebuilt = caps >= 0 && call(g_actor, "RecreateActorAnimationMembers", rp);
    }
    logf("spawn: SetSkeletalMesh %s, Skins %s, capabilities 0x%X, animation members %s", skel ? "ran" : "FAILED",
         skinsAt >= 0 ? "emptied" : "not found", caps, rebuilt ? "rebuilt" : "NOT rebuilt");
    g_clip = "ME_Fidget_A_idle";
    play(g_clip.c_str());
}

// Each frame while following: kAhead uu in front of the player, turned as the player, playing the clip of the
// player's motion (idle, walk, or a run forward, back, left or right).
void follow(void* pawn) {
    float loc[3], vel[3];
    int32_t yaw = 0;
    if (!pawn_pose(pawn, loc, &yaw, vel)) return;
    const float r = yaw * (6.2831853f / 65536.0f), fx = cosf(r), fy = sinf(r);
    loc[0] += fx * kAhead, loc[1] += fy * kAhead, loc[2] += kUp;
    // The Location field: Actor.SetLocation refuses this actor, and the field alone moves what is drawn.
    memcpy(static_cast<uint8_t*>(g_actor) + patterns::kActorLocOffset, loc, 12);
    struct {
        int32_t rot[3];
        uint32_t ret;
        int32_t pad[3];
    } sr{{0, yaw, 0}, 0, {}};
    call(g_actor, "SetRotation", &sr);
    const float along = vel[0] * fx + vel[1] * fy, across = vel[1] * fx - vel[0] * fy;
    const float speed = sqrtf(along * along + across * across);
    // The pawn's velocity reads 0 on single frames while moving: idle only after 3 frames and 0.4 s at rest.
    static ULONGLONG movedAt = 0;
    static int restFrames = 0;
    const ULONGLONG now = GetTickCount64();
    if (speed >= 20.0f) movedAt = now, restFrames = 0;
    else if (++restFrames < 3 || now - movedAt < 400) return;
    const char* clip = speed < 20.0f    ? "ME_Fidget_A_idle"
                       : speed < 260.0f ? "ME_WalkFWD_A_idle"
                       : fabsf(along) >= fabsf(across) ? (along > 0 ? "ME_runFWD_A_agg" : "ME_runBWD_A_agg")
                       : across > 0 ? "ME_runRIGHT_A_agg" : "ME_runLEFT_A_agg";
    if (g_clip == clip) return;
    g_clip = clip;
    logf("follow: speed %.0f uu/s -> %s", speed, clip);
    play(clip);
}

// ---- Input and the per-frame hook ---------------------------------------------------------------------------------

bool pressed(int vk) {
    static bool down[256] = {};
    const bool now = (GetAsyncKeyState(vk) & 0x8000) != 0;
    const bool edge = now && !down[vk];
    down[vk] = now;
    return edge;
}

bool game_in_front() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

// SteinmanDemo.cmd beside the DLL: one command per line, read twice a second and deleted.
std::string next_file_command() {
    static ULONGLONG at = 0;
    static std::string queued;
    if (queued.empty() && GetTickCount64() - at > 500) {
        at = GetTickCount64();
        const std::wstring path = g_dir + L"SteinmanDemo.cmd";
        if (FILE* f = _wfopen(path.c_str(), L"rb")) {
            char buf[256] = {};
            fread(buf, 1, sizeof buf - 1, f);
            fclose(f);
            DeleteFileW(path.c_str());
            queued = buf;
        }
    }
    const size_t start = queued.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return queued.clear(), std::string();
    const size_t end = queued.find_first_of(" \t\r\n", start);
    std::string cmd = queued.substr(start, end - start);
    queued = end == std::string::npos ? std::string() : queued.substr(end);
    return cmd;
}

// The engine's console (UGameEngine::Exec on its FExec subobject). The output device is a stub whose every slot takes
// two arguments and returns 0, which makes the engine's log helper skip it.
using ExecFn = int(__fastcall*)(void* self, void* edx, const wchar_t* cmd, void* out);
int __stdcall quiet_slot(const void*, int) { return 0; }
void* g_quietSlots[24];
struct { void** vptr; } g_quiet{g_quietSlots};

int exec_guarded(const wchar_t* cmd) {
    __try {
        auto* base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        auto* engine = *reinterpret_cast<uint8_t**>(base + patterns::kGameEnginePtrRva);
        if (!engine || *reinterpret_cast<uint8_t**>(engine) != base + patterns::kEngineVtableRva) return -1;
        for (void*& slot : g_quietSlots) slot = reinterpret_cast<void*>(&quiet_slot);
        return reinterpret_cast<ExecFn>(base + patterns::kEngineExecRva)(engine + patterns::kEngineExecThisOffset,
                                                                         nullptr, cmd, &g_quiet);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -2;
    }
}

// -loadsave=<name>: load that saved game on the first frame (the game itself has no switch for it).
void load_save_once() {
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    std::wstring cmd;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; argv && i < argc; ++i)
        if (!_wcsnicmp(argv[i], L"-loadsave=", 10) && argv[i][10]) cmd = std::wstring(L"LOADGAME ") + (argv[i] + 10);
    LocalFree(argv);
    if (cmd.empty()) return;
    const int r = exec_guarded(cmd.c_str());
    logf("%ls: %s", cmd.c_str(), r > 0 ? "handled" : r == 0 ? "unhandled" : r == -1 ? "no engine" : "FAULTED (caught)");
}

void tick(void* pc) {
    load_save_once();
    void* pawn = object_at(pc, L"Pawn");
    if (!pawn) return;
    if (g_actor && object_at(pawn, L"Level") != g_level) {
        logf("another level: the spawned actor is gone");
        g_actor = nullptr, g_follow = false, g_clip.clear();
    }
    std::string cmd = next_file_command();
    if (game_in_front()) {
        if (pressed(VK_F6)) cmd = "spawn";
        if (pressed(VK_F7)) cmd = "follow";
        if (pressed(VK_F8)) cmd = "despawn";
    }
    if (!cmd.empty()) logf("command: %s", cmd.c_str());
    if (cmd == "spawn") spawn(pawn);
    else if (cmd == "despawn") despawn();
    else if (cmd == "follow") {
        g_follow = g_actor && !g_follow;
        logf("follow %s", g_follow ? "on" : g_actor ? "off" : "off (nothing spawned: F6 first)");
    }
    if (g_follow && g_actor) follow(pawn);
}

void tick_guarded(void* pc) {
    __try {
        tick(pc);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static int s_n = 0;
        if (s_n++ < 5) logf("tick FAULTED (caught)");
    }
}

void __fastcall calc_view_detour(void* pc, void*, void** viewActor, float* camLoc, int32_t* camRot) {
    g_calcViewOrig(pc, viewActor, camLoc, camRot);
    tick_guarded(pc);
    // The frame rate in the log every 10 s: the plugin runs once a frame, so it can say how fast the game draws.
    static ULONGLONG s_since = GetTickCount64();
    static unsigned s_frames = 0;
    ++s_frames;
    const ULONGLONG now = GetTickCount64();
    if (now - s_since >= 10000) {
        logf("%.1f fps", s_frames * 1000.0 / (now - s_since));
        s_since = now, s_frames = 0;
    }
}

struct Check {
    const char* what;
    uint32_t rva;
    const uint8_t* bytes;
    size_t size;
    size_t at;
};

DWORD WINAPI start(void*) {
    const Check checks[] = {
        {"eventPlayerCalcView", patterns::kPlayerCalcViewRva, patterns::kPlayerCalcViewPrologue,
         sizeof patterns::kPlayerCalcViewPrologue, 0},
        {"FName constructor", patterns::kFNameCtorRva, patterns::kFNameCtorPrologue, sizeof patterns::kFNameCtorPrologue, 0},
        {"FindFunction", patterns::kFindFunctionRva, patterns::kFindFunctionPrologue,
         sizeof patterns::kFindFunctionPrologue, 0},
        {"ProcessEvent", patterns::kProcessEventRva, patterns::kProcessEventPrologue,
         sizeof patterns::kProcessEventPrologue, 0},
        {"FindField", patterns::kFindFieldRva, patterns::kFindFieldBody, sizeof patterns::kFindFieldBody,
         patterns::kFindFieldBodyOffset},
        {"StaticFindObject", patterns::kStaticFindObjectRva, patterns::kStaticFindObjectHead,
         sizeof patterns::kStaticFindObjectHead, patterns::kStaticFindObjectHeadAt},
        {"StaticLoadObject", patterns::kStaticLoadObjectRva, patterns::kStaticFindObjectHead,
         sizeof patterns::kStaticFindObjectHead, patterns::kStaticFindObjectHeadAt},
        {"AActor::Spawn", patterns::kActorSpawnRva, patterns::kActorSpawnPrologue, sizeof patterns::kActorSpawnPrologue, 0},
    };
    for (const Check& c : checks) {
        if (!bytes_match(c.rva, c.bytes, c.size, c.at)) {
            logf("%s does not match at RVA 0x%X: another build of the game - the demo stays off", c.what, c.rva);
            return 0;
        }
    }
    g_fname = reinterpret_cast<FNameCtorFn>(g_base + patterns::kFNameCtorRva);
    g_findFunction = reinterpret_cast<FindFunctionFn>(g_base + patterns::kFindFunctionRva);
    g_findField = reinterpret_cast<FindFieldFn>(g_base + patterns::kFindFieldRva);
    g_findObject = reinterpret_cast<FindObjectFn>(g_base + patterns::kStaticFindObjectRva);
    g_staticLoad = reinterpret_cast<StaticLoadObjectFn>(g_base + patterns::kStaticLoadObjectRva);
    g_spawnFn = reinterpret_cast<SpawnFn>(g_base + patterns::kActorSpawnRva);
    void* target = g_base + patterns::kPlayerCalcViewRva;
    const MH_STATUS init = MH_Initialize();
    const MH_STATUS made = MH_CreateHook(target, reinterpret_cast<void*>(&calc_view_detour),
                                         reinterpret_cast<void**>(&g_calcViewOrig));
    const MH_STATUS on = made == MH_OK ? MH_EnableHook(target) : made;
    logf("hook eventPlayerCalcView at %p: %s (init %d, create %d, enable %d). Keys: F6 spawn, F7 follow, F8 remove",
         target, on == MH_OK ? "on" : "FAILED", init, made, on);
    return 0;
}

} // namespace

BOOL APIENTRY DllMain(HMODULE self, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(self);
    g_base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(self, path, MAX_PATH);
    g_dir = path;
    g_dir.resize(g_dir.find_last_of(L"\\/") + 1);
    g_log = _wfopen((g_dir + L"SteinmanDemo.log").c_str(), L"w");
    logf("SteinmanDemo loaded into %p", g_base);
    // Loader lock: the checks and the hook run on a thread of their own.
    if (HANDLE t = CreateThread(nullptr, 0, &start, nullptr, 0, nullptr)) CloseHandle(t);
    return TRUE;
}
