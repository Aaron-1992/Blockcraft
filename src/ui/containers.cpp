#include "ui/containers.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cctype>

#include "game/session.h"
#include "ui/hud.h"

namespace bc {
namespace {

constexpr float kSlot = 44, kStep = 46;

std::string lower(std::string s) { for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c))); return s; }

std::vector<std::string> describe(ItemId id, const ItemStack* stack) {
    const Item& i = itemInfo(id);
    std::vector<std::string> out{i.label};
    if (i.kind == ItemKind::Tool || i.kind == ItemKind::Bow) {
        if (i.damage > 1) out.push_back("Damage " + std::to_string(int(i.damage)));
        if (i.durability) out.push_back("Lasts " + std::to_string(i.durability - (stack ? stack->wear : 0)) + " of " + std::to_string(i.durability));
    }
    if (i.kind == ItemKind::Armor) out.push_back("Protection " + std::to_string(i.armor));
    if (i.kind == ItemKind::Food) out.push_back("Food " + std::to_string(i.food));
    if (i.fuel > 0) out.push_back("Burns for " + std::to_string(i.fuel / Session::kTicks) + " s");
    return out;
}

}  // namespace

void ContainerScreen::open(Session&, Kind kind, IVec3 at) {
    kind_ = kind;
    at_ = at;
    listScroll_ = 0;
    listFor_ = 0;
    search_.clear();
    painted_.clear();
}

void ContainerScreen::close(Session& s) {
    auto giveBack = [&](ItemStack& i) {
        const ItemStack rest = s.player.inventory.add(i);
        if (!rest.empty()) s.toss(rest, s.player.eye(), s.player.direction() * 4.f);
        i = {};
    };
    giveBack(cursor_);
    for (ItemStack& i : grid_) giveBack(i);
}

// --- slots -----------------------------------------------------------------------------------------------------------

void ContainerScreen::slot(Ui& ui, Session&, const Slot& t) {
    const bool hot = ui.hovers(t.r);
    ui.paint.hollow(t.r, hot ? theme::slotHot : theme::slot);
    if (t.role == Role::Armour && t.stack->empty()) {
        static constexpr const char* names[4] = {"iron_helmet", "iron_chestplate", "iron_leggings", "iron_boots"};
        ui.paint.item(t.r.inset(6), item(names[t.armour]), 0xFFFFFF22);
    }
    drawStack(ui.paint, t.r.inset(4), *t.stack);
    if (hot) hovered_ = int(slots_.size());
    slots_.push_back(t);
}

void ContainerScreen::quickMove(const Slot& from) {
    ItemStack& i = *from.stack;
    if (i.empty()) return;
    const Item& what = itemInfo(i.item);
    auto into = [&](auto&& wanted) {   // first onto what is there already, then into free places
        for (const bool started : {true, false})
            for (Slot& t : slots_) {
                if (i.empty() || t.stack == from.stack || !wanted(t) || t.role == Role::Output) continue;
                if (t.role == Role::Armour && t.armour != what.armorSlot) continue;
                if (t.role == Role::Fuel && what.fuel <= 0) continue;
                if (t.stack->empty() == started) continue;
                merge(i, {t.stack, 1});
            }
    };
    if (from.group == 2) { into([](const Slot& t) { return t.group == 0; }); into([](const Slot& t) { return t.group == 1; }); return; }
    if (what.kind == ItemKind::Armor) into([](const Slot& t) { return t.role == Role::Armour; });
    if (kind_ == Kind::Furnace && RecipeBook::get().smelted(i.item).empty()) into([](const Slot& t) { return t.role == Role::Fuel; });
    if (kind_ == Kind::Chest || kind_ == Kind::Furnace) into([](const Slot& t) { return t.group == 2 && t.role == Role::Normal; });
    into([&](const Slot& t) { return t.group == 1 - from.group; });
}

