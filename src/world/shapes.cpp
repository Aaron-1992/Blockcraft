#include "world/shapes.h"

namespace bc {
namespace {

// Quarter turns clockwise seen from above; boxes are written down for "facing north" (-Z).
Box turned(Box b, int turns) {
    for (; turns > 0; --turns) b = {uint8_t(16 - b.z1), b.y0, b.x0, uint8_t(16 - b.z0), b.y1, b.x1};
    return b;
}
constexpr Box kFull{0, 0, 0, 16, 16, 16};

}  // namespace

bool connectsTo(BlockState self, BlockState other) {
    const StateInfo &a = info(self), &b = info(other);
    if (a.block == b.block || (a.shape == b.shape && a.shape != Shape::Pane)) return true;
    if (a.shape == Shape::Pane && (b.shape == Shape::Pane || (b.flags & kGlassy))) return true;
    return (b.flags & kOpaque) != 0;
}

BoxList modelBoxes(BlockState s, int con) {
    BoxList l;
    const StateInfo& i = info(s);
    const int m = i.meta;
    switch (i.shape) {
        case Shape::Slab: l.add(m == 0 ? Box{0, 0, 0, 16, 8, 16} : m == 1 ? Box{0, 8, 0, 16, 16, 16} : kFull); break;
        case Shape::Stairs: {
            const bool top = m & 4;
            l.add(top ? Box{0, 8, 0, 16, 16, 16} : Box{0, 0, 0, 16, 8, 16});
            l.add(turned(top ? Box{0, 0, 0, 16, 8, 8} : Box{0, 8, 0, 16, 16, 8}, m & 3));   // climbs in the facing direction
            break;
        }
        case Shape::Fence:
            l.add({6, 0, 6, 10, 16, 10});
            for (int d = 0; d < 4; ++d)
                if (con >> d & 1) { l.add(turned({7, 12, 0, 9, 15, 6}, d)); }
            for (int d = 0; d < 2; ++d)   // lower rails, joined across the post to stay within the list
                if (con >> d & 5) { const bool a = con >> d & 1, b = con >> d & 4; l.add(turned({7, 5, uint8_t(a ? 0 : 6), 9, 8, uint8_t(b ? 16 : 10)}, d)); }
            break;
        case Shape::Wall:
            if (con != 5 && con != 10) l.add({4, 0, 4, 12, 16, 12});
            for (int d = 0; d < 4; ++d) if (con >> d & 1) l.add(turned({5, 0, 0, 11, 14, uint8_t(con == 5 || con == 10 ? 8 : 4)}, d));
            break;
        case Shape::Pane:
            if (con == 0) con = 15;
            l.add({7, 0, 7, 9, 16, 9});
            for (int d = 0; d < 4; ++d) if (con >> d & 1) l.add(turned({7, 0, 0, 9, 16, 7}, d));
            break;
        case Shape::Door:
            // Closed it fills the doorway; open it has swung on its hinge (the west post) flat against the wall beside it,
            // so the painted face stays upright and the handle stays at the free edge.
            l.add(m & 4 ? turned({0, 0, 0, 3, 16, 16}, m & 3) : turned({0, 0, 13, 16, 16, 16}, m & 3));
            break;
        case Shape::Trapdoor:
            if (m & 4) l.add(turned({0, 0, 13, 16, 16, 16}, m & 3));
            else l.add(m & 8 ? Box{0, 13, 0, 16, 16, 16} : Box{0, 0, 0, 16, 3, 16});
            break;
        case Shape::Torch:
            if (m == 0) l.add({7, 0, 7, 9, 10, 9});
            else l.add(turned({7, 3, 11, 9, 13, 13}, (m - 1 + 2) & 3));
            break;
        case Shape::Layer: l.add({0, 0, 0, 16, uint8_t((m + 1) * 2), 16}); break;
        case Shape::Carpet: l.add({0, 0, 0, 16, 1, 16}); break;
        case Shape::Cactus: l.add({1, 0, 1, 15, 16, 15}); break;
        case Shape::Path: l.add({0, 0, 0, 16, 15, 16}); break;
        case Shape::Lantern: {
            const uint8_t y = m ? 1 : 0;
            l.add({5, y, 5, 11, uint8_t(y + 7), 11});
            l.add({6, uint8_t(y + 7), 6, 10, uint8_t(y + 9), 10});
            if (m) l.add({7, 10, 7, 9, 16, 9});
            break;
        }
        case Shape::Chest: l.add({1, 0, 1, 15, 14, 15}); break;
        case Shape::Bed:
            l.add({0, 3, 0, 16, 9, 16});
            l.add(turned({0, 0, uint8_t(m & 4 ? 0 : 13), 3, 3, uint8_t(m & 4 ? 3 : 16)}, m & 3));
            l.add(turned({13, 0, uint8_t(m & 4 ? 0 : 13), 16, 3, uint8_t(m & 4 ? 3 : 16)}, m & 3));
            break;
        case Shape::Spike: {   // drawn as stacked prisms, thinner towards the tip
            static constexpr uint8_t inset[4] = {6, 5, 4, 3};
            const int t = m & 3;
            const uint8_t a = inset[t], b = t == 0 ? 7 : uint8_t(a + 1);
            if (m & 4) { l.add({a, 0, a, uint8_t(16 - a), 8, uint8_t(16 - a)}); l.add({b, 8, b, uint8_t(16 - b), uint8_t(t == 0 ? 14 : 16), uint8_t(16 - b)}); }
            else { l.add({a, 8, a, uint8_t(16 - a), 16, uint8_t(16 - a)}); l.add({b, uint8_t(t == 0 ? 2 : 0), b, uint8_t(16 - b), 8, uint8_t(16 - b)}); }
            break;
        }
        default: break;
    }
    return l;
}

BoxList collisionBoxes(BlockState s, int con) {
    BoxList l;
    const StateInfo& i = info(s);
    if (!(i.flags & kSolid)) {
        if (i.shape == Shape::Layer && i.meta > 0) l.add({0, 0, 0, 16, uint8_t(i.meta * 2), 16});   // you sink into the last layer
        if (i.shape == Shape::LilyPad) l.add({1, 0, 1, 15, 1, 15});
        return l;
    }
    switch (i.shape) {
        case Shape::Cube: case Shape::Leaves: l.add(kFull); return l;
        case Shape::Ladder: l.add(turned({0, 0, 14, 16, 16, 16}, i.meta & 3)); return l;
        case Shape::Lantern: l.add({5, 0, 5, 11, 9, 11}); return l;
        case Shape::Spike: l.add({4, 0, 4, 12, 16, 12}); return l;
        case Shape::Bed: l.add({0, 0, 0, 16, 9, 16}); return l;
        default: return modelBoxes(s, con);
    }
}

BoxList outlineBoxes(BlockState s, int con) {
    BoxList l;
    const StateInfo& i = info(s);
    switch (i.shape) {
        case Shape::Air: case Shape::Liquid: break;
        case Shape::Cube: case Shape::Leaves: l.add(kFull); break;
        case Shape::Cross: case Shape::TallCross: case Shape::SeaPlant: case Shape::Fan: l.add({3, 0, 3, 13, 13, 13}); break;
        case Shape::Crop: l.add({0, 0, 0, 16, uint8_t(4 + i.meta * 3 / 2), 16}); break;
        case Shape::Vine: case Shape::Ladder: l.add(turned({0, 0, 14, 16, 16, 16}, i.meta & 3)); break;
        case Shape::Cluster: l.add({3, 3, 3, 13, 13, 13}); break;
        case Shape::LilyPad: l.add({1, 0, 1, 15, 1, 15}); break;
        default: return modelBoxes(s, con);
    }
    return l;
}

}  // namespace bc
