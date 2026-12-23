#include "render/occlusion.h"

namespace bc {

Occlusion::Occlusion() : choose_(gl::Shader::compute("cull.comp")), test_("box.vert", "box.frag") { none_.create(); }

void Occlusion::begin(size_t pieces, bool enabled) {
    draws_.clear();
    boxes_.clear();
    enabled_ = enabled;
    if (pieces <= pieces_) return;
    pieces_ = pieces + pieces / 2;
    const std::vector<uint32_t> never(pieces_, 0);
    visible_.storage(pieces_ * sizeof(uint32_t), never.data());
}

uint32_t Occlusion::box(uint32_t piece, Vec3 low, Vec3 high) {
    const Vec3 rim{0.13f, 0.13f, 0.13f};   // so that no surface lies in the side of its own box
    low = low - rim;
    high = high + rim;
    constexpr float near = 0.3f;
    if (low.x < near && high.x > -near && low.y < near && high.y > -near && low.z < near && high.z > -near) return piece | kAlways;   // the camera is inside
    boxes_.push_back({low, piece, high, 0});
    return piece;
}

void Occlusion::draw(uint32_t box, uint32_t firstQuad, uint32_t quads, uint32_t instance, bool late) {
    for (; quads; firstQuad += gl::kQuadsPerDraw) {
        const uint32_t n = std::min(quads, gl::kQuadsPerDraw);
        draws_.push_back({{n * 6, 1, 0, int32_t(firstQuad * 4), instance}, box | (late ? kLate : 0)});
        quads -= n;
    }
}

void Occlusion::upload(gl::Stream& stream) {
    stream_ = stream.id();
    const size_t bytes = draws_.size() * sizeof(Draw), at = stream.write(draws_.data(), draws_.size());
    boxesAt_ = stream.write(boxes_.data(), boxes_.size());
    ready_ = at != SIZE_MAX && boxesAt_ != SIZE_MAX && !draws_.empty();
    if (!ready_) return;
    if (draws_.size() > room_) {
        room_ = draws_.size() * 2;
        commands_.storage(room_ * sizeof(Draw));
    }
    glCopyNamedBufferSubData(stream.id(), commands_.id(), GLintptr(at), 0, GLsizeiptr(bytes));
}

void Occlusion::choose(int round) const {
    if (!ready_) return;
    choose_.use().set("uRound", enabled_ ? round : round + 2).set("uDraws", int(draws_.size()));
    commands_.bind(GL_SHADER_STORAGE_BUFFER, 2);
    visible_.bind(GL_SHADER_STORAGE_BUFFER, 3);
    glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT);
    glDispatchCompute(GLuint(draws_.size() + 63) / 64, 1, 1);
    glMemoryBarrier(GL_COMMAND_BARRIER_BIT);
}

void Occlusion::showNew() const {
    if (!ready_) return;
    if (enabled_ && !boxes_.empty()) {
        glDepthMask(GL_FALSE);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glEnable(GL_CULL_FACE);
        glBindVertexArray(none_.id());
        glBindBufferRange(GL_SHADER_STORAGE_BUFFER, 2, stream_, GLintptr(boxesAt_), GLsizeiptr(boxes_.size() * sizeof(Box)));
        visible_.bind(GL_SHADER_STORAGE_BUFFER, 3);
        test_.use();
        glDrawArraysInstanced(GL_TRIANGLES, 0, 36, GLsizei(boxes_.size()));
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
    }
    choose(1);
}

void Occlusion::submit(Range r) const {
    if (!ready_ || !r.count) return;
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, commands_.id());
    glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_INT, reinterpret_cast<const void*>(size_t(r.first) * sizeof(Draw)), GLsizei(r.count), sizeof(Draw));
}

}  // namespace bc
