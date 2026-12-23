// Pictures of the land from above, for the world menu and tools/worldmap.
#pragma once
#include <vector>

#include "worldgen/terrain.h"

namespace bc {

// width x height pixels of three bytes; the upper left one shows block x0, z0, each is `step` blocks wide.
std::vector<uint8_t> drawMap(const Terrain& t, int x0, int z0, int width, int height, int step);

}  // namespace bc
