#include "game/recipes.h"

#include <algorithm>
#include <map>
#include <sstream>

#include "core/log.h"

namespace bc {
namespace {

// result*count : rows from top to bottom, "." is a free cell : what the letters stand for
// result*count + ingredients in any order
// #name is a group. {wood}, {colour} with its {dye}, {rock}, {crystal}, {tool} and {armour} with their {metal} repeat a line.
constexpr const char* kCrafting = R"(
{wood}_planks*4 + {wood}_log
{wood}_planks*4 + stripped_{wood}_log
oak_planks*4 + driftwood_log
{wood}_slab*6 : PPP : P={wood}_planks
{wood}_stairs*4 : P../PP./PPP : P={wood}_planks
{wood}_fence*3 : PSP/PSP : P={wood}_planks S=stick
{wood}_door*3 : PP/PP/PP : P={wood}_planks
{wood}_trapdoor*2 : PPP/PPP : P={wood}_planks
stick*4 : P/P : P=#planks
crafting_table : PP/PP : P=#planks
chest : PPP/P.P/PPP : P=#planks
furnace : SSS/S.S/SSS : S=#stone
torch*4 : C/S : C=#coal S=stick
lantern : I/T : I=iron_ingot T=torch
crystal_lamp*2 : CGC/GTG/CGC : C=#shard G=glass T=torch
jack_o_lantern : P/T : P=pumpkin T=torch
ladder*3 : S.S/SSS/S.S : S=stick
{colour}_bed : WWW/PPP : W={colour}_wool P=#planks
paper*3 : RRR : R=reeds
book + paper paper paper leather
bookshelf : PPP/BBB/PPP : P=#planks B=book
bowl*4 : P.P/.P. : P=#planks
{tool}_pickaxe : MMM/.S./.S. : M={metal} S=stick
{tool}_axe : MM/MS/.S : M={metal} S=stick
{tool}_shovel : M/S/S : M={metal} S=stick
{tool}_hoe : MM/.S/.S : M={metal} S=stick
{tool}_sword : M/M/S : M={metal} S=stick
{armour}_helmet : MMM/M.M : M={metal}
{armour}_chestplate : M.M/MMM/MMM : M={metal}
{armour}_leggings : MMM/M.M/M.M : M={metal}
{armour}_boots : M.M/M.M : M={metal}
shears : .I/I. : I=iron_ingot
flint_and_steel + iron_ingot flint
bow : .ST/S.T/.ST : S=stick T=string
arrow*4 : F/S/E : F=flint S=stick E=feather
bucket : I.I/.I. : I=iron_ingot
compass : .I./IRI/.I. : I=iron_ingot R=ruby
tnt : GSG/SGS/GSG : G=gunpowder S=#sand
gunpowder*3 + sulfur #coal bone_meal
bread : WWW : W=wheat_sheaf
golden_apple : GGG/GAG/GGG : G=gold_ingot A=apple
mushroom_stew + red_mushroom brown_mushroom bowl
hay_bale : WWW/WWW/WWW : W=wheat_sheaf
wheat_sheaf*9 + hay_bale
thatch*4 : RR/RR : R=#straw
bone_meal*3 + bone
string*4 + #wool
{colour}_wool + #wool {dye}
white_wool : SS/SS : S=string
{colour}_carpet*3 : WW : W={colour}_wool
{colour}_terracotta*8 : TTT/TDT/TTT : T=terracotta D={dye}
{colour}_concrete*8 : SDS/G.G/SGS : S=#sand G=gravel D={dye}
{colour}_stained_glass*8 : GGG/GDG/GGG : G=glass D={dye}
stone_bricks*4 : SS/SS : S=stone
{rock}_bricks*4 : SS/SS : S=polished_{rock}
polished_{rock}*4 : SS/SS : S={rock}
mossy_cobblestone + cobblestone #moss
mossy_stone_bricks + stone_bricks #moss
chiseled_stone_bricks : S/S : S=stone_brick_slab
chiseled_sandstone : S/S : S=sandstone_slab
cut_sandstone*2 : S/S : S=polished_sandstone
marble_pillar*2 : S/S : S=polished_marble
bricks : BB/BB : B=brick
mud_bricks*4 : MM/MM : M=mud
stone_slab*6 : SSS : S=smooth_stone
cobblestone_slab*6 : SSS : S=cobblestone
stone_brick_slab*6 : SSS : S=stone_bricks
sandstone_slab*6 : SSS : S=sandstone
red_sandstone_slab*6 : SSS : S=red_sandstone
brick_slab*6 : SSS : S=bricks
marble_slab*6 : SSS : S=polished_marble
slate_slab*6 : SSS : S=slate_bricks
stone_stairs*4 : S../SS./SSS : S=smooth_stone
cobblestone_stairs*4 : S../SS./SSS : S=cobblestone
stone_brick_stairs*4 : S../SS./SSS : S=stone_bricks
sandstone_stairs*4 : S../SS./SSS : S=sandstone
red_sandstone_stairs*4 : S../SS./SSS : S=red_sandstone
brick_stairs*4 : S../SS./SSS : S=bricks
marble_stairs*4 : S../SS./SSS : S=polished_marble
slate_stairs*4 : S../SS./SSS : S=slate_bricks
cobblestone_wall*6 : SSS/SSS : S=cobblestone
mossy_cobblestone_wall*6 : SSS/SSS : S=mossy_cobblestone
stone_brick_wall*6 : SSS/SSS : S=stone_bricks
sandstone_wall*6 : SSS/SSS : S=sandstone
brick_wall*6 : SSS/SSS : S=bricks
slate_wall*6 : SSS/SSS : S=slate_bricks
iron_bars*16 : III/III : I=iron_ingot
copper_block : III/III/III : I=copper_ingot
iron_block : III/III/III : I=iron_ingot
gold_block : III/III/III : I=gold_ingot
diamond_block : III/III/III : I=diamond
copper_ingot*9 + copper_block
iron_ingot*9 + iron_block
gold_ingot*9 + gold_block
diamond*9 + diamond_block
{crystal}_block : SS/SS : S={crystal}_shard
clay : CC/CC : C=clay_ball
snow_block : SS/SS : S=snowball
snow*6 : SSS : S=snow_block
packed_ice : III/III/III : I=ice
blue_ice : III/III/III : I=packed_ice
moss_carpet*3 : MM : M=moss_block
coarse_dirt*4 : DG/GD : D=dirt G=gravel
)";

constexpr const char* kSmelting = R"(
raw_copper copper_ingot
raw_iron iron_ingot
raw_gold gold_ingot
copper_ore copper_ingot
iron_ore iron_ingot
gold_ore gold_ingot
sand glass
red_sand glass
black_sand glass
cobblestone stone
stone smooth_stone
stone_bricks cracked_stone_bricks
clay_ball brick
clay terracotta
{colour}_terracotta {colour}_glazed_terracotta
{wood}_log charcoal
stripped_{wood}_log charcoal
driftwood_log charcoal
raw_beef steak
raw_pork cooked_pork
raw_mutton cooked_mutton
raw_chicken cooked_chicken
raw_venison cooked_venison
raw_hare cooked_hare
raw_trout cooked_trout
potato baked_potato
)";

