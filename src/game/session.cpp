#include "game/session.h"

#include <algorithm>

#include "core/files.h"
#include "core/log.h"
#include "game/recipes.h"
#include "world/shapes.h"
#include "world/storage.h"

namespace bc {
namespace {

constexpr float kDt = 1.f / Session::kTicks;
constexpr uint32_t kVersion = 1;

DVec3 middleOf(IVec3 p) { return {p.x + 0.5, p.y + 0.5, p.z + 0.5}; }
Body small(DVec3 at, float size) {
    Body b;
    b.pos = b.last = at;
    b.width = b.height = size;
    return b;
}
// Gravity, water and friction for things that do not move by themselves.
void drift(const World& w, Body& b, float bounce = 0) {
    b.last = b.pos;
    feelSurroundings(w, b);
    if (b.wet > 0.3f || b.inLava) { b.vel.y += (1.2f - b.vel.y) * 0.15f; b.vel.x *= 0.9f; b.vel.z *= 0.9f; }
    else b.vel.y = std::max(b.vel.y - 24.f * kDt, -50.f);
    const float down = b.vel.y;
    moveBody(w, b, kDt);
    if (b.grounded) { b.vel.x *= 0.6f; b.vel.z *= 0.6f; if (down < -4.f) b.vel.y = -down * bounce; }
}

}  // namespace

Session::Session(WorldInfo i, std::shared_ptr<const Atlas> atlas, JobSystem& jobs)
    : info(std::move(i)), world(std::make_shared<const Generator>(std::move(atlas)), jobs, info.folder.empty() ? nullptr : std::make_shared<ChunkStorage>(info.folder)) {
    player.mode = info.mode;
    if (!info.folder.empty()) {
        WorldInfo same;
        if (const auto body = readWorld(info.folder, same); body && !body->empty()) { load(*body); return; }
    }
    const IVec3 spawn = info.start ? *info.start : world.generator().terrain().findSpawn();
    player.home = spawn;
    player.place({spawn.x + 0.5, double(spawn.y), spawn.z + 0.5});
    player.yaw = 0.6f;
}

Session::~Session() { save(true); }

bool Session::loaded() {
    world.stream(player.eye());
    const IVec3 p = player.body.pos.floor();
    for (int z = -1; z <= 1; ++z)
        for (int x = -1; x <= 1; ++x)
            if (!world.ready(ChunkPos::of(p.x, p.z) + ChunkPos{x, z})) return false;
    settle();
    return true;
}

// Only once after coming in: chunks are there now, so the feet can be put on the ground.
void Session::settle() {
    if (settled_) return;
    settled_ = true;
    Body& b = player.body;
    if (!player.homeSet && ticks_ == 0) {
        const IVec3 p = b.pos.floor();
        for (int r = 0; r < 24; ++r) {   // a spot under open sky, not in a treetop
            const int x = p.x + (r % 5 - 2) * 3, z = p.z + (r / 5 - 2) * 3;
            int y = world.top(x, z) + 1;
            while (y > 1 && !hasFlag(world.block({x, y - 1, z}), kSolid)) --y;
            const BlockState ground = world.block({x, y - 1, z});
            if (bc::info(ground).shape == Shape::Leaves || isLog(ground) || hasFlag(world.block({x, y, z}), kWater | kLava)) continue;
            b.pos = {x + 0.5, double(y), z + 0.5};
            break;
        }
    }
    for (int k = 0; k < kHeight && !fits(world, b, b.pos); ++k) b.pos.y = std::floor(b.pos.y) + 1;
    b.last = b.pos;
    b.vel = {};
}

float Session::daylight() const {
    const double t = time - std::floor(time);
    const float sun = std::sin(float((t - 0.25) * 2.0 * double(kPi))) * 0.913f;
    return smoothstep(-0.10f, 0.16f, sun) * (1.f - 0.3f * weather.overcast);
}
bool Session::rainingAt(DVec3 p) const {
    const IVec3 b = p.floor();
    return weather.rain > 0.2f && !weather.dry() && !weather.snows() && world.top(b.x, b.z) <= b.y;
}
bool Session::occupied(IVec3 q, const AABB& box) const {
    const DVec3 corner{double(q.x), double(q.y), double(q.z)};
    auto touches = [&](const Body& b) {
        AABB me = b.box();
        me.min = me.min + Vec3{0.01f, 0.01f, 0.01f};
        me.max = me.max - Vec3{0.01f, 0.01f, 0.01f};
        return box.shifted(corner - b.pos).overlaps(me);
    };
    if (touches(player.body)) return true;
    for (const Mob& m : creatures.all) if (!m.dying && touches(m.body)) return true;
    return false;
}

// --- happenings ------------------------------------------------------------------------------------------------------

void Session::toss(ItemStack s, DVec3 at, Vec3 vel) {
    if (s.empty()) return;
    Drop d;
    d.body = small(at, 0.25f);
    d.body.vel = vel;
    d.stack = s;
    d.wait = 25;
    drops.push_back(d);
}
void Session::drop(ItemStack s, DVec3 at) {
    toss(s, at, {rng_.range(-1.2f, 1.2f), rng_.range(1.5f, 3.f), rng_.range(-1.2f, 1.2f)});
    if (!drops.empty()) drops.back().wait = 8;
}
void Session::shoot(DVec3 at, Vec3 vel, float damage, bool byPlayer, bool snowball) { arrows.push_back({.pos = at, .last = at, .vel = vel, .damage = damage, .byPlayer = byPlayer, .snowball = snowball}); }
void Session::ignite(IVec3 p, float fuse) {
    LitTnt t;
    t.body = small({p.x + 0.5, double(p.y), p.z + 0.5}, 0.98f);
    t.body.vel = {0, 3.f, 0};
    t.fuse = fuse;
    bombs.push_back(t);
    sound({.cue = Cue::Fuse, .pos = middleOf(p)});
}
void Session::fall(IVec3 p, BlockState s, Vec3 vel, bool drops) {
    FallingBlock f;
    f.body = small({p.x + 0.5, double(p.y), p.z + 0.5}, 0.98f);
    f.body.vel = vel;
    f.state = s;
    f.drops = drops;
    falling.push_back(f);
}

void Session::sleep(IVec3 bed) {
    player.home = bed;
    player.homeSet = true;
    if (daylight() > 0.45f && weather.rain < 0.5f) { say("You can sleep at night. This is where you wake up from now on."); return; }
    for (const Mob& m : creatures.all) if (speciesOf(m.kind).hostile && length(m.body.pos - player.body.pos) < 9) { say("You cannot rest now, there are monsters nearby."); return; }
    asleep = 0.001f;
}

void Session::playerDied() {
    for (ItemStack& s : player.inventory.slots) { drop(s, player.body.middle()); s = {}; }
    for (size_t i = 0; i < drops.size(); ++i) drops[i].age = std::min(drops[i].age, 0);
}

void Session::respawn() {
    player.health = player.hunger = 20;
    player.reserve = 5;
    player.air = 12;
    player.pain = 0;
    player.flying = false;
    const IVec3 h = player.home;   // the bed, or where the world began
    player.place({h.x + 0.5, double(h.y) + 0.6, h.z + 0.5});
    settled_ = false;
}

// --- time ------------------------------------------------------------------------------------------------------------

void Session::update(const Controls& c, float dt) {
    world.stream(player.eye());
    if (paused) return;
    if (!settled_ && world.ready(ChunkPos::of(player.body.pos.floor().x, player.body.pos.floor().z))) settle();
    if (asleep > 0) {
        asleep += dt / 2.5f;
        if (asleep >= 1) {
            asleep = 0;
            time = std::floor(time) + (time - std::floor(time) > 0.27 ? 1.27 : 0.27);
            weather.rainy = weather.stormy = false;
            weather.rain = weather.overcast = 0;
            weather.left = rng_.range(9000, 22000);
        }
    }
    time += double(dt) / kDaySeconds;
    player.update(*this, asleep > 0 ? Controls{} : c, dt);
    left_ += double(dt);
    for (int k = 0; k < 5 && left_ >= double(kDt); ++k) { tick(); left_ -= double(kDt); }
    left_ = std::min(left_, double(kDt));
    world.updateLight();
    particles.update(world, dt);
    messageLeft = std::max(0.f, messageLeft - dt);
    weather.flash = std::max(0.f, weather.flash - dt * 4.f);
    if ((sinceSave_ += double(dt)) > 60) save(false);
}

void Session::tick() {
    ++ticks_;
    rules.tick();
    player.body.last = player.body.pos;
    player.tick(*this);
    creatures.tick(*this);
    tickThings();
    tickFurnaces();
    tickWeather();
    tickAmbience();
    particles.ambient(world, player.eye(), 1.f - daylight());
}

void Session::tickThings() {
    const DVec3 you = player.body.middle();
    std::erase_if(drops, [&](Drop& d) {
        ++d.age;
        if (!world.ready(ChunkPos::of(d.body.pos.floor().x, d.body.pos.floor().z))) return false;
        drift(world, d.body);
        if (d.body.inLava) { particles.puff(d.body.pos, {0.2f, 0.2f, 0.2f}, 0.1f, 3, 0.1f); return true; }
        if (d.age > 6000) return true;
        if (--d.wait > 0 || player.dead()) return false;
        const Vec3 to = you - d.body.pos;
        const float away = length(to);
        if (away > 2.4f) return false;
        const int had = d.stack.count;
        ItemStack rest = away < 1.3f ? player.inventory.add(d.stack) : d.stack;
        if (away < 1.3f && (rest.empty() || rest.count < had)) sound({.cue = Cue::Pickup, .pos = d.body.pos, .pitch = rng_.range(0.9f, 1.2f)});
        d.stack = rest;
        if (away >= 1.3f) d.body.vel += to / away * 2.2f;
        return d.stack.empty();
    });
    for (size_t i = 0; i < drops.size(); ++i)   // the same things flow together
        for (size_t j = i + 1; j < drops.size(); ++j)
            if (drops[i].stack.same(drops[j].stack) && drops[i].stack.count + drops[j].stack.count <= itemInfo(drops[i].stack.item).stack && length(drops[i].body.pos - drops[j].body.pos) < 0.7f) {
                drops[i].stack.count = uint8_t(drops[i].stack.count + drops[j].stack.count);
                drops[i].age = std::min(drops[i].age, drops[j].age);
                drops[j] = drops.back();
                drops.pop_back();
                --j;
            }

    std::erase_if(arrows, [&](Arrow& a) {
        ++a.age;
        a.last = a.pos;
        if (a.stuck) {
            if (!hasFlag(world.block((a.pos + a.vel * 0.02f).floor()), kSolid)) a.stuck = false;
            if (a.byPlayer && length(a.pos - you) < 1.5f && player.inventory.add(stackOf("arrow")).empty()) { sound({.cue = Cue::Pickup, .pos = a.pos}); return true; }
            return a.age > 1200;
        }
        const Vec3 d = a.vel * kDt;
        const float l = length(d);
        if (l < 1e-4f) return a.age > 200;
        const auto hit = world.raycast(a.pos, d, l);
        float reach = hit ? hit->distance : l;
        if (a.byPlayer) {
            if (const uint32_t id = creatures.under(a.pos, d / l, reach)) {
                creatures.strike(*this, id, a.damage, d, true);
                if (a.snowball) particles.chip(world, a.pos, {0, 1, 0}, B.snow, 6);
                sound({.cue = Cue::Thud, .pos = a.pos});
                return true;
            }
        } else if (!player.dead()) {
            if (const float t = hitBox(a.pos - player.body.pos, d / l, player.body.box(), reach); t >= 0) { player.hurt(*this, a.damage, a.pos - a.vel, 3.f); sound({.cue = Cue::Thud, .pos = a.pos}); return true; }
        }
        a.pos = a.pos + d / l * reach;
        if (hit) {
            sound({.cue = Cue::Thud, .pos = a.pos, .volume = 0.6f});
            if (a.snowball) { particles.chip(world, a.pos, {0, 1, 0}, B.snow, 6); return true; }
            a.stuck = true;
            a.age = 0;
            return false;
        }
        a.vel.y -= (a.snowball ? 14.f : 11.f) * kDt;
        a.vel = a.vel * (hasFlag(world.block(a.pos.floor()), kWater) ? 0.7f : 0.995f);
        return a.age > 1200 || a.pos.y < -20;
    });

    std::erase_if(falling, [&](FallingBlock& f) {
        ++f.age;
        drift(world, f.body);
        const IVec3 p = f.body.pos.floor();
        if (!f.body.grounded) return f.body.pos.y < -10 || f.age > 1200;
        const BlockState there = world.block(p);
        if (!f.drops && (there == 0 || blockOf(there).replaceable)) world.setBlock(p, f.state);
        else drop({ItemRegistry::get().ofBlock(f.state), 1, 0}, f.body.middle());
        sound({.cue = Cue::Place, .pos = f.body.pos, .material = blockOf(f.state).sound});
        return true;
    });

    for (size_t i = 0; i < bombs.size();) {
        LitTnt& t = bombs[i];
        drift(world, t.body, 0.3f);
        t.fuse -= kDt;
        if (ticks_ % 2 == 0) particles.puff(t.body.pos + Vec3{0, 1.1f, 0}, {0.35f, 0.35f, 0.35f}, 0.08f, 1, 0.05f);
        if (t.fuse > 0) { ++i; continue; }
        const DVec3 at = t.body.middle();
        bombs.erase(bombs.begin() + std::ptrdiff_t(i));
        rules.explode(at, 4.f);
        auto blast = [&](DVec3 p) { return std::max(0.f, 1.f - length(p - at) / 8.f); };
        if (const float k = blast(you); k > 0) player.hurt(*this, k * k * 26.f, at, 14.f * k);
        std::vector<std::pair<uint32_t, float>> hit;
        for (const Mob& m : creatures.all) if (const float k = blast(m.body.middle()); k > 0) hit.push_back({m.id, k});
        for (const auto& [id, k] : hit) if (Mob* m = creatures.find(id)) creatures.strike(*this, id, k * k * 26.f, m->body.pos - at, true);
    }
}

void Session::tickFurnaces() {
    const ChunkPos centre = world.centre();
    for (const ChunkPos o : world.spiral()) {
        if (o.x * o.x + o.z * o.z > 26) break;
        const World::Cell* c = world.cell(centre + o);
        if (!c || !c->chunk) continue;
        for (auto& [index, box] : c->chunk->containers) {
            const IVec3 p{(c->pos.x << 5) + (index & 31), index >> 10, (c->pos.z << 5) + (index >> 5 & 31)};
            const BlockState s = world.block(p), first = blockOf(s).first;
            if ((first != B.furnace && first != B.furnaceLit) || box.slots.size() < 3) continue;
            ItemStack &in = box.slots[0], &fuel = box.slots[1], &out = box.slots[2];
            const ItemStack result = in.empty() ? ItemStack{} : RecipeBook::get().smelted(in.item);
            const bool can = !result.empty() && (out.empty() || (out.same(result) && out.count + result.count <= itemInfo(out.item).stack));
            if (box.burn > 0) --box.burn;
            if (box.burn == 0 && can && !fuel.empty() && itemInfo(fuel.item).fuel > 0) {
                box.burn = box.burnTotal = itemInfo(fuel.item).fuel;
                const bool bucket = itemInfo(fuel.item).kind == ItemKind::Bucket;
                if (--fuel.count == 0) fuel = bucket ? stackOf("bucket") : ItemStack{};
                world.markModified(p);
            }
            if (box.burn > 0 && can) {
                if (++box.cook >= 200) {
                    box.cook = 0;
                    if (out.empty()) out = result; else out.count = uint8_t(out.count + result.count);
                    if (--in.count == 0) in = {};
                    world.markModified(p);
                }
            } else box.cook = std::max(0, box.cook - 2);
            const BlockState want = BlockState((box.burn > 0 ? B.furnaceLit : B.furnace) + bc::info(s).meta);
            if (want != s) world.setBlock(p, want);
        }
    }
}

void Session::tickWeather() {
    Weather& w = weather;
    if (ticks_ % 20 == 1) {
        const IVec3 p = player.eye().floor();
        const Column c = world.generator().terrain().column(p.x, p.z);
        w.temperature = c.temperature;
        w.humidity = c.humidity;
    }
    if (--w.left <= 0) {
        w.rainy = !w.rainy;
        w.stormy = w.rainy && rng_.chance(0.35f);
        w.left = w.rainy ? rng_.range(3500, 9500) : rng_.range(9000, 26000);
    }
    auto approach = [](float& v, float goal, float step) { v = goal > v ? std::min(goal, v + step) : std::max(goal, v - step); };
    approach(w.overcast, w.rainy ? 1.f : 0.f, 1.f / 400.f);   // clouds gather before it rains and stay a little after
    approach(w.rain, w.rainy && w.overcast > 0.8f ? 1.f : 0.f, 1.f / 160.f);
    approach(w.wetness, w.rain > 0.3f && !w.dry() && !w.snows() ? 1.f : 0.f, w.rain > 0.3f ? 1.f / 300.f : 1.f / 1800.f);
    if (w.stormy && w.rain > 0.7f && rng_.chance(1.f / 260.f)) { w.flash = 1; thunder_ = rng_.range(8, 70); }
    if (thunder_ > 0 && --thunder_ == 0) sound({.cue = Cue::Thunder, .pos = player.eye(), .pitch = rng_.range(0.8f, 1.1f), .here = true});
}

void Session::tickAmbience() {
    if (ticks_ % 10) return;
    const DVec3 e = player.eye();
    const IVec3 p = e.floor();
    const float open = float(world.light(p) >> 12) / 15.f, day = daylight();
    auto around = [&](float from, float to, float up) { const float a = rng_.range(-kPi, kPi), r = rng_.range(from, to); return e + Vec3{std::cos(a) * r, up, std::sin(a) * r}; };
    const Biome b = world.biome(p.x, p.z);
    if (open > 0.5f && weather.rain < 0.3f) {
        const bool wet = b == Biome::Swamp || b == Biome::Mangrove || b == Biome::SaltMarsh;
        if (day > 0.4f && biomeInfo(b).trees > 0.04f && rng_.chance(0.05f)) sound({.cue = Cue::Bird, .pos = around(12, 26, 8), .volume = 1.5f});
        if (day > 0.4f && biomeInfo(b).trees < 0.04f && weather.temperature < 0.1f && rng_.chance(0.008f)) sound({.cue = Cue::Crow, .pos = around(16, 34, 14), .volume = 1.5f});
        if (wet && day < 0.6f && rng_.chance(0.09f)) sound({.cue = Cue::Frog, .pos = around(6, 20, -1)});
        const DVec3 shore = around(4, 24, 0);
        const IVec3 s = shore.floor();
        if (world.top(s.x, s.z) == kSeaLevel && hasFlag(world.block({s.x, kSeaLevel, s.z}), kWater) && std::abs(p.y - kSeaLevel) < 14 && rng_.chance(0.14f)) sound({.cue = Cue::Wave, .pos = {shore.x, double(kSeaLevel), shore.z}, .volume = 1.4f});
    }
    if (open < 0.15f && p.y < 150) {
        if (rng_.chance(0.045f)) sound({.cue = Cue::Drip, .pos = around(3, 14, 1)});
        if (rng_.chance(0.0025f)) sound({.cue = Cue::Rockfall, .pos = around(12, 26, 0), .volume = 1.5f});
    }
    for (int k = 0; k < 40; ++k) {   // fires nearby
        const IVec3 q = p + IVec3{rng_.range(-6, 6), rng_.range(-3, 3), rng_.range(-6, 6)};
        const BlockState s = world.block(q);
        if ((blockOf(s).first == B.campfire || blockOf(s).first == B.furnaceLit) && rng_.chance(0.12f)) { sound({.cue = Cue::Fire, .pos = middleOf(q), .volume = 0.9f}); break; }
    }
}

// --- saving ----------------------------------------------------------------------------------------------------------

void Session::save(bool wait) {
    sinceSave_ = 0;
    if (info.folder.empty()) return;
    ByteWriter out;
    out.put(kVersion);
    out.put(ticks_);
    out.put(time);
    out.put(uint8_t(weather.rainy)); out.put(uint8_t(weather.stormy)); out.put(int32_t(weather.left));
    out.put(weather.rain); out.put(weather.overcast); out.put(weather.wetness);
    const Player& p = player;
    out.put(p.body.pos); out.put(p.yaw); out.put(p.pitch);
    out.put(p.health); out.put(p.hunger); out.put(p.reserve); out.put(p.air);
    out.put(uint8_t(p.flying)); out.put(uint8_t(p.held)); out.put(p.home); out.put(uint8_t(p.homeSet));
    out.put(uint32_t(p.inventory.slots.size()));
    for (const ItemStack& s : p.inventory.slots) putStack(out, s);
    creatures.save(out);
    out.put(uint32_t(drops.size()));
    for (const Drop& d : drops) { putStack(out, d.stack); out.put(d.body.pos); out.put(int32_t(d.age)); }
    info.mode = player.mode;
    if (!writeWorld(info, out.bytes)) { logf("The world could not be saved to %s", utf8(info.folder).c_str()); say("The world could not be saved. Is the disk full?"); }
    world.saveAll(wait);
}

void Session::load(const Bytes& body) {
    ByteReader in(body);
    if (in.get<uint32_t>() != kVersion) return;
    ticks_ = std::max<int64_t>(1, in.get<int64_t>());
    time = in.get<double>();
    weather.rainy = in.get<uint8_t>(); weather.stormy = in.get<uint8_t>(); weather.left = in.get<int32_t>();
    weather.rain = in.get<float>(); weather.overcast = in.get<float>(); weather.wetness = in.get<float>();
    Player& p = player;
    p.body.pos = p.body.last = in.get<DVec3>();
    p.yaw = in.get<float>(); p.pitch = in.get<float>();
    p.health = in.get<float>(); p.hunger = in.get<float>(); p.reserve = in.get<float>(); p.air = in.get<float>();
    p.flying = in.get<uint8_t>(); p.held = std::min<int>(in.get<uint8_t>(), Inventory::kHotbar - 1); p.home = in.get<IVec3>(); p.homeSet = in.get<uint8_t>();
    const auto slots = in.get<uint32_t>();
    for (uint32_t i = 0; i < slots && in.ok(); ++i) { const ItemStack s = getStack(in); if (i < p.inventory.slots.size()) p.inventory.slots[i] = s; }
    creatures.load(in);
    const auto n = in.get<uint32_t>();
    for (uint32_t i = 0; i < n && in.ok(); ++i) {
        Drop d;
        d.stack = getStack(in);
        d.body = small(in.get<DVec3>(), 0.25f);
        d.age = in.get<int32_t>();
        if (!d.stack.empty() && in.ok()) drops.push_back(d);
    }
    if (!in.ok()) logf("world.dat of %s is damaged; some of it was lost", info.name.c_str());
}

}  // namespace bc
