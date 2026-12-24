#include "render/chunks.h"

#include <algorithm>

#include "core/log.h"

namespace bc {

// --- memory ----------------------------------------------------------------------------------------------------------

void QuadArena::create(uint32_t quads, uint32_t stride) {
    stride_ = stride;
    buffer_.storage(size_t(quads) * stride, nullptr, GL_DYNAMIC_STORAGE_BIT);
    capacity_ = quads;
    clear();
}
void QuadArena::clear() {
    free_.clear();
    free_[0] = capacity_;
    used_ = 0;
}
uint32_t QuadArena::allocate(uint32_t quads) {
    quads = rounded(quads);
    auto best = free_.end();
    for (auto it = free_.begin(); it != free_.end(); ++it)
        if (it->second >= quads && (best == free_.end() || it->second < best->second)) { best = it; if (it->second == quads) break; }
    if (best == free_.end()) {
        const uint32_t before = capacity_, size = std::max(before + before / 2, before + quads);
        gl::Buffer larger;
        larger.storage(size_t(size) * stride_, nullptr, GL_DYNAMIC_STORAGE_BIT);
        glCopyNamedBufferSubData(buffer_.id(), larger.id(), 0, 0, GLsizeiptr(size_t(before) * stride_));
        buffer_ = std::move(larger);
        capacity_ = size;
        used_ += size - before;
        release(before, size - before);
        return allocate(quads);
    }
    const uint32_t offset = best->first, rest = best->second - quads;
    free_.erase(best);
    if (rest) free_[offset + quads] = rest;
    used_ += quads;
    return offset;
}
void QuadArena::release(uint32_t offset, uint32_t quads) {
    quads = rounded(quads);
    if (!quads) return;
    used_ -= quads;
    auto next = free_.lower_bound(offset);
    if (next != free_.begin()) {
        auto before = std::prev(next);
        if (before->first + before->second == offset) { offset = before->first; quads += before->second; free_.erase(before); }
    }
    if (next != free_.end() && offset + quads == next->first) { quads += next->second; free_.erase(next); }
    free_[offset] = quads;
}

// --- set-up ----------------------------------------------------------------------------------------------------------

namespace {
constexpr uint32_t kMaxPerDraw = gl::kQuadsPerDraw;
constexpr size_t kTintWords = sizeof(Tints) / 4;
constexpr float kTwigs = 90.f;   // blocks up to which the twigs around leaves are drawn
}  // namespace

ChunkRenderer::ChunkRenderer(JobSystem& jobs) : jobs_(jobs) {
    arena_.create(1u << 20);
    layout_.create();
    glVertexArrayElementBuffer(layout_.id(), gl::quadIndices().id());
    glEnableVertexArrayAttrib(layout_.id(), 0);
    glVertexArrayAttribIFormat(layout_.id(), 0, 4, GL_INT, 0);
    glVertexArrayAttribBinding(layout_.id(), 0, 0);
    glVertexArrayBindingDivisor(layout_.id(), 0, 1);
}
ChunkRenderer::~ChunkRenderer() = default;

void ChunkRenderer::reset() {
    inbox_ = std::make_shared<Inbox>();   // results of jobs still running go nowhere
    waiting_.clear();
    arena_.clear();
    sections_.clear();
    grid_ = 0;
    inFlight_ = 0;
    ++coverageVersion_;
    seen_.clear();
    near_.clear();
    wanted_.clear();
}

void ChunkRenderer::release(uint32_t index) {
    Section& s = sections_[index];
    if (s.quads) arena_.release(s.offset, s.quads);
    const uint32_t ticket = s.ticket + 1;
    s = Section{};
    s.ticket = ticket;
}

// Slots of the world's grid pass from chunk to chunk; let go of what belonged to the last one.
void ChunkRenderer::follow(World& world) {
    if (grid_ != world.gridSize()) {
        const auto keep = search_;
        reset();
        search_ = keep;
        grid_ = world.gridSize();
        const size_t n = size_t(grid_) * size_t(grid_);
        sections_.assign(n * kSections, {});
        owner_.assign(n, {});
        owned_.assign(n, 0);
        covered_.assign(n, 0);
        shown_.assign(n, 0);
        age_.assign(n, 0.f);
        missing_.assign(n, 0);
        reached_.assign(n, 0);
        entries_.assign(n * kSections, 0);
        tints_.storage(n * kTintWords * 4, nullptr, GL_DYNAMIC_STORAGE_BIT);
        world.remeshEverything();
    }
    const std::vector<World::Cell>& cells = world.cells();
    for (size_t i = 0; i < cells.size(); ++i) {
        const World::Cell& c = cells[i];
        const bool here = c.stage == World::Stage::Lit;
        if (owned_[i] && (!here || !(owner_[i] == c.pos))) {
            for (int s = 0; s < kSections; ++s) release(indexOf(i, s));
            owned_[i] = 0;
            covered_[i] = 0;
        }
        if (here && !owned_[i]) {
            owned_[i] = 1;
            owner_[i] = c.pos;
            glNamedBufferSubData(tints_.id(), GLintptr(i * kTintWords * 4), GLsizeiptr(kTintWords * 4), &c.chunk->tints);
        }
    }
}

// --- what can be seen ------------------------------------------------------------------------------------------------

// Walks outwards from the camera from section to section, only through faces that open blocks connect, never turning back.
void ChunkRenderer::findVisible(const World& world, const View& view) {
    ++search_;
    seen_.clear();
    near_.clear();
    queue_.clear();
    std::fill(missing_.begin(), missing_.end(), uint8_t(0));
    std::fill(reached_.begin(), reached_.end(), uint8_t(0));
    const int cx = view.block.x >> 5, cy = view.block.y >> 5, cz = view.block.z >> 5, radius = world.radius();
    const uint32_t stamp = search_ << 6;
    auto visit = [&](int x, int y, int z, int entered, int travelled) {
        if (y < 0 || y >= kSections || (x - cx) * (x - cx) + (z - cz) * (z - cz) > radius * radius) return;
        const size_t slot = world.slot({x, z});
        uint32_t& e = entries_[indexOf(slot, y)];
        if ((e & ~63u) != stamp) {
            if (!world.meshable({x, z})) return;
            e = stamp;
        }
        const uint32_t bit = 1u << std::min(entered, 5);
        if (e & bit) return;
        const bool first = (e & 63u) == 0;
        e |= bit;
        queue_.push_back({int16_t(x - cx), int16_t(y), int16_t(z - cz), uint8_t(entered), uint8_t(travelled)});
        if (!first) return;
        const uint32_t index = indexOf(slot, y);
        const IVec3 origin{x * kChunk, y * kChunk, z * kChunk};
        near_.push_back({origin, index});
        reached_[slot] = 1;
        if (!sections_[index].built) missing_[slot] = 1;
        const Vec3 lo = view.relative(origin.x, origin.y, origin.z);
        if (view.sees(lo, lo + Vec3{32, 32, 32})) seen_.push_back({origin, index});
    };
    if (cy >= 0 && cy < kSections) visit(cx, cy, cz, 6, 0);
    else for (int z = -radius; z <= radius; ++z) for (int x = -radius; x <= radius; ++x) visit(cx + x, cy < 0 ? 0 : kSections - 1, cz + z, cy < 0 ? 2 : 3, 0);
    for (size_t head = 0; head < queue_.size(); ++head) {
        const Step s = queue_[head];
        const int x = cx + s.x, z = cz + s.z;
        const uint16_t open = world.cells()[world.slot({x, z})].openings[size_t(s.y)];
        for (int f = 0; f < 6; ++f) {
            if (s.travelled >> opposite(f) & 1) continue;
            if (s.entered < 6 && !connects(open, s.entered, f)) continue;
            visit(x + kFaceX[f], s.y + kFaceY[f], z + kFaceZ[f], opposite(f), s.travelled | 1 << f);
        }
    }
    for (size_t i = 0; i < covered_.size(); ++i)
        if (!covered_[i] && reached_[i] && !missing_[i]) { covered_[i] = 1; age_[i] = 0; }
    stats.visible = int(seen_.size());
}

// Chunks take over from the distant land little by little: in time when they appear, with the distance at the edge.
void ChunkRenderer::blend(const World& world, const View& view, float fade) {
    const float edge = float(world.radius() * kChunk) - 6.f;
    for (size_t i = 0; i < covered_.size(); ++i) {
        uint8_t now = 0;
        if (covered_[i]) {
            age_[i] = std::min(1.f, age_[i] + fade);
            const Vec3 r = view.relative(owner_[i].x * kChunk + 16, view.block.y, owner_[i].z * kChunk + 16);
            now = uint8_t(255.f * std::min(age_[i], clamp01((edge - std::sqrt(r.x * r.x + r.z * r.z)) / 22.f)));
        }
        if (now != shown_[i]) { shown_[i] = now; ++coverageVersion_; }
    }
}

float ChunkRenderer::progress() const {
    if (near_.empty()) return 0.f;
    int built = 0;
    for (const Seen& s : near_) built += sections_[s.index].built;
    return float(built) / float(near_.size());
}

bool ChunkRenderer::covered(ChunkPos p) const {
    if (!grid_) return false;
    const auto i = size_t((p.z & (grid_ - 1)) * grid_ + (p.x & (grid_ - 1)));
    return shown_[i] == 255 && owner_[i] == p;
}

// --- meshing ---------------------------------------------------------------------------------------------------------

void ChunkRenderer::startJobs(World& world, bool bushyLeaves) {
    const int limit = jobs_.threadCount() * 4 + 4;
    MeshOptions options;
    options.bushyLeaves = bushyLeaves;
    auto start = [&](const Seen& s, float priority) {
        Section& e = sections_[s.index];
        const ChunkPos pos = owner_[s.index / kSections];
        const int section = int(s.index % kSections);
        const World::Cell& c = world.cells()[s.index / kSections];
        if (e.busy || (e.built && !(c.dirty >> section & 1))) return;
        e.busy = true;
        ++e.ticket;
        ++inFlight_;
        jobs_.submit(priority, [inbox = inbox_, pos, section, ticket = e.ticket, input = std::make_shared<MeshInput>(world.meshInput(pos, section, options))] {
            Done d{pos, section, ticket, buildMesh(*input)};
            std::lock_guard lock(inbox->mutex);
            inbox->done.push_back(std::move(d));
        });
        world.meshed(pos, uint16_t(1 << section));
    };
    // edits first, then what is in the picture, then what is behind the player; all lists start at the camera
    for (const Seen& s : seen_) if (sections_[s.index].built) start(s, -1.f);
    for (const Seen& s : seen_) { if (inFlight_ >= limit) return; start(s, 0.5f); }
    for (const Seen& s : near_) { if (inFlight_ >= limit) return; start(s, 1.5f); }
}

void ChunkRenderer::receive(World& world, gl::Stream& stream) {
    {
        std::lock_guard lock(inbox_->mutex);
        inFlight_ -= int(inbox_->done.size());
        for (Done& d : inbox_->done) waiting_.push_back(std::move(d));
        inbox_->done.clear();
    }
    size_t taken = 0;
    for (; taken < waiting_.size(); ++taken) {
        const Done& d = waiting_[taken];
        const size_t slot = world.slot(d.pos);
        const uint32_t index = indexOf(slot, d.section);
        if (!owned_[slot] || !(owner_[slot] == d.pos) || sections_[index].ticket != d.ticket) continue;
        const auto n = uint32_t(d.mesh.quads.size());
        size_t from = 0;
        if (n) {
            const size_t bytes = size_t(n) * sizeof(Quad);
            const gl::Stream::Slice slice = stream.left() > bytes + (2u << 20) ? stream.take(bytes) : gl::Stream::Slice{nullptr, 0};
            if (!slice.data && taken > 0) break;   // the rest waits for the next frame
            const uint32_t offset = arena_.allocate(n);
            if (slice.data) {
                std::memcpy(slice.data, d.mesh.quads.data(), bytes);
                from = slice.offset;
                glCopyNamedBufferSubData(stream.id(), arena_.id(), GLintptr(from), GLintptr(size_t(offset) * sizeof(Quad)), GLsizeiptr(bytes));
            } else glNamedBufferSubData(arena_.id(), GLintptr(size_t(offset) * sizeof(Quad)), GLsizeiptr(bytes), d.mesh.quads.data());
            Section& s = sections_[index];
            if (s.quads) arena_.release(s.offset, s.quads);
            s.offset = offset;
            s.quads = n;
        } else if (sections_[index].quads) {
            arena_.release(sections_[index].offset, sections_[index].quads);
            sections_[index].quads = 0;
        }
        Section& s = sections_[index];
        s.start = d.mesh.start;
        s.built = true;
        s.busy = false;
    }
    waiting_.erase(waiting_.begin(), waiting_.begin() + std::ptrdiff_t(taken));
}

void ChunkRenderer::update(World& world, const View& view, gl::Stream& stream, bool bushyLeaves, float fade) {
    follow(world);
    receive(world, stream);
    findVisible(world, view);
    blend(world, view, fade);
    startJobs(world, bushyLeaves);
    stats.waiting = inFlight_;
    stats.bytes = size_t(arena_.used()) * sizeof(Quad);
}

// --- drawing ---------------------------------------------------------------------------------------------------------

void ChunkRenderer::submit(const std::vector<Draw>& draws, const View& view, gl::Stream& stream) {
    if (draws.empty()) return;
    const size_t bytes = draws.size() * (sizeof(gl::DrawCommand) + 16) + 512;
    if (stream.left() < bytes) return;
    const auto commands = stream.take(draws.size() * sizeof(gl::DrawCommand), 4), origins = stream.take(draws.size() * 16, 16);
    auto* c = static_cast<gl::DrawCommand*>(commands.data);
    auto* at = static_cast<int32_t*>(origins.data);
    for (size_t i = 0; i < draws.size(); ++i) {
        const Draw& d = draws[i];
        c[i] = {d.quads * 6, 1, 0, int32_t(d.first * 4), uint32_t(i)};
        const int32_t v[4] = {d.origin.x - view.block.x, d.origin.y - view.block.y, d.origin.z - view.block.z, int32_t(d.slot | uint32_t(shown_[d.slot]) << 16)};
        std::memcpy(at + i * 4, v, 16);
        stats.quads += d.quads;
    }
    arena_.bind();
    tints_.bind(GL_SHADER_STORAGE_BUFFER, 1);
    glBindVertexArray(layout_.id());
    glVertexArrayVertexBuffer(layout_.id(), 0, stream.id(), GLintptr(origins.offset), 16);
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, stream.id());
    glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_INT, reinterpret_cast<const void*>(commands.offset), GLsizei(draws.size()), 0);
    stats.drawn += int(draws.size());
}