const std::map<std::string, std::vector<std::string>>& groups() {
    static const auto g = [] {
        std::map<std::string, std::vector<std::string>> m;
        for (const char* w : kWoodNames) m["planks"].push_back(std::string(w) + "_planks");
        for (const char* c : kColourNames) m["wool"].push_back(std::string(c) + "_wool");
        for (const char* c : kCrystalNames) m["shard"].push_back(std::string(c) + "_shard");
        for (const char* r : kRockNames) m["stone"].push_back(r);
        m["stone"].insert(m["stone"].begin(), "cobblestone");
        m["coal"] = {"coal", "charcoal"};
        m["sand"] = {"sand", "red_sand", "black_sand"};
        m["straw"] = {"reeds", "dry_grass", "wheat_sheaf", "bamboo"};
        m["moss"] = {"moss_block", "vine"};
        return m;
    }();
    return g;
}

// One line for each kind the placeholders in it stand for.
std::vector<std::string> expanded(const std::string& line) {
    using Row = std::vector<std::pair<std::string, std::string>>;
    static const std::vector<std::vector<Row>> tables = [] {
        std::vector<std::vector<Row>> t(6);
        for (const char* w : kWoodNames) t[0].push_back({{"{wood}", w}});
        static constexpr const char* dyes[kColours] = {"bone_meal", "daisy", "flint", "#coal", "brown_mushroom", "poppy", "orange_tulip", "dandelion", "fern", "cactus", "gentian", "blue_orchid", "cornflower", "lavender", "allium", "pink_tulip"};
        for (int i = 0; i < kColours; ++i) t[1].push_back({{"{colour}", kColourNames[i]}, {"{dye}", dyes[i]}});
        for (int i = 1; i < kRocks; ++i) t[2].push_back({{"{rock}", kRockNames[i]}});
        for (const char* c : kCrystalNames) t[3].push_back({{"{crystal}", c}});
        t[4] = {{{"{tool}", "wooden"}, {"{metal}", "#planks"}}, {{"{tool}", "stone"}, {"{metal}", "#stone"}}, {{"{tool}", "copper"}, {"{metal}", "copper_ingot"}},
                {{"{tool}", "golden"}, {"{metal}", "gold_ingot"}}, {{"{tool}", "iron"}, {"{metal}", "iron_ingot"}}, {{"{tool}", "diamond"}, {"{metal}", "diamond"}}};
        t[5] = {{{"{armour}", "leather"}, {"{metal}", "leather"}}, {{"{armour}", "copper"}, {"{metal}", "copper_ingot"}}, {{"{armour}", "golden"}, {"{metal}", "gold_ingot"}},
                {{"{armour}", "iron"}, {"{metal}", "iron_ingot"}}, {{"{armour}", "diamond"}, {"{metal}", "diamond"}}};
        return t;
    }();
    for (const auto& table : tables) {
        if (line.find(table[0][0].first) == std::string::npos) continue;
        std::vector<std::string> out;
        for (const Row& row : table) {
            std::string s = line;
            for (const auto& [from, to] : row)
                for (size_t at; (at = s.find(from)) != std::string::npos;) s.replace(at, from.size(), to);
            out.push_back(std::move(s));
        }
        return out;
    }
    return {line};
}

