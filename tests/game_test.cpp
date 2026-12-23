// Plays the game without a window: walking, digging, building, crafting, water, trees, saving.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <thread>

#include "game/recipes.h"
#include "game/session.h"
#include "planet.h"
#include "test.h"
#include "world/shapes.h"

using namespace bc;

namespace {

constexpr float kFrame = 1.f / 60.f;

struct Play {
    JobSystem jobs{2};
    Session s;
    explicit Play(WorldInfo info = {.name = "test", .seed = 7}) : s(std::move(info), testGenerator()->terrain().atlasPtr(), jobs) {
        while (!s.loaded()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    void run(float seconds, const Controls& c = {}) { for (float t = 0; t < seconds; t += kFrame) s.update(c, kFrame); }

    // An empty room of stone high above the land, so that no terrain is in the way.
    IVec3 room(int size, int height) {
        const IVec3 p = s.player.body.pos.floor();
        const IVec3 o{p.x - size / 2, 440, p.z - size / 2};
        for (int z = 0; z < size; ++z) for (int x = 0; x < size; ++x) for (int y = -2; y < height; ++y) s.world.setBlock(o + IVec3{x, y, z}, y < 0 ? B.rock[Granite] : B.air);
        s.player.place({o.x + size / 2 + 0.5, double(o.y), o.z + size / 2 + 0.5});
        s.creatures.all.clear();
        run(0.3f);
        return o;
    }
};

int count(const World& w, IVec3 from, IVec3 to, BlockState first) {
    int n = 0;
    for (int y = from.y; y <= to.y; ++y) for (int z = from.z; z <= to.z; ++z) for (int x = from.x; x <= to.x; ++x) n += blockOf(w.block({x, y, z})).first == first;
    return n;
}

}  // namespace

TEST(recipesNameRealItems) {
    const RecipeBook& book = RecipeBook::get();
    CHECK(book.all().size() > 280);
    int broken = 0;
    for (const Recipe& r : book.all()) {
        if (r.result.empty()) ++broken;
        for (const Ingredient& i : r.cells) for (const ItemId id : i) if (id == 0) ++broken;
        // every recipe can be laid out and is found again (or another with the same shape comes first, which would hide it)
        std::vector<ItemStack> grid(9);
        for (size_t k = 0; k < r.cells.size(); ++k) if (!r.cells[k].empty()) grid[r.width ? k / size_t(r.width) * 3 + k % size_t(r.width) : k] = {r.cells[k][0], 1, 0};
        const Recipe* found = book.match(grid, 3);
        if (found != &r) { std::printf("  hidden: %s by %s\n", itemInfo(r.result.item).name.c_str(), found ? itemInfo(found->result.item).name.c_str() : "nothing"); ++broken; }
    }
    CHECK(broken == 0);
    CHECK(book.smelted(item("iron_ore")).item == item("iron_ingot"));
    Inventory inv;
    inv.add(stackOf("oak_log", 2));
    const auto planks = std::find_if(book.all().begin(), book.all().end(), [](const Recipe& r) { return r.result.item == item("oak_planks"); });
    CHECK(planks != book.all().end() && RecipeBook::affordable(*planks, inv.counts()));
}

TEST(inventoryKeepsEverything) {
    Inventory inv;
    int left = 0;
    for (int k = 0; k < 40; ++k) { const ItemStack rest = inv.add(stackOf("cobblestone", 60)); left += rest.empty() ? 0 : rest.count; }
    CHECK(inv.count(item("cobblestone")) + left == 2400);
    CHECK(inv.count(item("cobblestone")) == 36 * 64);
    inv.remove(item("cobblestone"), 100);
    CHECK(inv.count(item("cobblestone")) == 36 * 64 - 100);
}

TEST(playerWalksJumpsAndFalls) {
    Play p;
    const IVec3 o = p.room(24, 8);
    Player& me = p.s.player;
    CHECK(me.body.grounded && std::fabs(me.body.pos.y - o.y) < 0.01);
    const DVec3 from = me.body.pos;
    me.yaw = 0;
    p.run(1.f, {.move = {0, 1}});
    CHECK(from.z - me.body.pos.z > 3.5 && from.z - me.body.pos.z < 4.6);
    float top = 0;
    for (int k = 0; k < 60; ++k) { p.s.update({.jump = k < 5}, kFrame); top = std::max(top, float(me.body.pos.y - o.y)); }
    CHECK(top > 1.15f && top < 1.45f);
    p.run(8.f, {.move = {0, 1}, .sneak = true});   // up to the edge of the platform
    p.run(8.f, {.move = {0, 1}, .sneak = true});
    CHECK(me.body.pos.y > o.y - 0.01);
    const float before = me.health;
    p.run(0.6f, {.move = {0, 1}});
    p.run(8.f);
    CHECK(me.body.pos.y < o.y - 40);
    CHECK(me.health < before);
}

TEST(diggingBuildingAndDrops) {
    Play p;
    const IVec3 o = p.room(16, 8);
    Player& me = p.s.player;
    me.inventory.slots[0] = stackOf("iron_pickaxe");
    me.inventory.slots[1] = stackOf("oak_planks", 5);
    me.yaw = 0;
    me.pitch = -0.7f;
    p.run(0.1f);
    CHECK(me.target.has_value());
    const IVec3 hole = me.target ? me.target->pos : IVec3{};
    p.run(1.3f, {.attack = true});
    CHECK(p.s.world.block(hole) != B.rock[Granite]);
    p.run(1.f);
    me.held = 1;
    p.run(0.1f);
    p.s.update({.use = true, .used = true}, kFrame);
    CHECK(me.inventory.count(item("oak_planks")) == 4);
    CHECK(me.inventory.count(item("cobblestone")) + int(p.s.drops.size()) >= 1);
    CHECK(count(p.s.world, o + IVec3{0, -2, 0}, o + IVec3{15, 7, 15}, B.wood[Oak].planks) == 1);
    CHECK(me.inventory.slots[0].wear > 0);
}

TEST(doorsAndBedsAreOneThing) {
    Play p;
    const IVec3 o = p.room(16, 8);
    World& w = p.s.world;
    const BlockState door = B.wood[Oak].door, bed = B.bed[0], tall = B.lilac;
    for (const bool other : {false, true}) {
        w.setBlock(o + IVec3{4, 0, 4}, door);
        w.setBlock(o + IVec3{4, 1, 4}, BlockState(door + 8));
        w.setBlock(o + IVec3{7, 0, 4}, BlockState(bed + 1));            // lies towards the east
        w.setBlock(o + IVec3{8, 0, 4}, BlockState(bed + 5));
        w.setBlock(o + IVec3{4, 0, 8}, tall);
        w.setBlock(o + IVec3{4, 1, 8}, BlockState(tall + 1));
        p.run(0.2f);
        CHECK(w.block(o + IVec3{4, 0, 4}) == door && w.block(o + IVec3{7, 0, 4}) == bed + 1 && w.block(o + IVec3{4, 0, 8}) == tall);
        p.s.drops.clear();
        p.s.rules.dig(o + IVec3{4, other, 4}, nullptr, true);
        p.s.rules.dig(o + IVec3{7 + int(other), 0, 4}, nullptr, true);
        p.s.rules.dig(o + IVec3{4, other, 8}, nullptr, true);
        p.run(0.3f);
        int things = 0;
        for (const Drop& d : p.s.drops) things += d.stack.count;
        CHECK(things == 3);
        for (const IVec3 q : {IVec3{4, 0, 4}, IVec3{4, 1, 4}, IVec3{7, 0, 4}, IVec3{8, 0, 4}, IVec3{4, 0, 8}, IVec3{4, 1, 8}}) CHECK(w.block(o + q) == 0);
    }
}

TEST(waterSpreadsAndDriesUp) {
    Play p;
    const IVec3 o = p.room(20, 5), mid = o + IVec3{10, 0, 4};
    p.s.world.setBlock(mid, B.water);
    p.run(4.f);
    const int wet = count(p.s.world, o, o + IVec3{19, 4, 19}, B.water);
    CHECK(wet > 60 && wet < 130);
    p.s.world.setBlock(mid, 0);
    p.run(8.f);
    CHECK(count(p.s.world, o, o + IVec3{19, 4, 19}, B.water) == 0);
    p.s.world.setBlock(mid, B.water);
    p.s.world.setBlock(mid + IVec3{3, 0, 0}, B.lava);
    p.run(3.f);
    CHECK(p.s.world.block(mid + IVec3{3, 0, 0}) == B.obsidian);
}

TEST(sandFallsAndTorchesNeedWalls) {
    Play p;
    const IVec3 o = p.room(16, 8), q = o + IVec3{4, 0, 4};
    p.s.world.setBlock(q + IVec3{0, 5, 0}, B.sand);
    p.s.world.setBlock(q + IVec3{3, 0, 0}, B.rock[Granite]);
    p.s.world.setBlock(q + IVec3{4, 0, 0}, BlockState(B.torch + 4));   // hangs on the wall to the west
    p.run(1.5f);
    CHECK(p.s.world.block(q) == B.sand);
    CHECK(p.s.world.block(q + IVec3{4, 0, 0}) == BlockState(B.torch + 4));
    p.s.world.setBlock(q + IVec3{3, 0, 0}, 0);
    p.run(0.3f);
    CHECK(p.s.world.block(q + IVec3{4, 0, 0}) == 0);
}

TEST(treesGrowAndComeDown) {
    Play p;
    const IVec3 o = p.room(28, 40), q = o + IVec3{6, 0, 6};
    for (int z = -2; z <= 2; ++z) for (int x = -2; x <= 2; ++x) p.s.world.setBlock(q + IVec3{x, -1, z}, B.dirt);
    p.s.world.setBlock(q, B.wood[Birch].sapling);
    for (int k = 0; k < 40 && blockOf(p.s.world.block(q)).first == B.wood[Birch].sapling; ++k) p.s.rules.fertilize(q);
    p.run(0.5f);
    const IVec3 to = o + IVec3{27, 39, 27};
    const int logs = count(p.s.world, o, to, B.wood[Birch].log), leaves = count(p.s.world, o, to, B.wood[Birch].leaves);
    CHECK(logs >= 4 && leaves > 20);
    p.s.rules.dig(q, nullptr, true);
    p.run(14.f);
    CHECK(count(p.s.world, o, to, B.wood[Birch].log) == 0);
    CHECK(count(p.s.world, o, to, B.wood[Birch].leaves) < leaves / 5);
}

TEST(creaturesLiveAndDie) {
    Play p;
    const IVec3 o = p.room(24, 8);
    Mob* sheep = p.s.creatures.spawn(Creature::Sheep, {o.x + 4.5, double(o.y), o.z + 4.5}, true);
    const uint32_t id = sheep->id;
    p.run(20.f);
    CHECK(p.s.creatures.find(id) != nullptr);
    CHECK(p.s.creatures.find(id) && p.s.creatures.find(id)->walked > 1.f);
    for (int k = 0; k < 6; ++k) { p.s.creatures.strike(p.s, id, 5, {1, 0, 0}, true); p.run(0.6f); }
    p.run(1.5f);
    CHECK(p.s.creatures.find(id) == nullptr);
    // monsters come close and bite
    p.s.time = 0;
    p.s.creatures.spawn(Creature::Ghoul, {o.x + 5.5, double(o.y), o.z + 12.5}, true);
    const float before = p.s.player.health;
    p.run(7.f);
    CHECK(p.s.player.health < before);
}

TEST(furnacesSmelt) {
    Play p;
    const IVec3 o = p.room(12, 5), q = o + IVec3{3, 0, 3};
    p.s.world.setBlock(q, B.furnace);
    Container& box = *p.s.world.container(q, 3);
    box.slots[0] = stackOf("raw_iron", 3);
    box.slots[1] = stackOf("coal", 1);
    p.run(12.f);
    CHECK(blockOf(p.s.world.block(q)).first == B.furnaceLit);
    CHECK(box.slots[2].item == item("iron_ingot") && box.slots[2].count == 1);
}

TEST(worldComesBackFromDisk) {
    const auto folder = std::filesystem::temp_directory_path() / "blockcraft-test-save";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    const WorldInfo info{.name = "Kept", .folder = folder, .seed = 7, .mode = GameMode::Survival};
    writeWorld(info, {});
    IVec3 mark;
    {
        Play p(info);
        const IVec3 o = p.room(12, 5);
        mark = o + IVec3{2, 0, 2};
        p.s.world.setBlock(mark, B.chest);
        p.s.world.container(mark, 27)->slots[5] = stackOf("diamond", 7);
        p.s.world.markModified(mark);
        p.s.player.inventory.add(stackOf("bread", 3));
        p.s.creatures.spawn(Creature::Cow, {o.x + 6.5, double(o.y), o.z + 3.5}, true);
        p.s.time = 0.77;
    }
    {
        Play p(info);
        CHECK(p.s.info.seed == 7);
        CHECK(p.s.world.block(mark) == B.chest);
        CHECK(p.s.world.container(mark, 27)->slots[5].item == item("diamond") && p.s.world.container(mark, 27)->slots[5].count == 7);
        CHECK(p.s.player.inventory.count(item("bread")) == 3);
        CHECK(p.s.creatures.all.size() >= 1 && p.s.creatures.all[0].kind == Creature::Cow);
        CHECK(std::fabs(p.s.time - 0.77) < 0.01);
        CHECK(std::fabs(p.s.player.body.pos.y - 440) < 0.1);
    }
    std::error_code left;   // Windows refuses to delete what is still open, so this also checks that a closed world lets go of its files
    std::filesystem::remove_all(folder, left);
    CHECK(!left);
}