void ChunkRenderer::draw(Pass pass, const View& view, gl::Stream& stream) {
    draws_.clear();
    if (pass == Pass::Solid) stats.quads = 0, stats.drawn = 0;
    auto add = [&](const Section& s, const Seen& e, uint32_t from, uint32_t to) {
        for (; from < to; from += kMaxPerDraw) draws_.push_back({s.offset + from, std::min(to - from, kMaxPerDraw), e.origin, e.index / kSections});
    };
    for (const Seen& e : seen_) {
        const Section& s = sections_[e.index];
        const uint8_t shown = shown_[e.index / kSections];
        if (!s.quads || !shown || (pass == Pass::Solid && shown < 255) || (pass == Pass::Fading && shown == 255)) continue;
        if (pass == Pass::Cutout) {
            const Vec3 r = view.relative(e.origin.x + 16, e.origin.y + 16, e.origin.z + 16);
            add(s, e, s.start[SectionMesh::Cutout], s.start[dot(r, r) < kTwigs * kTwigs ? SectionMesh::Blended : SectionMesh::Twigs]);
            continue;
        }
        if (pass == Pass::Blended) { add(s, e, s.start[SectionMesh::Blended], s.start[SectionMesh::Blended + 1]); continue; }
        const Vec3 r = view.relative(e.origin.x, e.origin.y, e.origin.z);
        const bool shows[7] = {r.x + 32 > 0, r.x < 0, r.y + 32 > 0, r.y < 0, r.z + 32 > 0, r.z < 0, true};
        for (size_t g = 0; g < 7;) {   // neighbouring groups become one draw
            if (!shows[g] || s.start[g] == s.start[g + 1]) { ++g; continue; }
            const size_t from = g;
            while (g < 7 && (shows[g] || s.start[g] == s.start[g + 1])) ++g;
            add(s, e, s.start[from], s.start[g]);
        }
    }
    if (pass == Pass::Blended) std::reverse(draws_.begin(), draws_.end());   // far ones first
    submit(draws_, view, stream);
}

