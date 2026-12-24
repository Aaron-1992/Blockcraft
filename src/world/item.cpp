#include "world/item.h"

#include <algorithm>
#include <unordered_map>

#include "core/random.h"

namespace bc {
namespace {

std::string titleCase(std::string_view name) {
    std::string s(name);
    bool up = true;
    for (char& c : s) {
        if (c == '_') { c = ' '; up = true; }
        else if (up) { c = char(std::toupper(static_cast<unsigned char>(c))); up = false; }
    }
    return s;
}

struct Material { const char* name; int tier; float speed, damage; int durability; int armor[4]; };
// Copper sits between stone and iron: found early, soon worn out.
constexpr Material kMaterials[] = {{"wooden", 1, 2.f, 0.f, 60, {}}, {"stone", 2, 4.f, 1.f, 132, {}}, {"copper", 2, 5.f, 1.5f, 190, {2, 4, 3, 1}}, {"golden", 1, 12.f, 0.5f, 48, {2, 5, 3, 1}},
                                    {"iron", 3, 6.f, 2.f, 260, {2, 6, 5, 2}}, {"diamond", 4, 8.f, 3.f, 1560, {3, 8, 6, 3}}, {"leather", 0, 0, 0, 80, {1, 3, 2, 1}}};
struct ToolType { const char* name; Tool tool; float damage; };
constexpr ToolType kTools[] = {{"pickaxe", Tool::Pickaxe, 2.f}, {"axe", Tool::Axe, 4.f}, {"shovel", Tool::Shovel, 1.5f}, {"hoe", Tool::Hoe, 1.f}, {"sword", Tool::Sword, 4.f}};
constexpr const char* kArmorNames[4] = {"helmet", "chestplate", "leggings", "boots"};

}  // namespace

ItemId ItemRegistry::add(Item i) {
    if (i.label.empty()) i.label = titleCase(i.name);
    items_.push_back(std::move(i));
    return ItemId(items_.size() - 1);
}

ItemRegistry::ItemRegistry() {
    const BlockRegistry& blocks = BlockRegistry::get();
    add({.name = "nothing"});
    byBlock_.assign(blocks.all().size(), 0);
    for (const Block& b : blocks.all()) {
        if (b.hidden) continue;
        Item i{.name = b.name, .label = b.label, .kind = ItemKind::Block, .places = b.first, .category = b.category};
        if (b.flammable) i.fuel = b.category == "wood" ? (b.name.find("_slab") != std::string::npos ? 150 : 300) : b.shape == Shape::Cross ? 60 : 200;
        byBlock_[b.id] = add(std::move(i));
    }

    for (const Material& m : kMaterials) {
        for (const ToolType& t : kTools) {
            if (m.tier == 0) break;
            const std::string name = std::string(m.name) + "_" + t.name;
            add({.name = name, .kind = ItemKind::Tool, .texture = name, .stack = 1, .tool = t.tool, .tier = m.tier, .speed = t.tool == Tool::Sword ? 1.5f : m.speed, .damage = t.damage + m.damage,
                 .durability = m.durability, .fuel = m.tier == 1 && m.speed < 3.f ? 200 : 0, .category = "tools"});
        }
        for (int s = 0; s < 4; ++s) {
            if (m.armor[s] == 0) continue;
            const std::string name = std::string(m.name) + "_" + kArmorNames[s];
            static constexpr int wear[4] = {11, 16, 15, 13};
            add({.name = name, .kind = ItemKind::Armor, .texture = name, .stack = 1, .durability = m.durability * wear[s] / 18, .armorSlot = s, .armor = m.armor[s], .category = "tools"});
        }
    }
    add({.name = "shears", .kind = ItemKind::Tool, .texture = "shears", .stack = 1, .tool = Tool::Shears, .tier = 3, .speed = 6.f, .durability = 238, .category = "tools"});
    add({.name = "flint_and_steel", .kind = ItemKind::Tool, .texture = "flint_and_steel", .stack = 1, .durability = 64, .category = "tools"});
    add({.name = "bow", .kind = ItemKind::Bow, .texture = "bow", .stack = 1, .durability = 384, .category = "tools"});
    add({.name = "arrow", .texture = "arrow", .category = "tools"});
    add({.name = "bucket", .kind = ItemKind::Bucket, .texture = "bucket", .stack = 16, .category = "tools"});
    add({.name = "water_bucket", .kind = ItemKind::Bucket, .places = B.water, .texture = "water_bucket", .stack = 1, .category = "tools"});
    add({.name = "lava_bucket", .kind = ItemKind::Bucket, .places = B.lava, .texture = "lava_bucket", .stack = 1, .fuel = 20000, .category = "tools"});
    add({.name = "compass", .texture = "compass", .stack = 1, .category = "tools"});

    struct Plain { const char* name; int fuel; };
    for (const Plain& p : {Plain{"stick", 100}, {"coal", 1600}, {"charcoal", 1600}, {"flint", 0}, {"clay_ball", 0}, {"brick", 0}, {"raw_copper", 0}, {"raw_iron", 0}, {"raw_gold", 0}, {"copper_ingot", 0},
                           {"iron_ingot", 0}, {"gold_ingot", 0}, {"ruby", 0}, {"emerald", 0}, {"diamond", 0}, {"lapis_lazuli", 0}, {"amethyst_shard", 0}, {"aquamarine_shard", 0}, {"citrine_shard", 0},
                           {"rose_quartz_shard", 0}, {"snowball", 0}, {"string", 0}, {"leather", 0}, {"feather", 0}, {"bone", 0}, {"bone_meal", 0}, {"gunpowder", 0}, {"paper", 0}, {"book", 0}, {"bowl", 0}, {"wheat_sheaf", 0}})
        add({.name = p.name, .texture = p.name, .fuel = p.fuel});
    add({.name = "wheat_seeds", .kind = ItemKind::Seeds, .places = B.wheat, .texture = "wheat_seeds"});

    struct Meal { const char* name; int food; float saturation; BlockState places; };
    for (const Meal& m : {Meal{"apple", 4, 2.4f, 0}, {"golden_apple", 4, 9.6f, 0}, {"bread", 5, 6.f, 0}, {"berries", 2, 0.4f, B.berryBush}, {"glow_berries", 2, 0.4f, B.glowVine}, {"melon_slice", 2, 1.2f, 0},
                          {"carrot", 3, 3.6f, B.carrots}, {"potato", 1, 0.6f, B.potatoes}, {"baked_potato", 5, 6.f, 0}, {"mushroom_stew", 6, 7.2f, 0}, {"raw_beef", 3, 1.8f, 0}, {"steak", 8, 12.8f, 0},
                          {"raw_pork", 3, 1.8f, 0}, {"cooked_pork", 8, 12.8f, 0}, {"raw_mutton", 2, 1.2f, 0}, {"cooked_mutton", 6, 9.6f, 0}, {"raw_chicken", 2, 1.2f, 0}, {"cooked_chicken", 6, 7.2f, 0},
                          {"raw_venison", 3, 1.8f, 0}, {"cooked_venison", 7, 10.f, 0}, {"raw_hare", 3, 1.8f, 0}, {"cooked_hare", 5, 6.f, 0}, {"raw_trout", 2, 0.4f, 0}, {"cooked_trout", 5, 6.f, 0}})
        add({.name = m.name, .kind = ItemKind::Food, .places = m.places, .texture = m.name, .stack = std::string_view(m.name) == "mushroom_stew" ? 1 : 64, .food = m.food, .saturation = m.saturation, .category = "food"});

    static const char* const creatures[size_t(Creature::Count)] = {"sheep", "cow", "boar", "deer", "hare", "hen", "wolf", "trout", "ghoul", "skeleton", "spider", "wisp"};
    for (int i = 0; i < int(Creature::Count); ++i)
        add({.name = std::string(creatures[i]) + "_spawn_egg", .kind = ItemKind::Spawner, .texture = "spawn_egg", .creature = Creature(i), .category = "creatures"});
}

const ItemRegistry& ItemRegistry::get() {
    static const ItemRegistry r;
    return r;
}

ItemId ItemRegistry::find(std::string_view name) const {
    static const auto index = [this] {
        std::unordered_map<std::string_view, ItemId> m;
        for (size_t i = 0; i < items_.size(); ++i) m.emplace(items_[i].name, ItemId(i));
        return m;
    }();
    const auto it = index.find(name);
    return it == index.end() ? ItemId(0) : it->second;
}

ItemId ItemRegistry::ofBlock(BlockState s) const {
    const Block& b = blockOf(s);
    if (byBlock_[b.id]) return byBlock_[b.id];
    if (s >= B.wheat && s < B.wheat + 8) return find("wheat_seeds");
    if (s >= B.carrots && s < B.carrots + 8) return find("carrot");
    if (s >= B.potatoes && s < B.potatoes + 8) return find("potato");
    if (s >= B.furnaceLit && s < B.furnaceLit + 4) return find("furnace");
    return 0;
}

// --- breaking --------------------------------------------------------------------------------------------------------

bool canHarvest(const Block& b, const Item* tool) { return b.tier == 0 || (tool && tool->tool == b.tool && tool->tier >= b.tier); }

float breakSeconds(BlockState s, const Item* tool) {
    const Block& b = blockOf(s);
    if (b.hardness < 0) return 1e9f;
    const bool right = tool && tool->tool != Tool::None && (tool->tool == b.tool || (tool->tool == Tool::Shears && b.shape == Shape::Leaves));
    return b.hardness * (canHarvest(b, tool) ? 1.5f : 5.f) / (right ? tool->speed : 1.f);
}

std::vector<ItemStack> dropsOf(BlockState s, const Item* tool, uint32_t luck) {
    const Block& b = blockOf(s);
    const int meta = info(s).meta;
    std::vector<ItemStack> out;
    auto give = [&](std::string_view name, int n) { if (const ItemId i = item(name); i && n > 0) out.push_back({i, uint8_t(n), 0}); };
    if (!canHarvest(b, tool)) return out;
    if (tool && tool->tool == Tool::Shears && (b.shape == Shape::Leaves || b.shape == Shape::Cross || b.shape == Shape::Vine) && !b.hidden) { give(b.name, 1); return out; }

    const uint32_t roll = mix32(luck);
    if (b.shape == Shape::Crop) {
        const bool ripe = meta == 7;
        if (s < B.wheat + 8 && s >= B.wheat) { give("wheat_seeds", ripe ? 1 + int(roll % 3) : 1); if (ripe) give("wheat_sheaf", 1); }
        else give(s < B.carrots + 8 && s >= B.carrots ? "carrot" : "potato", ripe ? 2 + int(roll % 3) : 1);
        return out;
    }
    if (s == B.berryBush || s == B.berryBush + 1) { give("berries", meta); return out; }
    if (s == B.gravel && roll % 9 == 0) { give("flint", 1); return out; }
    if (b.shape == Shape::Layer && s >= B.snowLayer && s < B.snowLayer + 8) { give("snowball", meta + 1); return out; }

    if (b.shape == Shape::Leaves && (roll >> 8) % 24 == 0) give("apple", b.name == "oak_leaves");
    int count = b.shape == Shape::Slab && meta == 2 ? 2 : 1;
    std::string_view name = b.drop;
    if (name == "-") return out;
    if (name.empty()) name = b.name;
    else {
        if (name.front() == '?') { if (roll % 12) return out; name.remove_prefix(1); }
        if (const size_t star = name.find('*'); star != std::string_view::npos) { count = name[star + 1] - '0'; name = name.substr(0, star); }
    }
    give(name, count);
    return out;
}

}  // namespace bc
