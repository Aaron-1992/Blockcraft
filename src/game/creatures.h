// Animals and monsters: what they are like, what they want, where they appear.
#pragma once
#include <vector>

#include "core/codec.h"
#include "core/random.h"
#include "game/body.h"

namespace bc {

class Session;

struct Species {
    const char* name;
    float width, height;
    float walk, run;            // blocks per second
    float health, damage;
    bool hostile;
    bool shy;                   // keeps away from people
    float pitch;                // of its voice
    const char* drops;          // item*most, separated by spaces
    const char* likes;          // food it follows and breeds with
};
const Species& speciesOf(Creature c);

struct Mob {
    enum class Mood : uint8_t { Rest, Wander, Flee, Follow, Hunt };
    uint32_t id = 0;
    Creature kind = Creature::Sheep;
    Body body;
    float yaw = 0, lastYaw = 0, headYaw = 0, headPitch = 0;   // the head turns relative to the body
    float health = 10;
    float walked = 0, lastWalked = 0, pace = 0;               // for the legs
    int hurt = 0, rest = 0, attack = 0, love = 0, age = 0;    // ticks; a negative age is a young one's time to grow up
    int alarm = 0;                                            // ticks of fear or anger left
    int air = 200, burning = 0, dying = 0;
    bool shorn = false, keep = false;                         // keep: somebody cared for it, so it stays and is saved
    Mood mood = Mood::Rest;
    DVec3 goal;
    std::vector<IVec3> path;
    size_t at = 0;
    int think = 0;
    bool young() const { return age < 0; }
    float scale() const { return young() ? 0.55f : 1.f; }
};

class Creatures {
public:
    std::vector<Mob> all;

    void tick(Session& s);
    Mob* spawn(Creature kind, DVec3 at, bool keep = false);
    Mob* find(uint32_t id);
    uint32_t under(DVec3 from, Vec3 dir, float reach) const;       // first creature along a ray, 0 = none
    void strike(Session& s, uint32_t id, float damage, Vec3 push, bool byPlayer);
    bool offer(Session& s, uint32_t id, ItemStack& hand);          // food, shears
    void populate(Session& s, int tries);

    void save(ByteWriter& out) const;
    void load(ByteReader& in);

private:
    void act(Session& s, Mob& m);
    void decide(Session& s, Mob& m);
    void steer(Session& s, Mob& m);
    void die(Session& s, Mob& m, bool byPlayer);
    uint32_t next_ = 1;
    Rng rng_{4711};
};

}  // namespace bc
