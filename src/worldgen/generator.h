// Builds chunks. Thread-safe: generate() may run on any number of threads at once.
#pragma once
#include <memory>

#include "world/chunk.h"
#include "worldgen/caves.h"
#include "worldgen/flora.h"
#include "worldgen/geology.h"
#include "worldgen/terrain.h"

namespace bc {

class Generator {
public:
    explicit Generator(std::shared_ptr<const Atlas> atlas);
    std::unique_ptr<Chunk> generate(ChunkPos pos) const;

    const Terrain& terrain() const { return terrain_; }
    const Flora& flora() const { return flora_; }
    const Geology& geology() const { return geology_; }
    uint32_t surfaceSeed() const { return seed_; }   // for groundCover()

private:
    struct Work;
    void raiseRock(Work& w) const;
    void hollowOut(Work& w) const;
    void pourWater(Work& w) const;
    void coverSurface(Work& w) const;
    void hangIslands(Work& w) const;
    void sowOres(Work& w) const;
    void furnishCaves(Work& w) const;
    void growPlants(Work& w) const;
    void layDownSnow(Work& w) const;
    void finish(Work& w, Chunk& chunk) const;

    Terrain terrain_;
    Caves caves_;
    Geology geology_;
    Flora flora_;
    uint32_t seed_;
};

// The ground cover of a column, also used to colour distant terrain.
struct Cover { BlockState top, under; int depth; };
Cover groundCover(const Column& c, float slope, int x, int z, uint32_t seed);

}  // namespace bc
