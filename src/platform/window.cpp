#include "platform/window.h"

#include <GLFW/glfw3.h>

#include "core/log.h"

#ifdef _WIN32
// Laptops with two graphics chips: ask the drivers for the fast one.
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

namespace bc {

Window& Window::of(GLFWwindow* w) { return *static_cast<Window*>(glfwGetWindowUserPointer(w)); }

Window::Window(const WindowConfig& config) : config_(config) {
    glfwSetErrorCallback([](int code, const char* text) { logf("GLFW %d: %s", code, text); });
    if (config.headless) glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_NULL);
    if (!glfwInit()) return;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_DEPTH_BITS, 0);
    glfwWindowHint(GLFW_STENCIL_BITS, 0);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
    if (config.headless) {
        glfwWindowHint(GLFW_CONTEXT_CREATION_API, GLFW_EGL_CONTEXT_API);
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    }
#ifndef NDEBUG
    glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
#endif
    window_ = glfwCreateWindow(config.width, config.height, "Blockcraft", nullptr, nullptr);
    if (!window_) return;
    glfwMakeContextCurrent(window_);
    glfwSetWindowUserPointer(window_, this);
    if (!config.headless) glfwSetWindowSizeLimits(window_, 640, 400, GLFW_DONT_CARE, GLFW_DONT_CARE);
    glfwGetFramebufferSize(window_, &width, &height);
    float sy;
    glfwGetWindowContentScale(window_, &scale_, &sy);

    glfwSetFramebufferSizeCallback(window_, [](GLFWwindow* w, int x, int y) { of(w).width = x; of(w).height = y; });
    glfwSetWindowContentScaleCallback(window_, [](GLFWwindow* w, float x, float) { of(w).scale_ = x; });
    glfwSetWindowFocusCallback(window_, [](GLFWwindow* w, int on) { of(w).focused_ = on; if (!on) of(w).input.held.reset(); });
    glfwSetKeyCallback(window_, [](GLFWwindow* w, int key, int, int action, int mods) {
        if (key <= 0) return;
        Input& in = of(w).input;
        in.mods = mods;
        if (action != GLFW_RELEASE) in.typedKeys.push_back(key);
        if (action == GLFW_PRESS) { in.held[size_t(key)] = true; in.pressed[size_t(key)] = true; }
        if (action == GLFW_RELEASE) { in.held[size_t(key)] = false; in.released[size_t(key)] = true; }
    });
    glfwSetMouseButtonCallback(window_, [](GLFWwindow* w, int button, int action, int mods) {
        Input& in = of(w).input;
        const auto key = size_t(kMouseButton + button);
        in.mods = mods;
        if (action == GLFW_PRESS) { in.held[key] = true; in.pressed[key] = true; }
        else { in.held[key] = false; in.released[key] = true; }
    });
    glfwSetCharCallback(window_, [](GLFWwindow* w, unsigned c) { of(w).input.text.push_back(char32_t(c)); });
    glfwSetScrollCallback(window_, [](GLFWwindow* w, double, double y) { of(w).input.scroll += float(y); });
    glfwSetCursorPosCallback(window_, [](GLFWwindow* w, double x, double y) {
        Window& self = of(w);
        int ww, wh;
        glfwGetWindowSize(w, &ww, &wh);
        const Vec2 p{float(x) * (self.locked_ || ww == 0 ? 1.f : float(self.width) / float(ww)), float(y) * (self.locked_ || wh == 0 ? 1.f : float(self.height) / float(wh))};
        if (self.skipMove_) self.skipMove_ = false;
        else self.input.mouseMove += p - self.input.mouse;
        self.input.mouse = p;
    });
    if (config.fullscreen) setFullscreen(true);
    setVsync(config.vsync);
}

Window::~Window() {
    if (window_) glfwDestroyWindow(window_);
    glfwTerminate();
}

bool Window::open() const { return window_ && !glfwWindowShouldClose(window_); }
void Window::close() { glfwSetWindowShouldClose(window_, GLFW_TRUE); }
void Window::poll() { input.nextFrame(); glfwPollEvents(); }
void Window::present() { if (!config_.headless) glfwSwapBuffers(window_); }
void Window::setTitle(const std::string& title) { glfwSetWindowTitle(window_, title.c_str()); }
double Window::time() { return glfwGetTime(); }
std::string Window::clipboard() const { const char* s = glfwGetClipboardString(window_); return s ? s : ""; }

void Window::lockMouse(bool lock) {
    if (lock == locked_ || config_.headless) return;
    locked_ = lock;
    skipMove_ = true;
    if (!lock) {
        int w, h;
        glfwGetWindowSize(window_, &w, &h);
        glfwSetInputMode(window_, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        glfwSetCursorPos(window_, w / 2, h / 2);
        input.mouse = {float(width) / 2, float(height) / 2};
        return;
    }
    glfwSetInputMode(window_, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    if (glfwRawMouseMotionSupported()) glfwSetInputMode(window_, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
}

void Window::setFullscreen(bool on) {
    if (config_.headless || on == (glfwGetWindowMonitor(window_) != nullptr)) return;
    if (on) {
        glfwGetWindowPos(window_, &restore_[0], &restore_[1]);
        glfwGetWindowSize(window_, &restore_[2], &restore_[3]);
        GLFWmonitor* monitor = glfwGetPrimaryMonitor();
        if (!monitor) return;
        const GLFWvidmode* mode = glfwGetVideoMode(monitor);
        glfwSetWindowMonitor(window_, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
    } else {
        glfwSetWindowMonitor(window_, nullptr, restore_[0], restore_[1], restore_[2], restore_[3], 0);
    }
    setVsync(config_.vsync);
}

void Window::setVsync(bool on) { config_.vsync = on; if (!config_.headless) glfwSwapInterval(on ? 1 : 0); }

std::string Window::keyName(int key) {
    if (key >= kMouseButton) {
        static const char* const names[] = {"Left Click", "Right Click", "Middle Click"};
        return key - kMouseButton < 3 ? names[key - kMouseButton] : "Mouse " + std::to_string(key - kMouseButton + 1);
    }
    switch (key) {
        case GLFW_KEY_SPACE: return "Space";
        case GLFW_KEY_LEFT_SHIFT: return "Left Shift";
        case GLFW_KEY_RIGHT_SHIFT: return "Right Shift";
        case GLFW_KEY_LEFT_CONTROL: return "Left Ctrl";
        case GLFW_KEY_RIGHT_CONTROL: return "Right Ctrl";
        case GLFW_KEY_LEFT_ALT: return "Left Alt";
        case GLFW_KEY_RIGHT_ALT: return "Right Alt";
        case GLFW_KEY_TAB: return "Tab";
        case GLFW_KEY_ENTER: return "Enter";
        case GLFW_KEY_ESCAPE: return "Escape";
        case GLFW_KEY_BACKSPACE: return "Backspace";
        case GLFW_KEY_UP: return "Up";
        case GLFW_KEY_DOWN: return "Down";
        case GLFW_KEY_LEFT: return "Left";
        case GLFW_KEY_RIGHT: return "Right";
        default: break;
    }
    if (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F25) return "F" + std::to_string(key - GLFW_KEY_F1 + 1);
    if (const char* n = glfwGetKeyName(key, 0)) {
        std::string s = n;
        for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
        return s;
    }
    return key <= 0 ? "None" : "Key " + std::to_string(key);
}

}  // namespace bc
