// The window, its OpenGL context and what the player does with keyboard and mouse. Key numbers are GLFW's.
#pragma once
#include <bitset>
#include <functional>
#include <string>
#include <vector>

#include "core/math.h"

struct GLFWwindow;

namespace bc {

constexpr int kMouseButton = 1000;   // mouse buttons share the key space: 1000 = left, 1001 = right, 1002 = middle

struct Input {
    std::bitset<1100> held, pressed, released;   // pressed and released only last for one frame
    std::vector<int> typedKeys;                  // presses and repeats in order, for text fields
    std::u32string text;
    Vec2 mouse, mouseMove;
    float scroll = 0;
    int mods = 0;

    bool down(int key) const { return key > 0 && held[size_t(key)]; }
    bool hit(int key) const { return key > 0 && pressed[size_t(key)]; }
    void consume(int key) { pressed[size_t(key)] = false; }
    void nextFrame() { pressed.reset(); released.reset(); typedKeys.clear(); text.clear(); mouseMove = {}; scroll = 0; }
};

struct WindowConfig {
    int width = 1280, height = 720;
    bool fullscreen = false, vsync = true;
    bool headless = false;                       // no window at all; for screenshots and automated checks
};

class Window {
public:
    explicit Window(const WindowConfig& config);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    bool ok() const { return window_ != nullptr; }
    bool open() const;
    void close();
    void poll();
    void present();
    void lockMouse(bool lock);
    bool mouseLocked() const { return locked_; }
    void setFullscreen(bool on);
    void setVsync(bool on);
    void setTitle(const std::string& title);
    bool headless() const { return config_.headless; }
    bool focused() const { return focused_; }
    float contentScale() const { return scale_; }
    std::string clipboard() const;
    static std::string keyName(int key);
    static double time();

    int width = 0, height = 0;                   // of the framebuffer, in pixels
    Input input;

private:
    static Window& of(GLFWwindow* w);
    WindowConfig config_;
    GLFWwindow* window_ = nullptr;
    bool locked_ = false, focused_ = true, skipMove_ = false;
    float scale_ = 1.f;
    int restore_[4] = {100, 100, 1280, 720};
};

}  // namespace bc
