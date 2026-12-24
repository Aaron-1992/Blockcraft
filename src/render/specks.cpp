#include "render/specks.h"

#include <cmath>

#include "game/session.h"
#include "render/actors.h"
#include "render/renderer.h"
#include "world/shapes.h"

namespace bc {

namespace { constexpr int kDrops = 9000, kRoof = 64; }

Specks::Specks(const Textures& t) : textures_(&t) {
    smokeLayer_ = t.layer("blocks/smoke");
    dropLayer_ = t.layer("blocks/raindrop");
    layout_.create();
    glVertexArrayElementBuffer(layout_.id(), gl::quadIndices().id());
    for (GLuint i = 0; i < 4; ++i) {
        glEnableVertexArrayAttrib(layout_.id(), i);
        if (i < 3) glVertexArrayAttribFormat(layout_.id(), i, 4, GL_FLOAT, GL_FALSE, i * 16);
        else glVertexArrayAttribIFormat(layout_.id(), i, 4, GL_INT, i * 16);
        glVertexArrayAttribBinding(layout_.id(), i, 0);
    }
    glVertexArrayBindingDivisor(layout_.id(), 0, 1);
    lines_.create();
    glVertexArrayElementBuffer(lines_.id(), gl::quadIndices().id());
    for (GLuint i = 0; i < 2; ++i) {
        glEnableVertexArrayAttrib(lines_.id(), i);
        glVertexArrayAttribFormat(lines_.id(), i, 4, GL_FLOAT, GL_FALSE, i * 16);
        glVertexArrayAttribBinding(lines_.id(), i, 0);
    }
    glVertexArrayBindingDivisor(lines_.id(), 0, 1);
    solid_ = gl::Shader("speck.vert", "speck.frag");
    soft_ = gl::Shader("speck.vert", "speck.frag", {"SOFT"});
    rain_ = gl::Shader("rain.vert", "rain.frag");
    line_ = gl::Shader("line.vert", "line.frag");
    roof_.make2D(GL_R32F, kRoof, kRoof, 1, GL_NEAREST, GL_REPEAT);
    cutout_.assign(size_t(t.count()), 0);
    for (const Block& b : BlockRegistry::get().all()) if (!hasFlag(b.first, kOpaque) && b.shape != Shape::Path) for (const FaceTexture& f : b.faces) cutout_[f.texture] = 1;
}

void Specks::collect(const Session& s, const View& view, const Scene& scene, gl::Stream& stream) {
    stream_ = stream.id();
    hard_.clear();
    puffs_.clear();
    edges_.clear();
    for (const Particle& p : s.particles.list) {
        const Vec3 r = p.pos - view.eye;
        if (dot(r, r) > 70.f * 70.f || !view.sees(r - Vec3{p.size, p.size, p.size}, r + Vec3{p.size, p.size, p.size})) continue;
        const float age = p.age / p.life;
        Speck k;
        const bool puff = p.kind == Particle::Puff;
        const float size = puff ? p.size * (0.7f + age * 1.8f) : p.kind == Particle::Glow ? p.size * (1.f - age * 0.7f) : p.size * std::min(1.f, (1.f - age) * 6.f);
        k.at = {r.x, r.y, r.z, size};
        k.colour = {p.colour.x, p.colour.y, p.colour.z, puff ? (1.f - age) * 0.55f : std::min(1.f, p.glow)};
        k.light = lightAt(s.world, p.pos);
        const int kind = (p.kind == Particle::Crumb || p.kind == Particle::Leaf) && cutout_[p.texture] ? int(Particle::Leaf) : int(p.kind);
        k.look[0] = kind; k.look[1] = p.texture; k.look[2] = p.u; k.look[3] = p.v;
        (puff ? puffs_ : hard_).push_back(k);
    }
    if (scene.outline && s.player.target && !s.player.dead()) {
        const World::Hit& t = *s.player.target;
        const DVec3 corner{double(t.pos.x), double(t.pos.y), double(t.pos.z)};
        const Vec3 o = corner - view.eye;
        int around = 0;
        for (int f = 0; f < 4; ++f) if (connectsTo(t.state, s.world.block(t.pos + IVec3{kFacingX[f], 0, kFacingZ[f]}))) around |= 1 << f;
        for (const Box& b : outlineBoxes(t.state, around)) {
            AABB a = b.aabb().shifted(o);
            for (int k = 0; k < 3; ++k) { a.min[k] -= 0.002f; a.max[k] += 0.002f; }
            for (int axis = 0; axis < 3; ++axis)
                for (int c = 0; c < 4; ++c) {
                    Vec3 p = a.min, q = a.min;
                    const int u = (axis + 1) % 3, v = (axis + 2) % 3;
                    if (c & 1) p[u] = q[u] = a.max[u];
                    if (c & 2) p[v] = q[v] = a.max[v];
                    q[axis] = a.max[axis];
                    edges_.push_back({{p.x, p.y, p.z, 0}, {q.x, q.y, q.z, 0}});
                }
        }
    }
    if (scene.debug & 1) {   // hitboxes: bodies, and the collision shapes of the blocks around the aim
        auto edgesOf = [&](const AABB& a) {
            for (int axis = 0; axis < 3; ++axis)
                for (int c = 0; c < 4; ++c) {
                    Vec3 p = a.min, q = a.min;
                    const int u = (axis + 1) % 3, v = (axis + 2) % 3;
                    if (c & 1) p[u] = q[u] = a.max[u];
                    if (c & 2) p[v] = q[v] = a.max[v];
                    q[axis] = a.max[axis];
                    edges_.push_back({{p.x, p.y, p.z, 0}, {q.x, q.y, q.z, 0}});
                }
        };
        auto bodyEdges = [&](const Body& b) { edgesOf(b.box().shifted(Vec3{b.pos - view.eye})); };
        bodyEdges(s.player.body);
        for (const Mob& m : s.creatures.all) bodyEdges(m.body);
        const IVec3 centre = s.player.target ? s.player.target->pos : (view.eye + lookDirection(scene.yaw, scene.pitch) * 3.f).floor();
        for (int dy = -1; dy <= 1; ++dy)
            for (int dz = -2; dz <= 2; ++dz)
                for (int dx = -2; dx <= 2; ++dx) {
                    const IVec3 p = centre + IVec3{dx, dy, dz};
                    const BlockState state = s.world.block(p);
                    if (!state) continue;
                    int around = 0;
                    for (int f = 0; f < 4; ++f) if (connectsTo(state, s.world.block(p + IVec3{kFacingX[f], 0, kFacingZ[f]}))) around |= 1 << f;
                    const Vec3 o = Vec3{DVec3{double(p.x), double(p.y), double(p.z)} - view.eye};
                    for (const Box& b : collisionBoxes(state, around)) edgesOf(b.aabb().shifted(o));
                }
    }
    if (scene.debug & 2) {   // chunk borders: verticals on the 16-block grid, squares on the section heights
        auto seg = [&](Vec3 a, Vec3 b) { edges_.push_back({{a.x, a.y, a.z, 0}, {b.x, b.y, b.z, 0}}); };
        const int y0 = (view.block.y & ~15) - 32;
        for (int gx = (view.block.x & ~15) - 48; gx <= view.block.x + 48; gx += 16)
            for (int gz = (view.block.z & ~15) - 48; gz <= view.block.z + 48; gz += 16)
                seg({float(gx - view.eye.x), float(y0 - view.eye.y), float(gz - view.eye.z)}, {float(gx - view.eye.x), float(y0 + 96 - view.eye.y), float(gz - view.eye.z)});
        for (int gy = y0; gy <= y0 + 96; gy += 16)
            for (int cx = (view.block.x & ~15) - 16; cx <= view.block.x + 16; cx += 16)
                for (int cz = (view.block.z & ~15) - 16; cz <= view.block.z + 16; cz += 16) {
                    const float x0 = float(cx - view.eye.x), z0 = float(cz - view.eye.z), y = float(gy - view.eye.y);
                    seg({x0, y, z0}, {x0 + 16, y, z0}); seg({x0 + 16, y, z0}, {x0 + 16, y, z0 + 16});
                    seg({x0 + 16, y, z0 + 16}, {x0, y, z0 + 16}); seg({x0, y, z0 + 16}, {x0, y, z0});
                }
    }
    auto put = [&](const auto& v, size_t& at) {
        if (v.empty()) return;
        at = stream.left() > v.size() * sizeof v[0] + 256 ? stream.write(v.data(), v.size(), 16) : SIZE_MAX;
    };
    put(hard_, hardAt_);
    put(puffs_, puffsAt_);
    put(edges_, edgesAt_);
    if (hardAt_ == SIZE_MAX) hard_.clear();
    if (puffsAt_ == SIZE_MAX) puffs_.clear();
    if (edgesAt_ == SIZE_MAX) edges_.clear();

    falling_ = s.weather.dry() ? 0.f : s.weather.rain;
    snow_ = s.weather.snows();
    if (falling_ > 0.01f) {
        static thread_local std::vector<float> top(kRoof * kRoof);
        for (int z = view.block.z - kRoof / 2; z < view.block.z + kRoof / 2; ++z)
            for (int x = view.block.x - kRoof / 2; x < view.block.x + kRoof / 2; ++x)
                top[size_t(floorMod(z, kRoof) * kRoof + floorMod(x, kRoof))] = float(s.world.top(x, z) + 1 - view.block.y);
        glTextureSubImage2D(roof_.id(), 0, 0, 0, kRoof, kRoof, GL_RED, GL_FLOAT, top.data());
    }
}

void Specks::drawSolid(const Mat4& look) const {
    if (hard_.empty()) return;
    textures_->colours().bind(0);
    solid_.use().set("uRight", Vec3{look.at(0, 0), look.at(1, 0), look.at(2, 0)}).set("uUp", Vec3{look.at(0, 1), look.at(1, 1), look.at(2, 1)});
    glBindVertexArray(layout_.id());
    glVertexArrayVertexBuffer(layout_.id(), 0, stream_, GLintptr(hardAt_), sizeof(Speck));
    glDisable(GL_CULL_FACE);
    glDrawElementsInstanced(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr, GLsizei(hard_.size()));
}

void Specks::drawLines(int height) const {
    if (edges_.empty()) return;
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_GEQUAL);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    line_.use().set("uThick", std::max(1.3f, float(height) / 620.f));
    glBindVertexArray(lines_.id());
    glVertexArrayVertexBuffer(lines_.id(), 0, stream_, GLintptr(edgesAt_), sizeof(Line));
    glDrawElementsInstanced(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr, GLsizei(edges_.size()));
}

