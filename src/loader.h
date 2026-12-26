#pragma once

namespace loader {

// Steinman's skeletal mesh: the one already loaded (a map that has him), or loaded from the 1-Medical map together
// with its animation package. Null when that failed.
void* steinman_mesh();

} // namespace loader