void ContainerScreen::handle(Ui& ui, Session& s) {
    Input& in = ui.input();
    const bool shift = in.down(GLFW_KEY_LEFT_SHIFT) || in.down(GLFW_KEY_RIGHT_SHIFT);
    if (hovered_ >= 0) {
        Slot t = slots_[size_t(hovered_)];
        ItemStack& i = *t.stack;
        const Item& held = itemInfo(cursor_.item);
        const bool fits = cursor_.empty() || (t.role == Role::Normal) || (t.role == Role::Armour && held.armorSlot == t.armour) || (t.role == Role::Fuel && held.fuel > 0);
        if (cursor_.empty() && !i.empty()) ui.tooltip(describe(i.item, &i));
        for (int k = 0; k < Inventory::kHotbar; ++k)   // number keys swap with the hotbar
            if (in.hit(GLFW_KEY_1 + k) && !ui.typing() && t.role != Role::Output) {
                ItemStack& bar = s.player.inventory.slots[size_t(k)];
                const Item& b = itemInfo(bar.item);
                if (t.role == Role::Normal || bar.empty() || (t.role == Role::Armour && b.armorSlot == t.armour) || (t.role == Role::Fuel && b.fuel > 0)) std::swap(bar, i);
            }
        if (t.role == Role::Output) {
            if (ui.clicked() || ui.clicked(1)) {
                if (kind_ == Kind::Furnace) {
                    if (shift) quickMove(t);
                    else if (cursor_.empty()) std::swap(cursor_, i);
                    else if (cursor_.same(i) && cursor_.count + i.count <= itemInfo(i.item).stack) { cursor_.count = uint8_t(cursor_.count + i.count); i = {}; }
                } else takeResult(s, shift);
            }
        } else if (ui.clicked() && shift) quickMove(t);
        else if (ui.clicked() && fits) {
            const int most = t.role == Role::Armour ? 1 : itemInfo(cursor_.item).stack;
            if (cursor_.empty()) std::swap(cursor_, i);
            else if (i.empty() || i.same(cursor_)) {
                const int n = std::min<int>(cursor_.count, most - (i.empty() ? 0 : i.count));
                if (n > 0) { i = {cursor_.item, uint8_t((i.empty() ? 0 : i.count) + n), cursor_.wear}; cursor_.count = uint8_t(cursor_.count - n); if (!cursor_.count) cursor_ = {}; }
            } else if (cursor_.count <= most) std::swap(cursor_, i);
        } else if (ui.clicked(1) && cursor_.empty() && !i.empty()) {   // half
            cursor_ = i;
            cursor_.count = uint8_t((i.count + 1) / 2);
            i.count = uint8_t(i.count - cursor_.count);
            if (!i.count) i = {};
            painted_ = {hovered_};
        } else if (ui.held(1) && !cursor_.empty() && fits && std::find(painted_.begin(), painted_.end(), hovered_) == painted_.end()) {   // one into every slot passed
            if (i.empty() || (i.same(cursor_) && i.count < itemInfo(i.item).stack)) {
                i = {cursor_.item, uint8_t((i.empty() ? 0 : i.count) + 1), cursor_.wear};
                if (--cursor_.count == 0) cursor_ = {};
                painted_.push_back(hovered_);
            }
        }
    }
    if (!ui.held(1)) painted_.clear();
}

void ContainerScreen::bag(Ui& ui, Session& s, float x, float y) {
    auto& all = s.player.inventory.slots;
    for (int k = 0; k < 27; ++k) slot(ui, s, {{x + float(k % 9) * kStep, y + float(k / 9) * kStep, kSlot, kSlot}, &all[size_t(9 + k)], Role::Normal, 0});
    for (int k = 0; k < 9; ++k) slot(ui, s, {{x + float(k) * kStep, y + 3 * kStep + 10, kSlot, kSlot}, &all[size_t(k)], Role::Normal, 1});
}

// --- crafting --------------------------------------------------------------------------------------------------------

void ContainerScreen::takeResult(Session& s, bool all) {
    const int width = kind_ == Kind::Craft ? 3 : 2;
    const std::span<ItemStack> grid{grid_.data(), size_t(width * width)};
    for (int round = 0; round < (all ? 64 : 1); ++round) {
        const Recipe* r = RecipeBook::get().match(grid, width);
        if (!r) return;
        if (all) {
            Inventory test = s.player.inventory;
            if (!test.add(r->result).empty()) return;
            s.player.inventory = test;
        } else if (cursor_.empty()) cursor_ = r->result;
        else if (cursor_.same(r->result) && cursor_.count + r->result.count <= itemInfo(cursor_.item).stack) cursor_.count = uint8_t(cursor_.count + r->result.count);
        else return;
        for (ItemStack& i : grid) if (!i.empty() && --i.count == 0) i = {};
        if (round == 0) s.sound({.cue = Cue::Craft, .pos = s.player.eye(), .here = true});
    }
}

