#include "ui/hud.h"

#include <cmath>

#include "game/session.h"

namespace bc {

void drawStack(Painter& p, Rect r, const ItemStack& s) {
    if (s.empty()) return;
    p.item(r, s.item);
    const Item& i = itemInfo(s.item);
    if (s.count > 1) p.text({r.x + r.w - 1, r.y + r.h - r.h * 0.44f}, std::to_string(s.count), r.h * 0.40f, 0xFFFFFFFF, Align::Right, true);
    if (i.durability > 0 && s.wear > 0) {
        const float left = std::max(0.f, 1.f - float(s.wear) / float(i.durability));
        const Rect bar{r.x + r.w * 0.12f, r.y + r.h * 0.90f, r.w * 0.76f, std::max(2.f, r.h * 0.06f)};
        const Rgba c = uint32_t(255.f * std::min(1.f, 2.f - 2.f * left)) << 24 | uint32_t(220.f * std::min(1.f, 2.f * left)) << 16 | 0x30FFu;
        p.box(bar, 0x000000B0, 1);
        p.box({bar.x, bar.y, bar.w * left, bar.h}, c, 1);
    }
}

void Hud::draw(Painter& p, const Session& s, float dt, bool crosshair, const std::vector<std::string>* details) {
    const Player& me = s.player;
    const float W = p.width(), H = p.height();
    const Textures& t = p.textures();
    beat_ += dt;

    if (crosshair) {
        const float x = std::round(W * 0.5f), y = std::round(H * 0.5f);
        p.box({x - 9, y - 1.5f, 18, 3}, 0x00000070, 1);
        p.box({x - 1.5f, y - 9, 3, 18}, 0x00000070, 1);
        p.box({x - 8, y - 0.75f, 16, 1.5f}, 0xFFFFFFE6);
        p.box({x - 0.75f, y - 8, 1.5f, 16}, 0xFFFFFFE6);
        if (me.pull > 0) { p.box({x - 20, y + 16, 40, 4}, 0x00000090, 2); p.box({x - 20, y + 16, 40 * std::min(1.f, me.pull), 4}, theme::accent, 2); }
    }

    // --- hotbar
    constexpr float size = 44, gap = 2;
    const float left = W * 0.5f - (9 * size + 8 * gap) * 0.5f, top = H - size - 10;
    p.box({left - 5, top - 5, 9 * size + 8 * gap + 10, size + 10}, 0x000000FF);
    p.box({left - 3, top - 3, 9 * size + 8 * gap + 6, size + 6}, 0x3A3C42E0);
    p.bevel({left - 3, top - 3, 9 * size + 8 * gap + 6, size + 6}, theme::light, 0x222428FF);
    for (int i = 0; i < Inventory::kHotbar; ++i) {
        const Rect r{left + float(i) * (size + gap), top, size, size};
        p.hollow(r, 0x1F2125D0);
        drawStack(p, r.inset(5), me.inventory.slots[size_t(i)]);
    }
    const Rect on{left + float(me.held) * (size + gap), top, size, size};
    p.frame({on.x - 5, on.y - 5, size + 10, size + 10}, 0x000000FF, 5);
    p.frame({on.x - 4, on.y - 4, size + 8, size + 8}, 0xF2F2F2FF, 3);

    // --- body
    if (!me.creative()) {
        constexpr float n = 19;
        const float y = top - 32;
        static const int heart[3] = {t.layer("items/heart_empty"), t.layer("items/heart_half"), t.layer("items/heart_full")}, food[3] = {t.layer("items/food_empty"), t.layer("items/food_half"), t.layer("items/food_full")},
                         armour[3] = {t.layer("items/armor_empty"), t.layer("items/armor_half"), t.layer("items/armor_full")}, bubble = t.layer("items/bubble");
        auto row = [&](const int* pictures, float value, float x, float dir, float line, bool shake) {
            for (int i = 0; i < 10; ++i) {
                const float v = std::ceil(value) - float(i) * 2.f;
                const float hop = shake ? std::sin(beat_ * 14.f + float(i) * 1.7f) * 1.2f : 0.f;
                p.picture({x + dir * float(i) * (n + 1) - (dir < 0 ? n : 0), line + hop, n, n}, pictures[v >= 2 ? 2 : v >= 1 ? 1 : 0]);
            }
        };
        const float right = left + 9 * size + 8 * gap;
        row(heart, me.health, left, 1, y, me.health <= 4);
        row(food, me.hunger, right, -1, y, me.hunger <= 4);
        if (me.inventory.armour() > 0) row(armour, float(std::min(20, me.inventory.armour())), left, 1, y - 22, false);
        if (me.air < 11.9f) for (int i = 0; i < 10; ++i) if (me.air > float(i) * 1.2f) p.picture({right - float(i + 1) * (n + 1), y - 22, n, n}, bubble);
    }

    // --- name of what is in the hand, messages
    if (me.hand().item != shownItem_ || me.held != shownSlot_) { shownItem_ = me.hand().item; shownSlot_ = me.held; nameLeft_ = 2.2f; }
    nameLeft_ = std::max(0.f, nameLeft_ - dt);
    float line = top - (me.creative() ? 34.f : me.inventory.armour() > 0 || me.air < 11.9f ? 82.f : 60.f);
    if (nameLeft_ > 0 && shownItem_) p.text({W * 0.5f, line}, itemInfo(shownItem_).label, 18, faded(0xFFFFFFFF, nameLeft_ * 2.f), Align::Centre, true);
    line -= 28;
    hintLeft_ = std::max(0.f, hintLeft_ - dt);
    const std::string& message = s.messageLeft > 0 ? s.message : hint_;
    const float shown = s.messageLeft > 0 ? s.messageLeft : hintLeft_;
    if (shown > 0 && !message.empty()) {
        const float w = p.measure(message, 17) + 28;
        p.box({W * 0.5f - w * 0.5f, line - 5, w, 30}, faded(0x0E1217C8, shown * 2.f), 6);
        p.text({W * 0.5f, line}, message, 17, faded(theme::text, shown * 2.f), Align::Centre);
    }

    if (me.pain > 0) p.gradient({0, 0, W, H}, faded(0xB0100C00 | 0x66, me.pain), faded(0xB0100C00 | 0x66, me.pain));
    if (s.asleep > 0) p.box({0, 0, W, H}, faded(0x05070CFF, std::min(1.f, s.asleep * 1.6f)));

    if (details) {
        float w = 0;
        for (const std::string& l : *details) w = std::max(w, p.measure(l, 14));
        p.box({6, 6, w + 20, 18.f * float(details->size()) + 12}, 0x0B0E12B8, 5);
        for (size_t i = 0; i < details->size(); ++i) p.text({16, 11 + 18.f * float(i)}, (*details)[i], 14, theme::text);
    }
}

}  // namespace bc
