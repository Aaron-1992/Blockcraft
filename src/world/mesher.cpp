#include "world/mesher.h"

#include <bit>
#include <cstring>

#include "world/shapes.h"

namespace bc {
namespace {

constexpr int N = kChunk, P = N + 2;            // padded side
constexpr int cell(int x, int y, int z) { return ((y + 1) * P + z + 1) * P + x + 1; }   // -1 .. 32
constexpr int kStepX = 1, kStepZ = P, kStepY = P * P;
constexpr int kStep[6] = {-kStepX, kStepX, -kStepY, kStepY, -kStepZ, kStepZ};

// How the picture lies on each face: right and up as (axis, sign). right x up points out of the block.
struct Frame { int uAxis, uSign, vAxis, vSign, nAxis, nSign; };
constexpr Frame kFrame[6] = {{2, 1, 1, 1, 0, -1}, {2, -1, 1, 1, 0, 1}, {0, 1, 2, 1, 1, -1}, {0, 1, 2, -1, 1, 1}, {0, -1, 1, 1, 2, -1}, {0, 1, 1, 1, 2, 1}};
constexpr int kAxisStep[3] = {kStepX, kStepY, kStepZ};

uint32_t pack3(int x, int y, int z, int bias) { return uint32_t(x + bias) | uint32_t(y + bias) << 10 | uint32_t(z + bias) << 20; }
uint32_t spread(uint16_t l) { return (l & 0xF000u) << 12 | (l & 0x0F00u) << 8 | (l & 0x00F0u) << 4 | (l & 0x000Fu); }
uint16_t average(uint32_t sum4) {
    const uint32_t a = (sum4 + 0x02020202u) >> 2 & 0x0F0F0F0Fu;
    return uint16_t((a >> 12 & 0xF000) | (a >> 8 & 0x0F00) | (a >> 4 & 0x00F0) | (a & 0x000F));
}

struct Style {
    int dv = -16, ao = 0xFF, flip = 0;
    Tint tint = Tint::None;
    Vary vary = Vary::None;
    Wave wave = Wave::None;
    bool up = false;       // lit as if it faced the sky (plants)
    bool high = false;     // stands on another swaying quad
    bool twig = false;     // shrinks away with the distance
    uint32_t pack() const {
        return uint32_t(dv + 512) | uint32_t(ao) << 10 | uint32_t(flip) << 18 | uint32_t(tint) << 19 | uint32_t(vary) << 21 | uint32_t(wave) << 23 | uint32_t(up) << 25 | uint32_t(high) << 26 | uint32_t(twig) << 27;
    }
};
uint32_t packMaterial(int texture, int u0, int v0, int du) { return uint32_t(texture) | uint32_t(u0) << 12 | uint32_t(v0) << 17 | uint32_t(du + 512) << 22; }

struct Face {              // one visible side of a full block
    uint64_t light = 0;    // four corners
    uint32_t look = 0;     // texture 12, tint 2, vary 2, wave 2, group 2, sink 1, ambient occlusion 8; 0 = nothing here
    bool operator==(const Face&) const = default;
};

class Mesher {
public:
    explicit Mesher(const MeshInput& in) : in_(in) {}

    SectionMesh run() {
        load();
        cubes();
        shapes();
        SectionMesh m;
        size_t total = 0;
        for (const auto& g : groups_) total += g.size();
        m.quads.reserve(total);
        for (int g = 0; g < SectionMesh::kGroups; ++g) {
            m.start[size_t(g)] = uint32_t(m.quads.size());
            m.quads.insert(m.quads.end(), groups_[size_t(g)].begin(), groups_[size_t(g)].end());
        }
        m.start[SectionMesh::kGroups] = uint32_t(m.quads.size());
        measure(m);
        return m;
    }

private:
    static void measure(SectionMesh& m) {
        int low[3] = {1023, 1023, 1023}, high[3] = {0, 0, 0};
        uint32_t light = 0;
        for (const Quad& q : m.quads) {
            light |= q.light0 | q.light1;
            for (int a = 0; a < 3; ++a) {
                const int o = int(q.origin >> (a * 10) & 1023), u = int(q.u >> (a * 10) & 1023) - 512, v = int(q.v >> (a * 10) & 1023) - 512;
                low[a] = std::min(low[a], o + std::min(u, 0) + std::min(v, 0));
                high[a] = std::max(high[a], o + std::max(u, 0) + std::max(v, 0));
            }
        }
        m.sunlit = (light & 0xF000F000u) != 0;
        if (!m.quads.empty()) for (size_t a = 0; a < 3; ++a) { m.low[a] = int8_t(floorDiv(low[a] - 64, 16)); m.high[a] = int8_t(floorDiv(high[a] - 64 + 15, 16)); }
    }