ItemId known(const std::string& name) {
    const ItemId i = item(name);
    if (!i) logf("Recipe with an unknown item: %s", name.c_str());
    return i;
}
Ingredient ingredient(const std::string& name) {
    if (name[0] != '#') return {known(name)};
    Ingredient out;
    for (const std::string& n : groups().at(name.substr(1))) out.push_back(known(n));
    return out;
}
ItemStack result(const std::string& text) {
    const size_t star = text.find('*');
    return {known(text.substr(0, star)), uint8_t(star == std::string::npos ? 1 : std::stoi(text.substr(star + 1))), 0};
}
bool accepts(const Ingredient& i, const ItemStack& s) { return i.empty() ? s.empty() : !s.empty() && std::find(i.begin(), i.end(), s.item) != i.end(); }

}  // namespace

RecipeBook::RecipeBook() : smelting_(ItemRegistry::get().all().size()) {
    std::string line;
    for (std::istringstream lines(kCrafting); std::getline(lines, line);) {
        if (line.empty()) continue;
        for (const std::string& text : expanded(line)) {
            std::istringstream in(text);
            std::string word, kind;
            Recipe r;
            in >> word >> kind;
            r.result = result(word);
            if (kind == "+") {
                while (in >> word) r.cells.push_back(ingredient(word));
            } else {
                std::string rows, colon;
                in >> rows >> colon;
                std::map<char, Ingredient> letters;
                while (in >> word) letters[word[0]] = ingredient(word.substr(2));
                r.height = int(std::count(rows.begin(), rows.end(), '/')) + 1;
                r.width = int((rows.size() + 1) / size_t(r.height)) - 1;
                for (const char c : rows) if (c != '/') r.cells.push_back(c == '.' ? Ingredient{} : letters.at(c));
            }
            recipes_.push_back(std::move(r));
        }
    }
    for (std::istringstream lines(kSmelting); std::getline(lines, line);) {
        if (line.empty()) continue;
        for (const std::string& text : expanded(line)) {
            const size_t space = text.find(' ');
            smelting_[known(text.substr(0, space))] = result(text.substr(space + 1));
        }
    }
}

const RecipeBook& RecipeBook::get() {
    static const RecipeBook book;
    return book;
}

ItemStack RecipeBook::smelted(ItemId i) const { return smelting_[i]; }

const Recipe* RecipeBook::match(std::span<const ItemStack> grid, int width) const {
    const int height = int(grid.size()) / width;
    int x0 = width, y0 = height, x1 = -1, y1 = -1, filled = 0;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            if (!grid[size_t(y * width + x)].empty()) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); ++filled; }
    if (!filled) return nullptr;
    const int w = x1 - x0 + 1, h = y1 - y0 + 1;
    for (const Recipe& r : recipes_) {
        if (r.width == 0) {
            if (int(r.cells.size()) != filled) continue;
            std::vector<char> used(r.cells.size(), 0);
            bool good = true;
            for (const ItemStack& s : grid) {
                if (s.empty()) continue;
                size_t k = 0;
                while (k < r.cells.size() && (used[k] || !accepts(r.cells[k], s))) ++k;
                if (k == r.cells.size()) { good = false; break; }
                used[k] = 1;
            }
            if (good) return &r;
            continue;
        }
        if (r.width != w || r.height != h) continue;
        for (const bool mirrored : {false, true}) {
            bool good = true;
            for (int y = 0; y < h && good; ++y)
                for (int x = 0; x < w && good; ++x)
                    good = accepts(r.cells[size_t(y * w + (mirrored ? w - 1 - x : x))], grid[size_t((y0 + y) * width + x0 + x)]);
            if (good) return &r;
        }
    }
    return nullptr;
}

bool RecipeBook::affordable(const Recipe& r, const std::vector<int>& have, std::vector<ItemStack>* take) {
    std::vector<ItemStack> need;   // what is set aside so far
    for (const Ingredient& i : r.cells) {
        if (i.empty()) continue;
        bool found = false;
        for (const ItemId id : i) {
            const auto it = std::find_if(need.begin(), need.end(), [&](const ItemStack& s) { return s.item == id; });
            const int reserved = it == need.end() ? 0 : it->count;
            if (have[id] <= reserved) continue;
            if (it == need.end()) need.push_back({id, 1, 0});
            else ++it->count;
            found = true;
            break;
        }
        if (!found) return false;
    }
    if (take) *take = std::move(need);
    return true;
}

}  // namespace bc