void ContainerScreen::craft(Session& s, const Recipe& r, bool all) {
    for (int round = 0; round < (all ? 64 : 1); ++round) {
        std::vector<ItemStack> take;
        Inventory& inv = s.player.inventory;
        if (!RecipeBook::affordable(r, inv.counts(), &take)) return;
        Inventory after = inv;
        for (const ItemStack& i : take) after.remove(i.item, i.count);
        if (!after.add(r.result).empty()) { s.say("There is no room for it."); return; }
        inv = after;
        if (round == 0) s.sound({.cue = Cue::Craft, .pos = s.player.eye(), .here = true});
    }
}

void ContainerScreen::recipes(Ui& ui, Session& s, Rect r) {
    const std::vector<int> have = s.player.inventory.counts();
    uint64_t now = 1469598103934665603ull;
    for (const int n : have) now = (now ^ uint64_t(n)) * 1099511628211ull;
    now = (now ^ std::hash<std::string>{}(search_) ^ uint64_t(kind_)) | 1;
    if (now != listFor_) {
        listFor_ = now;
        const std::string want = lower(search_);
        std::vector<const Recipe*> can, cannot;
        for (const Recipe& x : RecipeBook::get().all()) {
            if (kind_ != Kind::Craft && !x.small()) continue;
            if (!want.empty() && lower(itemInfo(x.result.item).label).find(want) == std::string::npos) continue;
            (RecipeBook::affordable(x, have) ? can : cannot).push_back(&x);
        }
        possible_.assign(can.size(), 1);
        possible_.resize(can.size() + cannot.size(), 0);
        list_ = std::move(can);
        list_.insert(list_.end(), cannot.begin(), cannot.end());
    }
    Painter& p = ui.paint;
    p.text({r.x, r.y - 2}, "Recipes", 18);
    ui.textField({r.x + 2, r.y + 26, r.w - 4, 28}, search_, "Search");
    const Rect area{r.x, r.y + 62, r.w, r.h - 62};
    const int columns = int((r.w - 8) / 44);
    const float off = ui.startScroll(area, float((int(list_.size()) + columns - 1) / columns) * 44.f, listScroll_);
    for (size_t k = 0; k < list_.size(); ++k) {
        const Rect c{area.x + float(int(k) % columns) * 44.f, area.y + float(int(k) / columns) * 44.f - off, 40, 40};
        if (c.y > area.y + area.h || c.y + c.h < area.y) continue;
        const Recipe& x = *list_[k];
        const bool can = possible_[k], hot = ui.hovers(c);
        p.hollow(c, can ? (hot ? 0x8C7A45FF : 0x5E5433FF) : hot ? theme::slotHot : theme::slot);
        p.item(c.inset(5), x.result.item, can ? 0xFFFFFFFF : 0xFFFFFF60);
        if (x.result.count > 1) p.text({c.x + c.w - 2, c.y + 23}, std::to_string(x.result.count), 14, can ? 0xFFFFFFFF : 0xFFFFFF80, Align::Right, true);
        if (!hot) continue;
        std::vector<std::string> tip{itemInfo(x.result.item).label + (x.result.count > 1 ? " x" + std::to_string(x.result.count) : "")};
        std::vector<std::pair<const Ingredient*, int>> parts;
        for (const Ingredient& i : x.cells) {
            if (i.empty()) continue;
            const auto it = std::find_if(parts.begin(), parts.end(), [&](const auto& q) { return *q.first == i; });
            if (it == parts.end()) parts.push_back({&i, 1}); else ++it->second;
        }
        for (const auto& [i, n] : parts) {
            int there = 0;
            for (const ItemId id : *i) there += have[id];
            tip.push_back(std::to_string(n) + " x " + itemInfo((*i)[0]).label + (i->size() > 1 ? " or similar" : "") + " (" + std::to_string(there) + ")");
        }
        tip.push_back(can ? "Click to make one, with Shift as many as possible" : "Something is missing");
        ui.tooltip(tip);
        if (can && ui.clicked()) craft(s, x, ui.input().down(GLFW_KEY_LEFT_SHIFT));
    }
    ui.endScroll();
}

// --- creative mode ---------------------------------------------------------------------------------------------------

