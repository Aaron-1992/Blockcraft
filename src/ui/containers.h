// Everything with slots: inventory, crafting, furnace, chest, and the catalogue of the creative mode.
#pragma once
#include <array>
#include <string>
#include <vector>

#include "game/recipes.h"
#include "ui/widgets.h"

namespace bc {

class Session;

class ContainerScreen {
public:
    enum class Kind { Inventory, Craft, Furnace, Chest };

    void open(Session& s, Kind kind, IVec3 at = {});
    void close(Session& s);                       // lets go of whatever lies about
    bool draw(Ui& ui, Session& s);                // false when there is nothing left to show, e.g. the chest is gone
    bool typing() const { return typing_; }       // the search field has the keyboard

private:
    enum class Role { Normal, Output, Armour, Fuel };
    struct Slot { Rect r; ItemStack* stack; Role role = Role::Normal; int group = 0; int armour = -1; };   // group: 0 bag, 1 hotbar, 2 the rest

    void slot(Ui& ui, Session& s, const Slot& t);
    void handle(Ui& ui, Session& s);
    void quickMove(const Slot& from);
    void bag(Ui& ui, Session& s, float x, float y);
    void recipes(Ui& ui, Session& s, Rect r);
    void catalogue(Ui& ui, Session& s, Rect r);
    void craft(Session& s, const Recipe& r, bool all);
    void takeResult(Session& s, bool all);

    Kind kind_ = Kind::Inventory;
    IVec3 at_;
    ItemStack cursor_;
    std::array<ItemStack, 9> grid_{};
    std::vector<Slot> slots_;
    std::string search_;
    float scroll_ = 0, listScroll_ = 0;
    int tab_ = 0;
    bool typing_ = false;
    int hovered_ = -1;
    // recipes that can be made now come first; sorted again when the inventory changes
    std::vector<const Recipe*> list_;
    std::vector<char> possible_;
    uint64_t listFor_ = 0;
    std::vector<int> painted_;                    // slots touched while dragging with a full hand
};

}  // namespace bc