    void load() {
        static thread_local std::vector<uint16_t> raw(PaletteStore::kVolume);
        for (int k = 0; k < 27; ++k) {
            const int dx = k % 3 - 1, dz = k / 3 % 3 - 1, dy = k / 9 - 1;
            const int x0 = dx < 0 ? N - 1 : 0, x1 = dx > 0 ? 1 : N, y0 = dy < 0 ? N - 1 : 0, y1 = dy > 0 ? 1 : N, z0 = dz < 0 ? N - 1 : 0, z1 = dz > 0 ? 1 : N;
            auto copy = [&](const PaletteStore* p, uint16_t fallback, uint16_t* out) {
                const bool middle = k == 13;
                if (p && middle) p->extract(raw.data());
                for (int y = y0; y < y1; ++y)
                    for (int z = z0; z < z1; ++z)
                        for (int x = x0; x < x1; ++x) {
                            const int i = PaletteStore::index(x, y, z);
                            out[cell(x + dx * N, y + dy * N, z + dz * N)] = !p ? fallback : middle ? raw[size_t(i)] : p->get(i);
                        }
            };
            copy(in_.blocks[k].get(), 0, blocks_);
            copy(in_.light[k].get(), 0xF000, light_);
        }
        for (int i = 0; i < P * P * P; ++i) flags_[i] = kStates[blocks_[i]].flags;
    }

    // Does the block next door hide this face?
    bool hides(int i, int n) const {
        const uint16_t f = flags_[n];
        if (f & kOpaque) return true;
        if (flags_[i] & kLeaves) return (f & kLeaves) != 0;
        return kStates[blocks_[i]].block == kStates[blocks_[n]].block;   // glass, ice
    }

    // Light and shade of the four corners of a face, from the blocks in front of it.
    void shade(int i, int face, uint64_t& light, uint32_t& ao) const {
        const Frame& f = kFrame[face];
        const int front = i + kStep[face], su = kAxisStep[f.uAxis] * f.uSign, sv = kAxisStep[f.vAxis] * f.vSign;
        auto blocks = [&](int c) { return (flags_[c] & (kOpaque | kLeaves)) != 0; };
        auto lit = [&](int c) { return spread(light_[(flags_[c] & kOpaque) ? front : c]); };
        const bool l = blocks(front - su), r = blocks(front + su), d = blocks(front - sv), u = blocks(front + sv);
        const uint32_t own = spread(light_[front]), ll = lit(front - su), lr = lit(front + su), ld = lit(front - sv), lu = lit(front + sv);
        auto corner = [&](bool a, bool b, uint32_t la, uint32_t lb, int diagonal, int shift) {
            const bool shut = a && b && (flags_[diagonal] & kOpaque);
            const int level = a && b ? 0 : 3 - int(a) - int(b) - int(blocks(diagonal));
            ao |= uint32_t(level) << (shift * 2);
            light |= uint64_t(average(own + la + lb + (shut ? own : lit(diagonal)))) << (shift * 16);
        };
        light = 0;
        ao = 0;
        corner(l, d, ll, ld, front - su - sv, 0);
        corner(r, d, lr, ld, front + su - sv, 1);
        corner(r, u, lr, lu, front + su + sv, 2);
        corner(l, u, ll, lu, front - su + sv, 3);
    }

