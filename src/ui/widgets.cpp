#include "ui/widgets.h"

#include <GLFW/glfw3.h>

#include <cmath>

namespace bc {

void Ui::begin(Input& input, bool active) {
    input_ = &input;
    active_ = active;
    mouse = paint.toUnits(input.mouse);
    if (!held()) dragged_ = 0;
    if (clicked()) focus_ = 0;   // a field that was hit takes it back
    tip_.clear();
    scrolling_ = false;
}

void Ui::end() {
    if (!tip_.empty()) {
        float w = 0;
        for (size_t i = 0; i < tip_.size(); ++i) w = std::max(w, paint.measure(tip_[i], i ? 14.f : 16.f));
        const float h = 13.f + 18.f * float(tip_.size());
        Rect r{mouse.x + 14, mouse.y + 6, w + 20, h};
        r.x = std::min(r.x, paint.width() - r.w - 4);
        r.y = std::min(r.y, paint.height() - r.h - 4);
        paint.box({r.x - 2, r.y - 2, r.w + 4, r.h + 4}, 0x4A3FA8FF);
        paint.box(r, 0x120E1EF6);
        for (size_t i = 0; i < tip_.size(); ++i) paint.text({r.x + 10, r.y + 6 + 18.f * float(i)}, tip_[i], i ? 14.f : 16.f, i ? theme::dim : theme::text);
    }
}

uint64_t Ui::idOf(Rect r, const std::string& label) const { return std::hash<std::string>{}(label) ^ uint64_t(int64_t(r.x * 7.f + r.w * 13.f) * 1000003 + int64_t(r.h)); }
void Ui::tooltip(const std::vector<std::string>& lines) { tip_ = lines; }

// The face shared by everything that can be pressed.
void Ui::face(Rect r, bool hot, bool enabled, bool pressed) {
    paint.box({r.x - 2, r.y - 2, r.w + 4, r.h + 4}, hot ? 0xFFFFFFFF : 0x000000FF);
    paint.stone(r, !enabled ? 0x4A4B50FF : pressed ? 0x6D7078FF : hot ? 0xA3ABBCFF : 0x85888FFF);
    paint.bevel(r, !enabled ? 0xFFFFFF10 : pressed ? 0x00000060 : 0xFFFFFF48, pressed ? 0xFFFFFF28 : 0x00000068);
}

bool Ui::button(Rect r, const std::string& label, bool enabled, bool strong) {
    const bool hot = enabled && hovers(r);
    face(r, hot, enabled, strong);
    const float size = std::min(20.f, r.h * 0.5f);
    paint.text({r.x + r.w * 0.5f, r.y + (r.h - size * 0.7f) * 0.5f}, label, size, !enabled ? theme::faint : hot ? theme::hot : strong ? theme::accent : theme::text, Align::Centre, true);
    if (!hot || !clicked()) return false;
    if (onClick) onClick();
    return true;
}

bool Ui::toggle(Rect r, const std::string& label, bool& value) {
    if (!button(r, label + ": " + (value ? "ON" : "OFF"))) return false;
    value = !value;
    return true;
}

bool Ui::choice(Rect r, const std::string& label, int& value, const std::vector<std::string>& options) {
    const int n = int(options.size());
    const bool back = hovers(r) && clicked(1);
    if (!button(r, label + ": " + options[size_t(std::clamp(value, 0, n - 1))]) && !back) return false;
    value = (value + (back ? n - 1 : 1)) % n;
    return true;
}

bool Ui::slider(Rect r, const std::string& label, float& value, float low, float high, float step, const std::string& shown) {
    const uint64_t id = idOf(r, label);
    if (hovers(r) && clicked()) dragged_ = id;
    const bool hot = hovers(r) || dragged_ == id;
    bool changed = false;
    constexpr float knob = 14;
    if (dragged_ == id) {
        const float t = std::clamp((mouse.x - r.x - knob * 0.5f) / (r.w - knob), 0.f, 1.f), v = std::clamp(low + std::round(t * (high - low) / step) * step, low, high);
        changed = v != value;
        value = v;
    }
    paint.box({r.x - 2, r.y - 2, r.w + 4, r.h + 4}, 0x000000FF);
    paint.stone(r, 0x46484DFF);
    paint.bevel(r, 0x00000070, 0xFFFFFF18);
    const float t = std::clamp((value - low) / (high - low), 0.f, 1.f);
    face({r.x + t * (r.w - knob), r.y, knob, r.h}, hot, true, false);
    const float size = std::min(20.f, r.h * 0.5f);
    paint.text({r.x + r.w * 0.5f, r.y + (r.h - size * 0.7f) * 0.5f}, label + ": " + shown, size, hot ? theme::hot : theme::text, Align::Centre, true);
    return changed;
}

bool Ui::textField(Rect r, std::string& value, const std::string& hint, size_t most) {
    const uint64_t id = idOf(r, hint);
    if (hovers(r) && clicked()) { focus_ = id; caret_ = value.size(); }
    const bool focused = focus_ == id && active_;
    paint.box({r.x - 2, r.y - 2, r.w + 4, r.h + 4}, focused ? 0xFFFFFFFF : hovers(r) ? 0xB8BAC0FF : 0x74787FFF);
    paint.box(r, 0x08090BFF);
    bool enter = false;
    if (focused) {
        caret_ = std::min(caret_, value.size());
        auto before = [&](size_t at) { while (at > 0 && (uint8_t(value[--at]) & 0xC0) == 0x80) {} return at; };
        auto after = [&](size_t at) { if (at < value.size()) ++at; while (at < value.size() && (uint8_t(value[at]) & 0xC0) == 0x80) ++at; return at; };
        for (const char32_t c : input_->text) if (value.size() < most && c >= 32) { std::string s; appendChar(s, uint32_t(c)); value.insert(caret_, s); caret_ += s.size(); }
        for (const int k : input_->typedKeys) {
            if (k == GLFW_KEY_BACKSPACE && caret_ > 0) { const size_t b = before(caret_); value.erase(b, caret_ - b); caret_ = b; }
            if (k == GLFW_KEY_DELETE) value.erase(caret_, after(caret_) - caret_);
            if (k == GLFW_KEY_LEFT) caret_ = before(caret_);
            if (k == GLFW_KEY_RIGHT) caret_ = after(caret_);
            if (k == GLFW_KEY_HOME) caret_ = 0;
            if (k == GLFW_KEY_END) caret_ = value.size();
            if (k == GLFW_KEY_ENTER || k == GLFW_KEY_KP_ENTER) enter = true;
        }
        input_->text.clear();
    }
    const float y = r.y + (r.h - 12) * 0.5f;
    if (value.empty()) paint.text({r.x + 12, y}, hint, 17, theme::faint);
    paint.text({r.x + 12, y}, value, 17);
    if (focused && std::fmod(Window::time(), 1.0) < 0.55) paint.box({r.x + 12 + paint.measure(std::string_view(value).substr(0, caret_), 17), y - 3, 2, 18}, theme::text);
    return enter;
}

float Ui::startScroll(Rect r, float content, float& offset) {
    const float most = std::max(0.f, content - r.h);
    if (hovers(r)) offset -= input_->scroll * 48.f;
    offset = std::clamp(offset, 0.f, most);
    if (most > 0) {
        const float h = std::max(28.f, r.h * r.h / content), y = r.y + (r.h - h) * offset / most;
        const Rect bar{r.x + r.w - 10, r.y, 10, r.h};
        const uint64_t id = idOf(r, "scroll");
        if (hovers(bar) && clicked()) dragged_ = id;
        if (dragged_ == id) offset = std::clamp((mouse.y - r.y - h * 0.5f) / (r.h - h), 0.f, 1.f) * most;
        paint.box(bar, 0x00000080);
        paint.box({bar.x, y, bar.w, h}, dragged_ == id || hovers(bar) ? 0xDADCE0FF : 0xA0A3A9FF);
        paint.bevel({bar.x, y, bar.w, h}, 0xFFFFFF60, 0x00000060);
    }
    paint.clip(r);
    scrollArea_ = r;
    scrolling_ = true;
    return offset;
}
void Ui::endScroll() {
    paint.unclip();
    scrolling_ = false;
}

}  // namespace bc
