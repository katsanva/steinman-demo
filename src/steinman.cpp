#include "steinman.h"

#include "loader.h"
#include "log.h"

#include <cstring>

namespace steinman {

State g_state;

namespace {

constexpr float kSpawnDistance = 200.0f;
constexpr float kHeightAbovePawn = 90.0f; // his origin over the player pawn's
constexpr int32_t kLoopFlag = 8;          // kCAIF_EndBehaviorLoop in Actor.uc

// An engine class that plays animations and has no AI.
void* actor_class() {
    void* cls = engine::find_object(L"VengeanceShared.ReactiveAnimatedMesh");
    return cls ? cls : engine::find_object(L"ReactiveAnimatedMesh");
}

// The class blocks players by default.
void disable_collision() {
    struct {
        uint32_t collideActors, blockActors, blockPlayers;
        int32_t padding[3];
    } parms{};
    engine::call(g_state.actor, "SetCollision", &parms);
}

// SetSkeletalMesh changes what is drawn; LinkMesh would change only the property.
bool set_mesh(void* mesh) {
    const int32_t meshAt = engine::param_offset(g_state.actor, "SetSkeletalMesh", L"NewSkeletalMesh");
    if (meshAt < 0) return false;
    uint8_t parms[engine::kParmsSize] = {};
    memcpy(parms + meshAt, &mesh, sizeof mesh);
    return engine::call(g_state.actor, "SetSkeletalMesh", parms);
}

// With an empty Skins array the mesh is drawn in its own materials.
bool clear_skins() {
    const int32_t skinsAt = engine::property_offset(g_state.actor, L"Skins");
    if (skinsAt < 0) return false;
    uint8_t* count = static_cast<uint8_t*>(g_state.actor) + skinsAt + 4; // TArray: data, then count
    *reinterpret_cast<int32_t*>(count) = 0;
    return true;
}

// Rebuilds the actor's animation members for the new skeleton. `capabilities` is -1 when the actor did not give them.
bool rebuild_animation_members(int32_t& capabilities) {
    capabilities = -1;
    const int32_t resultAt = engine::param_offset(g_state.actor, "GetDesiredAnimationCapabilities", L"ReturnValue");
    const int32_t inputAt = engine::param_offset(g_state.actor, "RecreateActorAnimationMembers", L"capabilities");
    if (resultAt < 0 || inputAt < 0) return false;
    uint8_t getParms[engine::kParmsSize] = {}, recreateParms[engine::kParmsSize] = {};
    if (engine::call(g_state.actor, "GetDesiredAnimationCapabilities", getParms))
        memcpy(&capabilities, getParms + resultAt, sizeof capabilities);
    memcpy(recreateParms + inputAt, &capabilities, sizeof capabilities);
    return capabilities >= 0 && engine::call(g_state.actor, "RecreateActorAnimationMembers", recreateParms);
}

void dress_as_steinman(void* mesh) {
    const bool meshSet = set_mesh(mesh);
    const bool skinsCleared = clear_skins();
    int32_t capabilities = -1;
    const bool rebuilt = rebuild_animation_members(capabilities);
    log_line("spawn: SetSkeletalMesh %s, Skins %s, capabilities 0x%X, animation members %s",
             meshSet ? "ran" : "FAILED", skinsCleared ? "emptied" : "not found", capabilities,
             rebuilt ? "rebuilt" : "NOT rebuilt");
}

} // namespace

engine::Vec3 point_ahead_of(const engine::Pose& player, float distance) {
    const engine::Heading ahead = engine::heading_of(player.yaw);
    return {player.location.x + ahead.x * distance, player.location.y + ahead.y * distance,
            player.location.z + kHeightAbovePawn};
}

void spawn(void* playerPawn) {
    void* mesh = loader::steinman_mesh();
    if (!mesh) {
        log_line("spawn: the model did not load from 1-Medical - refused");
        return;
    }
    despawn();
    void* cls = actor_class();
    engine::Pose player;
    if (!cls || !engine::read_pose(playerPawn, player)) {
        log_line("spawn: class %p, mesh %p - refused", cls, mesh);
        return;
    }
    const engine::Vec3 location = point_ahead_of(player, kSpawnDistance);
    const engine::Rotator facingPlayer{0, (player.yaw + engine::kFullTurn / 2) & (engine::kFullTurn - 1), 0};
    g_state.actor = engine::spawn_actor(playerPawn, cls, location, facingPlayer);
    log_line("spawn at (%.0f %.0f %.0f): actor %p", location.x, location.y, location.z, g_state.actor);
    if (!g_state.actor) return;
    g_state.level = engine::object_property(playerPawn, L"Level");
    disable_collision();
    dress_as_steinman(mesh);
    play(kIdleClip);
}

void despawn() {
    if (!g_state.actor) return;
    int32_t destroyed[engine::kParmsSize / 4] = {}; // the first is the return value: Destroy takes no parameters
    const bool ran = engine::call(g_state.actor, "Destroy", destroyed);
    log_line("despawn %p: Destroy %s", g_state.actor, !ran ? "FAILED" : destroyed[0] ? "ran" : "REFUSED");
    g_state = {};
}

void forget_if_level_changed(void* playerPawn) {
    if (!g_state.actor || engine::object_property(playerPawn, L"Level") == g_state.level) return;
    log_line("another level: the spawned actor is gone");
    g_state = {};
}

void play(const char* clip) {
    g_state.clip = clip;
    const int32_t nameAt = engine::param_offset(g_state.actor, "PlayAnimationOnChannel", L"AnimationName");
    const int32_t flagsAt = engine::param_offset(g_state.actor, "PlayAnimationOnChannel", L"Flags");
    const int32_t resultAt = engine::param_offset(g_state.actor, "PlayAnimationOnChannel", L"ReturnValue");
    const int32_t name[2] = {engine::name_index(clip), 0}; // FName: index, number
    if (nameAt < 0 || flagsAt < 0 || resultAt < 0 || name[0] < 0) {
        log_line("play %s: refused (offsets %d %d %d, name %d)", clip, nameAt, flagsAt, resultAt, name[0]);
        return;
    }
    uint8_t parms[engine::kParmsSize] = {}; // the channel stays 0
    memcpy(parms + nameAt, name, sizeof name);
    memcpy(parms + flagsAt, &kLoopFlag, sizeof kLoopFlag);
    const bool ran = engine::call(g_state.actor, "PlayAnimationOnChannel", parms);
    int32_t handle = 0;
    memcpy(&handle, parms + resultAt, sizeof handle);
    log_line("play %s: %s, handle %d%s", clip, ran ? "ran" : "FAILED", handle,
             handle > 0 ? "" : " (this map's AggressorBabyJane package lacks the clip)");
}

} // namespace steinman