    void cubes() {
        static thread_local std::array<Face, N * N> plane;
        for (int face = 0; face < 6; ++face) {
            const Frame& f = kFrame[face];
            for (int slice = 0; slice < N; ++slice) {
                bool any = false;
                for (int b = 0; b < N; ++b)
                    for (int a = 0; a < N; ++a) {
                        int p[3];
                        p[f.nAxis] = slice; p[f.uAxis] = a; p[f.vAxis] = b;
                        const int i = cell(p[0], p[1], p[2]);
                        Face& out = plane[size_t(b * N + a)];
                        out.look = 0;
                        const uint16_t fl = flags_[i];
                        if (fl & kFullCube) {
                            if (hides(i, i + kStep[face])) continue;
                            describe(i, face, out);
                            any = true;
                        } else if ((fl & kWater) && face == 3 && stillWater(i)) {   // calm water merges like blocks do
                            out.light = uint64_t(light_[i]) * 0x0001000100010001ull;
                            out.look = look(water_.texture, water_.tint, Vary::None, Wave::Liquid, 2, true, 0xFF);
                            any = true;
                        }
                    }
                if (any) merge(plane, face, slice);
            }
        }
    }

    static uint32_t look(int texture, Tint t, Vary v, Wave w, int group, bool sink, uint32_t ao) {
        return uint32_t(texture + 1) | uint32_t(t) << 12 | uint32_t(v) << 14 | uint32_t(w) << 16 | uint32_t(group) << 18 | uint32_t(sink) << 20 | ao << 24;
    }

    void describe(int i, int face, Face& out) const {
        const StateInfo& s = kStates[blocks_[i]];
        const Block& b = blockOf(blocks_[i]);
        FaceTexture t = b.faces[size_t(face)];
        Vary vary = b.vary == Vary::Turn || (b.vary == Vary::Mirror && face >= 2 && face <= 3) ? Vary::Turn : b.vary;
        if (b.orient == Orient::Axis && s.meta) {       // a log lying down shows its rings sideways
            const bool end = s.meta == 1 ? face < 2 : face >= 4;
            t = end ? b.faces[3] : b.faces[0];
        } else if (b.orient == Orient::Facing) {
            t = face == kFacingFace[s.meta] ? b.faces[4] : face == 2 || face == 3 ? b.faces[size_t(face)] : b.faces[0];
        } else if (!b.extra.empty()) {
            if (s.block == kStates[B.grass].block) {
                if (face != 2 && face != 3 && isSnow(i + kStepY)) t = {b.extra[0], Tint::None};
            } else if (b.shape == Shape::Cube && b.extra.size() == size_t(kRocks)) t.texture = b.extra[s.meta];   // ore in its host rock
        }
        uint32_t ao;
        shade(i, face, out.light, ao);
        const int group = (s.flags & kLeaves) ? 1 : (s.flags & kGlassy) ? 2 : 0;
        out.look = look(t.texture, t.tint, vary, (s.flags & kLeaves) ? Wave::Leaves : Wave::None, group, false, ao);
    }
    bool isSnow(int i) const { const uint16_t b = blocks_[i]; return b == B.snow || (b >= B.snowLayer && b < B.snowLayer + 8); }

