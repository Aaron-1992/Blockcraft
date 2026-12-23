#include "game/inventory.h"

#include <algorithm>

namespace bc {

void merge(ItemStack& from, std::span<ItemStack> into) {
    if (from.empty()) return;
    const int most = itemInfo(from.item).stack;
    for (const bool started : {true, false})
        for (ItemStack& s : into) {
            if (from.empty()) return;
            if (started ? !(!s.empty() && s.same(from) && s.count < most) : !s.empty()) continue;
            const int n = std::min<int>(from.count, most - (s.empty() ? 0 : s.count));
            s = {from.item, uint8_t((s.empty() ? 0 : s.count) + n), from.wear};
            from.count = uint8_t(from.count - n);
        }
    if (from.count == 0) from = {};
}

int Inventory::count(ItemId i) const {
    int n = 0;
    for (int k = 0; k < kCarried; ++k) if (slots[size_t(k)].item == i) n += slots[size_t(k)].count;
    return n;
}

std::vector<int> Inventory::counts() const {
    std::vector<int> n(ItemRegistry::get().all().size(), 0);
    for (int k = 0; k < kCarried; ++k) if (const ItemStack& s = slots[size_t(k)]; !s.empty()) n[s.item] += s.count;
    return n;
}

void Inventory::remove(ItemId i, int n) {
    for (int k = kCarried - 1; k >= 0 && n > 0; --k) {
        ItemStack& s = slots[size_t(k)];
        if (s.item != i) continue;
        const int take = std::min<int>(n, s.count);
        s.count = uint8_t(s.count - take);
        n -= take;
        if (s.count == 0) s = {};
    }
}

int Inventory::armour() const {
    int a = 0;
    for (int k = kCarried; k < kSlots; ++k) if (!slots[size_t(k)].empty()) a += itemInfo(slots[size_t(k)].item).armor;
    return a;
}

}  // namespace bc
