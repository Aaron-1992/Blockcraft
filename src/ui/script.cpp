#include "ui/script.h"

#include <GLFW/glfw3.h>

#include <cstdio>
#include <sstream>

#include "core/files.h"
#include "ui/app.h"

namespace bc {
namespace {

int keyOf(const std::string& n) {
    if (n.size() == 1 && n[0] >= 'a' && n[0] <= 'z') return GLFW_KEY_A + (n[0] - 'a');
    if (n.size() == 1 && n[0] >= '0' && n[0] <= '9') return GLFW_KEY_0 + (n[0] - '0');
    if (n.size() > 1 && n[0] == 'f') return GLFW_KEY_F1 + std::stoi(n.substr(1)) - 1;
    static const std::pair<const char*, int> names[] = {{"space", GLFW_KEY_SPACE}, {"shift", GLFW_KEY_LEFT_SHIFT}, {"ctrl", GLFW_KEY_LEFT_CONTROL}, {"escape", GLFW_KEY_ESCAPE}, {"enter", GLFW_KEY_ENTER}, {"left", kMouseButton}, {"right", kMouseButton + 1}, {"middle", kMouseButton + 2}};
    for (const auto& [name, key] : names) if (n == name) return key;
    return 0;
}

}  // namespace

Script::Script(const std::string& file) {
    const auto text = readFile(file);
    if (!text) { std::fprintf(stderr, "Cannot read %s\n", file.c_str()); return; }
    std::istringstream in(std::string(text->begin(), text->end()));
    for (std::string l; std::getline(in, l);) if (!l.empty() && l[0] != '#') lines_.push_back(l);
    ok_ = true;
}

bool Script::step(App& app) {
    Input& in = app.input();
    for (const int k : release_) { in.held[size_t(k)] = false; in.released[size_t(k)] = true; }
    release_.clear();
    if (wait_ > 0) { --wait_; return true; }
    if (measuring_) {
        std::printf("  %.1f ms per picture", (Window::time() - measured_) * 1000 / measuring_);
        for (const auto& [name, mean] : app.timer().results()) {
            std::printf(", %s %.1f", name.c_str(), double(mean.ms));
            if (mean.triangles > 1000) std::printf(" (%.0fk triangles)", double(mean.triangles / 1000));
        }
        std::printf("\n");
        std::fflush(stdout);
        measuring_ = 0;
    }
    if (Window::time() < until_) return true;
    while (at_ < lines_.size()) {
        std::istringstream words(lines_[at_]);
        std::string what, a;
        words >> what;
        Session* s = app.session();
        auto press = [&](int k, bool hold) { in.held[size_t(k)] = in.pressed[size_t(k)] = true; in.typedKeys.push_back(k); if (!hold) release_.push_back(k); };
        if (what == "until") {
            if (app.place() != App::Place::Playing) return true;   // look again next frame
            ++at_;
            continue;
        }
        ++at_;
        if (what == "frametime") words >> frameTime_;
        else if (what == "world") { unsigned seed = 0; words >> seed >> a; app.enter({.name = "Test", .seed = seed, .mode = a == "creative" ? GameMode::Creative : GameMode::Survival}); }
        else if (what == "wait") { words >> wait_; --wait_; return true; }
        else if (what == "pause") { double seconds = 0; words >> seconds; until_ = Window::time() + seconds; return true; }
        else if (what == "key") { std::string how; words >> a >> how; const int k = keyOf(a); if (how == "up") release_.push_back(k); else press(k, how == "down"); return true; }
        else if (what == "mouse" || what == "click") {
            float x = 0, y = 0;
            words >> x >> y;
            in.mouse = {x * 0.001f * float(app.width()), y * 0.001f * float(app.height())};
            if (what == "click") press(kMouseButton, false);
            return true;
        } else if (what == "text") { std::getline(words >> std::ws, a); for (size_t at = 0; at < a.size();) in.text += char32_t(nextChar(a, at)); return true; }
        else if (what == "scroll") { words >> in.scroll; return true; }
        else if (what == "shot") { words >> a; app.wantPicture(a); return true; }
        else if (what == "measure") { words >> measuring_; app.timer().enabled = true; app.timer().restart(); measured_ = Window::time(); wait_ = measuring_ - 1; return true; }
        else if (what == "settle") { float seconds = 60; words >> seconds; app.settle(seconds); }
        else if (what == "print") { if (s) for (const std::string& l : app.details()) std::printf("  %s\n", l.c_str()); }
        else if (what == "quality") { words >> a; for (int k = 0; k < 4; ++k) { std::string n = Settings::kPresets[k]; n[0] = char(n[0] + 32); if (n == a) app.settings().applyPreset(k); } app.applySettings(); }
        else if (what == "set") { std::string value; words >> a >> value; app.settings().read(a + "=" + value); app.applySettings(); }
        else if (!s) { std::printf("'%s' needs a world\n", what.c_str()); result_ = 1; }
        else if (what == "look") { float y = 0, p = 0; words >> y >> p; s->player.yaw = radians(y); s->player.pitch = radians(p); }
        else if (what == "tp") { DVec3 p; words >> p.x >> p.y >> p.z; s->player.place(p); }
        else if (what == "time") words >> s->time;
        else if (what == "weather") { words >> a; Weather& w = s->weather; w.rainy = a != "clear"; w.stormy = a == "storm"; w.rain = w.overcast = w.wetness = w.rainy ? 1.f : 0.f; w.left = 20000; }
        else if (what == "give") { int n = 1; words >> a >> n; if (!item(a)) { std::printf("There is no item %s\n", a.c_str()); result_ = 1; } else s->player.inventory.add(stackOf(a, n)); }
        else if (what == "spawn") {
            words >> a;
            const Vec3 d = s->player.direction();
            for (int k = 0; k < int(Creature::Count); ++k) if (a == speciesOf(Creature(k)).name) s->creatures.spawn(Creature(k), s->player.body.pos + normalize(Vec3{d.x, 0, d.z}) * 4.f + Vec3{0, 0.5f, 0}, true);
        } else if (what == "block") { IVec3 p; words >> p.x >> p.y >> p.z >> a; s->world.setBlock(p, itemInfo(item(a)).places); }
        else if (what == "mode") { words >> a; s->player.mode = a == "creative" ? GameMode::Creative : GameMode::Survival; }
        else if (what == "heal") { s->player.health = s->player.hunger = 20; }
        else if (what == "expect") {
            words >> a;
            bool holds = a == "alive" ? !s->player.dead() : a == "dead" ? s->player.dead() : false;
            if (a == "holding") { std::string n; words >> n; holds = s->player.inventory.count(item(n)) > 0; }
            if (a == "aiming") { std::string n; words >> n; holds = s->player.target && blockOf(s->player.target->state).name == n; }
            if (!holds) { std::printf("Not as expected: %s\n", lines_[at_ - 1].c_str()); result_ = 1; }
        } else { std::printf("Unknown command: %s\n", what.c_str()); result_ = 1; }
    }
    return false;
}

}  // namespace bc
