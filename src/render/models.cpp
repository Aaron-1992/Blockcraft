#include "render/models.h"

#include "core/log.h"

namespace bc {
namespace {

constexpr uint32_t pack(int x, int y, int z, int bias) { return uint32_t(x + bias) | uint32_t(y + bias) << 10 | uint32_t(z + bias) << 20; }

// A face seen from outside: `corner` is its lower left one, `right` and `up` its edges; the picture part is given in texels.
Quad face(IVec3 corner, IVec3 right, IVec3 up, int layer, int u, int v, int w, int h, Tint tint = Tint::None) {
    Quad q{};
    q.origin = pack(corner.x, corner.y, corner.z, 64);
    q.u = pack(right.x, right.y, right.z, 512);
    q.v = pack(up.x, up.y, up.z, 512);
    q.material = uint32_t(layer) | uint32_t(u) << 12 | uint32_t(v + h) << 17 | uint32_t(w + 512) << 22;
    q.style = uint32_t(512 - h) | 0xFFu << 10 | uint32_t(tint) << 19;
    return q;
}

}  // namespace

Models::Models(const Textures& t) : textures_(t) { buffer_.storage(size_t(kRoom) * sizeof(Quad), nullptr, GL_DYNAMIC_STORAGE_BIT); }

uint32_t Models::append(const std::vector<Quad>& q, size_t from, size_t to) {
    if (used_ + (to - from) > kRoom) { logf("Too many models"); return 0; }
    if (to > from) glNamedBufferSubData(buffer_.id(), GLintptr(size_t(used_) * sizeof(Quad)), GLsizeiptr((to - from) * sizeof(Quad)), q.data() + from);
    const uint32_t at = used_;
    used_ += uint32_t(to - from);
    return at;
}

void Models::measure(Model& m, const std::vector<Quad>& quads) const {
    m.low = {9, 9, 9};
    m.high = {-9, -9, -9};
    auto part = [](uint32_t v, int bias) { return Vec3{float(int(v & 1023) - bias), float(int(v >> 10 & 1023) - bias), float(int(v >> 20 & 1023) - bias)} * (1.f / 16.f); };
    for (const Quad& q : quads) {
        const Vec3 o = part(q.origin, 64), u = part(q.u, 512), v = part(q.v, 512);
        for (const Vec3 p : {o, o + u, o + v, o + u + v}) for (int a = 0; a < 3; ++a) { m.low[a] = std::min(m.low[a], p[a]); m.high[a] = std::max(m.high[a], p[a]); }
    }
    if (quads.empty()) { m.low = {}; m.high = {1, 1, 1}; }
}

const Model& Models::block(BlockState s, bool whole) {
    const uint32_t key = uint32_t(s) << 1 | uint32_t(whole);
    const auto it = blocks_.find(key);
    if (it != blocks_.end()) return it->second;
    const SectionMesh mesh = buildBlockModel(s, whole);
    Model m;
    m.solids = mesh.start[SectionMesh::LeavesFirst];
    m.cutouts = uint32_t(mesh.quads.size()) - m.solids;
    m.solid = append(mesh.quads, 0, m.solids);
    m.cutout = append(mesh.quads, m.solids, mesh.quads.size());
    measure(m, mesh.quads);
    for (const FaceTexture& f : blockOf(s).faces) if (f.tint != Tint::None) m.tint = f.tint;
    return blocks_.emplace(key, m).first->second;
}

const Model& Models::box(int w, int h, int d, int layer, int front) {
    const uint64_t key = uint64_t(w) | uint64_t(h) << 8 | uint64_t(d) << 16 | uint64_t(layer) << 24 | uint64_t(front) << 40;
    const auto it = boxes_.find(key);
    if (it != boxes_.end()) return it->second;
    const std::vector<Quad> q{
        face({w, 0, 0}, {-w, 0, 0}, {0, h, 0}, front, 0, 0, w, h), face({0, 0, d}, {w, 0, 0}, {0, h, 0}, layer, 0, 0, w, h),
        face({0, 0, 0}, {0, 0, d}, {0, h, 0}, layer, 0, 0, d, h),  face({w, 0, d}, {0, 0, -d}, {0, h, 0}, layer, 0, 0, d, h),
        face({0, h, d}, {w, 0, 0}, {0, 0, -d}, layer, 0, 0, w, d), face({0, 0, 0}, {w, 0, 0}, {0, 0, d}, layer, 0, 0, w, d),
    };
    Model m;
    m.solids = 6;
    m.solid = append(q, 0, 6);
    measure(m, q);
    return boxes_.emplace(key, m).first->second;
}

// Cuts the picture out of a plate one texel thick.
Model Models::sprite(int layer) {
    const auto it = sprites_.find(uint32_t(layer));
    if (it != sprites_.end()) return it->second;
    const Textures::Pixels& px = textures_.pixels(layer);
    auto there = [&](int x, int y) { return x >= 0 && y >= 0 && x < 16 && y < 16 && px[size_t((y * 16 + x) * 4 + 3)] >= 128; };
    std::vector<Quad> q{face({0, 0, 8}, {16, 0, 0}, {0, 16, 0}, layer, 0, 0, 16, 16), face({16, 0, 7}, {-16, 0, 0}, {0, 16, 0}, layer, 16, 0, -16, 16)};
    for (int side = 0; side < 4; ++side)
        for (int a = 0; a < 16; ++a)
            for (int b = 0; b < 16;) {
                auto edge = [&](int k) { return k < 16 && (side == 0 ? there(k, a) && !there(k, a - 1) : side == 1 ? there(k, a) && !there(k, a + 1) : side == 2 ? there(a, k) && !there(a - 1, k) : there(a, k) && !there(a + 1, k)); };
                if (!edge(b)) { ++b; continue; }
                const int from = b;
                while (edge(b)) ++b;
                const int n = b - from, y = 16 - a, low = 16 - b;
                if (side == 0) q.push_back(face({from, y, 8}, {n, 0, 0}, {0, 0, -1}, layer, from, a, n, 1));
                if (side == 1) q.push_back(face({from, y - 1, 7}, {n, 0, 0}, {0, 0, 1}, layer, from, a, n, 1));
                if (side == 2) q.push_back(face({a, low, 7}, {0, 0, 1}, {0, n, 0}, layer, a, from, 1, n));
                if (side == 3) q.push_back(face({a + 1, low, 8}, {0, 0, -1}, {0, n, 0}, layer, a, from, 1, n));
            }
    Model m;
    m.cutouts = uint32_t(q.size());
    m.cutout = append(q, 0, q.size());
    m.flat = true;
    measure(m, q);
    sprites_.emplace(uint32_t(layer), m);
    return m;
}

int Models::picture(ItemId i, Tint& tint) const {
    const Item& it = itemInfo(i);
    tint = Tint::None;
    if (!it.texture.empty()) return textures_.layer("items/" + it.texture);
    const Block& b = blockOf(it.places);
    const FaceTexture& f = b.faces[0];
    switch (b.shape) {
        case Shape::TallCross: case Shape::Crop: tint = f.tint; return b.extra.empty() ? f.texture : b.extra.back();
        case Shape::Cross: case Shape::Torch: case Shape::Ladder: case Shape::Vine: case Shape::LilyPad: case Shape::SeaPlant:
        case Shape::Fan: case Shape::Cluster: case Shape::Spike: case Shape::Pane: tint = f.tint; return f.texture;
        default: return -1;
    }
}

const Model& Models::item(ItemId i) {
    const auto it = items_.find(i);
    if (it != items_.end()) return it->second;
    Tint tint;
    const int layer = picture(i, tint);
    Model m = layer >= 0 ? sprite(layer) : block(itemInfo(i).places);
    if (layer >= 0) m.tint = tint;
    return items_.emplace(i, m).first->second;
}

}  // namespace bc
