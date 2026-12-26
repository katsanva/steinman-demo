#pragma once
// Following: Steinman stays in front of the player and walks, runs or idles as the player moves.

namespace follow {

void toggle();

// Once a frame; does nothing while following is off.
void update(void* playerPawn);

} // namespace follow
