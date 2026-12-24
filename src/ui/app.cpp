#include "ui/app.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <sstream>
#include <ctime>
#include <thread>

#include "core/files.h"
#include "core/log.h"
#include "core/version.h"
#include "stb/stb_image.h"
#include "ui/script.h"
#include "world/shapes.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_image_write.h"

namespace bc {

App::App(const StartOptions& o) : start_(o) {
    const bool known = settings_.load();
    WindowConfig config;
    config.width = o.width ? o.width : 1280;
    config.height = o.height ? o.height : 720;
    config.fullscreen = settings_.fullscreen && !o.headless;
    config.vsync = settings_.vsync;
    config.headless = o.headless;
    window_ = std::make_unique<Window>(config);
    if (!window_->ok() || !gl::init(o.verbose)) {
        problem_ = "Blockcraft needs a graphics card and a driver with OpenGL 4.5.\n\nA newer driver from the maker of the card may help.";
        return;
    }
    gpu_ = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    if (!known) settings_.applyPreset(Settings::guessPreset(gpu_));
    jobs_ = std::make_unique<JobSystem>();
    audio_ = std::make_unique<Audio>(*jobs_, gl::assets(), o.headless);
    renderer_ = std::make_unique<Renderer>(*jobs_);
    painter_ = std::make_unique<Painter>(renderer_->textures(), renderer_->models());
    ui_ = std::make_unique<Ui>(*painter_);
    ui_->onClick = [this] { audio_->click(); };
    menus_ = std::make_unique<Menus>(gpu_);
    if (const auto file = readFile(gl::assets() / "title.jpg")) {
        int w = 0, h = 0, n = 0;
        if (uint8_t* px = stbi_load_from_memory(file->data(), int(file->size()), &w, &h, &n, 4)) {
            titlePicture_.make2D(GL_RGBA8, w, h);
            glTextureSubImage2D(titlePicture_.id(), 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
            stbi_image_free(px);
        }
    }
    applySettings();
    if (gl::brokenShaders()) problem_ = "The graphics driver does not accept a part of the picture.\n\nWhat it says is written in " + utf8(userDataDir() / "log.txt");
}

App::~App() {
    leave();
    if (jobs_) { jobs_->clear(); jobs_->waitIdle(); }
}

void App::applySettings() {
    renderer_->setOptions(settings_.graphics);
    if (session_) session_->world.setRadius(settings_.graphics.nearChunks);
    window_->setFullscreen(settings_.fullscreen);
    window_->setVsync(settings_.vsync);
    audio_->setVolume(settings_.volume, settings_.music);
}

int App::run() {
    std::unique_ptr<Script> script;
    if (!start_.script.empty()) {
        script = std::make_unique<Script>(start_.script);
        if (!script->ok()) return 2;
    }
    double last = Window::time();
    while (window_->open()) {
        window_->poll();
        const double now = Window::time();
        float dt = float(std::clamp(now - last, 0.0, 0.25));
        frames_.push_back(float(now - last));
        if (frames_.size() > 120) frames_.pop_front();
        last = now;
        if (script) {
            if (!script->step(*this)) break;
            if (script->frameTime() > 0) dt = script->frameTime();
        }
        frame(dt);
        window_->present();
    }
    return script ? script->result() : 0;
}

// --- one frame -------------------------------------------------------------------------------------------------------

void App::frame(float dt) {
    clock_ += dt;
    sinceStart_ += dt;
    const int w = std::max(window_->width, 16), h = std::max(window_->height, 16);
    renderer_->beginFrame();
    painter_->begin(w, h, settings_.scale);
    const bool playing = place_ == Place::Playing && over_ == Over::None;
    window_->lockMouse(playing && window_->focused());
    ui_->begin(window_->input, !playing);
    if (place_ == Place::Playing) play(dt);
    if (place_ == Place::Loading) loading(dt);
    if (place_ == Place::Title || over_ == Over::Pause || over_ == Over::Dead) {
        if (place_ == Place::Title) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glClearColor(0, 0, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT);
            Listener l;
            l.mood = Listener::Mood::Title;
            audio_->setListener(l);
        }
        const bool escape = window_->input.hit(GLFW_KEY_ESCAPE) && !menus_->capturing();
        const Menus::Wish wish = menus_->draw(*ui_, settings_, window_->input, titlePicture_, clock_);
        if (escape) {
            if (over_ == Over::Pause && menus_->page() == Menus::Page::Pause) over_ = Over::None;
            else menus_->back();
        }
        switch (wish) {
            case Menus::Wish::Play: {
                const uint32_t seed = menus_->world.seed;
                auto known = menus_->preview.atlas(seed);
                auto running = menus_->preview.takeTask(seed);
                enter(menus_->world, std::move(known), std::move(running));
                menus_->show(Menus::Page::Title);   // for the next time
                break;
            }
            case Menus::Wish::Resume: over_ = Over::None; break;
            case Menus::Wish::Leave: leave(); menus_->show(Menus::Page::Title); break;
            case Menus::Wish::Quit: window_->close(); break;
            case Menus::Wish::Respawn:
                session_->respawn();
                over_ = Over::None;
                if (!session_->loaded()) { loading_ = std::make_unique<Loading>(Loading{session_->info, nullptr}); place_ = Place::Loading; }   // home is far away
                break;
            case Menus::Wish::Changed: applySettings(); break;
            case Menus::Wish::None: break;
        }
    }
    if (window_->input.hit(settings_.keys[size_t(Action::Screenshot)]) && !menus_->capturing() && !ui_->typing()) {
        char name[64];
        std::snprintf(name, sizeof name, "%lld_%d.png", static_cast<long long>(std::time(nullptr)), ++shotNumber_);
        const auto folder = userDataDir() / "screenshots";
        std::error_code ec;
        std::filesystem::create_directories(folder, ec);
        if (savePicture(folder / name) && session_) session_->say("Saved to " + utf8(folder / name));
    }
    ui_->end();
    painter_->end(renderer_->stream());
    renderer_->endFrame();
    if (const std::string file = std::exchange(wantedPicture_, {}); !file.empty()) {
        const bool good = savePicture(file);
        std::printf("%s%s\n", good ? "" : "Cannot write ", file.c_str());
    }
}

// --- entering and leaving a world ------------------------------------------------------------------------------------

void App::enter(const WorldInfo& w, std::shared_ptr<const Atlas> known, std::unique_ptr<PlanetTask> running) {
    leave();
    ui_->stopTyping();
    loading_ = std::make_unique<Loading>();
    loading_->info = w;
    place_ = Place::Loading;
    // worlds that are not saved (scripts) share the planets of tools/worldmap
    const auto file = w.folder.empty() ? std::filesystem::temp_directory_path() / ("blockcraft-atlas-" + std::to_string(w.seed) + ".bin") : w.folder / "planet.bin";
    if (running) {   // the menu has begun already
        loading_->planet = std::move(running);
        return;
    }
    loading_->planet = std::make_unique<PlanetTask>();
    PlanetTask* t = loading_->planet.get();
    t->seed = w.seed;
    t->atlas = std::async(std::launch::async, [t, known, file]() -> std::shared_ptr<const Atlas> {
        if (known) { known->save(file); return known; }
        if (auto a = Atlas::load(file, t->seed)) return a;
        auto a = Atlas::simulate(t->seed, &t->progress);
        if (a) a->save(file);
        return a;
    });
}

void App::leave() {
    if (loading_ && loading_->planet && loading_->planet->atlas.valid()) { loading_->planet->progress.cancel = true; loading_->planet->atlas.wait(); }
    loading_.reset();
    if (session_) {
        container_.close(*session_);
        renderer_->setWorld(nullptr);
        session_.reset();   // saves
    }
    place_ = Place::Title;
    over_ = Over::None;
}

void App::loading(float dt) {
    Loading& l = *loading_;
    float done = 0;
    std::string stage;
    if (!session_) {
        done = 0.7f * l.planet->progress.fraction.load();
        stage = l.planet->progress.stage.load();
        if (l.planet->atlas.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            const std::shared_ptr<const Atlas> atlas = l.planet->atlas.get();
            const auto file = l.info.folder / "planet.bin";
            std::error_code ec;
            if (!l.info.folder.empty() && !std::filesystem::exists(file, ec)) jobs_->submit(0.f, [atlas, file] { atlas->save(file); });
            session_ = std::make_unique<Session>(l.info, atlas, *jobs_);
            session_->world.setRadius(settings_.graphics.nearChunks);
            renderer_->setWorld(&session_->world);
            prepared_ = 0;
        }
    } else {
        l.waited += dt;
        const bool ground = session_->loaded();
        const float land = session_->world.progress(session_->player.eye(), std::min(settings_.graphics.nearChunks, 5));
        prepared_ = land * renderer_->prepare(sceneFor(0), window_->width, window_->height);   // the renderer only knows of land that is there
        done = 0.7f + 0.3f * prepared_;
        stage = "Building the land around you";
        if (ground && (prepared_ > 0.97f || (prepared_ > 0.6f && l.waited > 12.f))) {
            loading_.reset();
            place_ = Place::Playing;
            over_ = Over::None;
            slow_ = fine_ = 0;
            camera_ = 0;
            if (session_->ticks() < 5 && !session_->player.creative()) hud_.hint("Break wood with your hands, then open the inventory with " + Window::keyName(settings_.keys[size_t(Action::Inventory)]), 12);
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(start_.headless ? 1 : 4));   // leaves the processor to the workers
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glClearColor(0.03f, 0.04f, 0.055f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    Painter& p = *painter_;
    const float W = p.width(), H = p.height(), w = 420;
    if (titlePicture_.width > 1) { p.image({0, 0, W, H}, titlePicture_, {0.03f, 0.03f, 0.94f, 0.94f}); p.box({0, 0, W, H}, 0x05070AC8); }
    p.text({W * 0.5f, H * 0.40f}, l.info.name, 34, theme::text, Align::Centre, true);
    p.text({W * 0.5f, H * 0.50f}, stage, 18, theme::dim, Align::Centre, true);
    const Rect bar{W * 0.5f - w * 0.5f, H * 0.56f, w, 14};
    p.box({bar.x - 3, bar.y - 3, bar.w + 6, bar.h + 6}, 0x000000FF);
    p.box(bar, 0x2A2C31FF);
    p.box({bar.x, bar.y, bar.w * std::clamp(done, 0.f, 1.f), bar.h}, 0x7DB347FF);
    p.bevel({bar.x, bar.y, bar.w * std::clamp(done, 0.f, 1.f), bar.h}, 0xFFFFFF50, 0x00000050);
}

// --- playing ---------------------------------------------------------------------------------------------------------

Controls App::controls(float dt) {
    Controls c;
    if (commandOpen_) return c;
    const Input& in = window_->input;
    auto down = [&](Action a) { return in.down(settings_.keys[size_t(a)]); };
    auto hit = [&](Action a) { return in.hit(settings_.keys[size_t(a)]); };
    c.move = {float(down(Action::Right)) - float(down(Action::Left)), float(down(Action::Forward)) - float(down(Action::Back))};
    const float speed = 0.0022f * settings_.sensitivity * (fov_ / 70.f) * (1.f - 0.65f * zoomT_);
    c.look = {in.mouseMove.x * speed, in.mouseMove.y * speed * (settings_.invertY ? 1.f : -1.f)};
    c.jump = down(Action::Jump);
    c.jumped = hit(Action::Jump);
    c.sneak = down(Action::Sneak);
    forwardTap_ += dt;   // two quick steps start a sprint
    if (hit(Action::Forward)) { if (forwardTap_ < 0.3f) sprintLatch_ = true; forwardTap_ = 0; }
    if (!down(Action::Forward) || c.sneak) sprintLatch_ = false;
    c.sprint = down(Action::Sprint) || sprintLatch_;
    c.attack = in.down(kMouseButton);
    c.attacked = in.hit(kMouseButton);
    c.use = in.down(kMouseButton + 1);
    c.used = in.hit(kMouseButton + 1);
    c.pick = hit(Action::Pick);
    c.drop = hit(Action::Drop);
    c.dropStack = c.drop && in.down(GLFW_KEY_LEFT_CONTROL);
    for (int k = 0; k < Inventory::kHotbar; ++k) if (in.hit(GLFW_KEY_1 + k)) c.slot = k;
    scrollRest_ += in.scroll;
    c.scroll = int(scrollRest_);
    scrollRest_ -= float(c.scroll);
    return c;
}

Scene App::sceneFor(float dt) {
    const Session& s = *session_;
    const Player& me = s.player;
    const World& world = s.world;
    Scene v;
    v.session = &s;
    v.between = s.between();
    v.yaw = me.yaw;
    v.pitch = me.pitch;
    v.eye = me.eye();
    float wanted = settings_.fov * (me.sprinting ? 1.07f : 1.f) * (me.hand().item && itemInfo(me.hand().item).kind == ItemKind::Bow ? 1.f - 0.18f * me.pull : 1.f);
    if (me.flying && me.sprinting) wanted *= 1.05f;
    const float zoomTarget = window_->input.down(settings_.keys[size_t(Action::Zoom)]) && camera_ == 0 && !commandOpen_ && !me.dead() ? 1.f : 0.f;
    zoomT_ += (zoomTarget - zoomT_) * (dt > 0 ? 1.f - std::exp(-dt * 10.f) : 1.f);
    wanted *= std::pow(0.40f, zoomT_);
    fov_ += (wanted - fov_) * (dt > 0 ? 1.f - std::exp(-dt * 9.f) : 1.f);
    if (settings_.bobbing && camera_ == 0) {
        const float beat = me.walked * 1.55f;
        const Vec3 right{std::cos(me.yaw), 0, std::sin(me.yaw)};
        v.eye = v.eye + right * (std::sin(beat) * 0.028f * me.bob) + Vec3{0, std::fabs(std::cos(beat)) * 0.045f * me.bob - me.land * 0.5f, 0};
        v.roll = std::sin(beat) * 0.004f * me.bob;
    }
    if (me.pain > 0) v.roll += me.pain * me.pain * 0.05f;
    if (camera_) {
        const Vec3 back = lookDirection(me.yaw, me.pitch) * (camera_ == 1 ? -1.f : 1.f);
        const auto wall = world.raycast(v.eye, back, 4.2f);
        v.eye = v.eye + back * ((wall ? wall->distance : 4.2f) - 0.25f);
        if (camera_ == 2) { v.yaw += kPi; v.pitch = -v.pitch; }
    }
    v.showPlayer = camera_ != 0;
    v.fovY = radians(fov_);
    v.time = s.time;
    v.seconds = float(std::fmod(double(clock_), 3600.0));
    const Weather& w = s.weather;
    v.rain = w.dry() ? 0.f : w.rain;
    v.snow = w.snows() ? v.rain : 0.f;
    v.wetness = w.wetness;
    v.overcast = w.overcast;
    v.lightning = w.flash;
    v.hurt = me.dead() ? 0.6f : me.pain * 0.5f;
    const IVec3 at = v.eye.floor();
    const BlockState there = world.block(at);
    v.skyLight = float(world.light(at) >> 12) / 15.f;
    if (hasFlag(there, kWater | kLava)) {
        const bool more = hasFlag(world.block(at + IVec3{0, 1, 0}), kWater | kLava);
        const float level = more || info(there).shape != Shape::Liquid ? 1.f : liquidHeight(there);
        if (float(v.eye.y - double(at.y)) < level) v.medium = hasFlag(there, kLava) ? 2 : 1;
    }
    if (const Chunk* c = world.chunkAt(at.x, at.z)) {
        const uint32_t t = c->tints.water[size_t((at.z & 31) / 8 * 5 + (at.x & 31) / 8)];
        v.mediumColour = {float(t & 255) / 255.f, float(t >> 8 & 255) / 255.f, float(t >> 16 & 255) / 255.f};
    }
    if (v.medium == 2) v.mediumColour = {0.95f, 0.30f, 0.04f};
    const Item& held = itemInfo(me.hand().item);
    if (held.places && info(held.places).emission) {
        const uint16_t e = info(held.places).emission;
        const Vec3 c = Vec3{float(e >> 8 & 15), float(e >> 4 & 15), float(e & 15)} * (1.f / 15.f);
        v.handLight = {c.x, c.y, c.z, 5.f + 8.f * std::max({c.x, c.y, c.z})};
    }
    v.outline = !hideHud_ && !me.dead();
    v.debug = settings_.graphics.debugView;
    const Vec2 move = window_->input.mouseMove;
    if (dt > 0) for (int k = 0; k < 2; ++k) sway_[k] += (std::clamp((k ? move.y : -move.x) * 0.0006f, -0.035f, 0.035f) - sway_[k]) * (1.f - std::exp(-dt * 10.f));
    v.hands = {.visible = camera_ == 0 && !me.dead() && !hideHud_, .swing = me.swing, .equip = me.equip, .pull = me.pull, .walked = me.walked, .bob = settings_.bobbing ? me.bob : 0.f, .sway = {sway_[0], sway_[1]}, .item = me.hand().empty() ? ItemId(0) : me.hand().item};
    return v;
}

void App::openOver(Over o) {
    over_ = o;
    if (o == Over::Pause) menus_->show(Menus::Page::Pause);
    if (o == Over::Dead) menus_->show(Menus::Page::Dead);
}

void App::play(float dt) {
    Session& s = *session_;
    Input& in = window_->input;
    auto hit = [&](Action a) { return in.hit(settings_.keys[size_t(a)]); };
    if (commandOpen_) {
        for (const char32_t ch : in.text) if (ch >= 32 && ch < 127) command_ += char(ch);
        in.text.clear();
        for (const int k : in.typedKeys) if (k == GLFW_KEY_BACKSPACE && !command_.empty()) command_.pop_back();
        if (in.hit(GLFW_KEY_ESCAPE)) { commandOpen_ = false; in.consume(GLFW_KEY_ESCAPE); }
        else if (in.hit(GLFW_KEY_ENTER) || in.hit(GLFW_KEY_KP_ENTER)) { runCommand(command_); commandOpen_ = false; }
    }
    if (over_ == Over::None) {
        if (in.hit(GLFW_KEY_ESCAPE) || (!window_->focused() && start_.script.empty())) { openOver(Over::Pause); in.consume(GLFW_KEY_ESCAPE); }
        else if (hit(Action::Inventory)) { container_.open(s, ContainerScreen::Kind::Inventory); over_ = Over::Container; in.consume(settings_.keys[size_t(Action::Inventory)]); }
        if (hit(Action::Camera)) camera_ = (camera_ + 1) % 3;
        if (hit(Action::HideHud)) hideHud_ = !hideHud_;
        if (hit(Action::Debug)) { showDetails_ = !showDetails_; renderer_->timer.enabled = showDetails_; }
        if (in.hit(GLFW_KEY_F11)) { settings_.fullscreen = !settings_.fullscreen; settings_.save(); applySettings(); }
        if (!commandOpen_ && in.hit(GLFW_KEY_SLASH)) { commandOpen_ = true; command_.clear(); in.consume(GLFW_KEY_SLASH); }
        if (hit(Action::GameMode)) {
            s.player.mode = s.player.creative() ? GameMode::Survival : GameMode::Creative;
            s.player.flying = false;
            s.say(std::string("Game mode: ") + (s.player.creative() ? "Creative" : "Survival"));
        }
        if (hit(Action::DebugView)) {
            int& d = settings_.graphics.debugView;
            d = d == 0 ? 1 : d == 1 ? 2 : d == 2 ? 4 : d == 4 ? 7 : 0;
            settings_.save();
            s.say(d == 0 ? "Debug views off" : d == 1 ? "Debug: hitboxes" : d == 2 ? "Debug: chunk borders" : d == 4 ? "Debug: wireframe" : "Debug: everything");
        }
    }
    s.paused = over_ == Over::Pause;
    s.update(over_ == Over::None ? controls(dt) : Controls{}, dt);
    if (s.request.kind != Session::Request::None) {
        using R = Session::Request;
        container_.open(s, s.request.kind == R::Craft ? ContainerScreen::Kind::Craft : s.request.kind == R::Furnace ? ContainerScreen::Kind::Furnace : ContainerScreen::Kind::Chest, s.request.pos);
        s.request = {};
        over_ = Over::Container;
        in.consume(settings_.keys[size_t(Action::Inventory)]);
    }
    if (s.player.dead() && over_ != Over::Dead) {
        if (over_ == Over::Container) container_.close(s);
        openOver(Over::Dead);
    }

    const Scene scene = sceneFor(dt);
    renderer_->render(scene, window_->width, window_->height);
    hear(scene);
    if (!hideHud_ && over_ == Over::None) {
        const std::vector<std::string> lines = showDetails_ ? details() : std::vector<std::string>{};
        hud_.draw(*painter_, s, dt, camera_ == 0, showDetails_ ? &lines : nullptr);
    }
    if (commandOpen_) {
        Painter& p = *painter_;
        const float H = float(window_->height) / settings_.scale;
        p.box({14, H - 58, 520, 28}, 0x000000C8);
        p.text({24, H - 52}, "/" + command_ + (std::fmod(Window::time(), 1.0) < 0.55 ? "_" : ""), 17);
    }
    if (over_ == Over::Container) {
        const bool typing = ui_->typing();
        const bool leaveIt = in.hit(GLFW_KEY_ESCAPE) || (!typing && hit(Action::Inventory));
        if (leaveIt || !container_.draw(*ui_, s)) { container_.close(s); ui_->stopTyping(); over_ = Over::None; in.consume(GLFW_KEY_ESCAPE); }
    }
    tune(dt);
}

void App::hear(const Scene& scene) {
    Session& s = *session_;
    const float open = scene.skyLight * scene.skyLight, deep = scene.eye.y < 150 ? 1.f - scene.skyLight : 0.f;
    Listener l;
    l.pos = scene.eye;
    l.yaw = scene.yaw;
    l.under = scene.medium == 1;
    l.rain = scene.snow > 0 || l.under ? 0.f : scene.rain * (0.15f + 0.75f * open);
    l.night = l.under || s.weather.temperature < -0.35f ? 0.f : (1.f - s.daylight()) * open * (1.f - scene.rain);   // crickets
    l.water = l.under ? 0.8f : 0.f;
    l.cave = 0.55f * deep;
    l.hall = deep * 0.8f;
    l.mood = s.paused ? Listener::Mood::Silent : deep > 0.6f ? Listener::Mood::Deep : s.daylight() < 0.3f ? Listener::Mood::Night : Listener::Mood::Day;
    audio_->setListener(l);
    for (const SoundEvent& e : s.sounds) audio_->play(e);
    s.sounds.clear();
}

void App::runCommand(const std::string& line) {
    Session& s = *session_;
    std::istringstream words(line);
    std::string cmd, a;
    words >> cmd;
    if (cmd == "gamemode") {
        words >> a;
        if (a == "creative" || a == "1") { s.player.mode = GameMode::Creative; s.say("Game mode: Creative"); }
        else if (a == "survival" || a == "0") { s.player.mode = GameMode::Survival; s.player.flying = false; s.say("Game mode: Survival"); }
        else s.say("Usage: /gamemode survival or creative");
    } else if (cmd == "tp") {
        double x, y, z;
        if (words >> x >> y >> z) { s.player.place({x, y, z}); s.say("Teleported"); }
        else s.say("Usage: /tp x y z");
    } else if (cmd == "time") {
        double t;
        if (words >> t) { s.time = std::clamp(t, 0.0, 1.0); s.say("Time set"); }
        else s.say("Usage: /time 0..1 (0.35 is morning)");
    } else if (cmd == "weather") {
        words >> a;
        Weather& w = s.weather;
        w.rainy = a != "clear";
        w.stormy = a == "storm";
        w.rain = w.overcast = w.wetness = w.rainy ? 1.f : 0.f;
        w.left = 20000;
        s.say("Weather: " + a);
    } else if (cmd == "give") {
        int n = 1;
        words >> a >> n;
        if (item(a)) { s.player.inventory.add(stackOf(a, std::clamp(n, 1, 64))); s.say("Gave " + a); }
        else s.say("No item named " + a);
    } else if (cmd == "fly") {
        s.player.flying = !s.player.flying;
        s.say(s.player.flying ? "Flying on" : "Flying off");
    } else if (cmd == "seed") {
        s.say("Seed " + std::to_string(s.info.seed));
    } else if (cmd == "help") {
        s.say("/gamemode /tp /time /weather /give /fly /seed");
    } else if (!cmd.empty()) {
        s.say("Unknown command - /help lists them");
    }
}

// Goes down a step in quality when the picture stays slow, until the player chooses one.
void App::tune(float dt) {
    if (!settings_.tuning || !start_.script.empty() || over_ != Over::None || settings_.preset <= 0 || settings_.preset > 4) return;
    fine_ += dt;
    if (fine_ < 8) return;   // the first seconds are busy with loading
    slow_ += dt > 1.f / 42.f ? dt : -dt * 1.5f;
    slow_ = std::max(slow_, 0.f);
    if (slow_ < 4) return;
    settings_.applyPreset(settings_.preset - 1);
    settings_.save();
    applySettings();
    slow_ = fine_ = 0;
    hud_.hint(std::string("Picture quality set to ") + Settings::kPresets[settings_.preset] + " so that it runs smoothly", 6);
}

// --- pictures and numbers --------------------------------------------------------------------------------------------

void App::settle(float seconds) {
    if (!session_) return;
    const double end = Window::time() + double(seconds);
    for (int calm = 0; calm < 20 && Window::time() < end;) {
        const Scene scene = sceneFor(0);
        session_->world.stream(scene.eye);
        renderer_->beginFrame();
        const float built = renderer_->prepare(scene, window_->width, window_->height);
        renderer_->endFrame();
        calm = built > 0.999f && session_->world.progress(scene.eye, settings_.graphics.nearChunks) >= 1.f ? calm + 1 : 0;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

bool App::savePicture(const std::filesystem::path& file) {
    const int w = window_->width, h = window_->height;
    std::vector<uint8_t> px(size_t(w) * size_t(h) * 3);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    stbi_flip_vertically_on_write(1);
    Bytes png;
    stbi_write_png_to_func([](void* to, void* data, int size) { auto* p = static_cast<uint8_t*>(data); static_cast<Bytes*>(to)->insert(static_cast<Bytes*>(to)->end(), p, p + size); }, &png, w, h, 3, px.data(), w * 3);
    return !png.empty() && writeFile(file, png);
}

std::vector<std::string> App::details() const {
    const Session& s = *session_;
    const DVec3 p = s.player.body.pos;
    const IVec3 b = s.player.eye().floor();
    float sum = 0, worst = 0;
    for (const float f : frames_) { sum += f; worst = std::max(worst, f); }
    const uint16_t l = s.world.light(b);
    const double hours = (s.time - std::floor(s.time)) * 24.0;
    char t[256];
    std::vector<std::string> out;
    auto line = [&](const char* f, auto... a) { std::snprintf(t, sizeof t, f, a...); out.emplace_back(t); };
    line("Blockcraft %s", kVersionName);
    line("%.0f pictures per second, slowest %.1f ms", sum > 0 ? double(float(frames_.size()) / sum) : 0.0, double(worst * 1000));
    line("Position %.1f  %.1f  %.1f", p.x, p.y, p.z);
    line("%s, light %d sky, %d %d %d lamps", biomeInfo(s.world.biome(b.x, b.z)).name, l >> 12, l >> 8 & 15, l >> 4 & 15, l & 15);
    line("Day %d, %02d:%02d, seed %u", int(s.time) + 1, int(hours), int(hours * 60) % 60, s.info.seed);
    const auto c = s.world.counters();
    line("Chunks %d of %d ready, %d jobs", c.lit, c.loaded, jobs_->pending());
    line("Surfaces %uk near, %uk far, %zu MB", renderer_->chunks().stats.quads / 1000, renderer_->distant().stats.quads / 1000, renderer_->chunks().stats.bytes >> 20);
    line("Creatures %zu, particles %zu, things %zu", s.creatures.all.size(), s.particles.list.size(), s.drops.size());
    line("%s", gpu_.c_str());
    std::string passes;
    for (const auto& [n, mean] : renderer_->timer.results()) { std::snprintf(t, sizeof t, "%s %.1f  ", n.c_str(), double(mean.ms)); passes += t; }
    if (!passes.empty()) out.push_back(passes);
    return out;
}

}  // namespace bc
