// Draws maps of generated worlds without starting the game.
//   worldmap planet  <seed> <out.png>                       the whole planet, one pixel per 32 blocks
//   worldmap globe   <seed> <out.png> [size]                the planet seen from space
//   worldmap region  <seed> <out.png> <x> <z> <size> [step] blocks around a point, one pixel per `step` blocks
//   worldmap spawn   <seed>                                 prints the start position
//   worldmap census  <seed>                                 share of each biome over the land
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>

#include "worldgen/mapview.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include "stb/stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

using namespace bc;

static std::shared_ptr<const Atlas> planet(uint32_t seed) {
    const auto file = std::filesystem::temp_directory_path() / ("blockcraft-atlas-" + std::to_string(seed) + ".bin");
    if (auto a = Atlas::load(file, seed)) return a;
    const auto t0 = std::chrono::steady_clock::now();
    auto a = Atlas::simulate(seed);
    std::printf("planet simulated in %.2f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    a->save(file);
    return a;
}

static void drawArea(const Terrain& t, const char* out, int x0, int z0, int pixels, int step) {
    const std::vector<uint8_t> img = drawMap(t, x0, z0, pixels, pixels, step);
    stbi_write_png(out, pixels, pixels, 3, img.data(), pixels * 3);
}

int main(int argc, char** argv) {
    if (argc < 3) { std::puts("worldmap planet|region|spawn|census <seed> ..."); return 1; }
    const std::string mode = argv[1];
    const auto seed = uint32_t(std::strtoul(argv[2], nullptr, 10));
    const Terrain t(planet(seed));
    if (mode == "globe" && argc > 3) {
        const int size = argc > 4 ? std::atoi(argv[4]) : 1024;
        std::vector<uint8_t> img(size_t(size) * size_t(size) * 4);
        drawPlanet(t, img, size, size);
        stbi_write_png(argv[3], size, size, 4, img.data(), size * 4);
    } else if (mode == "planet" && argc > 3) drawArea(t, argv[3], 0, 0, Atlas::kSpan / 32, 32);
    else if (mode == "region" && argc > 6) {
        const int size = std::atoi(argv[6]), step = argc > 7 ? std::atoi(argv[7]) : 1;
        drawArea(t, argv[3], std::atoi(argv[4]) - size * step / 2, std::atoi(argv[5]) - size * step / 2, size, step);
    } else if (mode == "spawn") {
        const IVec3 p = t.findSpawn();
        std::printf("spawn %d %d %d in %s\n", p.x, p.y, p.z, biomeInfo(t.column(p.x, p.z).biome).name);
    } else if (mode == "census") {
        std::map<std::string, int> count;
        int land = 0;
        float top = 0;
        for (int z = 0; z < Atlas::kSpan; z += 96)
            for (int x = 0; x < Atlas::kSpan; x += 96) {
                const Column c = t.column(x, z);
                top = std::max(top, c.height);
                if (c.sea) continue;
                ++land;
                ++count[biomeInfo(c.biome).name];
            }
        std::printf("highest ground y=%.0f\n", top);
        for (const auto& [name, n] : count) std::printf("%-16s %5.2f %%\n", name.c_str(), 100.0 * n / land);
    } else return 1;
}
