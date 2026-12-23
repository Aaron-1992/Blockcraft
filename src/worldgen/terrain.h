// Turns the 16-block cells of the atlas into land, one block column at a time: gullies below the atlas resolution,
// rivers and lakes with real water levels, and landforms such as dunes, mesas, karst towers and floating islands.
// Every function here depends on nothing but the seed and the position, so chunks can be made in any order on any
// thread and always fit together; distant terrain asks the same functions for a coarser grid.
#pragma once
#include <memory>
#include <vector>

#include "world/constants.h"
#include "worldgen/atlas.h"
#include "worldgen/biome.h"

namespace bc {

struct Column {
    float height = 0;          // y of the ground surface; the top solid block is floor(height)
    int waterTop = -1;         // y of the topmost fluid block standing on the ground, -1 = dry
    float islandTop = 0, islandBottom = 0;   // floating island above this column when top > bottom
    int islandWater = -1;      // y of the water in the island's stream
    int fallTop = -1;          // a waterfall drops from this y down to the ground
    float roughness = 0;       // blocks by which 3D noise may push the surface in and out (cliffs, overhangs)
    float temperature = 0;     // at the ground, -1 .. 1; snow lies below -0.5
    float humidity = 0;        // 0 .. 1
    float uplift = 0, hardness = 0;
    float bank = 1e9f;         // distance to the nearest river bank, negative in the river
    float slope = 0;           // rough steepness in blocks per block (from the atlas, without the finest detail)
    float volcanic = 0;        // 0 .. 1 near volcanoes
    Biome biome = Biome::Grassland;
    bool lava = false;         // the fluid is lava
    bool sea = false;          // the water belongs to the sea
    int ground() const { return ifloor(height); }
    bool wet() const { return waterTop > ground(); }
    bool hasIsland() const { return islandTop > islandBottom; }
};

class Terrain {
public:
    explicit Terrain(std::shared_ptr<const Atlas> atlas);
    const Atlas& atlas() const { return *atlas_; }
    const std::shared_ptr<const Atlas>& atlasPtr() const { return atlas_; }
    uint32_t seed() const { return seed_; }

    // A rectangle of columns that share the rivers and volcanoes near them.
    class Area {
    public:
        Area(const Terrain& t, int x0, int z0, int x1, int z1);
        Column at(int x, int z) const;

    private:
        struct Reach { Vec2 a, b; float levelA, levelB, widthA, widthB; };   // piece of a river
        struct Macro { float height; Vec2 gradient; float temperature, humidity, uplift, hardness, crest; };

        Macro macro(float x, float z) const;
        float lake(float x, float z, float& level) const;
        void collectRivers(int cx0, int cz0, int cx1, int cz1);
        void collectIslands(int x0, int z0, int x1, int z1);
        void shapeLandforms(Column& c, float& h, float x, float z, const Macro& m) const;
        void shapeVolcanoes(Column& c, float& h, float x, float z, float& lavaLevel, float& craterLake) const;
        void shapeWater(Column& c, float h, float wx, float wz, float lavaLevel, float craterLake) const;
        void cenotes(Column& c, float x, float z, const Macro& m) const;
        void floatingIslands(Column& c, float x, float z) const;
        Biome classify(const Column& c, float x, float z, const Macro& m) const;

        const Terrain& t_;
        std::vector<Reach> reaches_;
        std::vector<Volcano> volcanoes_;   // moved next to this area
        struct Island { float x, z, radius, y; Vec2 stream; uint32_t id; };
        std::vector<Island> islands_;
    };

    Column column(int x, int z) const { return Area(*this, x, z, x, z).at(x, z); }

    // A pleasant place to start somewhere on the planet, and a dry one near a given point.
    IVec3 findSpawn() const;
    IVec3 dryPlaceNear(int x, int z) const;

    // Where the ground really is after 3D noise has pushed cliffs in and out.
    bool solidAt(const Column& c, int x, int y, int z) const;
    int groundAt(const Column& c, int x, int z) const;   // topmost solid y
    // Limestone towers and sinkholes need the same mask in several places.
    float karstRegion(float x, float z) const;

private:
    float gullies(float x, float z, Vec2 gradient, float crest) const;
    std::shared_ptr<const Atlas> atlas_;
    uint32_t seed_;
};

}  // namespace bc
