// Chunks on disk. Only chunks that somebody changed are kept; everything else is made again from the seed.
#pragma once
#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_map>

#include "core/codec.h"
#include "core/jobs.h"
#include "world/chunk.h"

namespace bc {

Bytes packChunk(const Chunk& c);
std::unique_ptr<Chunk> unpackChunk(ChunkPos pos, const Bytes& data);   // nullptr when the data is damaged

class ChunkStorage : public std::enable_shared_from_this<ChunkStorage> {
public:
    explicit ChunkStorage(std::filesystem::path folder);
    ~ChunkStorage();
    std::unique_ptr<Chunk> load(ChunkPos pos);                          // nullptr: never changed. Any thread
    void save(std::shared_ptr<const Chunk> snapshot, JobSystem& jobs);  // written by a job; load() sees it at once
    void flush();                                                       // writes whatever is still waiting
    bool ok() const { return ok_; }                                     // false after a failed write

private:
    struct Region;
    Region& region(ChunkPos pos);
    void write(ChunkPos pos);

    std::filesystem::path folder_;
    std::mutex waitingMutex_, fileMutex_;
    std::unordered_map<ChunkPos, std::shared_ptr<const Chunk>, ChunkPosHash> waiting_;
    std::unordered_map<ChunkPos, std::unique_ptr<Region>, ChunkPosHash> regions_;
    std::atomic<bool> ok_{true};
};

}  // namespace bc
