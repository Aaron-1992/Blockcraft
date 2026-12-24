#include "ui/menus.h"

#include <GLFW/glfw3.h>

#include <chrono>
#include <cmath>
#include <ctime>
#include <random>

#include "core/version.h"

namespace bc {
namespace {

std::string when(int64_t seconds) {
    const auto t = std::time_t(seconds);
    char text[64] = "";
    if (const std::tm* local = std::localtime(&t)) std::strftime(text, sizeof text, "%d.%m.%Y %H:%M", local);
    return text;
}
std::string number(float v, int digits = 0) { char t[32]; std::snprintf(t, sizeof t, "%.*f", digits, double(v)); return t; }

constexpr const char* kSplashes[] = {"Rivers that reach the sea!", "Every world is a planet!", "Mind the walkers!", "The machines remember", "Something walks in the deep", "Now in C++!", "16 by 16 is plenty!", "Dig deeper!", "Real sheep noises!", "Trees fall over!", "Walk to that mountain!",
                                     "Eat your carrots!", "The Deep is waiting!", "Follow the wisps!", "Shiny copper!", "Do not dig straight down!", "Weather permitting!", "Look, floating islands!"};

}  // namespace

Menus::Menus(const std::string& gpu) : gpu_(gpu), splash_(kSplashes[std::random_device{}() % std::size(kSplashes)]) {}

void Menus::rollSeed() { seed_ = std::to_string(std::random_device{}() % 1000000000u); }

void Menus::show(Page p) {
    if (p == Page::Settings && page_ != Page::Settings) before_ = page_;
    if (page_ == Page::Create && p != Page::Create) preview.close();
    page_ = p;
    scroll_ = 0;
    sure_ = false;
    key_ = -1;
    if (p == Page::Worlds) { list_ = listWorlds(); chosen_ = 0; if (list_.empty()) page_ = Page::Create; }
    if (page_ == Page::Create) { name_ = "New World"; mode_ = 0; rollSeed(); }
}

void Menus::back() {
    if (key_ >= 0) { key_ = -1; return; }
    if (page_ == Page::Settings) { page_ = before_; return; }
    if (page_ == Page::Create && !list_.empty()) { show(Page::Worlds); return; }
    if (page_ == Page::Worlds || page_ == Page::Create) show(Page::Title);
}

void Menus::heading(Ui& ui, const std::string& text) { ui.paint.text({ui.paint.width() * 0.5f, 26}, text, 28, theme::text, Align::Centre, true); }

Menus::Wish Menus::draw(Ui& ui, Settings& s, Input& input, const gl::Texture& picture, float time) {
    Painter& p = ui.paint;
    const float W = p.width(), H = p.height();
    const bool inGame = page_ == Page::Pause || page_ == Page::Dead || (page_ == Page::Settings && (before_ == Page::Pause || before_ == Page::Dead));
    if (inGame) p.box({0, 0, W, H}, page_ == Page::Dead ? 0x50080690 : 0x0000008C);
    else {
        if (picture.width > 1) {   // the title picture, drifting slowly
            const float want = W / H, have = float(picture.width) / float(picture.height), zoom = 0.94f - 0.03f * std::sin(time * 0.05f);
            const float w = (want < have ? want / have : 1.f) * zoom, h = (want < have ? 1.f : have / want) * zoom;
            p.image({0, 0, W, H}, picture, {(1 - w) * (0.5f + 0.45f * std::sin(time * 0.035f)), (1 - h) * (0.5f + 0.3f * std::cos(time * 0.028f)), w, h});
        } else p.gradient({0, 0, W, H}, 0x4C7FB0FF, 0x1A2A1CFF);
        if (page_ != Page::Title) p.box({0, 0, W, H}, 0x000000A8);
        else p.gradient({0, 0, W, H * 0.45f}, 0x00000070, 0x00000000);
    }
    switch (page_) {
        case Page::Title: return title(ui, time);
        case Page::Worlds: return worlds(ui);
        case Page::Create: return create(ui);
        case Page::Settings: return settings(ui, s, input);
        case Page::Pause: return pause(ui);
        case Page::Dead: return dead(ui);
    }
    return Wish::None;
}

Menus::Wish Menus::title(Ui& ui, float time) {
    Painter& p = ui.paint;
    const float W = p.width(), H = p.height(), x = W * 0.5f, wide = 400;
    p.logo(x, H * 0.12f, std::min(760.f, W - 80));
    p.text({x + std::min(760.f, W - 80) * 0.36f, H * 0.12f + 104}, splash_, 20.f + 1.2f * std::sin(time * 5.f), 0xFFFF40FF, Align::Centre, true);
    const float y = H * 0.45f;
    if (ui.button({x - wide * 0.5f, y, wide, 42}, "Singleplayer")) show(Page::Worlds);
    if (ui.button({x - wide * 0.5f, y + 54, wide * 0.5f - 5, 42}, "Settings")) show(Page::Settings);
    if (ui.button({x + 5, y + 54, wide * 0.5f - 5, 42}, "Quit Game")) return Wish::Quit;
    p.text({8, H - 26}, std::string("Blockcraft ") + kVersionName, 17, 0xFFFFFFFF, Align::Left, true);
    p.text({W - 8, H - 26}, "Not affiliated with Mojang", 17, 0xFFFFFFFF, Align::Right, true);
    return Wish::None;
}

Menus::Wish Menus::worlds(Ui& ui) {
    Painter& p = ui.paint;
    const float W = p.width(), H = p.height(), wide = std::min(760.f, W - 40), x = (W - wide) * 0.5f;
    heading(ui, "Select World");
    const Rect area{x, 74, wide, H - 74 - 124};
    p.box({0, area.y - 6, W, area.h + 12}, 0x00000070);
    const float off = ui.startScroll(area, float(list_.size()) * 72.f, scroll_);
    Wish wish = Wish::None;
    for (int k = 0; k < int(list_.size()); ++k) {
        const WorldInfo& w = list_[size_t(k)];
        const Rect row{area.x, area.y + float(k) * 72.f - off, area.w - 16, 66};
        if (row.y > area.y + area.h || row.y + row.h < area.y) continue;
        const bool hot = ui.hovers(row), on = chosen_ == k;
        if (on || hot) p.frame(row, on ? 0xFFFFFFFF : 0xFFFFFF60, 2);
        if (on) p.box(row, 0x00000080);
        p.item({row.x + 10, row.y + 9, 48, 48}, item(w.mode == GameMode::Creative ? "grass_block" : "crafting_table"));
        p.text({row.x + 72, row.y + 9}, w.name, 20, theme::text, Align::Left, true);
        p.text({row.x + 72, row.y + 36}, std::string(w.mode == GameMode::Creative ? "Creative Mode" : "Survival Mode") + ", seed " + std::to_string(w.seed), 16, theme::dim, Align::Left, true);
        p.text({row.x + row.w - 14, row.y + 36}, when(w.played), 16, theme::dim, Align::Right, true);
        if (hot && ui.clicked()) { if (on) { world = w; wish = Wish::Play; } chosen_ = k; sure_ = false; }   // a second click plays
    }
    ui.endScroll();
    const float half = 300, left = W * 0.5f - half - 5, right = W * 0.5f + 5, y = H - 106;
    const bool any = chosen_ < int(list_.size());
    if (ui.button({left, y, half, 40}, "Play Selected World", any) && any) { world = list_[size_t(chosen_)]; wish = Wish::Play; }
    if (ui.button({right, y, half, 40}, "Create New World")) show(Page::Create);
    else if (ui.button({left, y + 50, half, 40}, sure_ ? "Really delete it for ever?" : "Delete", any) && any) {
        if (sure_) { deleteWorld(list_[size_t(chosen_)]); show(Page::Worlds); }
        else sure_ = true;
    } else if (ui.button({right, y + 50, half, 40}, "Back")) show(Page::Title);
    return wish;
}

Menus::Wish Menus::create(Ui& ui) {
    Painter& p = ui.paint;
    const float W = p.width(), H = p.height(), side = std::min({H - 230.f, W * 0.46f, 460.f}), left = 380, x = std::round((W - left - side - 40) * 0.5f), mx = x + left + 40, top = 84;
    heading(ui, "Create New World");
    p.text({x, top}, "World Name", 17, theme::dim, Align::Left, true);
    bool go = ui.textField({x, top + 24, left, 38}, name_, "Name of the world", 32);
    p.text({x, top + 78}, "Seed", 17, theme::dim, Align::Left, true);
    go |= ui.textField({x, top + 102, left - 130, 38}, seed_, "any text or number", 32);
    if (ui.button({x + left - 120, top + 102, 120, 38}, "Random")) rollSeed();
    ui.choice({x, top + 160, left, 40}, "Game Mode", mode_, {"Survival", "Creative"});
    p.text({x, top + 208}, mode_ ? "Every block, flying, no danger." : "Gather, craft, eat, stay alive.", 16, theme::dim, Align::Left, true);
    const uint32_t seed = seedOf(seed_.empty() ? "0" : seed_);
    preview.show(seed);
    preview.draw(ui, {mx, top + 24, side, side});
    p.text({mx, top}, "Map of the planet", 17, theme::dim, Align::Left, true);
    float line = top + 248;
    for (const std::string& t : p.wrap("Click on the map to choose where you start. Turn the wheel to come closer, drag to move.", 16, left)) { p.text({x, line}, t, 16, theme::dim, Align::Left, true); line += 21; }
    if (preview.start()) p.text({x, line + 8}, "Start: " + std::to_string(preview.start()->x) + ", " + std::to_string(preview.start()->z), 16, theme::accent, Align::Left, true);
    if (!preview.facts().empty()) p.text({x, line + 32}, preview.facts(), 16, theme::dim, Align::Left, true);
    const float half = 300, y = H - 62;
    go |= ui.button({W * 0.5f - half - 5, y, half, 42}, "Create New World");
    if (ui.button({W * 0.5f + 5, y, half, 42}, "Back")) { back(); return Wish::None; }
    if (!go) return Wish::None;
    world = newWorld(name_, std::to_string(seed), mode_ ? GameMode::Creative : GameMode::Survival);
    world.seed = seed;
    world.start = preview.start();
    return Wish::Play;
}

Menus::Wish Menus::settings(Ui& ui, Settings& s, Input& input) {
    Painter& p = ui.paint;
    const float W = p.width(), H = p.height(), column = std::min(370.f, W * 0.5f - 24), left = W * 0.5f - column - 6;
    heading(ui, "Settings");
    static constexpr const char* tabs[5] = {"Video", "Effects", "Sound", "Controls", "Interface"};
    const float each = (column * 2 + 12 - 4 * 8) / 5;
    for (int k = 0; k < 5; ++k)
        if (ui.button({left + float(k) * (each + 8), 66, each, 36}, tabs[k], true, tab_ == k)) { tab_ = k; scroll_ = 0; key_ = -1; }
    const Rect area{left - 4, 116, column * 2 + 34, H - 116 - 72};
    p.box({0, area.y - 6, W, area.h + 12}, 0x00000070);
    const int rows[5] = {6, 5, 1, 2 + (int(s.keys.size()) + 1) / 2, 2};
    const float off = ui.startScroll(area, float(rows[tab_]) * 50.f + 10, scroll_);
    int at = 0;
    auto cell = [&] { const Rect r{left + float(at % 2) * (column + 12), area.y + 6 + float(at / 2) * 50.f - off, column, 40}; ++at; return r; };
    bool changed = false, custom = false;
    GraphicsOptions& g = s.graphics;
    if (tab_ == 0) {
        int preset = s.preset;
        if (ui.choice(cell(), "Quality", preset, {Settings::kPresets, Settings::kPresets + 5 + (s.preset == 5)})) { s.applyPreset(preset % 5); s.tuning = false; changed = true; }
        float near = float(g.nearChunks * kChunk), far = float(g.farBlocks) / 1024.f, scale = g.renderScale * 100.f, fov = s.fov, gamma = g.gamma, detail = g.farDetail;
        if (ui.slider(cell(), "Render Distance", near, 96, 640, 32, number(near) + " blocks")) { g.nearChunks = int(near) / kChunk; custom = true; }
        if (ui.slider(cell(), "Distant Land", far, 0, 12, 1, far > 0 ? number(far * 1024.f) + " blocks" : "OFF")) { g.farBlocks = int(far) * 1024; custom = true; }
        if (ui.slider(cell(), "Distant Detail", detail, 0.5f, 4, 0.5f, number(detail, 1))) { g.farDetail = detail; custom = true; }
        if (ui.slider(cell(), "Resolution", scale, 50, 200, 5, number(scale) + " %")) { g.renderScale = scale / 100.f; custom = true; }
        if (ui.slider(cell(), "Field of View", fov, 50, 100, 1, number(fov) + " degrees")) { s.fov = fov; changed = true; }
        if (ui.slider(cell(), "Brightness", gamma, 1.7f, 2.8f, 0.05f, number((gamma - 1.7f) / 1.1f * 100) + " %")) { g.gamma = gamma; changed = true; }
        changed |= ui.toggle(cell(), "Fullscreen", s.fullscreen);
        changed |= ui.toggle(cell(), "VSync", s.vsync);
        custom |= ui.toggle(cell(), "Smooth Edges", g.smoothing);
        const Rect r = cell();
        p.text({r.x + 4, r.y + 12}, "Graphics card: " + gpu_, 14, theme::dim, Align::Left, true);
    } else if (tab_ == 1) {
        custom |= ui.choice(cell(), "Shadows", g.shadows, {"OFF", "Simple", "Good", "Fine"});
        custom |= ui.choice(cell(), "Clouds", g.clouds, {"OFF", "Simple", "Good"});
        custom |= ui.toggle(cell(), "Mist and Sunbeams", g.mist);
        custom |= ui.toggle(cell(), "Reflections", g.reflections);
        custom |= ui.toggle(cell(), "Depth in Textures", g.parallax);
        custom |= ui.toggle(cell(), "Bushy Leaves", g.bushyLeaves);
        custom |= ui.toggle(cell(), "Glow", g.bloom);
        changed |= ui.toggle(cell(), "Swaying Plants", g.sway);
    } else if (tab_ == 2) {
        float volume = s.volume * 100, music = s.music * 100;
        if (ui.slider(cell(), "Sounds", volume, 0, 100, 5, volume > 0 ? number(volume) + " %" : "OFF")) { s.volume = volume / 100; changed = true; }
        if (ui.slider(cell(), "Music", music, 0, 100, 5, music > 0 ? number(music) + " %" : "OFF")) { s.music = music / 100; changed = true; }
    } else if (tab_ == 3) {
        float speed = s.sensitivity * 100;
        if (ui.slider(cell(), "Mouse Speed", speed, 10, 300, 5, number(speed) + " %")) { s.sensitivity = speed / 100; changed = true; }
        changed |= ui.toggle(cell(), "Invert Mouse", s.invertY);
        if (key_ >= 0)   // the next key or button is taken
            for (int k = 1; k < int(input.pressed.size()); ++k)
                if (input.pressed[size_t(k)]) {
                    if (k != GLFW_KEY_ESCAPE) { s.keys[size_t(key_)] = k; changed = true; }
                    input.pressed.reset();
                    key_ = -1;
                    break;
                }
        for (int k = 0; k < int(s.keys.size()); ++k)
            if (ui.button(cell(), std::string(kActions[k].label) + ": " + (key_ == k ? "> press a key <" : Window::keyName(s.keys[size_t(k)])), true, key_ == k)) key_ = k;
    } else {
        float size = s.scale * 100;
        if (ui.slider(cell(), "Interface Size", size, 70, 150, 5, number(size) + " %")) { s.scale = size / 100; changed = true; }
        changed |= ui.toggle(cell(), "View Bobbing", s.bobbing);
    }
    ui.endScroll();
    if (custom) { s.preset = 5; s.tuning = false; changed = true; }
    if (ui.button({W * 0.5f - 305, H - 58, 300, 42}, "Reset to Defaults")) {
        Settings fresh;
        fresh.applyPreset(Settings::guessPreset(gpu_));
        s = fresh;
        changed = true;
    }
    if (ui.button({W * 0.5f + 5, H - 58, 300, 42}, "Done")) { s.save(); back(); }
    if (changed) s.save();
    return changed ? Wish::Changed : Wish::None;
}

Menus::Wish Menus::pause(Ui& ui) {
    Painter& p = ui.paint;
    const float w = 400, x = p.width() * 0.5f - w * 0.5f, y = p.height() * 0.36f;
    p.text({p.width() * 0.5f, y - 62}, "Game Menu", 30, theme::text, Align::Centre, true);
    if (ui.button({x, y, w, 42}, "Back to Game")) return Wish::Resume;
    if (ui.button({x, y + 54, w, 42}, "Settings")) show(Page::Settings);
    else if (ui.button({x, y + 108, w, 42}, "Save and Quit to Title")) return Wish::Leave;
    return Wish::None;
}

Menus::Wish Menus::dead(Ui& ui) {
    Painter& p = ui.paint;
    const float w = 400, x = p.width() * 0.5f - w * 0.5f, y = p.height() * 0.46f;
    p.text({p.width() * 0.5f, y - 120}, "You died!", 60, theme::text, Align::Centre, true);
    p.text({p.width() * 0.5f, y - 34}, "Your things lie where you fell.", 18, theme::dim, Align::Centre, true);
    if (ui.button({x, y + 16, w, 42}, "Respawn")) return Wish::Respawn;
    if (ui.button({x, y + 70, w, 42}, "Save and Quit to Title")) return Wish::Leave;
    return Wish::None;
}

}  // namespace bc
