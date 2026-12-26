#include "engine.h"

#include "log.h"

#include <windows.h>

#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <utility>

namespace engine {
namespace {

using FNameCtorFn = void*(__thiscall*)(int32_t* name, const wchar_t* text, int findType, int one);
using FindFunctionFn = void*(__thiscall*)(void* object, int32_t nameIndex, int32_t nameNumber, int32_t global);
using ProcessEventFn = void(__thiscall*)(void* object, void* function, void* parms, void* result);
using FindFieldFn = void*(__fastcall*)(void* strct, const wchar_t* name);
using FindObjectFn = void*(__cdecl*)(void* cls, void* outer, const wchar_t* name, int32_t exactClass);
using SpawnFn = void*(__thiscall*)(void* spawner, void* cls, void* owner, const Vec3* location,
                                   const Rotator* rotation, int noCollisionFail, int32_t tagIndex, int32_t tagNumber,
                                   int32_t labelIndex, int32_t labelNumber);

constexpr int kAddNameIfMissing = 1;
constexpr int32_t kMaxPropertyOffset = 0x10000; // anything above is not an offset
constexpr float kRadiansPerUnit = 6.2831853f / kFullTurn;

uint8_t* g_base = nullptr;

uint8_t* bytes_of(void* object) { return static_cast<uint8_t*>(object); }

bool bytes_match(const uint8_t* at, const uint8_t* expected, size_t size) {
    __try {
        return memcmp(at, expected, size) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void* read_pointer(const void* at) {
    __try {
        return *static_cast<void* const*>(at);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* class_of(void* object) { return read_pointer(bytes_of(object) + patterns::kUObjectClassOffset); }

std::wstring widen(const char* text) {
    std::wstring wide;
    for (; *text; ++text) wide.push_back(static_cast<wchar_t>(static_cast<unsigned char>(*text)));
    return wide;
}

int32_t name_index_guarded(const wchar_t* text) {
    int32_t name[2] = {-1, 0}; // FName: index, number
    __try {
        function_at<FNameCtorFn>(patterns::kFNameCtorRva)(name, text, kAddNameIfMissing, 1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return name[0];
}

void* find_function_guarded(void* object, int32_t name) {
    __try {
        return function_at<FindFunctionFn>(patterns::kFindFunctionRva)(object, name, 0, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* find_field_guarded(void* strct, const wchar_t* name) {
    __try {
        return function_at<FindFieldFn>(patterns::kFindFieldRva)(strct, name);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// ProcessEvent silently skips a native function that has a number (Destroy, SetCollision and SetRotation do), so the
// number is hidden for the length of the call.
bool process_event_guarded(void* object, void* function, void* parms) {
    __try {
        auto* vtable = *static_cast<ProcessEventFn**>(object);
        auto* number = reinterpret_cast<uint16_t*>(bytes_of(function) + patterns::kFunctionNativeNumberOffset);
        const uint16_t savedNumber = *number;
        __try {
            *number = 0;
            vtable[patterns::kProcessEventVtableSlot](object, function, parms, nullptr);
        } __finally {
            *number = savedNumber;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The script function of that name on the object's class, cached per class. A class without it is logged once.
void* script_function(void* object, const char* function) {
    static std::map<std::pair<void*, int32_t>, void*> s_cache;
    void* cls = class_of(object);
    const int32_t name = name_index(function);
    if (!cls || name < 0) return nullptr;
    const auto key = std::make_pair(cls, name);
    const auto it = s_cache.find(key);
    if (it != s_cache.end()) return it->second;
    void* found = find_function_guarded(object, name);
    if (!found) log_line("%s: not on this object's class", function);
    return s_cache[key] = found;
}

// The offset of field `name` in a class or a function, or -1 when it is absent or not below `limit`.
int32_t field_offset(void* strct, const wchar_t* name, int32_t limit) {
    void* property = find_field_guarded(strct, name);
    if (!property) return -1;
    void* raw = read_pointer(bytes_of(property) + patterns::kPropertyOffsetOffset);
    const auto offset = static_cast<int32_t>(reinterpret_cast<intptr_t>(raw));
    return offset >= 0 && offset < limit ? offset : -1;
}

} // namespace

Heading heading_of(int32_t yaw) {
    const float radians = yaw * kRadiansPerUnit;
    return {cosf(radians), sinf(radians)};
}

void init() { g_base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)); }

uint8_t* address(uint32_t rva) { return g_base + rva; }

bool is_supported_build() {
    using namespace patterns;
    struct Check {
        const char* what;
        uint32_t rva;
        const uint8_t* expected;
        size_t size;
        size_t offset; // of the expected bytes from the function's start
    };
    const Check checks[] = {
        {"eventPlayerCalcView", kPlayerCalcViewRva, kPlayerCalcViewPrologue, sizeof kPlayerCalcViewPrologue, 0},
        {"FName constructor", kFNameCtorRva, kFNameCtorBody, sizeof kFNameCtorBody, kFNameCtorBodyOffset},
        {"FindFunction", kFindFunctionRva, kFindFunctionPrologue, sizeof kFindFunctionPrologue, 0},
        {"ProcessEvent", kProcessEventRva, kProcessEventPrologue, sizeof kProcessEventPrologue, 0},
        {"FindField", kFindFieldRva, kFindFieldBody, sizeof kFindFieldBody, kFindFieldBodyOffset},
        {"StaticFindObject", kStaticFindObjectRva, kStaticFindObjectHead, sizeof kStaticFindObjectHead,
         kStaticFindObjectHeadAt},
        {"StaticLoadObject", kStaticLoadObjectRva, kStaticFindObjectHead, sizeof kStaticFindObjectHead,
         kStaticFindObjectHeadAt},
        {"AActor::Spawn", kActorSpawnRva, kActorSpawnPrologue, sizeof kActorSpawnPrologue, 0},
    };
    for (const Check& check : checks) {
        if (bytes_match(address(check.rva) + check.offset, check.expected, check.size)) continue;
        log_line("%s does not match at RVA 0x%X: another build of the game - the demo stays off", check.what,
                 check.rva);
        return false;
    }
    return true;
}

int32_t name_index(const char* text) {
    static std::map<std::string, int32_t> s_cache;
    const auto it = s_cache.find(text);
    if (it != s_cache.end()) return it->second;
    return s_cache[text] = name_index_guarded(widen(text).c_str());
}

bool call(void* object, const char* function, void* parms) {
    void* found = object ? script_function(object, function) : nullptr;
    if (!found) return false;
    if (process_event_guarded(object, found, parms)) return true;
    log_line("%s FAULTED (caught)", function);
    return false;
}

int32_t property_offset(void* object, const wchar_t* property) {
    static std::map<std::pair<void*, const wchar_t*>, int32_t> s_cache; // the same few are asked for every frame
    void* cls = object ? class_of(object) : nullptr;
    if (!cls) return -1;
    const auto key = std::make_pair(cls, property);
    const auto it = s_cache.find(key);
    if (it != s_cache.end()) return it->second;
    return s_cache[key] = field_offset(cls, property, kMaxPropertyOffset);
}

int32_t param_offset(void* object, const char* function, const wchar_t* param) {
    void* found = object ? script_function(object, function) : nullptr;
    return found ? field_offset(found, param, kParmsSize) : -1;
}

void* object_property(void* object, const wchar_t* property) {
    const int32_t offset = property_offset(object, property);
    return offset >= 0 ? read_pointer(bytes_of(object) + offset) : nullptr;
}

void* find_object(const wchar_t* name) {
    void* const anyPackage = reinterpret_cast<void*>(-1);
    __try {
        const auto find = function_at<FindObjectFn>(patterns::kStaticFindObjectRva);
        void* found = find(nullptr, nullptr, name, 0);
        return found ? found : find(nullptr, anyPackage, name, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool read_pose(void* actor, Pose& pose) {
    const int32_t rotationAt = property_offset(actor, L"Rotation");
    const int32_t velocityAt = property_offset(actor, L"Velocity");
    if (rotationAt < 0 || velocityAt < 0) return false;
    __try {
        const uint8_t* bytes = bytes_of(actor);
        memcpy(&pose.location, bytes + patterns::kActorLocOffset, sizeof pose.location);
        pose.yaw = reinterpret_cast<const Rotator*>(bytes + rotationAt)->yaw & (kFullTurn - 1);
        memcpy(&pose.velocity, bytes + velocityAt, sizeof pose.velocity);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void* spawn_actor(void* spawner, void* cls, const Vec3& location, const Rotator& rotation) {
    __try {
        const auto spawn = function_at<SpawnFn>(patterns::kActorSpawnRva);
        return spawn(spawner, cls, nullptr, &location, &rotation, 1, 0, 0, 0, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

} // namespace engine
