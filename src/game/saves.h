// The worlds on disk. Each has a folder: world.dat (this file), planet.bin (Atlas), r.<x>.<z>.bcr (changed chunks).
#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "core/codec.h"
#include "game/player.h"

namespace bc {

struct WorldInfo {
    std::string name;
    std::filesystem::path folder;
    uint32_t seed = 0;
    GameMode mode = GameMode::Survival;
    int64_t played = 0;            // seconds since 1970
    std::optional<IVec3> start;    // chosen on the map; only matters when the world is entered for the first time
};

std::vector<WorldInfo> listWorlds();                       // last played first
WorldInfo newWorld(const std::string& name, const std::string& seed, GameMode mode);   // makes the folder
void deleteWorld(const WorldInfo& w);
uint32_t seedOf(const std::string& text);                  // numbers as they are, words as a hash, nothing = random

// The part of world.dat after the header; empty for a new world.
bool writeWorld(const WorldInfo& w, const Bytes& body);
std::optional<Bytes> readWorld(const std::filesystem::path& folder, WorldInfo& info);

// Items by name, so that later versions may add and reorder them.
void putStack(ByteWriter& out, const ItemStack& s);
ItemStack getStack(ByteReader& in);

}  // namespace bc
