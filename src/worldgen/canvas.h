#pragma once
#include "world/block.h"
#include "world/constants.h"

namespace bc {

// The chunk being made, addressed in world coordinates. Writes outside are dropped, so whatever overlaps a border is
// simply built once by each chunk it touches.
class Canvas {
public:
    Canvas(BlockState* raw, int x0, int z0) : v_(raw), x0_(x0), z0_(z0) {}

    static constexpr size_t index(int x, int y, int z) { return size_t(y) << 10 | size_t(z) << 5 | size_t(x); }   // local x, z
    bool inside(int x, int y, int z) const { return unsigned(x - x0_) < unsigned(kChunk) && unsigned(z - z0_) < unsigned(kChunk) && unsigned(y) < unsigned(kHeight); }
    BlockState get(int x, int y, int z) const { return inside(x, y, z) ? v_[index(x - x0_, y, z - z0_)] : BlockState(0); }
    void set(int x, int y, int z, BlockState s) { if (inside(x, y, z)) v_[index(x - x0_, y, z - z0_)] = s; }
    // Leaves and the like: only into air, grass, snow
    void soft(int x, int y, int z, BlockState s) {
        if (!inside(x, y, z)) return;
        BlockState& at = v_[index(x - x0_, y, z - z0_)];
        if (at == 0 || (hasFlag(at, kReplaceable) && !hasFlag(at, kWater | kLava))) at = s;
    }
    // Trunks: also through leaves and water plants
    void wood(int x, int y, int z, BlockState s) {
        if (!inside(x, y, z)) return;
        BlockState& at = v_[index(x - x0_, y, z - z0_)];
        if (at == 0 || hasFlag(at, kReplaceable | kLeaves | kPlant)) at = s;
    }
    BlockState* raw() { return v_; }

private:
    BlockState* v_;
    int x0_, z0_;
};

}  // namespace bc
