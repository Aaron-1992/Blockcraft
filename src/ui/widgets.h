// Buttons, sliders and text fields. Nothing is kept between frames except what has the mouse or the keyboard.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "platform/window.h"
#include "ui/painter.h"

namespace bc {

class Ui {
public:
    explicit Ui(Painter& p) : paint(p) {}
    void begin(Input& input, bool active = true);          // before the widgets of a frame
    void end();

    bool button(Rect r, const std::string& label, bool enabled = true, bool strong = false);   // strong: chosen, as in a row of tabs
    bool toggle(Rect r, const std::string& label, bool& value);
    bool slider(Rect r, const std::string& label, float& value, float low, float high, float step, const std::string& shown);
    bool choice(Rect r, const std::string& label, int& value, const std::vector<std::string>& options);
    bool textField(Rect r, std::string& value, const std::string& hint, size_t most = 48);   // true when Enter was pressed
    void tooltip(const std::vector<std::string>& lines);   // first line stands out; drawn last, next to the mouse
    // A scrolling area: call between start and end; content is drawn at y - offset.
    float startScroll(Rect r, float contentHeight, float& offset);
    void endScroll();
    bool hovers(Rect r) const { return active_ && r.contains(mouse) && (!scrolling_ || scrollArea_.contains(mouse)); }
    bool clicked(int button = 0) const { return active_ && input_->hit(kMouseButton + button); }
    bool held(int button = 0) const { return active_ && input_->down(kMouseButton + button); }
    Input& input() { return *input_; }
    bool typing() const { return focus_ != 0; }            // a text field has the keyboard
    void stopTyping() { focus_ = 0; }

    Painter& paint;
    Vec2 mouse;
    std::function<void()> onClick;

private:
    void face(Rect r, bool hot, bool enabled, bool pressed);
    uint64_t idOf(Rect r, const std::string& label) const;
    Input* input_ = nullptr;
    bool active_ = true, scrolling_ = false;
    Rect scrollArea_;
    uint64_t dragged_ = 0, focus_ = 0;
    size_t caret_ = 0;
    std::vector<std::string> tip_;
};

}  // namespace bc
