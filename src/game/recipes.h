// What can be crafted and smelted. The list itself is text, at the top of recipes.cpp.
#pragma once
#include <span>
#include <vector>

#include "game/inventory.h"

namespace bc {

using Ingredient = std::vector<ItemId>;   // any one of these

struct Recipe {
    ItemStack result;
    int width = 0, height = 0;            // 0 = the order does not matter
    std::vector<Ingredient> cells;        // row by row; an empty one stays free
    bool small() const { return width == 0 ? cells.size() <= 4 : width <= 2 && height <= 2; }   // needs no crafting table
};

class RecipeBook {
public:
    static const RecipeBook& get();
    const std::vector<Recipe>& all() const { return recipes_; }
    const Recipe* match(std::span<const ItemStack> grid, int width) const;         // nullptr when nothing comes of it
    ItemStack smelted(ItemId i) const;                                             // empty when it does not melt or cook
    // Can it be made from so many of each item? Then `take` gets what is used up.
    static bool affordable(const Recipe& r, const std::vector<int>& have, std::vector<ItemStack>* take = nullptr);

private:
    RecipeBook();
    std::vector<Recipe> recipes_;
    std::vector<ItemStack> smelting_;     // by item
};

}  // namespace bc
