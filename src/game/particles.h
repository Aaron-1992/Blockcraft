// Crumbs, smoke, sparks, leaves, rain: small flat things that live for a moment and touch nothing.
#pragma once
#include <vector>

#include "core/random.h"
#include "world/world.h"

namespace bc {

struct Particle {
    enum Kind : uint8_t { Crumb, Puff, Glow, Drop, Flake, Heart, Leaf };
    DVec3 pos;
    Vec3 vel;
    float size = 0.1f, age = 0, life = 1;
    float fall = 0, drag = 0;               // pull downwards; share of its speed it loses per second
    Kind kind = Crumb;
    uint16_t texture = 0;                   // Crumb, Leaf: block texture
    uint8_t u = 0, v = 0;                   // the corner of the piece it shows, in texels
    Vec3 colour{1, 1, 1};
    float glow = 0;
    bool solid = true;                      // stops at blocks
};

class Particles {
public:
    static constexpr size_t kMost = 6000;
    void add(const Particle& p) { if (list.size() < kMost) list.push_back(p); }
    void crumbs(const World& world, IVec3 block, BlockState s, int count);          // the whole block falls apart
    void chip(const World& world, DVec3 at, Vec3 away, BlockState s, int count = 1);   // a little is knocked off
    void puff(DVec3 at, Vec3 colour, float size, int count, float spread, float rise = 0.4f);
    void sparks(DVec3 at, Vec3 colour, int count, float speed);
    void hearts(DVec3 at);
    void splash(DVec3 at, int count);
    void ambient(const World& world, DVec3 eye, float night);                       // flames, embers, falling petals, fireflies
    void update(const World& world, float dt);

    std::vector<Particle> list;
    Rng rng{7};
};

}  // namespace bc
