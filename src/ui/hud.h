// What lies over the world while playing: crosshair, hotbar, hearts, messages, technical details.
#pragma once
#include <string>
#include <vector>

#include "ui/painter.h"

namespace bc {

class Session;

class Hud {
public:
    void draw(Painter& p, const Session& s, float dt, bool crosshair, const std::vector<std::string>* details);
    void hint(std::string text, float seconds = 6) { hint_ = std::move(text); hintLeft_ = seconds; }

private:
    ItemId shownItem_ = 0;
    int shownSlot_ = -1;
    float nameLeft_ = 0, hintLeft_ = 0, beat_ = 0;
    std::string hint_;
};

// An item with its number and the bar that shows its wear.
void drawStack(Painter& p, Rect r, const ItemStack& s);

}  // namespace bc