    // Joins equal neighbours into larger quads where light does not change along the way. Tinted faces stay within
    // cells of eight blocks, the grid on which colours are given, so that colour never jumps between two quads.
    void merge(std::array<Face, N * N>& plane, int face, int slice) {
        const Frame& f = kFrame[face];
        for (int b = 0; b < N; ++b)
            for (int a = 0; a < N;) {
                const Face k = plane[size_t(b * N + a)];
                if (!k.look) { ++a; continue; }
                const uint32_t ao = k.look >> 24;
                const uint16_t l0 = uint16_t(k.light), l1 = uint16_t(k.light >> 16), l2 = uint16_t(k.light >> 32), l3 = uint16_t(k.light >> 48);
                const int a0 = ao & 3, a1 = ao >> 2 & 3, a2 = ao >> 4 & 3, a3 = ao >> 6 & 3;
                const bool alongU = l0 == l1 && l3 == l2 && a0 == a1 && a3 == a2, alongV = l0 == l3 && l1 == l2 && a0 == a3 && a1 == a2;
                const bool tinted = (k.look >> 12 & 3) != 0;
                const int endA = tinted ? (a | 7) + 1 : std::min(N, a + 16), endB = tinted ? (b | 7) + 1 : std::min(N, b + 16);
                int w = 1, h = 1;
                if (alongU) while (a + w < endA && plane[size_t(b * N + a + w)] == k) ++w;
                if (alongV)
                    for (; b + h < endB; ++h) {
                        bool same = true;
                        for (int q = 0; q < w && same; ++q) same = plane[size_t((b + h) * N + a + q)] == k;
                        if (!same) break;
                    }
                for (int q = 0; q < h; ++q) for (int p = 0; p < w; ++p) plane[size_t((b + q) * N + a + p)].look = 0;

                int o[3], u[3] = {0, 0, 0}, v[3] = {0, 0, 0};
                o[f.nAxis] = slice + (f.nSign > 0 ? 1 : 0);
                o[f.uAxis] = f.uSign > 0 ? a : a + w;
                o[f.vAxis] = f.vSign > 0 ? b : b + h;
                u[f.uAxis] = f.uSign * w * 16;
                v[f.vAxis] = f.vSign * h * 16;
                Quad q;
                q.origin = pack3(o[0] * 16, o[1] * 16, o[2] * 16, 64);
                q.u = pack3(u[0], u[1], u[2], 512);
                q.v = pack3(v[0], v[1], v[2], 512);
                q.material = packMaterial(int(k.look & 0xFFF) - 1, 0, 16, w * 16);
                Style s;
                s.dv = -h * 16;
                s.ao = int(ao);
                s.flip = a0 + a2 + light4(l0) + light4(l2) < a1 + a3 + light4(l1) + light4(l3);
                s.tint = Tint(k.look >> 12 & 3);
                s.vary = Vary(k.look >> 14 & 3);
                s.wave = Wave(k.look >> 16 & 3);
                q.style = s.pack();
                q.light0 = uint32_t(k.light);
                q.light1 = uint32_t(k.light >> 32);
                q.sink = (k.look >> 20 & 1) ? 0x10101010u : 0;   // still water stands 1/8 below the block's top
                const int group = int(k.look >> 18 & 3);
                groups_[size_t(group == 0 ? face : group == 1 ? SectionMesh::LeavesFirst + face : SectionMesh::Blended)].push_back(q);
                a += w;
            }
    }
    static int light4(uint16_t l) { return (l >> 12) + (l >> 8 & 15) + (l >> 4 & 15) + (l & 15) > 0 ? ((l >> 12) + std::max({l >> 8 & 15, l >> 4 & 15, l & 15})) / 6 : 0; }

    // --- everything that is not a full block ------------------------------------------------------------------------

    void push(int group, Vec3 o, Vec3 u, Vec3 v, int texture, int u0, int v0, int du, Style s, uint16_t light) {
        auto r = [](float f) { return ifloor(f + 0.5f); };
        Quad q;
        q.origin = pack3(r(o.x), r(o.y), r(o.z), 64);
        q.u = pack3(r(u.x), r(u.y), r(u.z), 512);
        q.v = pack3(r(v.x), r(v.y), r(v.z), 512);
        q.material = packMaterial(texture, u0, v0, du);
        q.style = s.pack();
        q.light0 = q.light1 = uint32_t(light) * 0x10001u;
        q.sink = 0;
        groups_[size_t(group)].push_back(q);
    }

    // A box in sixteenths; each side shows the part of the texture it would cover on a full block.
    void box(int x, int y, int z, const Box& b, const std::array<uint16_t, 6>& textures, int group, uint16_t light, Style s = {}, int skip = 0) {
        const float lo[3] = {float(b.x0), float(b.y0), float(b.z0)}, hi[3] = {float(b.x1), float(b.y1), float(b.z1)};
        const float at[3] = {float(x * 16), float(y * 16), float(z * 16)};
        for (int face = 0; face < 6; ++face) {
            if (skip >> face & 1) continue;
            const Frame& f = kFrame[face];
            const int n = cell(x, y, z) + kStep[face];
            const bool flush = f.nSign > 0 ? hi[f.nAxis] >= 16 : lo[f.nAxis] <= 0;
            if (flush && (flags_[n] & kOpaque)) continue;
            float o[3], u[3] = {0, 0, 0}, v[3] = {0, 0, 0};
            const float w = hi[f.uAxis] - lo[f.uAxis], h = hi[f.vAxis] - lo[f.vAxis];
            o[f.nAxis] = at[f.nAxis] + (f.nSign > 0 ? hi : lo)[f.nAxis];
            o[f.uAxis] = at[f.uAxis] + (f.uSign > 0 ? lo : hi)[f.uAxis];
            o[f.vAxis] = at[f.vAxis] + (f.vSign > 0 ? lo : hi)[f.vAxis];
            u[f.uAxis] = float(f.uSign) * w;
            v[f.vAxis] = float(f.vSign) * h;
            const int u0 = int(f.uSign > 0 ? lo[f.uAxis] : 16 - hi[f.uAxis]), v0 = int(f.vSign > 0 ? 16 - lo[f.vAxis] : hi[f.vAxis]);
            s.dv = -int(h);
            push(group, {o[0], o[1], o[2]}, {u[0], u[1], u[2]}, {v[0], v[1], v[2]}, textures[size_t(face)], u0, v0, int(w), s, flush ? maxOf(light_[n], light) : light);
        }
    }
    static uint16_t maxOf(uint16_t a, uint16_t b) {
        uint16_t r = 0;
        for (int s = 0; s < 16; s += 4) r = uint16_t(r | std::max(a >> s & 15, b >> s & 15) << s);
        return r;
    }

