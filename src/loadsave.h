#pragma once

namespace loadsave {

// -loadsave=<name> on the game's command line: loads that saved game. The game has no switch of its own for it.
// Call it every frame; it acts on the first one.
void run_once();

} // namespace loadsave
