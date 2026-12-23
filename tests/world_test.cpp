#include <cstring>
#include <filesystem>
#include <thread>

#include "planet.h"
#include "test.h"
#include "world/storage.h"
#include "world/world.h"

using namespace bc;

namespace {

void settle(World& w, DVec3 at, int radius) {
    while (w.progress(at, radius) < 1.f) { w.stream(at); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
}

// Light made from scratch for one loaded chunk.
ChunkLight freshLight(const World& w, ChunkPos p) {
    std::array<ChunkBlocks, 9> blocks;
    std::array<const ChunkBlocks*, 9> around;
    for (int i = 0; i < 9; ++i) {
        const auto* c = w.cell({p.x + i % 3 - 1, p.z + i / 3 - 1});
        for (size_t s = 0; s < kSections; ++s) blocks[size_t(i)][s] = c->chunk->blocks[s];
        around[size_t(i)] = &blocks[size_t(i)];
    }
    return lightChunk(around);
}

int lightMistakes(const World& w, ChunkPos p) {
    const ChunkLight right = freshLight(w, p);
    int wrong = 0;
    for (int i = 0; i < kChunk * kChunk * kHeight; ++i) {
        const int x = i & 31, z = i >> 5 & 31, y = i >> 10;
        const uint16_t is = w.cell(p)->chunk->lightAt(x, y, z), should = right[size_t(y >> 5)]->get(PaletteStore::index(x, y & 31, z));
        if (is != should && ++wrong <= 3) std::printf("  light at %d %d %d (block %s): %04X, should be %04X\n", x, y, z, blockOf(w.cell(p)->chunk->block(x, y, z)).name.c_str(), is, should);
    }
    return wrong;
}

}  // namespace

TEST(paletteStoreKeepsEveryValue) {
    std::vector<uint16_t> raw(PaletteStore::kVolume), back(PaletteStore::kVolume);
    PaletteStore s(uint16_t(5));
    std::fill(raw.begin(), raw.end(), uint16_t(5));
    Rng r(1);
    for (int kinds : {2, 3, 9, 200, 3000}) {
        for (int k = 0; k < 20000; ++k) {
            const int i = r.range(0, PaletteStore::kVolume - 1);
            const auto v = uint16_t(r.range(0, kinds - 1) * 7);
            s.set(i, v);
            raw[size_t(i)] = v;
        }
        s.extract(back.data());
        CHECK(raw == back);
        const PaletteStore again(s.bits(), s.palette(), s.words());
        again.extract(back.data());
        CHECK(raw == back);
        CHECK(again.get(1234) == raw[1234]);
    }
}

TEST(chunksAreTheSameEveryTime) {
    const auto g = testGenerator();
    const auto a = g->generate({40, -7}), b = g->generate({40, -7});
    bool same = a->top == b->top;
    for (size_t s = 0; s < kSections; ++s)
        for (int i = 0; i < PaletteStore::kVolume; ++i) same &= a->blocks[s]->get(i) == b->blocks[s]->get(i);
    CHECK(same);
    CHECK(a->block(3, 0, 3) == B.bedrock);
}

TEST(chunkSurvivesPacking) {
    auto c = testGenerator()->generate({12, 9});
    c->containers[Chunk::blockIndex(3, 70, 5)].slots = {stackOf("diamond", 3), {}, stackOf("oak_planks", 64)};
    const auto back = unpackChunk(c->pos, packChunk(*c));
    CHECK(back != nullptr);
    if (!back) return;
    bool same = back->top == c->top && back->biomes == c->biomes && std::memcmp(&back->tints, &c->tints, sizeof(Tints)) == 0;
    for (size_t s = 0; s < kSections; ++s)
        for (int i = 0; i < PaletteStore::kVolume; ++i) same &= back->blocks[s]->get(i) == c->blocks[s]->get(i);
    CHECK(same);
    CHECK(back->containers.size() == 1 && back->containers.begin()->second.slots[0] == stackOf("diamond", 3) && back->containers.begin()->second.slots[1].empty());
    Bytes damaged = packChunk(*c);
    damaged.resize(damaged.size() / 2);
    CHECK(unpackChunk(c->pos, damaged) == nullptr);
}

TEST(editsKeepLightExact) {
    JobSystem jobs;
    World w(testGenerator(), jobs, nullptr);
    w.setRadius(2);
    const IVec3 spawn = w.generator().terrain().findSpawn();
    const DVec3 at{double(spawn.x), double(spawn.y), double(spawn.z)};
    settle(w, at, 2);
    const ChunkPos p = ChunkPos::of(spawn.x, spawn.z);
    CHECK(lightMistakes(w, p) == 0);

    Rng r(99);
    const BlockState kinds[] = {0, 0, 0, B.rock[Stone], B.glass, B.torch, B.lantern, B.wood[Oak].leaves, B.lamp, B.water};
    for (int round = 0; round < 40; ++round) {
        const IVec3 c{p.x * 32 + r.range(0, 31), w.top(p.x * 32 + 16, p.z * 32 + 16) + r.range(-30, 12), p.z * 32 + r.range(0, 31)};
        for (int k = r.range(1, 60); k > 0; --k) w.setBlock(c + IVec3{r.range(-3, 3), r.range(-9, 9), r.range(-3, 3)}, kinds[r.range(0, 9)]);
        w.updateLight();
    }
    for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) CHECK(lightMistakes(w, {p.x + dx, p.z + dz}) == 0);

