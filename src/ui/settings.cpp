#include "ui/settings.h"

#include <GLFW/glfw3.h>

#include <functional>
#include <map>
#include <sstream>

#include "core/files.h"
#include "platform/window.h"

namespace bc {

const ActionInfo kActions[size_t(Action::Count)] = {
    {"forward", "Walk forward", GLFW_KEY_W}, {"back", "Walk back", GLFW_KEY_S}, {"left", "Walk left", GLFW_KEY_A}, {"right", "Walk right", GLFW_KEY_D},
    {"jump", "Jump, swim up", GLFW_KEY_SPACE}, {"sneak", "Sneak, dive", GLFW_KEY_LEFT_SHIFT}, {"sprint", "Sprint", GLFW_KEY_LEFT_CONTROL},
    {"inventory", "Inventory", GLFW_KEY_E}, {"drop", "Drop item", GLFW_KEY_Q}, {"pick", "Pick block", kMouseButton + 2}, {"camera", "Change camera", GLFW_KEY_F5},
    {"hide_hud", "Hide interface", GLFW_KEY_F1}, {"debug", "Technical details", GLFW_KEY_F3}, {"screenshot", "Take a picture", GLFW_KEY_F2},
    {"zoom", "Zoom (hold)", GLFW_KEY_C}, {"gamemode", "Switch game mode", GLFW_KEY_F4}, {"debug_view", "Debug view", GLFW_KEY_F6}};

Settings::Settings() {
    for (size_t i = 0; i < keys.size(); ++i) keys[i] = kActions[i].key;
    applyPreset(2);
}

void Settings::applyPreset(int p) {
    if (p < 0 || p > 4) return;
    preset = p;
    GraphicsOptions g;
    g.gamma = graphics.gamma;
    g.sway = graphics.sway;
    g.debugView = graphics.debugView;
    static constexpr struct { int near, far; float detail, scale; int shadows, clouds; bool mist, reflections, parallax, bushy; } table[5] = {
        {5, 2048, 0.7f, 0.85f, 1, 1, false, false, false, false}, {7, 3072, 1.0f, 1.f, 1, 1, true, false, true, true},
        {9, 4096, 1.3f, 1.f, 2, 2, true, true, true, true}, {14, 8192, 2.0f, 1.f, 3, 2, true, true, true, true},
        {18, 12288, 2.6f, 1.f, 3, 2, true, true, true, true}};
    const auto& t = table[p];
    g.nearChunks = t.near; g.farBlocks = t.far; g.farDetail = t.detail; g.renderScale = t.scale; g.shadows = t.shadows; g.clouds = t.clouds;
    g.mist = t.mist; g.reflections = t.reflections; g.parallax = t.parallax; g.bushyLeaves = t.bushy;
    graphics = g;
}

int Settings::guessPreset(const std::string& gpu) {
    auto has = [&](const char* s) { return gpu.find(s) != std::string::npos; };
    if (has("llvmpipe") || has("softpipe") || has("HD Graphics") || has("UHD Graphics")) return 0;
    if (has("Iris") || has("Radeon(TM) Graphics") || has("Radeon Graphics") || has("Vega") || has("GTX 9") || has("GTX 10") || has("MX")) return 1;
    return 2;
}

namespace {

// Every setting once, for reading and writing alike.
struct Visitor {
    std::map<std::string, std::string>* values;
    bool writing;
    void operator()(const char* name, float& v) const { if (writing) { std::ostringstream o; o << v; (*values)[name] = o.str(); } else if (auto i = values->find(name); i != values->end()) { std::istringstream(i->second) >> v; } }
    void operator()(const char* name, int& v) const { if (writing) (*values)[name] = std::to_string(v); else if (auto i = values->find(name); i != values->end()) { std::istringstream(i->second) >> v; } }
    void operator()(const char* name, bool& v) const { int n = v; (*this)(name, n); v = n != 0; }
};
void visit(Settings& s, const Visitor& f) {
    f("preset", s.preset); f("tuning", s.tuning);
    f("view_chunks", s.graphics.nearChunks); f("view_far_blocks", s.graphics.farBlocks); f("far_detail", s.graphics.farDetail); f("skip_hidden", s.graphics.skipHidden); f("render_scale", s.graphics.renderScale);
    f("shadows", s.graphics.shadows); f("clouds", s.graphics.clouds); f("mist", s.graphics.mist); f("reflections", s.graphics.reflections); f("parallax", s.graphics.parallax);
    f("smoothing", s.graphics.smoothing); f("bushy_leaves", s.graphics.bushyLeaves); f("bloom", s.graphics.bloom); f("swaying_plants", s.graphics.sway); f("debug_view", s.graphics.debugView); f("gamma", s.graphics.gamma);
    f("field_of_view", s.fov); f("sensitivity", s.sensitivity); f("interface_scale", s.scale); f("volume", s.volume); f("music", s.music);
    f("invert_mouse", s.invertY); f("view_bobbing", s.bobbing); f("vsync", s.vsync); f("fullscreen", s.fullscreen);
    for (size_t i = 0; i < s.keys.size(); ++i) f((std::string("key_") + kActions[i].name).c_str(), s.keys[i]);
}

}  // namespace

bool Settings::load() {
    const auto file = readFile(userDataDir() / "settings.txt");
    if (file) read({reinterpret_cast<const char*>(file->data()), file->size()});
    return file.has_value();
}

void Settings::read(std::string_view lines) {
    std::map<std::string, std::string> values;
    std::istringstream in{std::string(lines)};
    for (std::string line; std::getline(in, line);)
        if (const size_t at = line.find('='); at != std::string::npos) values[line.substr(0, at)] = line.substr(at + 1);
    visit(*this, {&values, false});
    auto limit = [](auto& v, auto low, auto high) { v = std::clamp(v, low, high); };
    limit(preset, 0, 5); limit(graphics.nearChunks, 3, 24); limit(graphics.debugView, 0, 7); limit(graphics.farBlocks, 0, 16384); limit(graphics.farDetail, 0.5f, 4.f); limit(graphics.renderScale, 0.5f, 2.f);
    limit(graphics.shadows, 0, 3); limit(graphics.clouds, 0, 2); limit(graphics.gamma, 1.5f, 3.f);
    limit(fov, 40.f, 110.f); limit(sensitivity, 0.05f, 5.f); limit(scale, 0.6f, 1.6f); limit(volume, 0.f, 1.f); limit(music, 0.f, 1.f);
    for (int& k : keys) limit(k, 0, 1099);
}

void Settings::save() const {
    std::map<std::string, std::string> values;
    Settings copy = *this;
    visit(copy, {&values, true});
    std::string out;
    for (const auto& [k, v] : values) out += k + "=" + v + "\n";
    writeFile(userDataDir() / "settings.txt", reinterpret_cast<const uint8_t*>(out.data()), out.size());
}

}  // namespace bc
