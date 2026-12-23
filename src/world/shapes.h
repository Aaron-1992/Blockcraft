// The boxes blocks are made of, in sixteenths of a block. One source for drawing, collision and picking.
//
// Meaning of the states ("facing" is 0 north, 1 east, 2 south, 3 west: the way the player looked when placing it):
//   Slab 0 bottom, 1 top, 2 double       Stairs   facing | top << 2            Door  facing | open << 2 | upper << 3
//   Trapdoor facing | open << 2 | top << 3   Ladder, Vine, Chest  facing        Bed   facing | head << 2
//   Torch 0 standing, 1 + facing on a wall   Layer  height - 1 of 8             Lantern 0 standing, 1 hanging
//   Spike thickness 0..3 | upward << 2   Cluster  the face it grows towards     Liquid 0 source, 1..7 flowing, 8 falling
#pragma once
#include "core/math.h"
#include "world/block.h"

namespace bc {

struct Box {
    uint8_t x0, y0, z0, x1, y1, z1;
    AABB aabb() const { constexpr float s = 1.f / 16.f; return {{float(x0) * s, float(y0) * s, float(z0) * s}, {float(x1) * s, float(y1) * s, float(z1) * s}}; }
};

struct BoxList {
    Box box[8];
    int count = 0;
    void add(Box b) { box[count++] = b; }
    const Box* begin() const { return box; }
    const Box* end() const { return box + count; }
};

// Fences, walls and panes reach out to their neighbours: bit i = connected towards facing i.
bool connectsTo(BlockState self, BlockState neighbour);

BoxList modelBoxes(BlockState s, int connections);       // what is drawn; empty for cubes, plants and liquids
BoxList collisionBoxes(BlockState s, int connections);   // what stops bodies
BoxList outlineBoxes(BlockState s, int connections);     // what the crosshair can hit

// Height of a liquid's surface, 0..1, ignoring its neighbours.
inline float liquidHeight(BlockState s) { const int m = info(s).meta; return m == 0 ? 14.f / 16.f : m >= 8 ? 1.f : (14.f - float(m) * 1.75f) / 16.f; }

}  // namespace bc
