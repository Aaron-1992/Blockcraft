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
constexpr size_t kTintWords = sizeof(Tints) / 4;
constexpr float kTwigs = 88.f;        // blocks up to which the twigs around leaves are drawn; they shrink before that, see quad.glsl
constexpr float kOpenLeaves = 64.f;   // blocks from which on canopies are solid; they close before that, see world.frag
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
    changes_.clear();
    ++meshVersion_;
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
            for (int s = 0; s < kSections; ++s) {
                if (sections_[indexOf(i, s)].quads) noteChange({owner_[i].x * kChunk, s * kChunk, owner_[i].z * kChunk});
                release(indexOf(i, s));
            }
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
        s.sunlit = d.mesh.sunlit;
        s.low = d.mesh.low;
        s.high = d.mesh.high;
        noteChange({d.pos.x * kChunk, d.section * kChunk, d.pos.z * kChunk});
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

template <class F>
void ChunkRenderer::eachSide(const Section& s, size_t first, const bool* shows, size_t count, F&& add) {
    auto empty = [&](size_t g) { return s.start[first + g] == s.start[first + g + 1]; };
    for (size_t g = 0; g < count;) {
        if (!shows[g] || empty(g)) { ++g; continue; }
        const size_t from = g;
        while (g < count && (shows[g] || empty(g))) ++g;
        add(s.start[first + from], s.start[first + g]);
    }
}

std::array<int32_t, 4> ChunkRenderer::placeOf(const Seen& e, const View& view) const {
    const uint32_t slot = e.index / kSections;
    return {e.origin.x - view.block.x, e.origin.y - view.block.y, e.origin.z - view.block.z, int32_t(slot | uint32_t(shown_[slot]) << 16)};
}

void ChunkRenderer::bind(GLuint places, size_t offset) const {
    arena_.bind();
    tints_.bind(GL_SHADER_STORAGE_BUFFER, 1);
    glBindVertexArray(layout_.id());
    glVertexArrayVertexBuffer(layout_.id(), 0, places, GLintptr(offset), 16);
}

void ChunkRenderer::collect(const View& view, Occlusion& list, gl::Stream& stream) {
    struct Item { const Section* s; uint32_t box; uint8_t shown; bool open, twigs, shows[7]; };
    static thread_local std::vector<Item> items;
    items.clear();
    places_.clear();
    stats.quads = 0;
    for (const Seen& e : seen_) {
        const Section& s = sections_[e.index];
        const uint8_t shown = shown_[e.index / kSections];
        if (!s.quads || !shown) continue;
        const Vec3 r = view.relative(e.origin.x, e.origin.y, e.origin.z);
        const Vec3 low = r + Vec3{float(s.low[0]), float(s.low[1]), float(s.low[2])}, high = r + Vec3{float(s.high[0]), float(s.high[1]), float(s.high[2])};
        if (!view.sees(low, high)) continue;
        const Vec3 gap{std::max({low.x, -high.x, 0.f}), std::max({low.y, -high.y, 0.f}), std::max({low.z, -high.z, 0.f})};
        const float away = dot(gap, gap);
        items.push_back({&s, list.box(e.index, low, high), shown, away < kOpenLeaves * kOpenLeaves, away < kTwigs * kTwigs, {high.x > 0, low.x < 0, high.y > 0, low.y < 0, high.z > 0, low.z < 0, true}});
        places_.push_back(placeOf(e, view));
    }
    for (int p = 0; p < 5; ++p) {
        const Pass pass = Pass(p);
        ranges_[size_t(p)].first = list.size();
        for (size_t k = 0; k < items.size(); ++k) {
            const size_t i = pass == Pass::Blended ? items.size() - 1 - k : k;   // see-through things from the back to the front
            const Item& t = items[i];
            const Section& s = *t.s;
            auto add = [&](uint32_t from, uint32_t to) { list.draw(t.box, s.offset + from, to - from, uint32_t(i), pass == Pass::Blended); stats.quads += to - from; };
            if (pass == Pass::Solid || pass == Pass::Fading) { if ((pass == Pass::Solid) == (t.shown == 255)) eachSide(s, SectionMesh::SolidFirst, t.shows, 7, add); }
            else if (pass == Pass::Canopy) { if (!t.open) eachSide(s, SectionMesh::LeavesFirst, t.shows, 6, add); }
            else if (pass == Pass::Cutout) add(s.start[t.open ? SectionMesh::LeavesFirst : SectionMesh::Cutout], s.start[t.twigs ? SectionMesh::Blended : SectionMesh::Twigs]);
            else add(s.start[SectionMesh::Blended], s.start[SectionMesh::kGroups]);
        }
        ranges_[size_t(p)].count = list.size() - ranges_[size_t(p)].first;
    }
    placesIn_ = stream.id();
    placesAt_ = stream.write(places_.data(), places_.size());
    if (placesAt_ == SIZE_MAX) ranges_ = {};
}