    // a deep shaft, dug and filled again
    const IVec3 s{p.x * 32 + 9, w.top(p.x * 32 + 9, p.z * 32 + 9), p.z * 32 + 9};
    for (int y = s.y; y > 20; --y) w.setBlock({s.x, y, s.z}, 0);
    w.updateLight();
    CHECK(w.light({s.x, 40, s.z}) >> 12 == 15);
    CHECK(lightMistakes(w, p) == 0);
    w.setBlock({s.x, s.y, s.z}, B.rock[Stone]);
    w.updateLight();
    CHECK(lightMistakes(w, p) == 0);
}

TEST(editsAreSavedAndComeBack) {
    const auto folder = std::filesystem::temp_directory_path() / "blockcraft-test-save";
    std::filesystem::remove_all(folder);
    const DVec3 at{500, 200, 500}, away{5000, 200, 500};
    const IVec3 mark{500, 250, 501};
    for (int visit = 0; visit < 2; ++visit) {
        JobSystem jobs;
        World w(testGenerator(), jobs, std::make_shared<ChunkStorage>(folder));
        w.setRadius(2);
        settle(w, at, 1);
        if (visit == 1) CHECK(w.block(mark) == B.metal[2]);
        w.setBlock(mark, visit ? B.metal[3] : B.metal[2]);
        settle(w, away, 1);
        CHECK(!w.ready(ChunkPos::of(500, 500)));
        settle(w, at, 1);
        CHECK(w.block(mark) == (visit ? B.metal[3] : B.metal[2]));
    }
    std::error_code left;
    std::filesystem::remove_all(folder, left);
    CHECK(!left);
}

TEST(rayHitsTheRightFace) {
    JobSystem jobs;
    World w(testGenerator(), jobs, nullptr);
    w.setRadius(2);
    settle(w, {0, 200, 0}, 1);
    w.setBlock({4, 400, 4}, B.rock[Stone]);
    const auto down = w.raycast({4.5, 403, 4.5}, {0, -1, 0}, 5), west = w.raycast({7, 400.5, 4.4}, {-1, 0, 0}, 5);
    CHECK(down && down->face == 3 && down->pos == (IVec3{4, 400, 4}));
    CHECK(west && west->face == 1 && std::fabs(west->distance - 2.f) < 1e-4f);
    CHECK(!w.raycast({4.5, 407, 4.5}, {0, -1, 0}, 5));
}