void Specks::drawSoft(const Mat4& look) const {
    if (puffs_.empty() && falling_ <= 0.01f) return;
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    if (!puffs_.empty()) {
        textures_->colours().bind(0);
        soft_.use().set("uRight", Vec3{look.at(0, 0), look.at(1, 0), look.at(2, 0)}).set("uUp", Vec3{look.at(0, 1), look.at(1, 1), look.at(2, 1)}).set("uSmoke", smokeLayer_);
        glBindVertexArray(layout_.id());
        glVertexArrayVertexBuffer(layout_.id(), 0, stream_, GLintptr(puffsAt_), sizeof(Speck));
        glDrawElementsInstanced(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr, GLsizei(puffs_.size()));
    }
    if (falling_ > 0.01f) {
        roof_.bind(8);
        textures_->colours().bind(0);
        rain_.use().set("uSnow", snow_ ? 1 : 0).set("uDrop", snow_ ? smokeLayer_ : dropLayer_);
        glBindVertexArray(lines_.id());
        glVertexArrayVertexBuffer(lines_.id(), 0, stream_, 0, 0);   // the attributes are not read
        glDrawElements(GL_TRIANGLES, 6 * int(float(snow_ ? kDrops : kDrops * 3 / 4) * falling_), GL_UNSIGNED_INT, nullptr);
    }
    glDisable(GL_BLEND);
}

}  // namespace bc
