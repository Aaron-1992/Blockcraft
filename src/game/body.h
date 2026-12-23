// Boxes that move through the world: the player, creatures, things lying about.
#pragma once
#include "world/world.h"

namespace bc {

struct Body {
    DVec3 pos, last;                                 // middle of the feet; last = one tick ago, for smooth drawing
    Vec3 vel;                                        // blocks per second
    float width = 0.6f, height = 1.8f;
    float step = 0;                                  // ledges it climbs without jumping
    bool grounded = false, blocked = false;          // stood on something, ran into something during the last move
    bool climbing = false, inLava = false;
    float wet = 0;                                   // part of its height that is under water

    AABB box() const { const float r = width * 0.5f; return {{-r, 0, -r}, {r, height, r}}; }   // relative to pos
    DVec3 between(float t) const { return {last.x + (pos.x - last.x) * double(t), last.y + (pos.y - last.y) * double(t), last.z + (pos.z - last.z) * double(t)}; }
    DVec3 middle() const { return pos + Vec3{0, height * 0.5f, 0}; }
};

// Moves by vel * dt and stops at walls. With `careful` it does not walk off edges.
void moveBody(const World& world, Body& b, float dt, bool careful = false);
bool fits(const World& world, const Body& b, DVec3 at);
// Fills in wet, inLava and climbing.
void feelSurroundings(const World& world, Body& b);

// Where a ray enters a box, as a distance along it; negative when it misses.
float hitBox(Vec3 from, Vec3 dir, const AABB& box, float reach);

}  // namespace bc