void ContainerScreen::catalogue(Ui& ui, Session&, Rect r) {
    static const std::vector<std::pair<std::string, std::string>> tabs = [] {
        std::vector<std::pair<std::string, std::string>> t{{"", "All"}};
        for (const Item& i : ItemRegistry::get().all())
            if (!i.name.empty() && ItemRegistry::get().find(i.name) && std::none_of(t.begin(), t.end(), [&](const auto& x) { return x.first == i.category; })) {
                std::string label = i.category;
                label[0] = char(std::toupper(static_cast<unsigned char>(label[0])));
                t.push_back({i.category, label});
            }
        return t;
    }();
    Painter& p = ui.paint;
    float x = r.x, words = 0;
    for (const auto& t : tabs) words += p.measure(t.second, 15);
    const float rim = (r.w - words - 5.f * float(tabs.size() - 1)) / float(tabs.size());   // the row is as wide as the list below it
    for (int k = 0; k < int(tabs.size()); ++k) {
        const float w = p.measure(tabs[size_t(k)].second, 15) + rim;
        const Rect b{x, r.y, w, 28};
        const bool on = tab_ == k;
        if (ui.button(b, tabs[size_t(k)].second, true, on)) { tab_ = k; listScroll_ = 0; }
        x += w + 5;
    }
    ui.textField({r.x + 2, r.y + 40, r.w - 4, 28}, search_, "Search");
    const std::string want = lower(search_);
    std::vector<ItemId> shown;
    const auto& all = ItemRegistry::get().all();
    for (size_t k = 1; k < all.size(); ++k)
        if ((tab_ == 0 || all[k].category == tabs[size_t(tab_)].first) && (want.empty() || lower(all[k].label).find(want) != std::string::npos)) shown.push_back(ItemId(k));
    const Rect area{r.x, r.y + 78, r.w, r.h - 78};
    const int columns = int((area.w - 10) / kStep);
    const float off = ui.startScroll(area, float((int(shown.size()) + columns - 1) / columns) * kStep, listScroll_);
    for (size_t k = 0; k < shown.size(); ++k) {
        const Rect c{area.x + float(int(k) % columns) * kStep, area.y + float(int(k) / columns) * kStep - off, kSlot, kSlot};
        if (c.y > area.y + area.h || c.y + c.h < area.y) continue;
        const bool hot = ui.hovers(c);
        p.hollow(c, hot ? theme::slotHot : theme::slot);
        p.item(c.inset(4), shown[k]);
        if (!hot) continue;
        ui.tooltip(describe(shown[k], nullptr));
        const uint8_t most = uint8_t(itemInfo(shown[k]).stack);
        if (ui.clicked()) {
            if (!cursor_.empty() && cursor_.item != shown[k]) cursor_ = {};
            else if (ui.input().down(GLFW_KEY_LEFT_SHIFT)) cursor_ = {shown[k], most, 0};
            else if (cursor_.empty()) cursor_ = {shown[k], 1, 0};
            else if (cursor_.count < most) ++cursor_.count;
        }
        if (ui.clicked(1)) { if (cursor_.item == shown[k] && cursor_.count > 1) --cursor_.count; else cursor_ = {}; }
        if (ui.clicked(2)) cursor_ = {shown[k], most, 0};
    }
    ui.endScroll();
}

// --- the screen ------------------------------------------------------------------------------------------------------

