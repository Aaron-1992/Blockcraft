// A world being played: ties together the loaded chunks, the player, everything that moves, and the passing of time.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "game/creatures.h"
#include "game/events.h"
#include "game/particles.h"
#include "game/player.h"
#include "game/rules.h"
#include "game/saves.h"
#include "worldgen/generator.h"

namespace bc {

struct Drop { Body body; ItemStack stack; int age = 0, wait = 10; };
struct Arrow { DVec3 pos, last; Vec3 vel; float damage = 2; int age = 0; bool stuck = false, byPlayer = false, snowball = false; };
struct FallingBlock { Body body; BlockState state = 0; int age = 0; bool drops = false; };   // drops: lands as an item, not a block (felled logs)
struct LitTnt { Body body; float fuse = 4; };

struct Weather {
    float rain = 0, overcast = 0, wetness = 0, flash = 0;   // what it is like now, 0..1
    bool rainy = false, stormy = false;                     // what is on its way
    int left = 9000;                                        // ticks until it changes
    float temperature = 0, humidity = 0.5f;                 // where the player is
    bool snows() const { return temperature < -0.5f; }
    bool dry() const { return humidity < 0.16f; }
};

class Session {
public:
    static constexpr int kTicks = 20;               // per second
    static constexpr double kDaySeconds = 1200;

    Session(WorldInfo info, std::shared_ptr<const Atlas> atlas, JobSystem& jobs);
    ~Session();

    void update(const Controls& c, float dt);       // once per frame
    bool loaded();                                  // the surroundings of the player are there
    void save(bool wait);
    void respawn();

    // --- things that happen, called from everywhere in the game
    void sound(const SoundEvent& e) { sounds.push_back(e); }
    void say(std::string text) { message = std::move(text); messageLeft = 4; }
    void drop(ItemStack s, DVec3 at);
    void toss(ItemStack s, DVec3 at, Vec3 vel);
    void shoot(DVec3 at, Vec3 vel, float damage, bool byPlayer, bool snowball = false);
    void ignite(IVec3 p, float fuse);
    void fall(IVec3 p, BlockState s, Vec3 vel = {}, bool drops = false);
    void sleep(IVec3 bed);
    void playerDied();

    int64_t ticks() const { return ticks_; }
    float between() const { return float(left_) * float(kTicks); }   // how far we are between two ticks, 0..1
    float daylight() const;
    bool rainingAt(DVec3 p) const;
    bool occupied(IVec3 block, const AABB& box) const;   // would a block there be inside somebody?
    bool paused = false;

    WorldInfo info;
    World world;
    Player player;
    Creatures creatures;
    Rules rules{*this};
    Particles particles;
    Weather weather;
    std::vector<Drop> drops;
    std::vector<Arrow> arrows;
    std::vector<FallingBlock> falling;
    std::vector<LitTnt> bombs;
    double time = 0.32;                             // days; 0 = midnight, 0.5 = noon

    struct Request { enum Kind { None, Craft, Furnace, Chest } kind = None; IVec3 pos; } request;   // a screen the player wants to see
    std::vector<SoundEvent> sounds;                 // taken by the audio every frame
    std::string message;
    float messageLeft = 0, asleep = 0;              // asleep: 0..1 while the night passes

private:
    void tick();
    void tickThings();
    void tickFurnaces();
    void tickWeather();
    void tickAmbience();                            // birds, frogs, surf, dripping caves
    void settle();                                  // puts the player on solid ground
    void load(const Bytes& body);

    int64_t ticks_ = 0;
    double left_ = 0, sinceSave_ = 0;
    int thunder_ = 0;
    bool settled_ = false;
    Rng rng_{31};
};

}  // namespace bc
