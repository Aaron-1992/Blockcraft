// The person at the keyboard: how they move, how they feel, what they do with their hands.
#pragma once
#include <optional>

#include "game/body.h"
#include "game/inventory.h"

namespace bc {

class Session;
enum class GameMode : uint8_t { Survival, Creative };

// What the player wants during one frame, free of keys and mice.
struct Controls {
    Vec2 move;                       // right, forward
    Vec2 look;                       // radians
    bool jump = false, sneak = false, sprint = false, attack = false, use = false;   // held
    bool jumped = false, attacked = false, used = false, pick = false, drop = false, dropStack = false;   // just pressed
    int slot = -1, scroll = 0;
};

class Player {
public:
    static constexpr float kEye = 1.62f, kSneakEye = 1.35f;

    void update(Session& s, const Controls& c, float dt);   // every frame
    void tick(Session& s);                                  // twenty times a second
    void hurt(Session& s, float amount, DVec3 from, float push = 0, bool armoured = true);
    void feed(float food, float saturation) { hunger = std::min(20.f, hunger + food); reserve = std::min(hunger, reserve + saturation); }
    void tire(float amount) { tired += amount; }
    void place(DVec3 p) { body.pos = body.last = p; body.vel = {}; fallen_ = burning_ = 0; }   // somewhere else, at once

    DVec3 eye() const { return body.pos + Vec3{0, eyeHeight, 0}; }
    Vec3 direction() const { return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)}; }
    ItemStack& hand() { return inventory.slots[size_t(held)]; }
    const ItemStack& hand() const { return inventory.slots[size_t(held)]; }
    bool creative() const { return mode == GameMode::Creative; }
    bool dead() const { return health <= 0; }

    GameMode mode = GameMode::Survival;
    Body body;
    float yaw = 0, pitch = 0, eyeHeight = kEye;
    bool flying = false, sneaking = false, sprinting = false;
    float health = 20, hunger = 20, reserve = 5, air = 12, tired = 0;   // air in seconds
    Inventory inventory;
    int held = 0;
    IVec3 home{};                     // where they wake up again
    bool homeSet = false;

    // for the picture
    std::optional<World::Hit> target;
    uint32_t aimed = 0;               // creature under the crosshair, 0 = none
    float digging = 0;                // progress on the target, 0..1
    float swing = 0, equip = 1;       // hand animations, 0..1
    float walked = 0, bob = 0;        // distance on foot; strength of the bobbing
    float pull = 0;                   // how far the bow is drawn; how much of a meal is eaten
    float pain = 0;                   // red flash
    float land = 0;                   // the camera dips on landing

private:
    void walk(Session& s, const Controls& c, float dt);
    void aim(Session& s);
    void work(Session& s, const Controls& c, float dt);
    bool useItem(Session& s, bool pressed, float dt);
    bool useBlock(Session& s);
    void wear(int amount = 1);

    float fallen_ = 0, lastJump_ = 9, stepLeft_ = 0, useDelay_ = 0, heal_ = 0, safe_ = 0, burning_ = 0, digSound_ = 0, breakPause_ = 0;
    IVec3 digAt_;
    BlockState digState_ = 0;
    ItemId lastHeld_ = 0;
};

}  // namespace bc