bool ContainerScreen::draw(Ui& ui, Session& s) {
    Painter& p = ui.paint;
    Container* box = nullptr;
    if (kind_ == Kind::Furnace || kind_ == Kind::Chest) {
        box = s.world.container(at_);
        if (!box || length(s.player.eye() - DVec3{at_.x + 0.5, at_.y + 0.5, at_.z + 0.5}) > 8) return false;
    }
    slots_.clear();
    hovered_ = -1;
    p.box({0, 0, p.width(), p.height()}, 0x05070A80);
    const bool creative = s.player.creative() && kind_ == Kind::Inventory;
    const bool book = !creative && (kind_ == Kind::Inventory || kind_ == Kind::Craft);
    const float side = book ? 250.f : 0.f, bagW = 9 * kStep - 2, wide = creative ? 15 * kStep + 10 : bagW;
    const float w = wide + 40 + side, h = creative ? std::min(640.f, p.height() - 30) : kind_ == Kind::Chest ? 400.f : 430.f;
    const Rect all{std::round((p.width() - w) * 0.5f), std::round((p.height() - h) * 0.5f), w, h};
    p.panel(all);
    const float x = all.x + 20 + side, y = all.y + 18, bagY = all.y + h - 4 * kStep - 24;
    auto& inv = s.player.inventory;
    if (book) recipes(ui, s, {all.x + 18, y, side - 28, h - 36});

    if (creative) {
        catalogue(ui, s, {x, y, wide, h - 4 * kStep - 60});
    } else if (kind_ == Kind::Inventory) {
        p.text({x, y - 2}, "Inventory", 18);
        for (int k = 0; k < 4; ++k) slot(ui, s, {{x, y + 26 + float(k) * kStep, kSlot, kSlot}, &inv.slots[size_t(Inventory::kCarried + k)], Role::Armour, 2, k});
        p.text({x + 58, y + 32}, "Protection " + std::to_string(inv.armour()), 15, theme::dim);
        p.text({x + 58, y + 54}, "Health " + std::to_string(int(std::ceil(s.player.health))) + " of 20", 15, theme::dim);
        p.text({x + 58, y + 76}, "Food " + std::to_string(int(std::ceil(s.player.hunger))) + " of 20", 15, theme::dim);
        const float gx = x + bagW - 4 * kStep - 8, gy = y + 50;
        p.text({gx, y + 26}, "Craft", 15, theme::dim);
        for (int k = 0; k < 4; ++k) slot(ui, s, {{gx + float(k % 2) * kStep, gy + float(k / 2) * kStep, kSlot, kSlot}, &grid_[size_t(k)], Role::Normal, 2});
        p.text({gx + 2 * kStep + 16, gy + 30}, ">", 26, theme::dim, Align::Centre);
        const Recipe* r = RecipeBook::get().match({grid_.data(), 4}, 2);
        static ItemStack result;
        result = r ? r->result : ItemStack{};
        slot(ui, s, {{gx + 3 * kStep + 4, gy + 23, kSlot, kSlot}, &result, Role::Output, 2});
    } else if (kind_ == Kind::Craft) {
        p.text({x, y - 2}, "Crafting Table", 18);
        const float gx = x + 60, gy = y + 34;
        for (int k = 0; k < 9; ++k) slot(ui, s, {{gx + float(k % 3) * kStep, gy + float(k / 3) * kStep, kSlot, kSlot}, &grid_[size_t(k)], Role::Normal, 2});
        p.text({gx + 3 * kStep + 34, gy + 50}, ">", 30, theme::dim, Align::Centre);
        const Recipe* r = RecipeBook::get().match({grid_.data(), 9}, 3);
        static ItemStack result;
        result = r ? r->result : ItemStack{};
        slot(ui, s, {{gx + 3 * kStep + 68, gy + kStep, kSlot, kSlot}, &result, Role::Output, 2});
    } else if (kind_ == Kind::Furnace) {
        p.text({x, y - 2}, "Furnace", 18);
        const float gx = x + 110, gy = y + 36;
        slot(ui, s, {{gx, gy, kSlot, kSlot}, &box->slots[0], Role::Normal, 2});
        slot(ui, s, {{gx, gy + 2 * kStep, kSlot, kSlot}, &box->slots[1], Role::Fuel, 2});
        const float fire = box->burnTotal > 0 ? float(box->burn) / float(box->burnTotal) : 0.f, done = float(box->cook) / 200.f;
        p.box({gx + 6, gy + kStep + 18, 30, 6}, 0x00000060, 3);
        if (fire > 0) p.box({gx + 6, gy + kStep + 18, 30 * fire, 6}, 0xFF8A2BFF, 3);
        p.box({gx + 62, gy + kStep + 18, 70, 6}, 0x00000060, 3);
        if (done > 0) p.box({gx + 62, gy + kStep + 18, 70 * done, 6}, theme::accent, 3);
        slot(ui, s, {{gx + 154, gy + kStep, kSlot, kSlot}, &box->slots[2], Role::Output, 2});
    } else {
        p.text({x, y - 2}, "Chest", 18);
        for (int k = 0; k < int(box->slots.size()); ++k) slot(ui, s, {{x + float(k % 9) * kStep, y + 26 + float(k / 9) * kStep, kSlot, kSlot}, &box->slots[size_t(k)], Role::Normal, 2});
    }
    bag(ui, s, x + (wide - bagW) * 0.5f, bagY);
    handle(ui, s);
    if (box) s.world.markModified(at_);
    if (!cursor_.empty()) {
        drawStack(p, {ui.mouse.x - 17, ui.mouse.y - 17, 34, 34}, cursor_);
        if (!all.contains(ui.mouse) && (ui.clicked() || ui.clicked(1))) {   // thrown away
            ItemStack out = cursor_;
            if (ui.clicked(1)) out.count = 1;
            cursor_.count = uint8_t(cursor_.count - out.count);
            if (!cursor_.count) cursor_ = {};
            s.toss(out, s.player.eye() + Vec3{0, -0.3f, 0}, s.player.direction() * 6.f);
        }
    }
    return true;
}

}  // namespace bc