    void cross(int x, int y, int z, int texture, Style s, uint16_t light, float size = 16.f, float jitter = 0.f, float lift = 0.f, int group = SectionMesh::Cutout) {
        const uint32_t h = hash3(x + in_.section.x * N, 0, z + in_.section.z * N, 77);
        const float jx = jitter * (float(h & 255) / 255.f - 0.5f), jz = jitter * (float(h >> 8 & 255) / 255.f - 0.5f);
        const float mx = float(x * 16) + 8.f + jx, mz = float(z * 16) + 8.f + jz, r = size * 0.45f, y0 = float(y * 16) + lift;
        push(group, {mx - r, y0, mz - r}, {2 * r, 0, 2 * r}, {0, size, 0}, texture, 0, 16, 16, s, light);
        push(group, {mx - r, y0, mz + r}, {2 * r, 0, -2 * r}, {0, size, 0}, texture, 0, 16, 16, s, light);
    }

    int connections(int i) const {
        int c = 0;
        static constexpr int step[4] = {-kStepZ, kStepX, kStepZ, -kStepX};
        for (int d = 0; d < 4; ++d) if (connectsTo(blocks_[i], blocks_[i + step[d]])) c |= 1 << d;
        return c;
    }

    void shapes() {
        for (int y = 0; y < N; ++y)
            for (int z = 0; z < N; ++z)
                for (int x = 0; x < N; ++x) {
                    const int i = cell(x, y, z);
                    const BlockState s = blocks_[i];
                    if (s == 0 || (flags_[i] & kOpaque)) continue;
                    const uint16_t fl = flags_[i];
                    if ((fl & kLeaves) && in_.options.bushyLeaves) tuft(x, y, z, i);
                    if (fl & kFullCube) continue;
                    if (fl & (kWater | kLava)) liquid(x, y, z, i);
                    if (kStates[s].shape != Shape::Liquid) shape(x, y, z, i);
                }
    }

    // Twigs that stick out of the canopy, so it does not look cut from cardboard.
    void tuft(int x, int y, int z, int i) {
        int open = 0;
        for (const int step : kStep) open += (flags_[i + step] & (kOpaque | kLeaves)) == 0;
        if (open < 1) return;
        const Block& b = blockOf(blocks_[i]);
        Style s;
        s.tint = b.faces[0].tint;
        s.wave = Wave::Leaves;
        s.twig = true;
        uint16_t light = light_[i];
        for (const int step : kStep) if (!(flags_[i + step] & kOpaque)) light = maxOf(light, light_[i + step]);
        cross(x, y, z, b.faces[0].texture, s, light, 24.f, 5.f, -4.f, SectionMesh::Twigs);
    }

