#include "ui/map_preview.h"

#include <algorithm>
#include <cmath>

namespace bc {

MapPreview::~MapPreview() { close(); }

void MapPreview::close() {
    if (task_) { task_->progress.cancel = true; retired_.push_back(std::move(task_)); }
    for (auto& t : retired_) if (t->atlas.valid()) t->atlas.wait();
    retired_.clear();
    if (picture_.valid()) picture_.wait();
    picture_ = {};
    terrain_ = nullptr;
    wanted_ = false;
    start_.reset();
    shownStep_ = 0;
    facts_.clear();
}

void MapPreview::show(uint32_t seed) {
    if (wanted_ && seed == seed_) return;
    if (task_) { task_->progress.cancel = true; retired_.push_back(std::move(task_)); }
    seed_ = seed;
    wanted_ = true;
    since_ = Window::time();
    terrain_ = nullptr;
    start_.reset();
    shownStep_ = 0;
    facts_.clear();
}

void MapPreview::paint() {
    if (picture_.valid() || !terrain_) return;
    picture_ = std::async(std::launch::async, [t = terrain_, x = x_, z = z_, step = step_] {
        const int half = kPixels / 2 * step;
        return Picture{drawMap(*t, int(x) - half, int(z) - half, kPixels, kPixels, step), x, z, step};
    });
}

// The opening view of a new world is the planet from space, not a tiling square: one round world, lit once.
void MapPreview::paintPlanet() {
    if (picture_.valid() || !terrain_) return;
    picture_ = std::async(std::launch::async, [t = terrain_] {
        std::vector<uint8_t> rgb(size_t(kPixels) * size_t(kPixels) * 4);
        drawPlanet(*t, rgb, kPixels, kPixels);
        return Picture{std::move(rgb), -1, -1, 0, true};
    });
}

void MapPreview::draw(Ui& ui, Rect r) {
    std::erase_if(retired_, [](const auto& t) { return t->atlas.wait_for(std::chrono::seconds(0)) == std::future_status::ready; });
    if (wanted_ && !terrain_ && !task_ && Window::time() - since_ > 0.6) {
        task_ = std::make_unique<PlanetTask>();
        task_->seed = seed_;
        task_->atlas = std::async(std::launch::async, [t = task_.get()] { return Atlas::simulate(t->seed, &t->progress); });
    }
    if (task_ && task_->atlas.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        if (const auto a = task_->atlas.get()) {
            terrain_ = std::make_shared<const Terrain>(a);
            spawn_ = terrain_->findSpawn();
            x_ = z_ = Atlas::kSpan / 2;
            step_ = Atlas::kSpan / kPixels;
            float top = 0;
            for (int i = 0; i < Atlas::kSize * Atlas::kSize; i += 3) top = std::max(top, a->height(i));
            facts_ = "Highest mountain: " + std::to_string(int(top)) + " blocks above the sea";
            paintPlanet();
        }
        task_.reset();
    }
    if (picture_.valid() && picture_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const Picture p = picture_.get();
        if (p.planet) {
            if (!texture_) texture_.make2D(GL_RGBA8, kPixels, kPixels, 1, GL_LINEAR);
            glTextureSubImage2D(texture_.id(), 0, 0, 0, kPixels, kPixels, GL_RGBA, GL_UNSIGNED_BYTE, p.rgb.data());
            shownStep_ = -1;
            if (dragging_) paint();   // dragged or zoomed while it was being drawn: the flat map follows at once
        } else {
            if (!texture_) texture_.make2D(GL_RGB8, kPixels, kPixels, 1, GL_LINEAR);
            glTextureSubImage2D(texture_.id(), 0, 0, 0, kPixels, kPixels, GL_RGB, GL_UNSIGNED_BYTE, p.rgb.data());
            shownX_ = p.x0; shownZ_ = p.z0; shownStep_ = p.step;
            if (shownX_ != x_ || shownZ_ != z_ || shownStep_ != step_) paint();   // moved on in the meantime
        }
    }

    Painter& p = ui.paint;
    p.box({r.x - 3, r.y - 3, r.w + 6, r.h + 6}, 0x000000FF);
    p.box(r, 0x0B1626FF);
    if (!shownStep_) {
        const float done = task_ ? task_->progress.fraction.load() : terrain_ ? 1.f : 0.f;
        p.text({r.x + r.w * 0.5f, r.y + r.h * 0.42f}, task_ ? task_->progress.stage.load() : terrain_ ? "Drawing the map" : "A new planet", 17, theme::dim, Align::Centre, true);
        p.box({r.x + r.w * 0.2f, r.y + r.h * 0.52f, r.w * 0.6f, 10}, 0x000000A0);
        p.box({r.x + r.w * 0.2f, r.y + r.h * 0.52f, r.w * 0.6f * done, 10}, 0x7DB347FF);
        return;
    }
    if (shownStep_ < 0) {   // the planet from space: drawn whole, until the player drags or zooms into the flat map
        p.clip(r);
        p.image(r, texture_, {0, 0, 1, 1});
        p.unclip();
        if (dragging_ || ui.input().scroll != 0) paint();
        return;
    }
    // the picture on the screen may still be of the last view: shift and scale it until the new one is there
    const double span = double(kPixels) * step_, shown = double(kPixels) * shownStep_;
    const double u = 0.5 + (x_ - span * 0.5 - shownX_) / shown, v = 0.5 + (z_ - span * 0.5 - shownZ_) / shown;
    p.clip(r);
    p.image(r, texture_, {float(u), float(v), float(span / shown), float(span / shown)});
    auto place = [&](IVec3 at) {   // the planet is round: take the copy that is closest to the middle
        const double dx = std::remainder(double(at.x) - x_, double(Atlas::kSpan)), dz = std::remainder(double(at.z) - z_, double(Atlas::kSpan));
        return Vec2{r.x + r.w * 0.5f + float(dx / span) * r.w, r.y + r.h * 0.5f + float(dz / span) * r.h};
    };
    const Vec2 m = place(start_ ? *start_ : spawn_);
    p.box({m.x - 7, m.y - 7, 14, 14}, 0x000000FF, 7);
    p.box({m.x - 5, m.y - 5, 10, 10}, start_ ? 0xFFD75EFF : 0xE5503DFF, 5);
    p.unclip();
    p.text({m.x, m.y + 8}, start_ ? "Your start" : "Start", 15, theme::text, Align::Centre, true);

    const auto under = [&] { return DVec3{x_ + double((ui.mouse.x - r.x) / r.w - 0.5f) * span, 0, z_ + double((ui.mouse.y - r.y) / r.h - 0.5f) * span}; };
    if (ui.hovers(r)) {
        if (const float wheel = ui.input().scroll; wheel != 0) {
            const DVec3 before = under();
            step_ = std::clamp(wheel > 0 ? step_ / 2 : step_ * 2, 2, Atlas::kSpan / kPixels);
            const double now = double(kPixels) * step_;
            x_ = before.x - double((ui.mouse.x - r.x) / r.w - 0.5f) * now;   // what is under the mouse stays there
            z_ = before.z - double((ui.mouse.y - r.y) / r.h - 0.5f) * now;
            if (step_ == Atlas::kSpan / kPixels) x_ = z_ = Atlas::kSpan / 2;
            paint();
        }
        if (ui.clicked()) { dragging_ = true; moved_ = false; grab_ = ui.mouse; }
    }
    if (dragging_) {
        const Vec2 d = ui.mouse - grab_;
        if (std::fabs(d.x) + std::fabs(d.y) > 4 || moved_) {
            moved_ = true;
            x_ -= double(d.x / r.w) * span;
            z_ -= double(d.y / r.h) * span;
            grab_ = ui.mouse;
            paint();
        }
        if (!ui.held()) {
            dragging_ = false;
            if (!moved_) {
                const DVec3 at = under();
                start_ = terrain_->dryPlaceNear(int(at.x), int(at.z));
                if (ui.onClick) ui.onClick();
            }
        }
    }
}

}  // namespace bc
