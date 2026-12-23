#pragma once
#include "worldgen/biome.h"
#include "worldgen/canvas.h"

namespace bc {

constexpr int kTreeReach = 12;   // no tree extends further than this sideways

// Grows one tree (or mushroom, boulder, spire ...) standing on the ground block at (x, y, z).
void growTree(Canvas& c, TreeKind kind, int x, int y, int z, uint32_t seed);

// Rough outline for distant terrain: total height, canopy radius, and where the canopy starts as a share of the height.
struct TreeOutline { int height, radius; bool canopy; float base = 0.4f; };
TreeOutline treeOutline(TreeKind kind);
Wood treeWood(TreeKind kind);
bool isLarge(TreeKind kind);     // needs more room than its neighbours

}  // namespace bc