    void shape(int x, int y, int z, int i) {
        const BlockState state = blocks_[i];
        const StateInfo& s = kStates[state];
        const Block& b = blockOf(state);
        const uint16_t light = light_[i];
        const int m = s.meta;
        Style st;
        st.tint = b.faces[0].tint;
        std::array<uint16_t, 6> t;
        for (int f = 0; f < 6; ++f) t[size_t(f)] = b.faces[size_t(f)].texture;

        switch (s.shape) {
            case Shape::Cross: {
                st.wave = b.sound == Sound::Wood ? Wave::None : Wave::Plant;
                st.up = true;
                const int texture = m > 0 && size_t(m) <= b.extra.size() ? b.extra[size_t(m - 1)] : t[0];
                cross(x, y, z, texture, st, light, 16.f, 5.f);
                break;
            }
            case Shape::TallCross:
                st.wave = Wave::Plant;
                st.up = true;
                st.high = m != 0;
                cross(x, y, z, m ? b.extra[0] : t[0], st, light, 16.f, 5.f);
                break;
            case Shape::SeaPlant: case Shape::Fan:
                st.wave = b.states > 1 ? Wave::Leaves : Wave::Plant;   // kelp drifts as a whole
                st.up = true;
                cross(x, y, z, m ? b.extra[0] : t[0], st, light);
                break;
            case Shape::Crop: {
                st.wave = Wave::Plant;
                st.up = true;
                const int texture = b.extra[size_t(m / 2)];
                const float ox = float(x * 16), oy = float(y * 16) - 1.f, oz = float(z * 16);
                for (const float d : {4.f, 12.f}) {
                    push(SectionMesh::Cutout, {ox, oy, oz + d}, {16, 0, 0}, {0, 16, 0}, texture, 0, 16, 16, st, light);
                    push(SectionMesh::Cutout, {ox + d, oy, oz + 16}, {0, 0, -16}, {0, 16, 0}, texture, 0, 16, 16, st, light);
                }
                break;
            }
            case Shape::Cluster: {   // the picture grows upwards; turn it towards m
                const float ox = float(x * 16), oy = float(y * 16), oz = float(z * 16);
                const Vec3 c{ox + 8, oy + 8, oz + 8}, n{float(kFaceX[m]), float(kFaceY[m]), float(kFaceZ[m])};
                const Vec3 a = std::fabs(n.y) > 0.5f ? Vec3{1, 0, 0} : Vec3{0, 1, 0}, d = cross3(n, a);
                for (const float k : {1.f, -1.f}) {
                    const Vec3 u = (a + d * k) * 5.6f;
                    push(SectionMesh::Cutout, c - n * 8.f - u, u * 2.f, n * 16.f, t[0], 0, 16, 16, st, light);
                }
                break;
            }
            case Shape::Vine: case Shape::Ladder: {
                const int f = kFacingFace[(m + 2) & 3];
                if (s.shape == Shape::Vine) { st.wave = Wave::Plant; st.high = true; }   // hangs: the top is fixed, the loose end sways
                const Frame& fr = kFrame[f];
                float o[3] = {float(x * 16), float(y * 16), float(z * 16)}, u[3] = {0, 0, 0}, v[3] = {0, 16, 0};
                o[fr.nAxis] += fr.nSign > 0 ? 1.f : 15.f;
                if (fr.uSign < 0) o[fr.uAxis] += 16;
                u[fr.uAxis] = float(fr.uSign) * 16;
                push(SectionMesh::Cutout, {o[0], o[1], o[2]}, {u[0], u[1], u[2]}, {v[0], v[1], v[2]}, t[0], 0, 16, 16, st, light);
                break;
            }
            case Shape::LilyPad:
                push(SectionMesh::Cutout, {float(x * 16), float(y * 16) - 1.f, float(z * 16 + 16)}, {16, 0, 0}, {0, 0, -16}, t[0], 0, 16, 16, st, light);
                break;
            case Shape::Torch: {
                const Box flame = modelBoxes(state, 0).box[0];
                box(x, y, z, flame, t, SectionMesh::Cutout, light, st);
                break;
            }
            case Shape::Chest: case Shape::Bed: {
                for (int f = 0; f < 6; ++f) t[size_t(f)] = f == 2 || f == 3 ? b.faces[size_t(f)].texture : f == kFacingFace[m & 3] && s.shape == Shape::Chest ? b.faces[4].texture : b.faces[0].texture;
                if (s.shape == Shape::Bed && (m & 4)) t[3] = b.extra[0];
                for (const Box& k : modelBoxes(state, 0)) box(x, y, z, k, t, SectionMesh::SolidOther, light, st);
                break;
            }
            case Shape::Door: {
                if (m & 8) t.fill(b.extra[0]);
                box(x, y, z, modelBoxes(state, 0).box[0], t, SectionMesh::Cutout, light, st);
                break;
            }
            case Shape::Path:
                if (m) t[3] = b.extra[0];
                st.vary = Vary::None;
                for (const Box& k : modelBoxes(state, 0)) box(x, y, z, k, t, SectionMesh::SolidOther, light, st);
                break;
            default: {
                const bool cut = s.shape == Shape::Pane || s.shape == Shape::Trapdoor || s.shape == Shape::Cactus || s.shape == Shape::Lantern;
                const bool joins = s.shape == Shape::Fence || s.shape == Shape::Wall || s.shape == Shape::Pane;
                int skip = 0;
                if (s.shape == Shape::Layer || s.shape == Shape::Carpet)   // hide sides against equal neighbours
                    for (int f = 0; f < 6; ++f) if (f != 2 && f != 3 && blocks_[i + kStep[f]] == state) skip |= 1 << f;
                if (s.shape == Shape::Cactus) for (int f = 2; f < 4; ++f) if (blocks_[i + kStep[f]] == state) skip |= 1 << f;
                for (const Box& k : modelBoxes(state, joins ? connections(i) : 0)) box(x, y, z, k, t, cut ? SectionMesh::Cutout : SectionMesh::SolidOther, light, st, skip);
                break;
            }
        }
    }
    static Vec3 cross3(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

    // --- liquids ----------------------------------------------------------------------------------------------------

    bool sameLiquid(int i, uint16_t kind) const { return (flags_[i] & kind) != 0; }
    float surface(int i, uint16_t kind) const {   // 0..1, or -1 when there is no such liquid
        if (!sameLiquid(i, kind)) return -1.f;
        if (sameLiquid(i + kStepY, kind)) return 1.f;
        return kStates[blocks_[i]].shape == Shape::Liquid ? liquidHeight(blocks_[i]) : 14.f / 16.f;
    }
    bool stillWater(int i) const {
        if (flags_[i + kStepY] & (kWater | kOpaque)) return false;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                const int n = i + dx * kStepX + dz * kStepZ;
                const uint16_t f = flags_[n];
                if (f & kWater) { if (surface(n, kWater) != 14.f / 16.f) return false; }
                else if (!(f & kSolid)) return false;   // it would slope towards an opening
            }
        return true;
    }
    float corner(int i, int dx, int dz, uint16_t kind) const {
        const int n[4] = {i, i + dx * kStepX, i + dz * kStepZ, i + dx * kStepX + dz * kStepZ};
        float sum = 0, weight = 0;
        for (const int c : n) {
            const float h = surface(c, kind);
            if (h >= 1.f) return 1.f;
            if (h >= 0.f) { const float w = h >= 0.87f ? 10.f : 1.f; sum += h * w; weight += w; }
            else if (!(flags_[c] & kSolid)) weight += 1.f;
        }
        return weight > 0 ? sum / weight : 0.f;
    }

