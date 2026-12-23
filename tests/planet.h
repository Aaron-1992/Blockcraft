// One planet for all tests; simulating it takes a few seconds, so it is kept in the temp folder.
#pragma once
#include <filesystem>

#include "worldgen/generator.h"

inline std::shared_ptr<const bc::Generator> testGenerator() {
    static const auto g = [] {
        const auto file = std::filesystem::temp_directory_path() / "blockcraft-test-planet.bin";
        auto atlas = bc::Atlas::load(file, 7);
        if (!atlas) { atlas = bc::Atlas::simulate(7); atlas->save(file); }
        return std::make_shared<const bc::Generator>(atlas);
    }();
    return g;
}
