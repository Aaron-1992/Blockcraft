// The planet of a seed, shown while a new world is being set up. The simulation runs in the background; what it finds is
// handed to the game afterwards, so nobody waits twice.
#pragma once
#include <future>
#include <memory>
#include <optional>
#include <vector>

#include "ui/widgets.h"
#include "worldgen/mapview.h"

namespace bc {

struct PlanetTask {
    uint32_t seed = 0;
    Atlas::Progress progress;
    std::future<std::shared_ptr<const Atlas>> atlas;
};

class MapPreview {
public:
    ~MapPreview();
    void show(uint32_t seed);                      // may be called every frame
    void draw(Ui& ui, Rect r);                     // the wheel zooms, dragging moves, a click chooses where to start
    void close();
    std::shared_ptr<const Atlas> atlas(uint32_t seed) const { return terrain_ && seed == seed_ ? terrain_->atlasPtr() : nullptr; }
    std::unique_ptr<PlanetTask> takeTask(uint32_t seed) { return task_ && seed == seed_ ? std::move(task_) : nullptr; }   // still at work
    std::optional<IVec3> start() const { return start_; }
    const std::string& facts() const { return facts_; }

private:
    struct Picture { std::vector<uint8_t> rgb; double x0, z0; int step; bool planet = false; };
    static constexpr int kPixels = 512;

    void paint();
    void paintPlanet();
    uint32_t seed_ = 0;
    bool wanted_ = false;
    double since_ = 0;                             // when the seed last changed: typing should not start ten planets
    std::unique_ptr<PlanetTask> task_;
    std::vector<std::unique_ptr<PlanetTask>> retired_;   // given up, but not finished yet
    std::shared_ptr<const Terrain> terrain_;
    std::future<Picture> picture_;
    gl::Texture texture_;
    double shownX_ = 0, shownZ_ = 0, x_ = 0, z_ = 0;   // middle of the picture that is shown, and of the one wanted
    int shownStep_ = 0, step_ = 64;
    IVec3 spawn_{};
    std::optional<IVec3> start_;
    std::string facts_;
    Vec2 grab_;
    bool dragging_ = false, moved_ = false;
};

}  // namespace bc
