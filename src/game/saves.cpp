#include "game/saves.h"

#include <algorithm>
#include <chrono>
#include <random>

#include "core/files.h"
#include "core/log.h"

namespace bc {
namespace fs = std::filesystem;
namespace {

constexpr uint32_t kMagic = 0x31574342;   // "BCW1"
constexpr uint32_t kMostBytes = 64u << 20;

fs::path worldsFolder() { return userDataDir() / "worlds"; }
int64_t now() { return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }

}  // namespace

uint32_t seedOf(const std::string& text) {
    if (text.empty()) return std::random_device{}();
    if (text.find_first_not_of("0123456789") == std::string::npos && text.size() < 10) return uint32_t(std::stoul(text));
    uint32_t h = 2166136261u;
    for (const char c : text) h = (h ^ uint8_t(c)) * 16777619u;
    return h;
}

bool writeWorld(const WorldInfo& w, const Bytes& body) {
    ByteWriter out;
    out.put(kMagic);
    out.putString(w.name);
    out.put(w.seed);
    out.put(uint8_t(w.mode));
    out.put(now());
    const Bytes packed = compress(body.data(), body.size());
    out.put(uint32_t(body.size()));
    out.put(uint32_t(packed.size()));
    out.putBytes(packed.data(), packed.size());
    return writeFile(w.folder / "world.dat", out.bytes);
}

std::optional<Bytes> readWorld(const fs::path& folder, WorldInfo& w) {
    const auto file = readFile(folder / "world.dat");
    if (!file) return std::nullopt;
    ByteReader in(*file);
    if (in.get<uint32_t>() != kMagic) return std::nullopt;
    w.folder = folder;
    w.name = in.getString();
    w.seed = in.get<uint32_t>();
    w.mode = GameMode(std::min<uint8_t>(in.get<uint8_t>(), 1));
    w.played = in.get<int64_t>();
    const auto size = in.get<uint32_t>(), packed = in.get<uint32_t>();
    const uint8_t* p = in.getBytes(packed);
    if (!in.ok() || size > kMostBytes) return std::nullopt;
    Bytes body(size);
    if (size && !decompress(p, packed, body.data(), size)) return std::nullopt;
    return body;
}

std::vector<WorldInfo> listWorlds() {
    std::vector<WorldInfo> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(worldsFolder(), ec)) {
        WorldInfo w;
        if (e.is_directory() && readWorld(e.path(), w)) out.push_back(std::move(w));
    }
    std::sort(out.begin(), out.end(), [](const WorldInfo& a, const WorldInfo& b) { return a.played > b.played; });
    return out;
}

WorldInfo newWorld(const std::string& name, const std::string& seed, GameMode mode) {
    WorldInfo w;
    w.name = name.empty() ? "New World" : name;
    w.seed = seedOf(seed);
    w.mode = mode;
    std::string plain;
    for (const char c : w.name) plain += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
    if (plain.size() > 40) plain.resize(40);
    std::error_code ec;
    w.folder = worldsFolder() / plain;
    for (int k = 2; fs::exists(w.folder, ec); ++k) w.folder = worldsFolder() / (plain + "_" + std::to_string(k));
    fs::create_directories(w.folder, ec);
    if (ec) logf("Cannot make %s: %s", utf8(w.folder).c_str(), ec.message().c_str());
    writeWorld(w, {});
    return w;
}

void deleteWorld(const WorldInfo& w) {
    std::error_code ec;
    if (w.folder.parent_path() == worldsFolder() && fs::exists(w.folder / "world.dat", ec)) fs::remove_all(w.folder, ec);
    if (ec) logf("Cannot delete %s: %s", utf8(w.folder).c_str(), ec.message().c_str());
}

void putStack(ByteWriter& out, const ItemStack& s) {
    out.putString(s.empty() ? std::string() : itemInfo(s.item).name);
    out.put(s.count);
    out.put(s.wear);
}
ItemStack getStack(ByteReader& in) {
    const std::string name = in.getString();
    ItemStack s;
    s.item = name.empty() ? ItemId(0) : item(name);
    s.count = in.get<uint8_t>();
    s.wear = in.get<uint16_t>();
    return s.empty() ? ItemStack{} : s;
}

}  // namespace bc
