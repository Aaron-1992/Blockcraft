#include "render/distant.h"

#include <algorithm>
#include <cmath>

namespace bc {

// --- choosing and drawing --------------------------------------------------------------------------------------------

DistantTerrain::DistantTerrain(JobSystem& jobs, const Textures& textures) : jobs_(jobs), colours_(std::make_shared<BlockColours>(textures)), shader_("distant.vert", "distant.frag") {
    arena_.create(1u << 19, sizeof(FarQuad));
    layout_.create();
    glVertexArrayElementBuffer(layout_.id(), gl::quadIndices().id());
    glEnableVertexArrayAttrib(layout_.id(), 0);
    glVertexArrayAttribIFormat(layout_.id(), 0, 4, GL_INT, 0);
    glVertexArrayAttribBinding(layout_.id(), 0, 0);
    glVertexArrayBindingDivisor(layout_.id(), 0, 1);
}

void DistantTerrain::setWorld(std::shared_ptr<const Generator> generator) {
    generator_ = std::move(generator);
    inbox_ = std::make_shared<Inbox>();
    waiting_.clear();
    tiles_.clear();
    chosen_.clear();
    shown_.clear();
    arena_.clear();
    freeNames_.clear();
    names_ = 0;
    range_ = {};
    maskVersion_ = ~0u;
    inFlight_ = 0;
}

float DistantTerrain::distanceTo(const Key& k, const View& view) const {
    const double size = FarTile::size(k.level), x = view.eye.x - double(k.x) * size, z = view.eye.z - double(k.z) * size;
    const double dx = std::max({-x, x - size, 0.0}), dz = std::max({-z, z - size, 0.0});
    return float(std::sqrt(dx * dx + dz * dz));
}

DistantTerrain::Tile* DistantTerrain::ask(const Key& k, float distance) {
    ++wanted_;
    const auto [it, isNew] = tiles_.try_emplace(k);
    it->second.lastUse = frame_;
    if (it->second.ready) { ++present_; return &it->second; }
    if (isNew) { tiles_.erase(it); orders_.push_back({float(kLevels - k.level) * 400.f + distance, k}); }
    return nullptr;
}

void DistantTerrain::visit(const Key& k, const View& view) {
    const float distance = distanceTo(k, view);
    if (distance > float(farLimit_)) return;
    const auto size = float(FarTile::size(k.level));
    // what the loaded chunks will cover anyway needs no fine tiles
    const bool hidden = distance + size * 1.42f < float(nearRadius_);
    // Hysteresis both ways: whichever detail is currently on screen (this tile, or its children) keeps its
    // level until 45% past the boundary. Peek-only hysteresis would flip-flop: children take over, then the
    // parent immediately qualifies again at the same distance.
    bool onScreen = shown_.contains(k);
    if (!onScreen && k.level > 0)
        for (int i = 0; i < 4; ++i)
            if (shown_.contains(Key{k.level - 1, k.x * 2 + (i & 1), k.z * 2 + (i >> 1)})) { onScreen = true; break; }
    const float thresh = size * detail_ * (onScreen ? 1.45f : 1.f);
    if (k.level > 0 && distance < thresh && !(hidden && k.level <= 3)) {
        bool all = true;
        for (int i = 0; i < 4; ++i) {
            const Key child{k.level - 1, k.x * 2 + (i & 1), k.z * 2 + (i >> 1)};
            const float d = distanceTo(child, view);
            if (d <= float(farLimit_) && !ask(child, d)) all = false;
        }
        if (all) {
            for (int i = 0; i < 4; ++i) visit({k.level - 1, k.x * 2 + (i & 1), k.z * 2 + (i >> 1)}, view);
            return;
        }
    }
    if (ask(k, distance)) chosen_.push_back(k);
}

void DistantTerrain::update(const View& view, int nearRadius, int farLimit, float detail, gl::Stream& stream, float fade) {
    if (!generator_) return;
    ++frame_;
    nearRadius_ = nearRadius;
    farLimit_ = farLimit;
    detail_ = detail;
    {
        std::lock_guard lock(inbox_->mutex);
        inFlight_ -= int(inbox_->done.size());
        for (Done& d : inbox_->done) waiting_.push_back(std::move(d));
        inbox_->done.clear();
    }
    size_t taken = 0;
    for (; taken < waiting_.size(); ++taken) {
        const Done& d = waiting_[taken];
        Tile& t = tiles_[d.key];
        const auto n = uint32_t(d.tile.quads.size());
        const size_t bytes = size_t(n) * sizeof(FarQuad);
        if (n) {
            const auto slice = stream.left() > bytes + (3u << 20) ? stream.take(bytes) : gl::Stream::Slice{nullptr, 0};
            if (!slice.data) { if (taken > 0) break; t.offset = arena_.allocate(n); glNamedBufferSubData(arena_.id(), GLintptr(size_t(t.offset) * sizeof(FarQuad)), GLsizeiptr(bytes), d.tile.quads.data()); }
            else {
                t.offset = arena_.allocate(n);
                std::memcpy(slice.data, d.tile.quads.data(), bytes);
                glCopyNamedBufferSubData(stream.id(), arena_.id(), GLintptr(slice.offset), GLintptr(size_t(t.offset) * sizeof(FarQuad)), GLsizeiptr(bytes));
            }
        }
        t.start = d.tile.start;
        if (!t.ready) {
            if (freeNames_.empty()) t.name = names_++;
            else { t.name = freeNames_.back(); freeNames_.pop_back(); }
        }
        t.ready = true;
        t.lastUse = frame_;
        t.low = kHeight;
        t.high = 0;
        for (const FarQuad& q : d.tile.quads) { const int top = int(q.height & 1023), wall = int(q.height >> 10 & 1023); t.high = std::max(t.high, top); t.low = std::min(t.low, top - wall); }
    }
    waiting_.erase(waiting_.begin(), waiting_.begin() + std::ptrdiff_t(taken));

    chosen_.clear();
    orders_.clear();
    wanted_ = present_ = 0;
    const int size = FarTile::size(kLevels - 1), cx = floorDiv(view.block.x, size), cz = floorDiv(view.block.z, size), reach = farLimit / size + 1;
    if (farLimit > nearRadius) for (int z = -reach; z <= reach; ++z) for (int x = -reach; x <= reach; ++x) visit({kLevels - 1, cx + x, cz + z}, view);

    for (auto& [key, s] : shown_) s.chosen = false;
    for (const Key& k : chosen_) {
        const auto [it, isNew] = shown_.try_emplace(k);
        it->second.chosen = true;
        if (it->second.leaving) it->second = {1.f - it->second.part, false, true};
    }
    for (auto it = shown_.begin(); it != shown_.end();) {
        Shown& s = it->second;
        if (!s.chosen && !s.leaving) s = {1.f - s.part, true, false};
        s.part = std::min(1.f, s.part + fade);
        if (s.leaving && s.part >= 1.f) { it = shown_.erase(it); continue; }
        tiles_[it->first].lastUse = frame_;
        ++it;
    }

    std::sort(orders_.begin(), orders_.end(), [](const Order& a, const Order& b) { return a.priority < b.priority; });
    const int limit = jobs_.threadCount() * 2 + 1;
    for (const Order& o : orders_) {
        if (inFlight_ >= limit) break;
        if (tiles_.contains(o.key)) continue;
        tiles_[o.key].lastUse = frame_;
        ++inFlight_;
        jobs_.submit(30.f + o.priority * 0.05f, [key = o.key, generator = generator_, colours = colours_, inbox = inbox_] {
            Done d{key, buildFarTile(*generator, *colours, key.level, key.x, key.z)};
            std::lock_guard lock(inbox->mutex);
            inbox->done.push_back(std::move(d));
        });
    }
    if (frame_ % 64 == 0)   // forget what has not been drawn for a while
        for (auto it = tiles_.begin(); it != tiles_.end();) {
            if (it->second.ready && frame_ - it->second.lastUse > 600) {
                arena_.release(it->second.offset, it->second.quads());
                freeNames_.push_back(it->second.name);
                it = tiles_.erase(it);
            }
            else ++it;
        }
    stats.tiles = int(tiles_.size());
}

void DistantTerrain::collect(const View& view, const World& world, const ChunkRenderer& chunks, size_t firstPiece, Occlusion& list, gl::Stream& stream) {
    stats.quads = 0;
    range_ = {list.size(), 0};
    if (shown_.empty()) return;
    const int grid = chunks.gridSize();
    if (grid && maskVersion_ != chunks.coverageVersion()) {
        if (mask_.width != grid) mask_.make2D(GL_R8UI, grid, grid, 1, GL_NEAREST, GL_REPEAT);
        glTextureSubImage2D(mask_.id(), 0, 0, 0, grid, grid, GL_RED_INTEGER, GL_UNSIGNED_BYTE, chunks.coverage().data());
        maskVersion_ = chunks.coverageVersion();
    }
    glProgramUniform4i(shader_.id(), glGetUniformLocation(shader_.id(), "uGrid"), world.centre().x, world.centre().z, grid, grid / 2);
    std::vector<std::array<int32_t, 4>> places;
    for (const auto& [k, s] : shown_) {
        const Tile& t = tiles_[k];
        const int size = FarTile::size(k.level);
        const Vec3 lo = view.relative(k.x * size, t.low, k.z * size), hi = lo + Vec3{float(size), float(t.high - t.low), float(size)};
        if (!t.quads() || !view.sees(lo, hi)) continue;
        if (distanceTo(k, view) < float(nearRadius_)) {   // nothing to see where all chunks are there
            bool open = false;
            for (int z = k.z * size >> 5; z <= ((k.z + 1) * size - 1) >> 5 && !open; ++z)
                for (int x = k.x * size >> 5; x <= ((k.x + 1) * size - 1) >> 5 && !open; ++x) open = !chunks.covered({x, z});
            if (!open) continue;
        }
        const uint32_t box = list.box(uint32_t(firstPiece) + t.name, lo, hi);
        const bool shows[6] = {hi.x > 0, lo.x < 0, hi.y > 0, lo.y < 0, hi.z > 0, lo.z < 0};
        for (size_t f = 0; f < 6;) {   // neighbouring sides become one draw
            if (!shows[f]) { ++f; continue; }
            const uint32_t from = t.start[f];
            while (f < 6 && shows[f]) ++f;
            list.draw(box, t.offset + from, t.start[f] - from, uint32_t(places.size()));
            stats.quads += t.start[f] - from;
        }
        places.push_back({k.x * size - view.block.x, -view.block.y, k.z * size - view.block.z, 2 << k.level | int(s.part * 255.f) << 8 | int(s.leaving) << 16});
    }
    placesIn_ = stream.id();
    placesAt_ = stream.write(places.data(), places.size(), 16);
    if (placesAt_ != SIZE_MAX) range_.count = list.size() - range_.first;
}

void DistantTerrain::draw(const Occlusion& list) const {
    if (!range_.count) return;
    shader_.use();
    if (mask_) mask_.bind(12);
    arena_.bind();
    glBindVertexArray(layout_.id());
    glVertexArrayVertexBuffer(layout_.id(), 0, placesIn_, GLintptr(placesAt_), 16);
    list.submit(range_);
}

}  // namespace bc
