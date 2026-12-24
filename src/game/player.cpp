#include "game/player.h"

#include "game/session.h"
#include "world/shapes.h"

namespace bc {
namespace {

float toward(float now, float goal, float rate, float dt) { return now + (goal - now) * (1.f - std::exp(-rate * dt)); }

}  // namespace

// --- moving ----------------------------------------------------------------------------------------------------------

void Player::update(Session& s, const Controls& c, float dt) {
    if (dead()) { body.last = body.pos; return; }
    yaw = std::remainder(yaw + c.look.x, kTau);
    pitch = std::clamp(pitch + c.look.y, -1.553f, 1.553f);
    if (c.slot >= 0) held = c.slot;
    if (c.scroll) held = floorMod(held - c.scroll, Inventory::kHotbar);
    if (hand().item != lastHeld_) { lastHeld_ = hand().item; equip = 0; pull = 0; }
    equip = std::min(1.f, equip + dt * 4.f);
    swing = std::max(0.f, swing - dt * 4.2f);
    pain = std::max(0.f, pain - dt * 2.f);
    land = toward(land, 0, 9.f, dt);
    for (float left = std::min(dt, 0.25f); left > 0; left -= 1.f / 90.f) walk(s, c, std::min(left, 1.f / 90.f));
    aim(s);
    work(s, c, dt);
}

void Player::walk(Session& s, const Controls& c, float dt) {
    const World& w = s.world;
    feelSurroundings(w, body);
    lastJump_ += dt;
    if (c.jumped && dt > 0) {
        if (creative() && lastJump_ < 0.32f && lastJump_ > 0.02f) flying = !flying, body.vel.y = 0;
        if (lastJump_ > 0.02f) lastJump_ = 0;
    }
    if (flying && body.grounded && !c.jump) flying = false;
    sneaking = c.sneak && !flying;
    eyeHeight = toward(eyeHeight, sneaking ? kSneakEye : kEye, 16.f, dt);
    body.height = sneaking && body.grounded ? 1.5f : 1.8f;
    if (body.height > 1.6f && !flying && !fits(w, body, body.pos)) body.height = 1.5f;
    body.step = 0.6f;

    Vec2 wish = c.move;
    if (const float l = length(wish); l > 1.f) wish = wish / l;
    if (pull > 0.05f) wish = wish * 0.4f;
    const bool swimming = body.wet > 0.35f && !flying;
    sprinting = c.sprint && wish.y > 0.1f && !sneaking && (creative() || hunger > 6.f);
    float speed = sneaking ? 1.35f : sprinting ? 5.7f : 4.35f;
    if (flying) speed = sprinting ? 34.f : 11.5f;
    if (swimming) speed = sprinting ? 4.2f : 2.5f;
    if (body.inLava) speed *= 0.35f;
    const float sy = std::sin(yaw), cy = std::cos(yaw);
    const Vec3 goal = Vec3{sy * wish.y + cy * wish.x, 0, -cy * wish.y + sy * wish.x} * speed;
    const BlockState under = w.block((body.pos + Vec3{0, -0.2f, 0}).floor());
    const bool slippery = body.grounded && (blockOf(under).first == B.ice || blockOf(under).first == B.packedIce || blockOf(under).first == B.blueIce);
    const float grip = flying ? 7.f : swimming ? 5.f : slippery ? 1.6f : body.grounded ? 16.f : 3.2f;
    body.vel.x = toward(body.vel.x, goal.x, grip, dt);
    body.vel.z = toward(body.vel.z, goal.z, grip, dt);

    if (flying) {
        body.vel.y = toward(body.vel.y, (float(c.jump) - float(c.sneak)) * speed * 0.75f, 9.f, dt);
        fallen_ = 0;
    } else if (swimming || body.inLava) {
        const float lift = c.jump ? 3.4f : c.sneak ? -3.2f : sprinting ? std::sin(pitch) * 4.f : -0.6f;
        body.vel.y = toward(body.vel.y, lift, 4.5f, dt);
        if (c.jump && body.blocked) body.vel.y = 5.2f;   // out of the water, onto the bank
        fallen_ = 0;
    } else if (body.climbing) {
        body.vel.y = c.jump || (body.blocked && wish.y > 0) ? 2.6f : c.sneak ? 0.f : std::max(body.vel.y - 28.f * dt, -2.8f);
        fallen_ = 0;
    } else {
        if (c.jump && body.grounded) {
            body.vel.y = 8.6f;
            if (sprinting) { body.vel.x += sy * 1.6f; body.vel.z -= cy * 1.6f; }
            tire(sprinting ? 0.2f : 0.05f);
        }
        body.vel.y = std::max(body.vel.y - 28.f * dt, -72.f);
    }

    const DVec3 from = body.pos;
    const float before = body.wet, speedDown = -body.vel.y;
    moveBody(w, body, dt, sneaking);
    if (!w.chunkAt(body.pos.floor().x, body.pos.floor().z)) { body.pos = from; body.vel = {}; return; }   // the world ends here for now
    const Vec3 went = body.pos - from;
    const float ground = std::sqrt(went.x * went.x + went.z * went.z);
    if (went.y < 0) fallen_ -= went.y;
    if (body.grounded) {
        if (fallen_ > 0.6f) { land = std::min(0.35f, fallen_ * 0.05f); s.sound({.cue = Cue::Land, .pos = body.pos, .volume = std::min(1.f, fallen_ * 0.15f), .material = blockOf(under).sound}); }
        if (fallen_ > 3.4f && !creative()) {
            const Sound soft = blockOf(under).sound;
            hurt(s, std::floor((fallen_ - 2.4f) * (soft == Sound::Snow || soft == Sound::Leaves || blockOf(under).first == B.hay ? 0.4f : 1.f)), body.pos, 0, false);
        }
        fallen_ = 0;
    }
    feelSurroundings(w, body);
    if (before < 0.05f && body.wet > 0.05f && speedDown > 4.f) { s.particles.splash(body.pos + Vec3{0, body.wet * body.height, 0}, int(std::min(40.f, speedDown * 3.f))); s.sound({.cue = Cue::Splash, .pos = body.pos, .volume = std::min(1.f, speedDown * 0.08f)}); }
    const bool stepping = body.grounded && !flying;
    bob = toward(bob, stepping ? std::min(1.f, ground / dt / 4.5f) : 0.f, 8.f, dt);
    if (stepping) walked += ground;
    if (stepping || (swimming && ground > 0)) stepLeft_ -= ground;
    if (stepLeft_ <= 0) {
        stepLeft_ = sprinting ? 2.5f : 1.9f;
        const BlockState at = w.block(body.pos.floor());
        const Sound m = swimming ? Sound::Water : info(at).shape == Shape::Layer || info(at).shape == Shape::Carpet || hasFlag(at, kPlant) ? blockOf(at).sound : blockOf(under).sound;
        if (!sneaking) s.sound({.cue = Cue::Step, .pos = body.pos, .volume = swimming ? 0.5f : 0.7f, .material = m});
    }
    if (!creative()) tire(sprinting ? ground * 0.06f : swimming ? ground * 0.012f : 0.f);
}

// --- looking ---------------------------------------------------------------------------------------------------------

void Player::aim(Session& s) {
    const float reach = creative() ? 6.f : 4.6f;
    const DVec3 from = eye();
    const Vec3 dir = direction();
    target = s.world.raycast(from, dir, reach);
    aimed = s.creatures.under(from, dir, std::min(reach, target ? target->distance : reach));
}

void Player::wear(int amount) {
    ItemStack& h = hand();
    const Item& i = itemInfo(h.item);
    if (creative() || i.durability == 0) return;
    h.wear = uint16_t(h.wear + amount);
    if (h.wear >= i.durability) h = {};
}

// --- hands -----------------------------------------------------------------------------------------------------------

void Player::work(Session& s, const Controls& c, float dt) {
    World& w = s.world;
    const Item& tool = itemInfo(hand().item);
    useDelay_ -= dt;
    breakPause_ -= dt;
    digSound_ -= dt;

    if (c.pick && target) {   // take the pointed-at block into the hand
        const ItemId want = ItemRegistry::get().ofBlock(target->state);
        int at = -1;
        for (int i = 0; i < Inventory::kCarried && at < 0; ++i) if (inventory.slots[size_t(i)].item == want) at = i;
        if (want && at >= 0 && at < Inventory::kHotbar) held = at;
        else if (want && at >= 0) std::swap(inventory.slots[size_t(at)], hand());
        else if (want && creative()) {
            for (int i = 0; i < Inventory::kHotbar && !hand().empty(); ++i) if (inventory.slots[size_t(i)].empty()) held = i;
            hand() = {want, 1, 0};
        }
    }
    if ((c.drop || c.dropStack) && !hand().empty()) {
        ItemStack out = hand();
        if (!c.dropStack) out.count = 1;
        hand().count = uint8_t(hand().count - out.count);
        if (hand().count == 0) hand() = {};
        s.toss(out, eye() + Vec3{0, -0.3f, 0}, direction() * 6.f);
        swing = 1;
    }

    if (c.attacked && aimed) {
        swing = 1;
        if (useDelay_ <= 0) {   // a blow takes the time its weapon needs; swinging at air all day hits nothing
            const float cool = tool.kind == ItemKind::Tool ? (tool.tool == Tool::Sword ? 0.38f : tool.tool == Tool::Axe ? 0.62f : 0.52f) : 0.5f;
            useDelay_ = cool;
            const bool heavy = !body.grounded && body.vel.y < -1.f && !flying;
            float damage = tool.damage * (heavy ? 1.5f : 1.f) * (creative() ? 3.f : 1.f);
            if (const Mob* m = s.creatures.find(aimed)) {
                const float reach = float(length(m->body.middle() - eye()));
                damage *= std::clamp(1.18f - reach / 4.6f, 0.55f, 1.f);   // a blow landed at full stretch has little behind it
                const Vec3 fwd{std::sin(m->yaw), 0, -std::cos(m->yaw)}, toMe = normalize(eye() - m->body.middle());
                if (dot(fwd, toMe) < -0.3f) damage *= 1.5f;   // struck from behind, where it never saw
            }
            s.creatures.strike(s, aimed, damage, direction(), true);
            if (tool.durability) wear(tool.kind == ItemKind::Tool && tool.tool != Tool::Sword ? 2 : 1);
            tire(0.1f);
            breakPause_ = 0.3f;
        }
    } else if (c.attacked) swing = 1;

    // --- digging
    if (!c.attack || !target || aimed || breakPause_ > 0) { if (!c.attack || !target) digging = 0; }
    else {
        if (!(target->pos == digAt_) || target->state != digState_) { digging = 0; digAt_ = target->pos; digState_ = target->state; }
        const Block& b = blockOf(target->state);
        if (swing <= 0) swing = 1;
        const DVec3 at = eye() + direction() * (target->distance - 0.02f);
        const Vec3 out{float(kFaceX[target->face]), float(kFaceY[target->face]), float(kFaceZ[target->face])};
        if (digSound_ <= 0) { digSound_ = 0.21f; s.sound({.cue = Cue::Dig, .pos = at, .volume = 0.6f, .material = b.sound}); s.particles.chip(w, at, out, target->state, 3); }
        float seconds = creative() ? 0.f : breakSeconds(target->state, &tool);
        if (!creative() && !flying && !body.grounded && !body.climbing) seconds *= body.wet > 0.3f ? 2.f : 1.6f;
        digging += seconds <= 0 ? 1.f : dt / seconds;
        if (digging >= 1.f && (b.hardness >= 0 || creative())) {
            s.rules.dig(target->pos, &tool, !creative() && canHarvest(b, &tool));
            if (b.hardness > 0) wear();
            tire(0.03f);
            digging = 0;
            breakPause_ = creative() ? 0.16f : seconds > 0 ? 0.05f : 0.12f;
        }
    }

    // --- using
    const bool longUse = tool.kind == ItemKind::Food || tool.kind == ItemKind::Bow;
    if (c.used || (c.use && useDelay_ <= 0 && !longUse)) {
        useDelay_ = 0.21f;
        if (c.used && aimed && s.creatures.offer(s, aimed, hand())) { swing = 1; return; }
        if (target && !(sneaking && !hand().empty()) && c.used && useBlock(s)) { swing = 1; return; }
        if (!longUse && useItem(s, c.used, dt)) { swing = 1; return; }
    }
    if (longUse && c.use) useItem(s, c.used, dt);
    else if (longUse && pull > 0) {   // let go
        if (tool.kind == ItemKind::Bow && pull > 0.15f && (creative() || inventory.count(item("arrow")) > 0)) {
            if (!creative()) inventory.remove(item("arrow"), 1);
            s.shoot(eye() + direction() * 0.4f + Vec3{0, -0.1f, 0}, direction() * (12.f + 38.f * pull), 2.f + 7.f * pull, true);
            s.sound({.cue = Cue::Bow, .pos = eye(), .pitch = 0.8f + pull * 0.4f});
            wear();
        }
        pull = 0;
    }
}

bool Player::useBlock(Session& s) {
    World& w = s.world;
    const IVec3 p = target->pos;
    const BlockState state = target->state, first = blockOf(state).first;
    if (s.rules.toggle(p)) return true;
    if (first == B.craftingTable) { s.request = {Session::Request::Craft, p}; return true; }
    if (first == B.furnace || first == B.furnaceLit) { w.container(p, 3); s.request = {Session::Request::Furnace, p}; return true; }
    if (first == B.chest) { w.container(p, 27); s.request = {Session::Request::Chest, p}; s.sound({.cue = Cue::Chest, .pos = {p.x + 0.5, p.y + 0.5, p.z + 0.5}}); return true; }
    if (info(state).shape == Shape::Bed) { s.sleep(p); return true; }
    if (first == B.berryBush && info(state).meta == 2) {
        w.setBlock(p, first);
        s.drop(stackOf("berries", 2 + int(mix32(uint32_t(s.ticks())) % 2)), {p.x + 0.5, p.y + 0.6, p.z + 0.5});
        s.sound({.cue = Cue::Break, .pos = {p.x + 0.5, p.y + 0.5, p.z + 0.5}, .material = Sound::Leaves});
        return true;
    }
    return false;
}

bool Player::useItem(Session& s, bool pressed, float dt) {
    World& w = s.world;
    ItemStack& h = hand();
    if (h.empty()) return false;
    const Item& i = itemInfo(h.item);
    auto useUp = [&](ItemStack left = {}) {
        if (creative()) return;
        h.count = uint8_t(h.count - 1);
        if (h.count == 0) h = left;
        else if (!left.empty()) if (const ItemStack rest = inventory.add(left); !rest.empty()) s.drop(rest, body.middle());
    };
    if (i.kind == ItemKind::Food && (hunger < 19.5f || creative() || i.name == "golden_apple") && !(i.places && target && blockOf(target->state).first == B.farmland)) {
        const float before = pull;
        pull += dt / 1.5f;
        if (int(before * 7) != int(pull * 7)) { s.sound({.cue = Cue::Eat, .pos = eye()}); s.particles.chip(w, eye() + direction() * 0.45f + Vec3{0, -0.2f, 0}, direction() * 0.3f, B.hay, 2); }
        if (pull >= 1.f) {
            feed(float(i.food), i.saturation);
            if (i.name == "golden_apple") health = std::min(20.f, health + 10.f);
            pull = 0;
            useUp(i.name == "mushroom_stew" ? stackOf("bowl") : ItemStack{});
        }
        return true;
    }
    if (i.kind == ItemKind::Bow) {
        if (creative() || inventory.count(item("arrow")) > 0) pull = std::min(1.f, pull + dt / 0.9f);
        return true;
    }
    if (i.kind == ItemKind::Armor && pressed) { std::swap(h, inventory.slots[size_t(Inventory::kCarried + i.armorSlot)]); s.sound({.cue = Cue::Pickup, .pos = eye(), .pitch = 0.7f}); return true; }
    if (i.name == "snowball" && pressed) { s.shoot(eye() + direction() * 0.4f, direction() * 22.f, 0.5f, true, true); s.sound({.cue = Cue::Bow, .pos = eye(), .pitch = 1.5f}); useUp(); return true; }
    if (i.kind == ItemKind::Bucket) {
        const auto hit = w.raycast(eye(), direction(), 5.f, i.places == 0);
        if (!hit) return false;
        if (i.places == 0) {
            const bool water = hasFlag(hit->state, kWater), source = info(hit->state).shape == Shape::Liquid && info(hit->state).meta == 0;
            if (!source) return false;
            w.setBlock(hit->pos, 0);
            useUp(stackOf(water ? "water_bucket" : "lava_bucket"));
            s.sound({.cue = Cue::Splash, .pos = eye(), .volume = 0.6f});
            return true;
        }
        const IVec3 p = blockOf(hit->state).replaceable ? hit->pos : hit->pos + IVec3{kFaceX[hit->face], kFaceY[hit->face], kFaceZ[hit->face]};
        const BlockState there = w.block(p);
        if (there != 0 && !blockOf(there).replaceable) return false;
        w.setBlock(p, i.places);
        s.sound({.cue = Cue::Splash, .pos = eye(), .volume = 0.6f});
        useUp(stackOf("bucket"));
        return true;
    }
    if (!target) return false;
    const IVec3 p = target->pos;
    const BlockState first = blockOf(target->state).first;
    const DVec3 mid{p.x + 0.5, p.y + 0.5, p.z + 0.5};
    auto turnInto = [&](BlockState b) { w.setBlock(p, b); s.sound({.cue = Cue::Dig, .pos = mid, .material = blockOf(b).sound}); wear(); return true; };
    const bool openAbove = w.block(p + IVec3{0, 1, 0}) == 0 || hasFlag(w.block(p + IVec3{0, 1, 0}), kPlant);
    if (i.tool == Tool::Hoe && openAbove && (first == B.grass || first == B.dirt || first == B.path || first == B.coarseDirt)) return turnInto(first == B.coarseDirt ? B.dirt : B.farmland);
    if (i.tool == Tool::Shovel && openAbove && (first == B.grass || first == B.dirt)) return turnInto(B.path);
    if (i.tool == Tool::Axe) for (const auto& l : B.wood) if (first == l.log) return turnInto(BlockState(l.stripped + info(target->state).meta));
    if (i.name == "flint_and_steel" && first == B.tnt) { w.setBlock(p, 0); s.ignite(p, 4.f); wear(); return true; }
    if (i.name == "bone_meal") { if (!s.rules.fertilize(p)) return false; useUp(); return true; }
    if (i.kind == ItemKind::Spawner && pressed) { s.creatures.spawn(i.creature, mid + Vec3{float(kFaceX[target->face]), target->face == 3 ? 0.5f : -0.5f, float(kFaceZ[target->face])}, true); useUp(); return true; }
    if (i.places && s.rules.place(*target, i.places, direction(), eye(), yaw)) { useUp(); return true; }
    return false;
}

// --- body ------------------------------------------------------------------------------------------------------------

void Player::hurt(Session& s, float amount, DVec3 from, float push, bool armoured) {
    if (amount <= 0 || creative() || dead() || safe_ > 0) return;
    if (armoured) {
        amount *= 1.f - float(std::min(inventory.armour(), 20)) * 0.04f;
        for (int k = Inventory::kCarried; k < Inventory::kSlots; ++k)
            if (ItemStack& a = inventory.slots[size_t(k)]; !a.empty() && ++a.wear >= itemInfo(a.item).durability) a = {};
    }
    health = std::max(0.f, health - amount);
    pain = 1;
    safe_ = 0.45f;
    tire(0.1f);
    if (push > 0) { const Vec3 d = normalize(Vec3{float(body.pos.x - from.x), 0, float(body.pos.z - from.z)}); body.vel += d * push + Vec3{0, push * 0.55f, 0}; }
    s.sound({.cue = dead() ? Cue::Die : Cue::Hurt, .pos = eye(), .here = true});
    if (dead()) s.playerDied();
}

void Player::tick(Session& s) {
    if (dead()) return;
    constexpr float dt = 1.f / Session::kTicks;
    const World& w = s.world;
    safe_ -= dt;
    if (creative()) { health = hunger = 20; air = 12; burning_ = 0; return; }
    const BlockState head = w.block(eye().floor()), under = w.block((body.pos + Vec3{0, -0.1f, 0}).floor());
    if (hasFlag(head, kWater)) { air -= dt; if (air <= 0) { air = 1; hurt(s, 2, body.pos, 0, false); } }
    else air = std::min(12.f, air + dt * 6.f);
    if (body.inLava) { burning_ = 6; hurt(s, 4, body.pos); }
    else if (burning_ > 0) { burning_ -= dt; if (body.wet > 0.1f || s.rainingAt(body.pos)) burning_ = 0; else if (s.ticks() % 20 == 0) hurt(s, 1, body.pos, 0, false); }
    if (blockOf(under).first == B.magma && !sneaking) hurt(s, 1, body.pos);
    for (const IVec3 o : {IVec3{0, 0, 0}, IVec3{1, 0, 0}, IVec3{-1, 0, 0}, IVec3{0, 0, 1}, IVec3{0, 0, -1}, IVec3{0, -1, 0}}) {
        const IVec3 q = body.pos.floor() + o;
        if (blockOf(w.block(q)).first == B.cactus && body.box().overlaps(AABB{{0, 0, 0}, {1, 1, 1}}.shifted(DVec3{double(q.x), double(q.y), double(q.z)} - body.pos))) hurt(s, 1, body.pos);
    }
    if (hasFlag(head, kFullCube) && hasFlag(head, kSolid) && s.ticks() % 10 == 0) hurt(s, 1, body.pos, 0, false);   // buried
    if (tired >= 4) { tired -= 4; if (reserve > 0) reserve = std::max(0.f, reserve - 1); else hunger = std::max(0.f, hunger - 1); }
    heal_ += dt;
    if (hunger >= 17 && health < 20 && heal_ >= (reserve > 0 ? 1.5f : 4.f)) { heal_ = 0; health = std::min(20.f, health + 1); tire(1.5f); }
    if (hunger <= 0 && heal_ >= 4) { heal_ = 0; if (health > 1) hurt(s, 1, body.pos, 0, false); }
}

}  // namespace bc
