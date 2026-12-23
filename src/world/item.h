// Items: every placeable block, plus tools, armour, food and materials.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "world/block.h"

namespace bc {

using ItemId = uint16_t;   // 0 is nothing

enum class ItemKind : uint8_t { Block, Material, Tool, Armor, Food, Bucket, Bow, Seeds, Spawner };
enum class Creature : uint8_t { Sheep, Cow, Boar, Deer, Hare, Hen, Wolf, Trout, Ghoul, Skeleton, Spider, Wisp, Count };

struct Item {
    std::string name, label;
    ItemKind kind = ItemKind::Material;
    BlockState places = 0;        // the block it turns into, 0 = none
    std::string texture;          // items/<texture>; empty for blocks shown as a model
    int stack = 64;
    Tool tool = Tool::None;
    int tier = 0;                 // 1 wood and gold, 2 stone and copper, 3 iron, 4 diamond
    float speed = 1.f, damage = 1.f;
    int durability = 0;
    int armorSlot = -1, armor = 0;   // 0 head, 1 chest, 2 legs, 3 feet
    int food = 0;
    float saturation = 0;
    int fuel = 0;                 // ticks it burns
    Creature creature = Creature::Count;
    std::string category = "materials";
};

struct ItemStack {
    ItemId item = 0;
    uint8_t count = 0;
    uint16_t wear = 0;
    bool empty() const { return item == 0 || count == 0; }
    bool operator==(const ItemStack&) const = default;
    bool same(const ItemStack& o) const { return item == o.item && wear == o.wear; }
};

class ItemRegistry {
public:
    static const ItemRegistry& get();
    const std::vector<Item>& all() const { return items_; }
    ItemId find(std::string_view name) const;             // 0 when unknown
    ItemId ofBlock(BlockState s) const;                   // what picking a block gives

private:
    ItemRegistry();
    ItemId add(Item i);
    std::vector<Item> items_;
    std::vector<ItemId> byBlock_;
};

inline const Item& itemInfo(ItemId i) { return ItemRegistry::get().all()[i]; }
inline ItemId item(std::string_view name) { return ItemRegistry::get().find(name); }
inline ItemStack stackOf(std::string_view name, int count = 1) { return {item(name), uint8_t(count), 0}; }

// What a block gives when it is broken with this tool (nullptr: by hand, or not by a player at all).
std::vector<ItemStack> dropsOf(BlockState s, const Item* tool, uint32_t luck);
bool canHarvest(const Block& b, const Item* tool);
float breakSeconds(BlockState s, const Item* tool);

}  // namespace bc
