#include "world/storage.h"

#include <algorithm>
#include <fstream>
#include <string>

#include "core/files.h"
#include "core/log.h"

namespace bc {
namespace fs = std::filesystem;

// --- One chunk as bytes ----------------------------------------------------------------------------------------------
// Blocks and items are written by name, so a save survives new blocks in later versions of the game.

namespace {
constexpr uint32_t kChunkFormat = 1;

void putStack(ByteWriter& w, const ItemStack& s) {
    w.putString(s.empty() ? std::string() : itemInfo(s.item).name);
    w.put(s.count);
    w.put(s.wear);
}
ItemStack getStack(ByteReader& r) {
    ItemStack s;
    s.item = item(r.getString());
    s.count = r.get<uint8_t>();
    s.wear = r.get<uint16_t>();
    return s.item ? s : ItemStack{};
}
}  // namespace

Bytes packChunk(const Chunk& c) {
    std::vector<int> number(size_t(BlockRegistry::get().stateCount()), -1);
    std::vector<BlockState> used;
    auto numberOf = [&](BlockState s) {
        int& n = number[s];
        if (n < 0) { n = int(used.size()); used.push_back(s); }
        return uint16_t(n);
    };
    ByteWriter body;
    for (const StorePtr& s : c.blocks) {
        body.put(uint8_t(s->bits()));
        body.put(uint16_t(s->palette().size()));
        for (const uint16_t v : s->palette()) body.put(numberOf(v));
        if (s->bits() == 16) {
            for (uint64_t w : s->words()) {
                uint64_t out = 0;
                for (int k = 0; k < 64; k += 16) out |= uint64_t(numberOf(BlockState(w >> k))) << k;
                body.put(out);
            }
        } else body.putBytes(reinterpret_cast<const uint8_t*>(s->words().data()), s->words().size() * 8);
    }
    ByteWriter w;
    w.put(uint16_t(used.size()));
    for (const BlockState s : used) { w.putString(blockOf(s).name); w.put(info(s).meta); }
    w.putBytes(reinterpret_cast<const uint8_t*>(c.biomes.data()), c.biomes.size());
    w.put(c.tints);
    w.put(uint16_t(c.containers.size()));
    for (const auto& [at, box] : c.containers) {
        w.put(int32_t(at));
        w.put(box.burn); w.put(box.burnTotal); w.put(box.cook);
        w.put(uint16_t(box.slots.size()));
        for (const ItemStack& s : box.slots) putStack(w, s);
    }
    w.putBytes(body.bytes.data(), body.bytes.size());

    ByteWriter out;
    out.put(kChunkFormat);
    out.put(uint32_t(w.bytes.size()));
    const Bytes z = compress(w.bytes.data(), w.bytes.size());
    out.putBytes(z.data(), z.size());
    return std::move(out.bytes);
}

std::unique_ptr<Chunk> unpackChunk(ChunkPos pos, const Bytes& data) {
    ByteReader head(data);
    if (head.get<uint32_t>() != kChunkFormat) return nullptr;
    const auto size = head.get<uint32_t>();
    if (size > 64u << 20) return nullptr;
    Bytes raw(size);
    if (!decompress(data.data() + 8, data.size() - 8, raw.data(), raw.size())) return nullptr;
    ByteReader r(raw);
    auto c = std::make_unique<Chunk>();
    c->pos = pos;
    c->modified = true;
    std::vector<BlockState> states(r.get<uint16_t>());
    for (BlockState& s : states) {
        const Block* b = BlockRegistry::get().find(r.getString());
        const int meta = r.get<uint8_t>();
        s = b ? BlockState(b->first + std::min(meta, int(b->states) - 1)) : BlockState(0);
    }
    auto stateOf = [&](uint16_t n) { return n < states.size() ? states[n] : BlockState(0); };
    if (const uint8_t* p = r.getBytes(c->biomes.size()))
        for (size_t i = 0; i < c->biomes.size(); ++i) c->biomes[i] = Biome(std::min<int>(p[i], int(Biome::Count) - 1));
    c->tints = r.get<Tints>();
    for (int n = r.get<uint16_t>(); n > 0 && r.ok(); --n) {
        Container& box = c->containers[r.get<int32_t>()];
        box.burn = r.get<int>(); box.burnTotal = r.get<int>(); box.cook = r.get<int>();
        box.slots.resize(std::min<size_t>(r.get<uint16_t>(), 256));
        for (ItemStack& s : box.slots) s = getStack(r);
    }
    for (StorePtr& s : c->blocks) {
        const int bits = r.get<uint8_t>();
        std::vector<uint16_t> palette(r.get<uint16_t>());
        for (uint16_t& v : palette) v = stateOf(r.get<uint16_t>());
        const size_t words = size_t(PaletteStore::kVolume) * size_t(bits) / 64;
        if (!r.ok() || !PaletteStore::plausible(bits, palette.size(), words)) return nullptr;
        const uint8_t* p = r.getBytes(words * 8);
        if (!p && words) return nullptr;
        std::vector<uint64_t> w(words);
        if (words) std::memcpy(w.data(), p, words * 8);
        if (bits == 16)
            for (uint64_t& v : w) {
                uint64_t out = 0;
                for (int k = 0; k < 64; k += 16) out |= uint64_t(stateOf(uint16_t(v >> k))) << k;
                v = out;
            }
        s = std::make_shared<PaletteStore>(bits, std::move(palette), std::move(w));
    }
    if (!r.ok()) return nullptr;
    c->findTops();
    return c;
}

// --- 32 x 32 chunks share a file -------------------------------------------------------------------------------------
// A new version of a chunk goes to a free place and only then is the table at the start of the file pointed to it, so
// a crash in between costs nothing but that one save.

struct ChunkStorage::Region {
    static constexpr uint32_t kMagic = 0x31524342, kSector = 4096, kTableSectors = 3;
    struct Entry { uint32_t sector = 0, bytes = 0; };