    void liquid(int x, int y, int z, int i) {
        const uint16_t kind = flags_[i] & (kWater | kLava);
        const Block& b = blockOf(kind & kLava ? B.lava : B.water);
        const FaceTexture t = b.faces[0];
        const int group = kind & kLava ? SectionMesh::SolidOther : SectionMesh::Blended;
        Style s;
        s.tint = t.tint;
        s.wave = Wave::Liquid;
        const uint16_t light = light_[i];
        const bool covered = sameLiquid(i + kStepY, kind);
        const float h[4] = {covered ? 1.f : corner(i, -1, 1, kind), covered ? 1.f : corner(i, 1, 1, kind), covered ? 1.f : corner(i, 1, -1, kind), covered ? 1.f : corner(i, -1, -1, kind)};   // SW SE NE NW
        const float ox = float(x * 16), oy = float(y * 16), oz = float(z * 16);
        auto sink = [](float level) { return uint32_t(std::clamp((1.f - level) * 128.f, 0.f, 255.f)); };
        if (!covered && !(flags_[i + kStepY] & kOpaque) && !(kind == kWater && stillWater(i))) {
            s.dv = -16;
            push(group, {ox, oy + 16, oz + 16}, {16, 0, 0}, {0, 0, -16}, t.texture, 0, 16, 16, s, light);
            groups_[size_t(group)].back().sink = sink(h[0]) | sink(h[1]) << 8 | sink(h[2]) << 16 | sink(h[3]) << 24;
        }
        for (int face = 0; face < 6; ++face) {
            if (face == 3) continue;
            const int n = i + kStep[face];
            if ((flags_[n] & kOpaque) || sameLiquid(n, kind) || (kStates[blocks_[n]].flags & kFullCube && !(flags_[n] & kLeaves))) continue;
            const Frame& f = kFrame[face];
            if (face == 2) { push(group, {ox, oy, oz}, {16, 0, 0}, {0, 0, 16}, t.texture, 0, 16, 16, s, light_[n]); continue; }
            float o[3] = {ox, oy, oz}, u[3] = {0, 0, 0};
            o[f.nAxis] += f.nSign > 0 ? 15.95f : 0.05f;
            if (f.uSign < 0) o[f.uAxis] += 16;
            u[f.uAxis] = float(f.uSign) * 16;
            push(group, {o[0], o[1], o[2]}, {u[0], u[1], u[2]}, {0, 16, 0}, t.texture, 0, 16, 16, s, maxOf(light, light_[n]));
            static constexpr int right[6] = {0, 2, 0, 0, 3, 1}, left[6] = {3, 1, 0, 0, 2, 0};   // corners at the end and start of u
            groups_[size_t(group)].back().sink = sink(h[right[face]]) << 16 | sink(h[left[face]]) << 24;
        }
    }

