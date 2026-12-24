// Pictures of the land from above, for the world menu and tools/worldmap.
#pragma once
#include <vector>

#include "worldgen/terrain.h"

namespace bc {

// width x height pixels of three bytes; the upper left one shows block x0, z0, each is `step` blocks wide.
std::vector<uint8_t> drawMap(const Terrain& t, int x0, int z0, int width, int height, int step);

// The whole planet at once, seen from space: the flat picture above, bent around a sphere and lit by one sun.
// drawPlanet is what the world menu shows before anybody zooms in.
void drawPlanet(const Terrain& t, std::vector<uint8_t>& rgb, int width, int height);

}  // namespace bc
