#include "follow.h"

#include "engine.h"
#include "log.h"
#include "steinman.h"

#include <windows.h>

#include <cmath>
#include <cstring>

namespace follow {
namespace {

constexpr float kDistanceAhead = 150.0f;

// Player speeds in units per second: below kWalkSpeed he idles, from kRunSpeed he runs.
constexpr float kWalkSpeed = 20.0f;
constexpr float kRunSpeed = 260.0f;

// The pawn's velocity reads 0 on single frames while it moves, so a stop counts only after both of these.
constexpr int kMinRestFrames = 3;
constexpr ULONGLONG kMinRestMs = 400;

// The player's movement on the ground, split along the direction the player faces.
struct Motion {
    float forward; // negative: backward
    float right;   // negative: left
    float speed;
};

Motion motion_of(const engine::Pose& player) {
    const engine::Heading ahead = engine::heading_of(player.yaw);
    const float forward = player.velocity.x * ahead.x + player.velocity.y * ahead.y;
    const float right = player.velocity.y * ahead.x - player.velocity.x * ahead.y;
    return {forward, right, sqrtf(forward * forward + right * right)};
}

const char* clip_for(const Motion& motion) {
    if (motion.speed < kWalkSpeed) return steinman::kIdleClip;
    if (motion.speed < kRunSpeed) return "ME_WalkFWD_A_idle";
    if (fabsf(motion.forward) >= fabsf(motion.right))
        return motion.forward > 0 ? "ME_runFWD_A_agg" : "ME_runBWD_A_agg";
    return motion.right > 0 ? "ME_runRIGHT_A_agg" : "ME_runLEFT_A_agg";
}

// True while the player has stopped, but not for long enough to call it a stop.
bool is_brief_stop(float speed) {
    static ULONGLONG s_movedAt = 0;
    static int s_restFrames = 0;
    const ULONGLONG now = GetTickCount64();
    if (speed >= kWalkSpeed) {
        s_movedAt = now;
        s_restFrames = 0;
        return false;
    }
    return ++s_restFrames < kMinRestFrames || now - s_movedAt < kMinRestMs;
}

void place_ahead_of(const engine::Pose& player) {
    void* actor = steinman::g_state.actor;
    // Actor.SetLocation refuses this actor; writing the Location field alone moves what is drawn.
    const engine::Vec3 location = steinman::point_ahead_of(player, kDistanceAhead);
    memcpy(static_cast<uint8_t*>(actor) + patterns::kActorLocOffset, &location, sizeof location);
    struct {
        engine::Rotator rotation;
        uint32_t result;
        int32_t padding[3];
    } parms{{0, player.yaw, 0}, 0, {}};
    engine::call(actor, "SetRotation", &parms);
}

} // namespace

void toggle() {
    steinman::State& state = steinman::g_state;
    state.following = state.actor && !state.following;
    log_line("follow %s", state.following ? "on" : state.actor ? "off" : "off (nothing spawned: F6 first)");
}

void update(void* playerPawn) {
    if (!steinman::g_state.following) return;
    engine::Pose player;
    if (!engine::read_pose(playerPawn, player)) return;
    place_ahead_of(player);
    const Motion motion = motion_of(player);
    if (is_brief_stop(motion.speed)) return; // the current clip plays on
    const char* clip = clip_for(motion);
    if (steinman::g_state.clip == clip) return;
    log_line("follow: speed %.0f uu/s -> %s", motion.speed, clip);
    steinman::play(clip);
}

} // namespace follow
