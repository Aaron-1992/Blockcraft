#pragma once
#include <array>
#include <span>
#include <vector>

#include "world/item.h"

namespace bc {

// Puts as much of a stack as fits into the slots, first where the same thing already lies.
void merge(ItemStack& from, std::span<ItemStack> into);

class Inventory {
public:
    static constexpr int kHotbar = 9, kCarried = 36, kSlots = 40;   // 0-8 hotbar, 9-35 bag, 36-39 helmet to boots
    std::array<ItemStack, kSlots> slots{};

    std::span<ItemStack> carried() { return {slots.data(), size_t(kCarried)}; }
    ItemStack add(ItemStack s) { merge(s, carried()); return s; }   // returns what did not fit
    int count(ItemId i) const;
    std::vector<int> counts() const;                                 // of every item, by id
    void remove(ItemId i, int n);
    int armour() const;
};

}  // namespace bc
