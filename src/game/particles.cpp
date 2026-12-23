#include "game/particles.h"

#include "world/shapes.h"

namespace bc {
namespace {

// The colour of the land for textures that take it on.
Vec3 tintAt(const World& world, IVec3 p, Tint t) {
    if (t == Tint::None) return {1, 1, 1};
    const Chunk* c = world.chunkAt(p.x, p.z);
    if (!c) return {1, 1, 1};
    const auto& table = t == Tint::Grass ? c->tints.grass : t == Tint::Foliage ? c->tints.foliage : c->tints.water;
    const uint32_t v = table[size_t((p.z & 31) / 8 * 5 + (p.x & 31) / 8)];
    return {float(v & 255) / 255.f, float(v >> 8 & 255) / 255.f, float(v >> 16 & 255) / 255.f};
}

}  // namespace

void Particles::chip(const World& world, DVec3 at, Vec3 away, BlockState s, int count) {
    const FaceTexture f = blockOf(blockOf(s).first == B.grass ? B.dirt : s).faces[0];
    const Vec3 tint = tintAt(world, at.floor(), f.tint);
    for (int i = 0; i < count; ++i) {
        Particle p;
        p.pos = at;
        p.vel = away * rng.range(0.6f, 1.8f) + Vec3{rng.range(-1.f, 1.f), rng.range(0.2f, 1.8f), rng.range(-1.f, 1.f)};
        p.size = rng.range(0.035f, 0.075f);
        p.life = rng.range(0.4f, 1.1f);
        p.fall = 16.f;
        p.texture = f.texture;
        p.u = uint8_t(rng.range(0, 12));
        p.v = uint8_t(rng.range(0, 12));
        p.colour = tint;
        add(p);
    }
}

void Particles::crumbs(const World& world, IVec3 b, BlockState s, int count) {
    for (int i = 0; i < count; ++i) {
        const Vec3 o{rng.unit(), rng.unit(), rng.unit()};
        chip(world, DVec3{double(b.x), double(b.y), double(b.z)} + o, (o - Vec3{0.5f, 0.4f, 0.5f}) * 2.f, s);
    }
}

void Particles::puff(DVec3 at, Vec3 colour, float size, int count, float spread, float rise) {
    for (int i = 0; i < count; ++i) {
        Particle p;
        p.kind = Particle::Puff;
        p.pos = at + Vec3{rng.range(-spread, spread), rng.range(-spread, spread), rng.range(-spread, spread)};
        p.vel = Vec3{rng.range(-0.3f, 0.3f), rng.range(0.4f, 1.f) * rise * 2.f, rng.range(-0.3f, 0.3f)} + (p.pos - at) * 1.5f;
        p.size = size * rng.range(0.7f, 1.4f);
        p.life = rng.range(0.7f, 1.8f);
        p.drag = 0.7f;
        p.colour = colour * rng.range(0.8f, 1.1f);
        p.solid = false;
        add(p);
    }
}

void Particles::sparks(DVec3 at, Vec3 colour, int count, float speed) {
    for (int i = 0; i < count; ++i) {
        Particle p;
        p.kind = Particle::Glow;
        p.pos = at;
        p.vel = normalize(Vec3{rng.range(-1.f, 1.f), rng.range(-0.4f, 1.f), rng.range(-1.f, 1.f)}) * rng.range(0.3f, 1.f) * speed;
        p.size = rng.range(0.03f, 0.07f);
        p.life = rng.range(0.4f, 1.3f);
        p.fall = 7.f;
        p.drag = 0.4f;
        p.colour = colour;
        p.glow = 6.f;
        add(p);
    }
}

void Particles::hearts(DVec3 at) {
    for (int i = 0; i < 6; ++i) {
        Particle p;
        p.kind = Particle::Heart;
        p.pos = at + Vec3{rng.range(-0.5f, 0.5f), rng.range(-0.1f, 0.5f), rng.range(-0.5f, 0.5f)};
        p.vel = {0, rng.range(0.4f, 0.9f), 0};
        p.size = 0.16f;
        p.life = rng.range(0.8f, 1.4f);
        p.colour = {0.86f, 0.10f, 0.12f};
        p.solid = false;
        add(p);
    }
}

void Particles::splash(DVec3 at, int count) {
    for (int i = 0; i < count; ++i) {
        Particle p;
        p.kind = Particle::Drop;
        p.pos = at + Vec3{rng.range(-0.35f, 0.35f), 0.05f, rng.range(-0.35f, 0.35f)};
        p.vel = {rng.range(-1.8f, 1.8f), rng.range(1.5f, 4.2f), rng.range(-1.8f, 1.8f)};
        p.size = rng.range(0.03f, 0.06f);
        p.life = rng.range(0.4f, 0.9f);
        p.fall = 16.f;
        p.colour = {0.72f, 0.84f, 0.92f};
        add(p);
    }
}

// Looks at random blocks nearby; those that burn, drip or bloom let something go.
void Particles::ambient(const World& world, DVec3 eye, float night) {
    const IVec3 e = eye.floor();
    for (int i = 0; i < 220; ++i) {
        const int reach = i < 110 ? 9 : 22;
        const IVec3 p{e.x + rng.range(-reach, reach), e.y + rng.range(-reach / 2, reach / 2), e.z + rng.range(-reach, reach)};
        const BlockState s = world.block(p);
        const DVec3 at{double(p.x), double(p.y), double(p.z)};
        const StateInfo& si = info(s);
        if (s == 0) {   // fireflies over warm meadows, spores in the depths
            if (night > 0.6f && reach == 22 && rng.chance(0.02f) && world.light(p) >> 12 > 9) {
                const BlockState below = world.block({p.x, p.y - 2, p.z});
                if (below != B.grass && !hasFlag(below, kPlant)) continue;
                Particle g;
                g.kind = Particle::Glow;
                g.pos = at + Vec3{rng.unit(), rng.unit(), rng.unit()};
                g.vel = {rng.range(-0.3f, 0.3f), rng.range(-0.05f, 0.15f), rng.range(-0.3f, 0.3f)};
                g.size = 0.035f;
                g.life = rng.range(2.f, 5.f);
                g.colour = {0.75f, 1.f, 0.25f};
                g.glow = 3.f;
                add(g);
            }
            continue;
        }
        if (si.shape == Shape::Torch) {
            Vec3 tip{0.5f, 0.68f, 0.5f};
            if (si.meta) tip = Vec3{0.5f + float(kFacingX[si.meta - 1]) * 0.25f, 0.86f, 0.5f + float(kFacingZ[si.meta - 1]) * 0.25f};
            Particle f;
            f.kind = Particle::Glow;
            f.pos = at + tip + Vec3{rng.range(-0.03f, 0.03f), 0, rng.range(-0.03f, 0.03f)};
            f.vel = {0, rng.range(0.15f, 0.45f), 0};
            f.size = 0.045f;
            f.life = rng.range(0.4f, 0.8f);
            f.colour = {1.f, 0.55f, 0.16f};
            f.glow = 4.f;
            add(f);
            if (rng.chance(0.4f)) puff(at + tip + Vec3{0, 0.12f, 0}, {0.10f, 0.10f, 0.10f}, 0.05f, 1, 0.02f, 0.35f);
        } else if (blockOf(s).first == B.furnaceLit) {
            const int f = si.meta;
            const Vec3 mouth{0.5f + float(kFacingX[f]) * 0.55f + (kFacingX[f] ? 0 : rng.range(-0.25f, 0.25f)), rng.range(0.15f, 0.45f), 0.5f + float(kFacingZ[f]) * 0.55f + (kFacingZ[f] ? 0 : rng.range(-0.25f, 0.25f))};
            sparks(at + mouth, {1.f, 0.5f, 0.12f}, 1, 0.5f);
            puff(at + mouth, {0.12f, 0.12f, 0.12f}, 0.08f, 1, 0.05f, 0.5f);
        } else if (hasFlag(s, kLava) && rng.chance(0.12f) && world.block({p.x, p.y + 1, p.z}) == 0) {
            sparks(at + Vec3{rng.unit(), 1.f, rng.unit()}, {1.f, 0.42f, 0.08f}, 1, 3.5f);
        } else if (si.shape == Shape::Leaves && world.block({p.x, p.y - 1, p.z}) == 0) {
            const bool petals = blockOf(s).first == B.wood[Cherry].leaves, maple = blockOf(s).first == B.wood[Maple].leaves;
            if (!rng.chance(petals ? 0.6f : maple ? 0.35f : 0.03f)) continue;
            Particle l;
            l.kind = Particle::Leaf;
            l.pos = at + Vec3{rng.unit(), -0.05f, rng.unit()};
            l.vel = {rng.range(-0.5f, 0.7f), -0.5f, rng.range(-0.5f, 0.5f)};
            l.size = 0.07f;
            l.life = rng.range(4.f, 9.f);
            l.fall = 0.35f;
            l.drag = 0.35f;
            const FaceTexture f = blockOf(s).faces[0];
            l.texture = f.texture;
            l.u = uint8_t(rng.range(0, 12));
            l.v = uint8_t(rng.range(0, 12));
            l.colour = tintAt(world, p, f.tint);
            add(l);
        } else if (hasFlag(s, kOpaque) && rng.chance(0.03f) && world.block({p.x, p.y - 1, p.z}) == 0 && hasFlag(world.block({p.x, p.y + 1, p.z}), kWater)) {
            Particle d;   // wet ceilings drip
            d.kind = Particle::Drop;
            d.pos = at + Vec3{rng.unit(), -0.03f, rng.unit()};
            d.size = 0.035f;
            d.life = 3.f;
            d.fall = 12.f;
            d.colour = {0.6f, 0.75f, 0.85f};
            add(d);
        }
    }
}

void Particles::update(const World& world, float dt) {
    size_t kept = 0;
    for (Particle& p : list) {
        p.age += dt;
        if (p.age >= p.life) continue;
        p.vel.y -= p.fall * dt;
        p.vel = p.vel * std::exp(-p.drag * dt);
        if (p.kind == Particle::Leaf) { p.vel.x += std::sin(p.age * 3.1f + p.life * 9.f) * dt * 1.2f; p.vel.z += std::cos(p.age * 2.3f + p.life * 5.f) * dt * 1.2f; }
        if (p.kind == Particle::Glow && p.fall == 0 && p.life > 2.f) { p.vel.x += std::sin(p.age * 2.3f + p.life * 17.f) * dt; p.vel.y += std::cos(p.age * 1.9f + p.life * 7.f) * dt * 0.4f; p.vel.z += std::cos(p.age * 2.7f + p.life * 11.f) * dt; }
        const DVec3 to = p.pos + p.vel * dt;
        if (p.solid && hasFlag(world.block(to.floor()), kFullCube)) {
            p.vel = {0, 0, 0};
            if (p.kind == Particle::Drop) continue;
        } else p.pos = to;
        list[kept++] = p;
    }
    list.resize(kept);
}

}  // namespace bc
