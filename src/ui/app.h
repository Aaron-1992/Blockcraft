// The program: opens the window, moves between title, loading and playing, and joins input, game, picture and sound.
#pragma once
#include <deque>
#include <future>
#include <memory>
#include <string>

#include "audio/audio.h"
#include "core/jobs.h"
#include "game/session.h"
#include "platform/window.h"
#include "render/renderer.h"
#include "ui/containers.h"
#include "ui/hud.h"
#include "ui/menus.h"
#include "ui/settings.h"
#include "ui/widgets.h"

namespace bc {

struct StartOptions {
    bool headless = false, verbose = false;
    int width = 0, height = 0;       // 0 = as usual
    std::string script;              // commands to run by itself; see script.h
};

class App {
public:
    explicit App(const StartOptions& o);
    ~App();
    const std::string& problem() const { return problem_; }   // why it cannot run; empty = all is well
    int run();

    // --- for scripts
    enum class Place { Title, Loading, Playing };
    enum class Over { None, Pause, Container, Dead };
    Place place() const { return place_; }
    Session* session() { return session_.get(); }
    Input& input() { return window_->input; }
    int width() const { return window_->width; }
    int height() const { return window_->height; }
    Settings& settings() { return settings_; }
    void wantPicture(const std::string& file) { wantedPicture_ = file; }   // of the next frame, with the interface
    void quit() { window_->close(); }
    void enter(const WorldInfo& w, std::shared_ptr<const Atlas> known = nullptr, std::unique_ptr<PlanetTask> running = nullptr);
    void applySettings();
    void settle(float seconds);      // builds what can be seen from here, without drawing
    gl::Timer& timer() { return renderer_->timer; }
    std::vector<std::string> details() const;

private:
    void frame(float dt);
    void loading(float dt);
    void play(float dt);
    void leave();
    Controls controls(float dt);
    Scene sceneFor(float dt);
    void hear(const Scene& scene);
    void tune(float dt);
    void openOver(Over o);
    void runCommand(const std::string& line);
    bool savePicture(const std::filesystem::path& file);

    StartOptions start_;
    std::string problem_;
    Settings settings_;
    std::unique_ptr<Window> window_;
    std::unique_ptr<JobSystem> jobs_;
    std::unique_ptr<Audio> audio_;
    std::unique_ptr<Renderer> renderer_;
    std::unique_ptr<Painter> painter_;
    std::unique_ptr<Ui> ui_;
    std::unique_ptr<Menus> menus_;
    std::unique_ptr<Session> session_;
    gl::Texture titlePicture_;
    std::string gpu_;

    Place place_ = Place::Title;
    Over over_ = Over::None;
    ContainerScreen container_;
    Hud hud_;
    bool hideHud_ = false, showDetails_ = false;
    int camera_ = 0;                                       // 0 own eyes, 1 from behind, 2 from the front

    struct Loading { WorldInfo info; std::unique_ptr<PlanetTask> planet; float waited = 0; };
    std::unique_ptr<Loading> loading_;
    float prepared_ = 0;

    // feel of the camera
    float fov_ = 70, scrollRest_ = 0, forwardTap_ = 9, sway_[2] = {0, 0}, clock_ = 0;
    float zoomT_ = 0;
    bool commandOpen_ = false;
    std::string command_;
    bool sprintLatch_ = false;
    // measuring
    std::deque<float> frames_;
    float slow_ = 0, fine_ = 0, sinceStart_ = 0;
    int shotNumber_ = 0;
    std::string wantedPicture_;
};

}  // namespace bc
