#pragma once
// The way into the game's engine: the build check, script functions and properties by name, object lookup, spawning.
// Every call that enters the engine is guarded: a fault there comes back as a null, a false or a -1.

#include "patterns.h"

#include <cstddef>
#include <cstdint>

namespace engine {

struct Vec3 {
    float x, y, z;
};

// Angles in the engine's units: kFullTurn is 360 degrees.
struct Rotator {
    int32_t pitch, yaw, roll;
};
inline constexpr int32_t kFullTurn = 0x10000;

struct Pose {
    Vec3 location;
    int32_t yaw;
    Vec3 velocity;
};

// The unit vector a yaw looks along, on the ground plane.
struct Heading {
    float x, y;
};
Heading heading_of(int32_t yaw);

// Takes the exe's base address. Call it before anything else here.
void init();

// Compares the bytes at the engine functions in patterns.h, and logs the first one that differs.
bool is_supported_build();

uint8_t* address(uint32_t rva);

template <typename Fn>
Fn function_at(uint32_t rva) {
    return reinterpret_cast<Fn>(address(rva));
}

// The size of the parameter blocks this plugin passes to script functions: more than any of them takes.
inline constexpr int32_t kParmsSize = 64;

// The FName index of `text`, added to the engine's name table when absent; -1 on a fault.
int32_t name_index(const char* text);

// Runs script function `function` on `object`. `parms` is zero-filled apart from the inputs and at least as large as
// the function's ParmsSize.
bool call(void* object, const char* function, void* parms);

// Byte offsets of a property in `object`, and of a parameter in a script function's block; -1 when there is none.
// `property` must be a string literal: the cache keeps its address.
int32_t property_offset(void* object, const wchar_t* property);
int32_t param_offset(void* object, const char* function, const wchar_t* param);

// The object an object property points to, or null.
void* object_property(void* object, const wchar_t* property);

// An object that is already loaded, by its short name or full path, or null.
void* find_object(const wchar_t* name);

bool read_pose(void* actor, Pose& pose);

// AActor::Spawn: a new actor of `cls`, or null.
void* spawn_actor(void* spawner, void* cls, const Vec3& location, const Rotator& rotation);

} // namespace engine
