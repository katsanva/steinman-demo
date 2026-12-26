#include "loader.h"

#include "engine.h"
#include "log.h"

#include <windows.h>

#include <cwchar>

namespace loader {
namespace {

using StaticLoadObjectFn = void*(__cdecl*)(void* cls, void* outer, const wchar_t* name, const wchar_t* file,
                                           uint32_t flags, void* sandbox, uint32_t unknown);
using EndLoadFn = void(__cdecl*)();

constexpr const wchar_t* kMapFile = L"1-Medical.bsm";
constexpr const wchar_t* kMeshPath = L"1-Medical.AggressorBabyJane.Agg_Doctor_Mesh";
constexpr const wchar_t* kAnimationsPath = L"1-Medical.AggressorBabyJane.UAPW_AggressorBabyJane";
// Once the mesh is loaded, StaticFindObject finds it by its short name and not by its full path.
constexpr const wchar_t* kMeshName = L"Agg_Doctor_Mesh";

// Without the bits of 0xA0000 the seek-free build throws ObjectNotFound (patterns.h, kStaticLoadObjectRva).
constexpr uint32_t kSeekFreeLoadFlags = 0x82002;

constexpr int32_t kMaxLinkers = 4096; // ends the walk should the count be garbage

bool is_map_file(const wchar_t* path) {
    const size_t length = wcslen(path), nameLength = wcslen(kMapFile);
    if (length <= nameLength) return false;
    const wchar_t* name = path + length - nameLength;
    return (name[-1] == L'\\' || name[-1] == L'/') && !_wcsicmp(name, kMapFile);
}

// The path of 1-Medical in the engine's list of open packages; null until the first object has opened it. The second
// object needs the path the first one opened.
const wchar_t* open_map_path() {
    __try {
        const uint8_t* list = engine::address(patterns::kObjLoadersRva); // TArray: data, then count
        const auto* linkers = *reinterpret_cast<const uint8_t* const* const*>(list);
        const int32_t count = *reinterpret_cast<const int32_t*>(list + 4);
        for (int32_t i = 0; linkers && i < count && i < kMaxLinkers; ++i) {
            const uint8_t* fileName = linkers[i] + patterns::kLinkerFilenameOffset; // FString: text, then length
            if (*reinterpret_cast<const int32_t*>(fileName + 4) <= 0) continue;
            const wchar_t* path = *reinterpret_cast<const wchar_t* const*>(fileName);
            if (is_map_file(path)) return path;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return nullptr;
}

void* load_object_guarded(void* cls, const wchar_t* path, const wchar_t* file, bool* faulted) {
    __try {
        const auto load = engine::function_at<StaticLoadObjectFn>(patterns::kStaticLoadObjectRva);
        return load(cls, nullptr, path, file, kSeekFreeLoadFlags, nullptr, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *faulted = true;
        return nullptr;
    }
}

bool end_load_guarded() {
    __try {
        engine::function_at<EndLoadFn>(patterns::kEndLoadRva)();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Loads the mesh and its animations as single objects inside one BeginLoad/EndLoad. Never the whole map: loading that
// faults in Havok.
void* load_from_medical() {
    void* cls = engine::find_object(L"Core.Object");
    if (!cls) return nullptr;
    void* mesh = nullptr;
    auto* depth = reinterpret_cast<volatile int32_t*>(engine::address(patterns::kLoadDepthRva));
    const int32_t depthBefore = *depth;
    const ULONGLONG startedAt = GetTickCount64();
    *depth = depthBefore + 1; // BeginLoad
    for (const wchar_t* path : {kMeshPath, kAnimationsPath}) {
        bool faulted = false;
        void* object = load_object_guarded(cls, path, open_map_path(), &faulted);
        if (faulted) *depth = depthBefore + 1; // a fault unwinds past StaticLoadObject's own EndLoad
        log_line("load %ls: %s %p", path, faulted ? "FAULTED (caught)" : (object ? "object" : "null"), object);
        if (path == kMeshPath) mesh = object;
    }
    if (!end_load_guarded()) *depth = depthBefore;
    log_line("load done in %llu ms", static_cast<unsigned long long>(GetTickCount64() - startedAt));
    return mesh ? mesh : engine::find_object(kMeshName);
}

} // namespace

void* steinman_mesh() {
    void* loaded = engine::find_object(kMeshName);
    return loaded ? loaded : load_from_medical();
}

} // namespace loader
