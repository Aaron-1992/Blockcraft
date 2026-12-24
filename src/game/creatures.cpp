#include "game/creatures.h"

#include <algorithm>
#include <queue>
#include <sstream>
#include <unordered_map>

#include "game/session.h"
#include "world/shapes.h"

namespace bc {
namespace {

constexpr float kDt = 1.f / Session::kTicks;

constexpr Species kSpecies[] = {
    {"sheep", 0.9f, 1.25f, 1.1f, 2.6f, 8, 0, false, false, 1.0f, "raw_mutton*2 white_wool*1", "wheat_sheaf"},
    {"cow", 0.95f, 1.4f, 1.0f, 2.6f, 10, 0, false, false, 0.6f, "raw_beef*3 leather*2", "wheat_sheaf"},
    {"boar", 0.9f, 0.95f, 1.2f, 3.4f, 10, 3, false, false, 0.75f, "raw_pork*3", "carrot"},
    {"deer", 0.8f, 1.6f, 1.4f, 5.6f, 10, 0, false, true, 0.9f, "raw_venison*3 leather*1", "apple"},
    {"hare", 0.4f, 0.5f, 1.6f, 5.8f, 3, 0, false, true, 1.9f, "raw_hare*1", "carrot"},
    {"hen", 0.45f, 0.75f, 0.9f, 2.4f, 4, 0, false, false, 1.6f, "raw_chicken*1 feather*2", "wheat_seeds"},
    {"wolf", 0.65f, 0.85f, 1.5f, 5.0f, 12, 4, false, false, 0.9f, "bone*1", "raw_mutton"},
    {"trout", 0.45f, 0.35f, 1.2f, 3.6f, 3, 0, false, true, 2.f, "raw_trout*1", "bread"},
    {"walker", 0.6f, 1.95f, 1.1f, 3.3f, 20, 3, true, false, 0.55f, "raw_iron*2 copper_ingot*1", ""},
    {"shooter", 0.6f, 1.9f, 1.2f, 3.0f, 18, 3, true, false, 1.1f, "raw_iron*1 copper_ingot*1 arrow*3", ""},
    {"spider", 1.2f, 0.75f, 1.6f, 4.2f, 14, 3, true, false, 1.3f, "string*2 gunpowder*1", ""},
    {"wisp", 0.4f, 0.4f, 1.0f, 2.8f, 6, 0, false, true, 2.2f, "citrine_shard*1 glow_berries*2", "glow_berries"},
};

bool likes(const Species& s, ItemId i) { return i && s.likes[0] && itemInfo(i).name == s.likes; }
float turnTo(float now, float goal, float most) { return now + std::clamp(std::remainder(goal - now, kTau), -most, most); }

bool open(const World& w, IVec3 p) { const BlockState s = w.block(p); return !hasFlag(s, kSolid | kLava) || info(s).shape == Shape::Carpet; }
bool stands(const World& w, IVec3 p, int tall) {
    if (!hasFlag(w.block(p + IVec3{0, -1, 0}), kSolid | kWater)) return false;
    for (int y = 0; y < tall; ++y) if (!open(w, p + IVec3{0, y, 0})) return false;
    return true;
}

// A* over the places one can stand: one step up, up to three down.
std::vector<IVec3> route(const World& w, IVec3 from, IVec3 to, int tall, int limit) {
    struct Node { float cost; IVec3 pos; bool operator<(const Node& o) const { return cost > o.cost; } };
    struct Seen { float cost; IVec3 from; };
    struct Hash { size_t operator()(IVec3 p) const { return size_t(hash3(p.x, p.y, p.z, 5)); } };
    auto guess = [&](IVec3 p) { return float(std::abs(p.x - to.x) + std::abs(p.z - to.z)) + 0.5f * float(std::abs(p.y - to.y)); };
    std::priority_queue<Node> queue;
    std::unordered_map<IVec3, Seen, Hash> seen;
    queue.push({guess(from), from});
    seen[from] = {0, from};
    IVec3 best = from;
    float bestLeft = guess(from);
    for (int steps = 0; steps < limit && !queue.empty(); ++steps) {
        const IVec3 p = queue.top().pos;
        queue.pop();
        if (const float left = guess(p); left < bestLeft) { bestLeft = left; best = p; if (left < 1.5f) break; }
        const float cost = seen[p].cost;
        for (int d = 0; d < 4; ++d) {
            IVec3 q = p + IVec3{kFacingX[d], 0, kFacingZ[d]};
            if (!stands(w, q, tall)) {
                if (!open(w, q) ) { q.y += 1; if (!open(w, p + IVec3{0, tall, 0}) || !stands(w, q, tall)) continue; }
                else { int drop = 0; while (drop < 3 && !stands(w, q, tall) && open(w, q)) { q.y -= 1; ++drop; } if (!stands(w, q, tall)) continue; }
            }
            const float c = cost + 1.f + (q.y != p.y ? 0.4f : 0.f) + (hasFlag(w.block(q), kWater) ? 2.f : 0.f);
            const auto it = seen.find(q);
            if (it != seen.end() && it->second.cost <= c) continue;
            seen[q] = {c, p};
            queue.push({c + guess(q), q});
        }
    }
    std::vector<IVec3> path;
    for (IVec3 p = best; !(p == from); p = seen[p].from) path.push_back(p);
    std::reverse(path.begin(), path.end());
    return path;
}

bool sees(const World& w, DVec3 a, DVec3 b) {
    const Vec3 d = b - a;
    const float l = length(d);
    return l < 0.1f || !w.raycast(a, d / l, l);
}

}  // namespace

const Species& speciesOf(Creature c) { return kSpecies[size_t(c)]; }

Mob* Creatures::spawn(Creature kind, DVec3 at, bool keep) {
    Mob m;
    m.id = next_++;
    m.kind = kind;
    const Species& s = speciesOf(kind);
    m.body.pos = m.body.last = m.goal = at;
    m.body.width = s.width;
    m.body.height = s.height;
    m.body.step = 0.6f;
    m.yaw = m.lastYaw = rng_.range(-kPi, kPi);
    m.health = s.health;
    m.keep = keep;
    m.rest = rng_.range(0, 80);
    all.push_back(m);
    return &all.back();
}

Mob* Creatures::find(uint32_t id) {
    for (Mob& m : all) if (m.id == id) return &m;
    return nullptr;
}

uint32_t Creatures::under(DVec3 from, Vec3 dir, float reach) const {
    uint32_t best = 0;
    for (const Mob& m : all) {
        if (m.dying) continue;
        const float d = hitBox(from - m.body.pos, dir, m.body.box(), reach);
        if (d >= 0 && d <= reach) { reach = d; best = m.id; }
    }
    return best;
}

void Creatures::strike(Session& s, uint32_t id, float damage, Vec3 push, bool byPlayer) {
    Mob* m = find(id);
    if (!m || m->dying || m->hurt > 6) return;
    m->health -= damage;
    m->hurt = 10;
    m->alarm = 200;
    m->path.clear();
    m->think = 0;
    const Vec3 flat = normalize(Vec3{push.x, 0, push.z});
    m->body.vel += flat * 6.f + Vec3{0, 4.f, 0};
    s.particles.chip(s.world, m->body.middle(), {0, 1, 0}, B.wool[Red], 5);
    if (m->health <= 0) { die(s, *m, byPlayer); return; }
    s.sound({.cue = Cue::Hurt, .pos = m->body.middle(), .pitch = speciesOf(m->kind).pitch * (m->young() ? 1.5f : 1.f), .creature = m->kind});
    if (m->kind == Creature::Wolf) for (Mob& o : all) if (o.kind == Creature::Wolf && length(o.body.pos - m->body.pos) < 20) o.alarm = 300;   // the pack
}

void Creatures::die(Session& s, Mob& m, bool) {
    m.dying = 1;
    s.sound({.cue = Cue::Die, .pos = m.body.middle(), .pitch = speciesOf(m.kind).pitch, .creature = m.kind});
    if (m.young()) return;
    std::istringstream words(speciesOf(m.kind).drops);
    for (std::string w; words >> w;) {
        const size_t star = w.find('*');
        const int most = std::stoi(w.substr(star + 1)), n = rng_.range(most > 1 || rng_.chance(0.6f) ? 1 : 0, most);
        if (n > 0 && !(m.shorn && w.find("wool") != std::string::npos)) s.drop(stackOf(w.substr(0, star), n), m.body.middle());
    }
}

bool Creatures::offer(Session& s, uint32_t id, ItemStack& hand) {
    Mob* m = find(id);
    if (!m || m->dying || hand.empty()) return false;
    const Item& i = itemInfo(hand.item);
    if (i.name == "shears" && m->kind == Creature::Sheep && !m->shorn && !m->young()) {
        m->shorn = m->keep = true;
        s.drop(stackOf("white_wool", rng_.range(1, 3)), m->body.middle());
        s.sound({.cue = Cue::Snap, .pos = m->body.middle()});
        if (!s.player.creative() && ++hand.wear >= i.durability) hand = {};
        return true;
    }
    if (!likes(speciesOf(m->kind), hand.item) || (m->love > 0 && m->health >= speciesOf(m->kind).health)) return false;
    m->keep = true;
    m->health = std::min(speciesOf(m->kind).health, m->health + 4);
    if (m->young()) m->age = std::min(-1, m->age + 1200);
    else if (m->rest > -1) m->love = 600;
    if (!s.player.creative() && --hand.count == 0) hand = {};
    s.particles.hearts(m->body.middle() + Vec3{0, m->body.height * 0.4f, 0});
    s.sound({.cue = Cue::Eat, .pos = m->body.middle()});
    return true;
}

// --- minds -----------------------------------------------------------------------------------------------------------

void Creatures::decide(Session& s, Mob& m) {
    const Species& sp = speciesOf(m.kind);
    const World& w = s.world;
    const DVec3 you = s.player.body.pos;
    const float away = length(you - m.body.pos);
    const bool alive = !s.player.dead(), prey = alive && !s.player.creative();
    const bool angry = sp.hostile || ((m.kind == Creature::Wolf || m.kind == Creature::Boar) && m.alarm > 0);

    if (angry && prey && away < (m.mood == Mob::Mood::Hunt ? 28.f : 18.f) && (m.mood == Mob::Mood::Hunt || sees(w, m.body.pos + Vec3{0, m.body.height * 0.85f, 0}, s.player.eye()))) {
        m.mood = Mob::Mood::Hunt;
        m.goal = you;
        const Vec3 d = you - m.body.pos;
        const bool straight = std::fabs(d.y) < 1.2f && away < 14 && sees(w, m.body.pos + Vec3{0, 0.6f, 0}, you + Vec3{0, 0.6f, 0});
        m.path = straight ? std::vector<IVec3>{} : route(w, m.body.pos.floor(), you.floor(), m.body.height > 1.2f ? 2 : 1, 350);
        m.at = 0;
        m.think = straight ? 8 : 20;
        return;
    }
    if (!sp.hostile && (m.alarm > 0 || (sp.shy && alive && away < (s.player.sneaking ? 2.5f : 7.f)))) {   // run from the player
        m.mood = Mob::Mood::Flee;
        const Vec3 d = normalize(Vec3{float(m.body.pos.x - you.x), 0, float(m.body.pos.z - you.z)});
        const float a = std::atan2(d.z, d.x) + rng_.range(-0.7f, 0.7f);
        m.goal = m.body.pos + Vec3{std::cos(a) * 9.f, 0, std::sin(a) * 9.f};
        m.path.clear();
        m.think = rng_.range(12, 25);
        return;
    }
    if (likes(sp, s.player.hand().item) && alive && away < 9 && away > 2) { m.mood = Mob::Mood::Follow; m.goal = you; m.path.clear(); m.think = 8; return; }
    if (m.love > 0) {
        for (Mob& o : all) {
            if (&o == &m || o.kind != m.kind || o.love <= 0 || o.dying) continue;
            const float d = length(o.body.pos - m.body.pos);
            if (d > 10) continue;
            m.mood = Mob::Mood::Follow; m.goal = o.body.pos; m.path.clear(); m.think = 6;
            if (d < 1.6f) {
                m.love = o.love = 0;
                m.rest = o.rest = -6000;   // no more young for a while
                const DVec3 at = m.body.pos;
                const Creature kind = m.kind;
                Mob* child = spawn(kind, at, true);   // may move the list: m is not used after this
                child->age = -12000;
                child->body.width *= 0.55f;
                child->body.height *= 0.55f;
                s.particles.hearts(at + Vec3{0, 0.8f, 0});
            }
            return;
        }
    }
    if (rng_.chance(0.45f)) { m.mood = Mob::Mood::Rest; m.path.clear(); m.think = rng_.range(30, 130); return; }
    m.mood = Mob::Mood::Wander;
    const bool swims = m.kind == Creature::Trout, flies = m.kind == Creature::Wisp;
    for (int k = 0; k < 6; ++k) {
        const float a = rng_.range(-kPi, kPi), r = rng_.range(3.f, 11.f);
        DVec3 g = m.body.pos + Vec3{std::cos(a) * r, swims || flies ? rng_.range(-2.5f, 2.5f) : 0.f, std::sin(a) * r};
        const IVec3 p = g.floor();
        if (swims ? hasFlag(w.block(p), kWater) : flies ? w.block(p) == 0 : !hasFlag(w.block({p.x, w.top(p.x, p.z), p.z}), kWater | kLava)) { m.goal = g; break; }
    }
    m.path.clear();
    m.think = rng_.range(50, 140);
}

void Creatures::steer(Session& s, Mob& m) {
    const World& w = s.world;
    const Species& sp = speciesOf(m.kind);
    Body& b = m.body;
    const bool swims = m.kind == Creature::Trout, flies = m.kind == Creature::Wisp;
    DVec3 to = m.goal;
    if (m.at < m.path.size()) {
        const IVec3 n = m.path[m.at];
        to = {n.x + 0.5, double(n.y), n.z + 0.5};
        if (std::fabs(to.x - b.pos.x) < 0.45 && std::fabs(to.z - b.pos.z) < 0.45 && std::fabs(to.y - b.pos.y) < 1.3) { ++m.at; if (m.at < m.path.size()) to = {m.path[m.at].x + 0.5, double(m.path[m.at].y), m.path[m.at].z + 0.5}; }
    }
    Vec3 d = to - b.pos;
    const float flat = std::sqrt(d.x * d.x + d.z * d.z);
    float speed = m.mood == Mob::Mood::Rest ? 0.f : m.mood == Mob::Mood::Flee || m.mood == Mob::Mood::Hunt ? sp.run : m.mood == Mob::Mood::Follow ? (sp.walk + sp.run) * 0.5f : sp.walk;
    if (m.mood == Mob::Mood::Hunt && m.kind == Creature::Skeleton) {   // archers keep their distance
        const float away = length(s.player.body.pos - b.pos);
        if (away < 5.f) { d = -d; } else if (away < 11.f && sees(w, b.pos + Vec3{0, 1.6f, 0}, s.player.eye())) speed = 0;
    }
    if (flat < (m.mood == Mob::Mood::Hunt ? 0.6f : 0.4f)) { speed = 0; if (m.mood == Mob::Mood::Wander) m.think = std::min(m.think, 5); }
    if (b.wet > 0.3f && !swims) speed *= 0.6f;
    Vec3 dir = flat > 1e-3f ? Vec3{d.x / flat, 0, d.z / flat} : Vec3{};

    if (speed > 0 && !flies && !swims && m.mood != Mob::Mood::Hunt && b.grounded) {   // do not walk off cliffs or into lava
        const IVec3 front = (b.pos + dir * (b.width * 0.5f + 0.7f)).floor();
        int drop = 0;
        while (drop < 4 && !hasFlag(w.block({front.x, front.y - drop - 1, front.z}), kSolid | kWater | kLava)) ++drop;
        if (drop >= 4 || hasFlag(w.block({front.x, front.y - drop - 1, front.z}), kLava) || (hasFlag(w.block({front.x, front.y - drop - 1, front.z}), kWater) && b.wet < 0.1f && m.mood == Mob::Mood::Wander)) { speed = 0; m.think = 0; }
    }
    if (speed > 0) m.yaw = turnTo(m.yaw, std::atan2(dir.x, -dir.z), 0.35f);
    if (swims || flies) {
        const bool inIt = flies || b.wet > 0.5f;
        if (inIt) {
            const Vec3 goal = speed > 0 ? normalize(d) * speed : Vec3{};
            b.vel += (goal - b.vel) * 0.12f;
            if (flies) b.vel.y += std::sin(float(s.ticks()) * 0.13f + float(m.id)) * 0.06f;
        } else { b.vel.y -= 28.f * kDt; if (b.grounded && rng_.chance(0.1f)) b.vel = {rng_.range(-2.f, 2.f), 4.f, rng_.range(-2.f, 2.f)}; }
    } else {
        const float grip = b.grounded ? 0.45f : b.wet > 0.2f ? 0.2f : 0.08f;
        b.vel.x += (dir.x * speed - b.vel.x) * grip;
        b.vel.z += (dir.z * speed - b.vel.z) * grip;
        if (b.wet > 0.4f) b.vel.y += (1.8f - b.vel.y) * 0.25f;
        else if (b.climbing && b.blocked) b.vel.y = 2.4f;
        else b.vel.y = std::max(b.vel.y - 28.f * kDt, m.kind == Creature::Hen ? -2.2f : -60.f);
        if (b.blocked && speed > 0) {
            if (m.kind == Creature::Spider) b.vel.y = 3.2f;
            else if (b.grounded || b.wet > 0.3f) b.vel.y = 7.9f;
        }
        if (m.kind == Creature::Hare && b.grounded && speed > 1.f && !b.blocked) b.vel.y = 4.2f;
    }

    const bool was = b.grounded;
    const float falling = -b.vel.y;
    moveBody(w, b, kDt);
    if (b.grounded && !was && falling > 15.f && m.kind != Creature::Hen && m.kind != Creature::Spider) strike(s, m.id, std::floor((falling - 13.f) * 0.8f), {0, 0, 0}, false);
}

void Creatures::act(Session& s, Mob& m) {
    const Species& sp = speciesOf(m.kind);
    const World& w = s.world;
    m.body.last = m.body.pos;
    m.lastYaw = m.yaw;
    m.lastWalked = m.walked;
    m.hurt = std::max(0, m.hurt - 1);
    m.alarm = std::max(0, m.alarm - 1);
    m.attack = std::max(0, m.attack - 1);
    m.love = std::max(0, m.love - 1);
    if (m.rest < 0) ++m.rest;
    if (m.age < 0 && ++m.age == 0) { m.body.width = sp.width; m.body.height = sp.height; }
    if (m.dying) { ++m.dying; m.body.vel.x *= 0.7f; m.body.vel.z *= 0.7f; m.body.vel.y -= 28.f * kDt; moveBody(w, m.body, kDt); return; }

    feelSurroundings(w, m.body);
    const IVec3 head = (m.body.pos + Vec3{0, m.body.height * 0.85f, 0}).floor();
    const bool drowned = m.kind == Creature::Trout ? m.body.wet < 0.1f : m.kind != Creature::Wisp && hasFlag(w.block(head), kWater);
    m.air = drowned ? m.air - 1 : std::min(200, m.air + 4);
    const uint32_t id = m.id;
    if (m.air <= 0) { m.air = 20; m.hurt = 0; strike(s, id, 2, {}, false); }
    if (m.body.inLava && s.ticks() % 8 == 0) strike(s, id, 4, {}, false);
    if ((m.kind == Creature::Ghoul || m.kind == Creature::Skeleton) && s.daylight() > 0.7f && w.light(head) >> 12 >= 14 && m.body.wet < 0.1f && !s.rainingAt(m.body.pos)) {
        if (s.ticks() % 4 == 0) s.particles.sparks(m.body.middle() + Vec3{rng_.range(-0.3f, 0.3f), rng_.range(-0.8f, 0.8f), rng_.range(-0.3f, 0.3f)}, {1.f, 0.5f, 0.12f}, 1, 1.f);
        if (s.ticks() % 25 == 0) strike(s, id, 2, {}, false);
    }
    if (m.dying) return;

    if (--m.think <= 0) {
        decide(s, m);
        Mob* same = find(id);   // a birth may have moved the list
        if (same != &m) return;
    }
    steer(s, m);
    const Vec3 went = m.body.pos - m.body.last;
    const float ground = std::sqrt(went.x * went.x + went.z * went.z);
    m.walked += ground;
    m.pace += (std::min(1.f, ground / kDt / std::max(sp.run * 0.6f, 0.1f)) - m.pace) * 0.3f;

    // --- the head follows what matters
    const Vec3 toYou = s.player.eye() - (m.body.pos + Vec3{0, m.body.height * 0.85f, 0});
    const float away = length(toYou);
    float yaw = 0, pitch = m.mood == Mob::Mood::Rest && !sp.hostile && (m.id + uint32_t(s.ticks() / 90)) % 3 == 0 ? -0.9f : 0.f;   // grazing
    if (away < 9 && !s.player.dead() && (m.mood == Mob::Mood::Hunt || m.mood == Mob::Mood::Follow || (m.id + uint32_t(s.ticks() / 70)) % 3 == 1)) {
        yaw = std::clamp(std::remainder(std::atan2(toYou.x, -toYou.z) - m.yaw, kTau), -1.1f, 1.1f);
        pitch = std::clamp(std::asin(toYou.y / std::max(away, 0.1f)), -0.8f, 0.8f);
    }
    m.headYaw += (yaw - m.headYaw) * 0.2f;
    m.headPitch += (pitch - m.headPitch) * 0.2f;

    // --- fighting
    if (m.mood == Mob::Mood::Hunt && !s.player.dead()) {
        if (m.kind == Creature::Skeleton) {
            if (away < 15 && m.attack == 0 && sees(w, m.body.pos + Vec3{0, 1.6f, 0}, s.player.eye())) {
                m.attack = 38;
                m.yaw = std::atan2(toYou.x, -toYou.z);
                const Vec3 aim = toYou / std::max(away, 0.1f) + Vec3{rng_.range(-0.05f, 0.05f), away * 0.011f + rng_.range(-0.03f, 0.03f), rng_.range(-0.05f, 0.05f)};
                s.shoot(m.body.pos + Vec3{0, 1.5f, 0} + aim * 0.6f, aim * 26.f, 3.f, false);
                s.sound({.cue = Cue::Bow, .pos = m.body.middle()});
            }
        } else if (away < m.body.width * 0.5f + 1.35f && m.attack == 0 && std::fabs(m.body.pos.y - s.player.body.pos.y) < 1.7) {
            m.attack = 20;
            s.player.hurt(s, sp.damage, m.body.pos, 5.f);
        } else if (m.kind == Creature::Spider && away > 2.f && away < 4.5f && m.body.grounded && rng_.chance(0.12f)) {
            m.body.vel += normalize(Vec3{toYou.x, 0, toYou.z}) * 6.f + Vec3{0, 6.f, 0};
        }
    }
    if (m.kind == Creature::Wisp && s.ticks() % 3 == 0) {
        Particle p;
        p.kind = Particle::Glow;
        p.pos = m.body.middle() + Vec3{rng_.range(-0.2f, 0.2f), rng_.range(-0.2f, 0.2f), rng_.range(-0.2f, 0.2f)};
        p.vel = {0, -0.25f, 0};
        p.size = 0.04f;
        p.life = 1.2f;
        p.colour = {0.45f, 0.9f, 1.f};
        p.glow = 3.f;
        s.particles.add(p);
    }
    if (rng_.chance(sp.hostile ? 0.006f : 0.0022f)) s.sound({.cue = Cue::Voice, .pos = m.body.middle(), .pitch = sp.pitch * (m.young() ? 1.5f : 1.f) * rng_.range(0.93f, 1.08f), .creature = m.kind});
}

void Creatures::tick(Session& s) {
    for (size_t i = 0; i < all.size(); ++i) {
        if (!s.world.ready(ChunkPos::of(all[i].body.pos.floor().x, all[i].body.pos.floor().z))) continue;
        act(s, all[i]);
    }
    // nobody stands inside somebody else
    for (size_t i = 0; i < all.size(); ++i)
        for (size_t j = i + 1; j < all.size(); ++j) {
            Vec3 d = all[j].body.pos - all[i].body.pos;
            const float reach = (all[i].body.width + all[j].body.width) * 0.5f;
            if (std::fabs(d.y) > 1.2f || d.x * d.x + d.z * d.z > reach * reach) continue;
            d.y = 0;
            const Vec3 push = normalize(length(d) < 0.01f ? Vec3{0.1f, 0, 0.07f} : d) * 0.5f;
            all[i].body.vel -= push;
            all[j].body.vel += push;
        }
    const DVec3 you = s.player.body.pos;
    std::erase_if(all, [&](const Mob& m) {
        if (m.dying > 14) { s.particles.puff(m.body.middle(), {0.8f, 0.8f, 0.8f}, 0.2f, 8, 0.3f); return true; }
        if (m.keep) return false;
        const float away = length(m.body.pos - you);
        return away > 110 || m.body.pos.y < -5 || (away > 45 && speciesOf(m.kind).hostile && rng_.chance(s.daylight() > 0.5f ? 0.01f : 0.001f));
    });
    if (s.ticks() % 10 == 0) populate(s, all.size() < 8 ? 6 : 2);
}

// --- where they come from --------------------------------------------------------------------------------------------

void Creatures::populate(Session& s, int tries) {
    const World& w = s.world;
    int friends = 0, foes = 0, fish = 0, wisps = 0;
    for (const Mob& m : all) {
        if (speciesOf(m.kind).hostile) ++foes;
        else if (m.kind == Creature::Trout) ++fish;
        else if (m.kind == Creature::Wisp) ++wisps;
        else ++friends;
    }
    const float day = s.daylight();
    const DVec3 you = s.player.body.pos;
    auto group = [&](Creature kind, DVec3 at, int n) {
        for (int k = 0; k < n; ++k) {
            const IVec3 p = (at + Vec3{rng_.range(-3.f, 3.f), 0, rng_.range(-3.f, 3.f)}).floor();
            for (int y = p.y + 2; y > p.y - 3; --y)
                if (stands(w, {p.x, y, p.z}, 2) && !hasFlag(w.block({p.x, y - 1, p.z}), kWater)) { spawn(kind, {p.x + 0.5, double(y) + 0.05, p.z + 0.5}); break; }
        }
    };
    for (int t = 0; t < tries; ++t) {
        const float a = rng_.range(-kPi, kPi), r = rng_.range(24.f, 76.f);
        const IVec3 p = (you + Vec3{std::cos(a) * r, 0, std::sin(a) * r}).floor();
        if (!w.ready(ChunkPos::of(p.x, p.z))) continue;
        const int top = w.top(p.x, p.z);
        if (top < 1) continue;
        const BlockState ground = w.block({p.x, top, p.z});
        const Biome biome = w.biome(p.x, p.z);
        if (hasFlag(ground, kWater)) {
            if (fish < 10 && hasFlag(w.block({p.x, top - 2, p.z}), kWater)) { const int n = rng_.range(2, 4); for (int k = 0; k < n; ++k) spawn(Creature::Trout, {p.x + rng_.unit(), top - 1.5, p.z + rng_.unit()}); fish += n; }
            continue;
        }
        int y = top + 1;
        while (y > 1 && !hasFlag(w.block({p.x, y - 1, p.z}), kSolid)) --y;   // below grass and flowers
        const BlockState soil = w.block({p.x, y - 1, p.z});
        if (friends < 20 && info(soil).shape != Shape::Leaves && !isLog(soil) && stands(w, {p.x, y, p.z}, 2) && day > 0.3f) {
            Creature kind = Creature::Count;
            const float roll = rng_.unit();
            auto one = [&](std::initializer_list<Creature> l) { return l.begin()[rng_.range(0, int(l.size()) - 1)]; };
            switch (biome) {
                case Biome::Grassland: case Biome::FlowerFields: case Biome::LavenderHills: case Biome::Heath: kind = one({Creature::Sheep, Creature::Cow, Creature::Hare, Creature::Hen, Creature::Deer}); break;
                case Biome::OakForest: case Biome::BirchForest: case Biome::MapleForest: case Biome::CherryGrove: kind = one({Creature::Deer, Creature::Boar, Creature::Hare, Creature::Hen, Creature::Sheep, Creature::Wolf}); break;
                case Biome::RedwoodForest: case Biome::Taiga: case Biome::SnowyTaiga: kind = one({Creature::Deer, Creature::Wolf, Creature::Hare, Creature::Boar}); break;
                case Biome::Tundra: case Biome::IceSheet: kind = one({Creature::Hare, Creature::Wolf}); break;
                case Biome::AlpineMeadow: kind = one({Creature::Sheep, Creature::Cow, Creature::Hare}); break;
                case Biome::Savanna: case Biome::Shrubland: case Biome::Steppe: kind = one({Creature::Cow, Creature::Hare, Creature::Sheep, Creature::Boar}); break;
                case Biome::Jungle: case Biome::BambooJungle: case Biome::KarstJungle: case Biome::Swamp: case Biome::Mangrove: case Biome::SaltMarsh: kind = one({Creature::Boar, Creature::Hen, Creature::Deer}); break;
                case Biome::Desert: case Biome::Badlands: if (roll < 0.3f) kind = Creature::Hare; break;
                case Biome::Skylands: case Biome::StonePillars: kind = one({Creature::Sheep, Creature::Hen}); break;
                default: break;
            }
            if (kind != Creature::Count) { const int n = rng_.range(1, kind == Creature::Deer || kind == Creature::Wolf || kind == Creature::Boar ? 3 : 4); group(kind, {p.x + 0.5, double(y), p.z + 0.5}, n); friends += n; continue; }
        }
        // monsters: on the surface at night, underground at any time
        if (rng_.chance(0.6f)) y = int(you.y) + rng_.range(-26, 14);
        while (y > 2 && !hasFlag(w.block({p.x, y - 1, p.z}), kSolid) && y > int(you.y) - 30) --y;
        if (y < 3 || !stands(w, {p.x, y, p.z}, 2) || hasFlag(w.block({p.x, y - 1, p.z}), kWater)) continue;
        const uint16_t light = w.light({p.x, y, p.z});
        const int lamp = std::max({light >> 8 & 15, light >> 4 & 15, light & 15}), sky = int(float(light >> 12) * day);
        if (sky == 0 && light >> 12 == 0 && wisps < 4 && y < 70 && rng_.chance(0.25f)) { spawn(Creature::Wisp, {p.x + 0.5, y + 1.2, p.z + 0.5}); ++wisps; continue; }
        if (foes >= (s.player.creative() ? 8 : 22) || lamp > 3 || sky > 4) continue;
        const Creature kind = rng_.chance(0.45f) ? Creature::Ghoul : rng_.chance(0.5f) ? Creature::Skeleton : Creature::Spider;
        const int n = rng_.range(1, 2);
        group(kind, {p.x + 0.5, double(y), p.z + 0.5}, n);
        foes += n;
    }
}

// --- saving ----------------------------------------------------------------------------------------------------------

void Creatures::save(ByteWriter& out) const {
    uint32_t n = 0;
    for (const Mob& m : all) n += m.keep && !m.dying;
    out.put(n);
    for (const Mob& m : all) {
        if (!m.keep || m.dying) continue;
        out.putString(speciesOf(m.kind).name);
        out.put(m.body.pos);
        out.put(m.yaw);
        out.put(m.health);
        out.put(int32_t(m.age));
        out.put(uint8_t(m.shorn));
    }
}

void Creatures::load(ByteReader& in) {
    const auto n = in.get<uint32_t>();
    for (uint32_t i = 0; i < n && in.ok(); ++i) {
        const std::string name = in.getString();
        const auto pos = in.get<DVec3>();
        const float yaw = in.get<float>(), health = in.get<float>();
        const int age = in.get<int32_t>();
        const bool shorn = in.get<uint8_t>() != 0;
        for (size_t k = 0; k < size_t(Creature::Count) && in.ok(); ++k) {
            if (name != kSpecies[k].name) continue;
            Mob* m = spawn(Creature(k), pos, true);
            m->yaw = m->lastYaw = yaw;
            m->health = health;
            m->age = age;
            m->shorn = shorn;
            if (age < 0) { m->body.width *= 0.55f; m->body.height *= 0.55f; }
        }
    }
}

}  // namespace bc
