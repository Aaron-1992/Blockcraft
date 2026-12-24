// How blocks behave: what may stand where, what falls, flows, grows, decays and blows up.
#pragma once
#include <optional>
#include <queue>
#include <unordered_map>
#include <unordered_set>

#include "core/random.h"
#include "world/world.h"

namespace bc {

class Session;

class Rules {
public:
    explicit Rules(Session& s) : s_(s) {}

    // --- by hand
    bool place(const World::Hit& hit, BlockState block, Vec3 dir, DVec3 eye, float yaw);   // true when it was built
    void dig(IVec3 p, const Item* tool, bool drops);      // breaks a block together with whatever depends on it
    bool toggle(IVec3 p);                                 // doors and trapdoors
    bool fertilize(IVec3 p);                              // bone meal
    void explode(DVec3 at, float power);

    // --- on its own
    void tick();
    bool supported(IVec3 p, BlockState s) const;

private:
    enum class Task : uint8_t { Flow, Leaf, Fell };
    struct Due { int64_t tick; IVec3 pos; Task task; bool operator<(const Due& o) const { return tick > o.tick; } };
    struct PosHash { size_t operator()(IVec3 p) const { return size_t(hash3(p.x, p.y, p.z, 1)); } };

    void later(IVec3 p, Task t, int ticks);
    void react(IVec3 p);                                  // it or a neighbour of it has changed
    void flow(IVec3 p);
    bool harden(IVec3 p);                                 // lava that meets water
    std::optional<IVec3> otherHalf(IVec3 p, BlockState s) const;   // of doors, beds and tall plants
    bool floodable(BlockState s) const;
    void flood(IVec3 p, BlockState liquid);
    int distanceToDrop(IVec3 p, int from, int depth, uint16_t kind) const;
    void grow(IVec3 p, BlockState s);                     // a random moment in the life of a block
    bool growSapling(IVec3 p, Wood wood);
    void logGone(IVec3 p);                                // may bring down the rest of the tree
    bool holdsLeaf(IVec3 p) const;

    Session& s_;
    std::priority_queue<Due> due_;
    std::unordered_set<IVec3, PosHash> waiting_[3];
    std::unordered_map<IVec3, int, PosHash> leafTries_;   // leaves still held by a falling trunk get asked again
    Rng rng_{99};
};

int facingOf(float yaw);                                  // 0 north, 1 east, 2 south, 3 west
bool isLog(BlockState s);
bool isSoil(BlockState s);

}  // namespace bc