    explicit Region(const fs::path& path) {
        std::error_code ec;
        if (!fs::exists(path, ec)) {
            std::ofstream make(path, std::ios::binary);
            const std::vector<char> zero(kSector * kTableSectors);
            make.write(reinterpret_cast<const char*>(&kMagic), 4);
            make.write(zero.data(), std::streamsize(zero.size()) - 4);
        }
        file.open(path, std::ios::binary | std::ios::in | std::ios::out);
        uint32_t magic = 0;
        file.read(reinterpret_cast<char*>(&magic), 4);
        file.read(reinterpret_cast<char*>(table.data()), sizeof table);
        if (!file || magic != kMagic) { logf("Region file unreadable: %s", utf8(path).c_str()); table.fill({}); good = false; }
        used.assign(kTableSectors, true);
        for (const Entry& e : table) mark(e, true);
    }
    static uint32_t sectors(uint32_t bytes) { return (bytes + kSector - 1) / kSector; }
    void mark(const Entry& e, bool on) {
        if (!e.bytes || e.sector > 1u << 22) return;
        const size_t end = size_t(e.sector) + sectors(e.bytes);
        if (used.size() < end) used.resize(end, false);
        std::fill(used.begin() + e.sector, used.begin() + std::ptrdiff_t(end), on);
    }
    static size_t indexOf(ChunkPos p) { return size_t((p.z & 31) * 32 + (p.x & 31)); }

    std::optional<Bytes> read(ChunkPos p) {
        const Entry e = table[indexOf(p)];
        if (!e.bytes) return std::nullopt;
        Bytes b(e.bytes);
        file.clear();
        file.seekg(std::streamoff(e.sector) * kSector);
        file.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size()));
        if (!file) return std::nullopt;
        return b;
    }
    bool write(ChunkPos p, const Bytes& b) {
        const uint32_t need = sectors(uint32_t(b.size()));
        uint32_t at = kTableSectors, run = 0;
        for (uint32_t i = kTableSectors; i < used.size() && run < need; ++i) {
            if (used[i]) { run = 0; at = i + 1; }
            else ++run;
        }
        const Entry fresh{at, uint32_t(b.size())};
        file.clear();
        file.seekp(std::streamoff(at) * kSector);
        file.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
        file.flush();
        Entry& e = table[indexOf(p)];
        file.seekp(std::streamoff(4 + indexOf(p) * sizeof(Entry)));
        file.write(reinterpret_cast<const char*>(&fresh), sizeof fresh);
        file.flush();
        if (!file) return false;
        mark(e, false);
        e = fresh;
        mark(e, true);
        return true;
    }

    std::fstream file;
    std::array<Entry, 1024> table{};
    std::vector<bool> used;
    bool good = true;
};

ChunkStorage::ChunkStorage(fs::path folder) : folder_(std::move(folder)) {
    std::error_code ec;
    fs::create_directories(folder_, ec);
}
ChunkStorage::~ChunkStorage() { flush(); }

ChunkStorage::Region& ChunkStorage::region(ChunkPos p) {
    const ChunkPos key{p.x >> 5, p.z >> 5};
    auto& r = regions_[key];
    if (!r) r = std::make_unique<Region>(folder_ / ("r." + std::to_string(key.x) + "." + std::to_string(key.z) + ".bcr"));
    return *r;
}

std::unique_ptr<Chunk> ChunkStorage::load(ChunkPos pos) {
    {
        std::lock_guard lock(waitingMutex_);
        if (const auto it = waiting_.find(pos); it != waiting_.end()) {   // not even written yet
            auto c = std::make_unique<Chunk>(*it->second);
            return c;
        }
    }
    std::optional<Bytes> data;
    {
        std::lock_guard lock(fileMutex_);
        const ChunkPos key{pos.x >> 5, pos.z >> 5};
        std::error_code ec;
        if (!regions_.contains(key) && !fs::exists(folder_ / ("r." + std::to_string(key.x) + "." + std::to_string(key.z) + ".bcr"), ec)) return nullptr;
        data = region(pos).read(pos);
    }
    if (!data) return nullptr;
    auto c = unpackChunk(pos, *data);
    if (!c) logf("Chunk %d %d is damaged and will be made anew", pos.x, pos.z);
    return c;
}

void ChunkStorage::save(std::shared_ptr<const Chunk> snapshot, JobSystem& jobs) {
    const ChunkPos pos = snapshot->pos;
    {
        std::lock_guard lock(waitingMutex_);
        waiting_[pos] = std::move(snapshot);
    }
    jobs.submit(50.f, [self = shared_from_this(), pos] { self->write(pos); });
}

void ChunkStorage::write(ChunkPos pos) {
    std::lock_guard file(fileMutex_);   // one writer at a time, so a newer version can never be overtaken by an older one
    std::shared_ptr<const Chunk> c;
    {
        std::lock_guard lock(waitingMutex_);
        const auto it = waiting_.find(pos);
        if (it == waiting_.end()) return;
        c = it->second;
    }
    if (!region(pos).write(pos, packChunk(*c)) && ok_.exchange(false)) logf("Could not write chunk %d %d - is the disk full?", pos.x, pos.z);
    std::lock_guard lock(waitingMutex_);
    if (const auto it = waiting_.find(pos); it != waiting_.end() && it->second == c) waiting_.erase(it);
}

void ChunkStorage::flush() {
    std::vector<ChunkPos> left;
    {
        std::lock_guard lock(waitingMutex_);
        for (const auto& [p, c] : waiting_) left.push_back(p);
    }
    for (const ChunkPos p : left) write(p);
}

}  // namespace bc