void ChunkRenderer::draw(Pass pass, const Occlusion& list) const {
    if (!ranges_[size_t(pass)].count) return;
    bind(placesIn_, placesAt_);
    list.submit(ranges_[size_t(pass)]);
}

// --- shadows ---------------------------------------------------------------------------------------------------------

namespace {
bool shadesSphere(IVec3 section, const View& view, Vec3 toLight, float radius) {
    const Vec3 c = view.relative(section.x + 16, section.y + 16, section.z + 16);
    const float along = dot(c, toLight), reach = radius + 27.8f;   // the ball around a section
    const Vec3 across = c - toLight * along;
    return along > -reach && dot(across, across) < reach * reach;
}
}  // namespace

void ChunkRenderer::noteChange(IVec3 origin) {
    changes_.push_back({++meshVersion_, origin});
    if (changes_.size() > 512) changes_.pop_front();
}

bool ChunkRenderer::changedSince(uint32_t version, const View& view, Vec3 toLight, float radius) const {
    if (version == meshVersion_) return false;
    if (changes_.empty() || changes_.front().version > version + 1) return true;   // too long ago to tell
    for (auto c = changes_.rbegin(); c != changes_.rend() && c->version > version; ++c) if (shadesSphere(c->origin, view, toLight, radius)) return true;
    return false;
}

void ChunkRenderer::findCasters(Casters& out, const View& view, Vec3 toLight, float radius) const {
    out.sections.clear();
    out.next = 0;
    out.quads = 0;
    for (size_t slot = 0; slot < owned_.size(); ++slot) {
        if (!owned_[slot]) continue;
        for (int y = 0; y < kSections; ++y) {
            const Section& s = sections_[indexOf(slot, y)];
            const IVec3 origin{owner_[slot].x * kChunk, y * kChunk, owner_[slot].z * kChunk};
            if (!s.quads || !s.sunlit || !shadesSphere(origin, view, toLight, radius)) continue;   // no ray of the sun gets past anything in a sealed cave
            out.sections.push_back({origin, indexOf(slot, y)});
            out.quads += s.quads;
        }
    }
    auto height = [&](const Seen& e) { return float(e.origin.x - view.block.x) * toLight.x + float(e.origin.y) * toLight.y + float(e.origin.z - view.block.z) * toLight.z; };
    std::sort(out.sections.begin(), out.sections.end(), [&](const Seen& a, const Seen& b) { return height(a) > height(b); });   // what is on top hides the rest
}

void ChunkRenderer::drawShadow(Pass pass, Casters& casters, const View& view, Vec3 toLight, uint32_t atMost, gl::Stream& stream) {
    casts_.clear();
    places_.clear();
    const bool x = toLight.x > 0, y = toLight.y > 0, z = toLight.z > 0, lit[13] = {!x, x, !y, y, !z, z, true, !x, x, !y, y, !z, z};
    for (uint32_t quads = 0; !casters.done() && quads < atMost; ++casters.next) {
        const Seen& e = casters.sections[casters.next];
        const size_t slot = e.index / kSections;
        const Section& s = sections_[e.index];
        if (!owned_[slot] || !(owner_[slot] == ChunkPos{e.origin.x >> 5, e.origin.z >> 5}) || !s.quads) continue;   // gone in the meantime
        auto add = [&](uint32_t from, uint32_t to) {
            for (; from < to; from += gl::kQuadsPerDraw) casts_.push_back({std::min(to - from, gl::kQuadsPerDraw) * 6, 1, 0, int32_t((s.offset + from) * 4), uint32_t(places_.size())});
        };
        if (pass == Pass::Cutout) add(s.start[SectionMesh::LeavesFirst], s.start[SectionMesh::Blended]);
        else eachSide(s, SectionMesh::SolidFirst, lit, pass == Pass::Canopy ? 13 : 7, add);
        places_.push_back(placeOf(e, view));
        quads += s.quads;
    }
    if (casts_.empty()) return;
    const size_t commands = stream.write(casts_.data(), casts_.size()), at = stream.write(places_.data(), places_.size());
    if (commands == SIZE_MAX || at == SIZE_MAX) return;
    bind(stream.id(), at);
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, stream.id());
    glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_INT, reinterpret_cast<const void*>(commands), GLsizei(casts_.size()), 0);
}

}  // namespace bc