    const MeshInput& in_;
    uint16_t blocks_[P * P * P], light_[P * P * P], flags_[P * P * P];
    std::array<std::vector<Quad>, SectionMesh::kGroups> groups_;
    const FaceTexture water_ = blockOf(B.water).faces[0];
};

}  // namespace

uint16_t findOpenings(const PaletteStore& blocks) {
    if (blocks.uniform()) return hasFlag(blocks.get(0), kOpaque) ? 0 : kAllOpen;
    static thread_local std::vector<uint16_t> raw(PaletteStore::kVolume);
    static thread_local std::vector<uint8_t> seen(PaletteStore::kVolume);
    static thread_local std::vector<int> stack;
    blocks.extract(raw.data());
    int opaque = 0;
    for (int i = 0; i < PaletteStore::kVolume; ++i) opaque += seen[size_t(i)] = hasFlag(raw[size_t(i)], kOpaque);
    if (opaque < N * N) return kAllOpen;   // too few to seal anything off
    uint16_t out = 0;
    for (int start = 0; start < PaletteStore::kVolume && out != kAllOpen; ++start) {
        if (seen[size_t(start)]) continue;
        int faces = 0;
        stack.assign(1, start);
        seen[size_t(start)] = 1;
        while (!stack.empty()) {
            const int i = stack.back();
            stack.pop_back();
            const int x = i & 31, z = i >> 5 & 31, y = i >> 10;
            auto go = [&](int face, bool edge, int n) {
                if (edge) faces |= 1 << face;
                else if (!seen[size_t(n)]) { seen[size_t(n)] = 1; stack.push_back(n); }
            };
            go(0, x == 0, i - 1); go(1, x == 31, i + 1); go(2, y == 0, i - 1024); go(3, y == 31, i + 1024); go(4, z == 0, i - 32); go(5, z == 31, i + 32);
        }
        for (int a = 0; a < 6; ++a)
            for (int b = a + 1; b < 6; ++b)
                if ((faces >> a & 1) && (faces >> b & 1)) out = uint16_t(out | 1 << openingBit(a, b));
    }
    return out;
}

SectionMesh buildMesh(const MeshInput& in) { return std::make_unique<Mesher>(in)->run(); }

SectionMesh buildBlockModel(BlockState s, bool whole) {
    MeshInput in;
    auto store = std::make_shared<PaletteStore>(uint16_t(0));
    const Shape shape = info(s).shape;
    const bool bed = whole && shape == Shape::Bed;
    store->set(PaletteStore::index(1, 1, bed ? 2 : 1), s);   // not in the corner, where the neighbours would be missing
    if (bed) store->set(PaletteStore::index(1, 1, 1), BlockState(s + 4));
    if (whole && shape == Shape::TallCross) store->set(PaletteStore::index(1, 2, 1), BlockState(s + 1));
    if (whole && shape == Shape::Door) store->set(PaletteStore::index(1, 2, 1), BlockState(s + 8));
    in.blocks[13] = store;
    in.options.bushyLeaves = false;
    SectionMesh mesh = buildMesh(in);
    for (Quad& q : mesh.quads) q.origin -= 16u | 16u << 10 | 16u << 20;
    return mesh;
}

}  // namespace bc
