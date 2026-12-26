#pragma once
// The spawned Dr. Steinman: a plain animated mesh actor with his model, no AI and no collision.

#include "engine.h"

#include <string>

namespace steinman {

struct State {
    void* actor = nullptr; // null when he is not spawned
    void* level = nullptr; // the level he was spawned in
    bool following = false;
    std::string clip; // the animation last started
};
extern State g_state;

inline constexpr const char* kIdleClip = "ME_Fidget_A_idle";

// Loads the model if needed and spawns him in front of the player, facing the player and idling. Replaces an earlier
// one.
void spawn(void* playerPawn);
void despawn();

// A level load destroys him with the level: forgets him when the player is in another one.
void forget_if_level_changed(void* playerPawn);

// Starts an animation clip, looped.
void play(const char* clip);

// The point `distance` units ahead of the player, at the height that puts his feet on the floor.
engine::Vec3 point_ahead_of(const engine::Pose& player, float distance);

} // namespace steinman