void ChunkRenderer::drawShadow(Pass pass, const View& view, Vec3 toLight, float radius, gl::Stream& stream) {
    draws_.clear();
    const bool lit[7] = {toLight.x < 0, toLight.x > 0, toLight.y < 0, toLight.y > 0, toLight.z < 0, toLight.z > 0, true};
    constexpr float kBall = 27.8f;   // around a section
    for (size_t slot = 0; slot < owned_.size(); ++slot) {
        if (!owned_[slot]) continue;
        const Vec3 corner = view.relative(owner_[slot].x * kChunk + 16, 16, owner_[slot].z * kChunk + 16);
        if (std::fabs(corner.x) > 900.f || std::fabs(corner.z) > 900.f) continue;
        for (int y = 0; y < kSections; ++y) {
            const Section& s = sections_[indexOf(slot, y)];
            if (!s.quads) continue;
            const Vec3 c = corner + Vec3{0, float(y * kChunk), 0};
            const float along = dot(c, toLight);
            const Vec3 across = c - toLight * along;
            if (along < -radius - kBall || dot(across, across) > (radius + kBall) * (radius + kBall)) continue;
            const IVec3 origin{owner_[slot].x * kChunk, y * kChunk, owner_[slot].z * kChunk};
            if (pass == Pass::Cutout) {
                if (const uint32_t n = s.start[radius < 60.f ? SectionMesh::Blended : SectionMesh::Twigs] - s.start[SectionMesh::Cutout]) draws_.push_back({s.offset + s.start[SectionMesh::Cutout], std::min(n, kMaxPerDraw), origin, uint32_t(slot)});
                continue;
            }
            for (size_t g = 0; g < 7;) {
                if (!lit[g] || s.start[g] == s.start[g + 1]) { ++g; continue; }
                const size_t from = g;
                while (g < 7 && (lit[g] || s.start[g] == s.start[g + 1])) ++g;
                draws_.push_back({s.offset + s.start[from], std::min(s.start[g] - s.start[from], kMaxPerDraw), origin, uint32_t(slot)});
            }
        }
    }
    submit(draws_, view, stream);
}

}  // namespace bc
