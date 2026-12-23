#include "game/body.h"

#include "world/shapes.h"

namespace bc {
namespace {

constexpr float kGap = 1e-4f;

float clip(const std::vector<AABB>& walls, const AABB& me, int axis, float d) {
    const int a = (axis + 1) % 3, b = (axis + 2) % 3;
    for (const AABB& w : walls) {
        if (me.max[a] <= w.min[a] + kGap || me.min[a] >= w.max[a] - kGap || me.max[b] <= w.min[b] + kGap || me.min[b] >= w.max[b] - kGap) continue;
        if (d > 0 && me.max[axis] <= w.min[axis] + kGap) d = std::min(d, std::max(0.f, w.min[axis] - me.max[axis]));
        if (d < 0 && me.min[axis] >= w.max[axis] - kGap) d = std::max(d, std::min(0.f, w.max[axis] - me.min[axis]));
    }
    return d;
}

// Goes along the axes one after the other and returns how far it got.
Vec3 slide(const std::vector<AABB>& walls, AABB me, Vec3 d) {
    Vec3 done;
    const bool xFirst = std::fabs(d.x) > std::fabs(d.z);
    for (const int axis : {1, xFirst ? 0 : 2, xFirst ? 2 : 0}) {
        done[axis] = clip(walls, me, axis, d[axis]);
        me.min[axis] += done[axis];
        me.max[axis] += done[axis];
    }
    return done;
}

std::vector<AABB>& wallsAround(const World& world, const Body& b, Vec3 d, float up) {
    static thread_local std::vector<AABB> walls;
    walls.clear();
    const AABB me = b.box();
    const Vec3 lo{me.min.x + std::min(d.x, 0.f) - 0.1f, me.min.y + std::min(d.y, 0.f) - 1.1f, me.min.z + std::min(d.z, 0.f) - 0.1f};   // fences reach up from below
    const Vec3 hi{me.max.x + std::max(d.x, 0.f) + 0.1f, me.max.y + std::max(d.y, 0.f) + up + 0.1f, me.max.z + std::max(d.z, 0.f) + 0.1f};
    world.collect((b.pos + lo).floor(), (b.pos + hi).floor(), b.pos, walls);
    return walls;
}

}  // namespace

void moveBody(const World& world, Body& b, float dt, bool careful) {
    Vec3 d = b.vel * dt;
    const std::vector<AABB>& walls = wallsAround(world, b, d, b.step);
    const AABB me = b.box();
    if (careful && b.grounded && d.y <= 0) {
        auto holds = [&](float x, float z) { return clip(walls, me.shifted({x, 0, z}), 1, -0.65f) > -0.64f; };
        for (int k = 0; k < 20 && !holds(d.x, 0); ++k) d.x *= k < 19 ? 0.8f : 0.f;
        for (int k = 0; k < 20 && !holds(d.x, d.z); ++k) d.z *= k < 19 ? 0.8f : 0.f;
    }
    Vec3 done = slide(walls, me, d);
    const bool ground = d.y < 0 && done.y > d.y + 1e-6f;
    bool stuck = std::fabs(done.x - d.x) > 1e-5f || std::fabs(done.z - d.z) > 1e-5f;
    if (stuck && b.step > 0 && (ground || b.grounded)) {   // up the step, along, down again
        const float up = clip(walls, me, 1, b.step);
        const AABB high = me.shifted({0, up, 0});
        const Vec3 along = slide(walls, high, {d.x, 0, d.z});
        if (along.x * along.x + along.z * along.z > done.x * done.x + done.z * done.z + 1e-6f) {
            const float down = clip(walls, high.shifted({along.x, 0, along.z}), 1, -up);
            done = {along.x, up + down, along.z};
            stuck = std::fabs(done.x - d.x) > 1e-5f || std::fabs(done.z - d.z) > 1e-5f;
        }
    }
    b.pos += done;
    if (ground) {   // exactly onto the edge, so that floor() names the block above it
        const double edge = std::round(b.pos.y * 16) / 16;
        if (std::fabs(edge - b.pos.y) < 1e-3) b.pos.y = edge;
    }
    b.grounded = ground;
    b.blocked = stuck;
    if (std::fabs(done.x - d.x) > 1e-5f) b.vel.x = 0;
    if (std::fabs(done.z - d.z) > 1e-5f) b.vel.z = 0;
    if (std::fabs(done.y - d.y) > 1e-5f) b.vel.y = 0;
}

bool fits(const World& world, const Body& b, DVec3 at) {
    Body t = b;
    t.pos = at;
    const std::vector<AABB>& walls = wallsAround(world, t, {}, 0);
    AABB me = t.box();
    me.min = me.min + Vec3{kGap, kGap, kGap};
    me.max = me.max - Vec3{kGap, kGap, kGap};
    for (const AABB& w : walls) if (w.overlaps(me)) return false;
    return true;
}

void feelSurroundings(const World& world, Body& b) {
    const IVec3 feet = b.pos.floor();
    b.wet = 0;
    b.inLava = b.climbing = false;
    for (int y = feet.y, end = int(std::floor(b.pos.y + double(b.height))); y <= end; ++y) {
        const BlockState s = world.block({feet.x, y, feet.z});
        if (hasFlag(s, kClimbable) && y <= feet.y + 1) b.climbing = true;
        if (!hasFlag(s, kWater | kLava)) continue;
        const bool more = hasFlag(world.block({feet.x, y + 1, feet.z}), info(s).flags & (kWater | kLava));
        const float surface = more ? 1.f : info(s).shape == Shape::Liquid ? liquidHeight(s) : 14.f / 16.f;
        const float depth = float(double(y) + double(surface) - b.pos.y);
        if (depth <= 0) continue;
        if (hasFlag(s, kLava)) b.inLava = true;
        else b.wet = std::min(1.f, depth / b.height);
    }
}

float hitBox(Vec3 from, Vec3 dir, const AABB& box, float reach) {
    float in = 0, out = reach;
    for (int a = 0; a < 3; ++a) {
        if (std::fabs(dir[a]) < 1e-7f) {
            if (from[a] < box.min[a] || from[a] > box.max[a]) return -1;
            continue;
        }
        float near = (box.min[a] - from[a]) / dir[a], far = (box.max[a] - from[a]) / dir[a];
        if (near > far) std::swap(near, far);
        in = std::max(in, near);
        out = std::min(out, far);
        if (in > out) return -1;
    }
    return in;
}

}  // namespace bc
