#include "render/renderer.h"

#include <cmath>

#include "core/log.h"
#include "core/noise.h"
#include "game/session.h"

namespace bc {

// Same layout as the block in common.glsl.
struct Renderer::FrameBlock {
    Mat4 viewProj, invViewProj, steady, prev, shadow[4];
    Vec4 shadowFar, shadowTexel, shadowLayer;
    int32_t camera[4];
    Vec4 cameraFract, sun, moon, light, lightColour, screen, jitter, fog, weather, medium, hand, exposure, near, turn;
};

Vec3 lookDirection(float yaw, float pitch) { return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)}; }

namespace {
Vec4 vec4(Vec3 v, float w) { return {v.x, v.y, v.z, w}; }
float halton(int i, int base) { float f = 1, r = 0; for (; i > 0; i /= base) { f /= float(base); r += f * float(i % base); } return r; }
constexpr float kNear = 0.05f;
}  // namespace

Renderer::Renderer(JobSystem& jobs) : chunks_(jobs), distant_(jobs, (textures_.load(), textures_)), actors_(textures_), specks_(textures_) {
    stream_.create(24u << 20);
    buildCloudNoise();
    land_.make2D(GL_RGBA8, 1024, 1024, 1, GL_LINEAR, GL_REPEAT);
    buildShaders();
}

void Renderer::buildShaders() {
    const GraphicsOptions& o = options_;
    std::vector<std::string> solid, light{"SHADOW_TAPS " + std::string(o.shadows >= 3 ? "12" : o.shadows == 2 ? "8" : "4"), "CAUSTICS"}, water;
    if (o.parallax) solid.push_back("PARALLAX");
    if (o.reflections) light.push_back("MIRROR");
    if (o.mist) { light.push_back("VOLUME"); water.push_back("VOLUME"); }
    solid_ = gl::Shader("world.vert", "world.frag", solid);
    solid.push_back("FADING");
    fading_ = gl::Shader("world.vert", "world.frag", solid);
    canopy_ = gl::Shader("world.vert", "world.frag", {"CANOPY", "FADING"});
    cutout_ = gl::Shader("world.vert", "world.frag", {"CUTOUT"});
    shadowSolid_ = gl::Shader("shadow.vert", "shadow.frag");
    shadowCutout_ = gl::Shader("shadow.vert", "shadow.frag", {"CUTOUT"});
    clouds_ = gl::Shader("screen.vert", "clouds.frag");
    mist_ = gl::Shader("screen.vert", "volume.frag");
    light_ = gl::Shader("screen.vert", "light.frag", light);
    water_ = gl::Shader("world.vert", "water.frag", water);
    taa_ = gl::Shader("screen.vert", "taa.frag");
    bloomDown_ = gl::Shader("screen.vert", "bloom_down.frag");
    bloomUp_ = gl::Shader("screen.vert", "bloom_up.frag");
    final_ = gl::Shader("screen.vert", "final.frag");
}

void Renderer::setOptions(const GraphicsOptions& o) {
    if (o == options_) return;
    const bool shaders = o.parallax != options_.parallax || o.reflections != options_.reflections || o.mist != options_.mist || o.shadows != options_.shadows;
    const bool size = o.renderScale != options_.renderScale || o.shadows != options_.shadows, leaves = o.bushyLeaves != options_.bushyLeaves;
    options_ = o;
    if (shaders) buildShaders();
    if (size) width_ = 0;
    if (leaves && world_) world_->remeshEverything();
}

void Renderer::setWorld(World* world) {
    world_ = world;
    chunks_.reset();
    distant_.setWorld(world ? world->generatorPtr() : nullptr);
    if (world) buildLandMap(world->generator().terrain().atlas());
    fresh_ = true;
    settled_ = 0;
    lastTime_ = -1;
    for (Cascade& c : cascades_) c.valid = false;
}

// Tiling 3D noise: billows in x, finer wisps in y.
void Renderer::buildCloudNoise() {
    constexpr int n = 64;
    std::vector<uint8_t> v(size_t(n) * n * n * 2);
    auto worley = [](Vec3 p, int cells, uint32_t seed) {   // 1 at a centre, 0 far from all
        const int bx = int(p.x * float(cells)), by = int(p.y * float(cells)), bz = int(p.z * float(cells));
        float best = 9;
        for (int k = 0; k < 27; ++k) {
            const int cx = bx + k % 3 - 1, cy = by + k / 3 % 3 - 1, cz = bz + k / 9 - 1;
            const uint32_t h = hash3(floorMod(cx, cells), floorMod(cy, cells), floorMod(cz, cells), seed);
            const Vec3 d = Vec3{float(cx) + hashFloat(h), float(cy) + hashFloat(mix32(h + 1)), float(cz) + hashFloat(mix32(h + 2))} - p * float(cells);
            best = std::min(best, dot(d, d));
        }
        return 1.f - std::min(1.f, std::sqrt(best));
    };
    parallelFor(n, [&](int from, int to) {
        for (int z = from; z < to; ++z)
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    const Vec3 p{(float(x) + 0.5f) / n, (float(y) + 0.5f) / n, (float(z) + 0.5f) / n};
                    const float big = worley(p, 4, 1) * 0.60f + worley(p, 8, 2) * 0.27f + worley(p, 16, 3) * 0.13f, fine = worley(p, 8, 4) * 0.6f + worley(p, 16, 5) * 0.4f;
                    uint8_t* o = &v[(size_t(z) * n * n + size_t(y) * n + size_t(x)) * 2];
                    o[0] = uint8_t(smoothstep(0.12f, 0.80f, big) * 255.f);
                    o[1] = uint8_t(clamp01(fine) * 255.f);
                }
    });
    noise_.make3D(GL_RG8, n, n, n);
    glTextureSubImage3D(noise_.id(), 0, 0, 0, 0, n, n, n, GL_RG, GL_UNSIGNED_BYTE, v.data());
}

void Renderer::buildLandMap(const Atlas& atlas) {
    constexpr int n = 1024, cell = Atlas::kSize / n;
    std::vector<uint8_t> v(size_t(n) * n * 4, 0);
    parallelFor(n, [&](int from, int to) {
        for (int z = from; z < to; ++z)
            for (int x = 0; x < n; ++x) {
                const float h = std::max(atlas.height(Atlas::index(x * cell, z * cell)), 0.f);
                float steep[2] = {0, 0};
                for (const int d : {3, 5, 7, 10, 14, 19, 26, 35, 47, 63, 85, 115}) {
                    const float far = float(d * Atlas::kCell);
                    steep[0] = std::max(steep[0], (atlas.height(Atlas::index(x * cell + d, z * cell)) - h) / far);
                    steep[1] = std::max(steep[1], (atlas.height(Atlas::index(x * cell - d, z * cell)) - h) / far);
                }
                uint8_t* o = &v[(size_t(z) * n + size_t(x)) * 4];
                for (size_t k = 0; k < 2; ++k) o[k] = uint8_t(std::min(steep[k], 1.f) * 255.f);
                o[2] = uint8_t(std::clamp((h + float(kSeaLevel)) * 0.5f, 0.f, 255.f));
            }
    });
    glTextureSubImage2D(land_.id(), 0, 0, 0, n, n, GL_RGBA, GL_UNSIGNED_BYTE, v.data());
}

void Renderer::resize(int w, int h) {
    if (w == width_ && h == height_) return;
    width_ = w;
    height_ = h;
    fresh_ = true;
    depth_.make2D(GL_DEPTH_COMPONENT32F, w, h, 1, GL_NEAREST);
    depthCopy_.make2D(GL_DEPTH_COMPONENT32F, w, h, 1, GL_NEAREST);
    colour_.make2D(GL_RGBA8, w, h, 1, GL_NEAREST);
    normal_.make2D(GL_RGBA16, w, h, 1, GL_NEAREST);
    material_.make2D(GL_RGBA8, w, h, 1, GL_NEAREST);
    lightmap_.make2D(GL_RGBA8, w, h, 1, GL_NEAREST);
    scene_.make2D(GL_R11F_G11F_B10F, w, h);
    sceneCopy_.make2D(GL_R11F_G11F_B10F, w, h);
    geometry_.create();
    geometry_.attach({&colour_, &normal_, &material_, &lightmap_}, &depth_);
    lit_.create();
    lit_.attach({&scene_});
    waterTarget_.create();
    waterTarget_.attach({&scene_}, &depth_);
    soft_.make2D(GL_RGBA16F, w, h);
    softTarget_.create();
    softTarget_.attach({&soft_}, &depthCopy_);   // rain, smoke and lines live here, never in the temporal history
    const int cw = std::max(w / 2, 1), ch = std::max(h / 2, 1);
    for (int i = 0; i < 2; ++i) {
        history_[i].make2D(GL_RGBA16F, w, h);
        historyTarget_[i].create();
        historyTarget_[i].attach({&history_[i]});
        cloud_[i].make2D(GL_RGBA16F, cw, ch);
        cloudTarget_[i].create();
        cloudTarget_[i].attach({&cloud_[i]});
        const float clear[4] = {0, 0, 0, 1};
        glClearTexImage(cloud_[i].id(), 0, GL_RGBA, GL_FLOAT, clear);
    }
    volume_.make2D(GL_RGBA16F, cw, ch);
    volumeTarget_.create();
    volumeTarget_.attach({&volume_});
    for (int i = 0, bw = cw, bh = ch; i < 6; ++i, bw = std::max(bw / 2, 1), bh = std::max(bh / 2, 1)) {
        bloom_[i].make2D(GL_R11F_G11F_B10F, bw, bh);
        bloomTarget_[i].create();
        bloomTarget_[i].attach({&bloom_[i]});
    }
    if (options_.shadows) {
        const int size = options_.shadows == 3 ? 3072 : options_.shadows == 2 ? 2048 : 1024;
        shadow_.makeArray(GL_DEPTH_COMPONENT16, size, size, kShadowLayers);
        glTextureParameteri(shadow_.id(), GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTextureParameteri(shadow_.id(), GL_TEXTURE_COMPARE_FUNC, GL_GEQUAL);
        for (int i = 0; i < kShadowLayers; ++i) { shadowTarget_[i].create(); shadowTarget_[i].attach({}, &shadow_, i); }
        for (int i = 0; i < 4; ++i) { cascades_[size_t(i)] = {}; cascades_[size_t(i)].layer = i; }
        live_ = {};
        spare_ = kSpare;
        growing_.index = -1;
    }
}

void Renderer::fillFrame(const Scene& s, int w, int h) {
    sky_ = skyAt(s.time, s.overcast);
    Mat4 proj = Mat4::perspectiveReversed(s.fovY, float(w) / float(h), kNear);
    const Mat4 look = look_ = Mat4::rotateZ(s.roll) * Mat4::lookDir({}, lookDirection(s.yaw, s.pitch), {0, 1, 0});
    view_.set(s.eye, proj * look);

    FrameBlock f{};
    f.steady = view_.viewProj;
    const int k = frame_ % 16 + 1;
    const Vec2 jitter = options_.smoothing ? Vec2{halton(k, 2) - 0.5f, halton(k, 3) - 0.5f} : Vec2{};
    proj.m[8] += jitter.x * 2.f / float(w);
    proj.m[9] += jitter.y * 2.f / float(h);
    f.viewProj = proj * look;
    f.invViewProj = f.viewProj.inverse();
    if (fresh_) { previous_ = view_.viewProj; previousEye_ = s.eye; }
    f.prev = previous_ * Mat4::translate(s.eye - previousEye_);
    previous_ = view_.viewProj;
    previousEye_ = s.eye;

    planShadows(s);
    Mat4 half;
    half.m[0] = half.m[5] = 0.5f;
    half.m[12] = half.m[13] = 0.5f;
    for (int i = 0; i < 4; ++i) {
        const Cascade& c = i < 2 ? live_[size_t(i)] : cascades_[size_t(i)];
        f.shadow[i] = half * c.matrix * Mat4::translate(s.eye - c.eye);
        f.shadowFar[i] = c.valid ? c.reach : 0.f;
        f.shadowTexel[i] = std::max(c.texel, 1e-4f);
        f.shadowLayer[i] = float(c.layer);
    }

    f.camera[0] = view_.block.x; f.camera[1] = view_.block.y; f.camera[2] = view_.block.z; f.camera[3] = frame_;
    f.cameraFract = vec4(view_.fract, s.seconds);
    f.sun = vec4(sky_.sun, sky_.day);
    f.moon = vec4(sky_.moon, sky_.phase);
    f.light = vec4(sky_.light, sky_.strength);
    f.lightColour = vec4(sky_.lightColour, s.overcast);
    f.screen = {float(w), float(h), 1.f / float(w), 1.f / float(h)};
    const float nearBlocks = float(options_.nearChunks * kChunk);
    const float outside = clamp01(s.skyLight), target = 1.f - smoothstep(0.02f, 0.45f, outside);
    underground_ = fresh_ ? target : underground_ + (target - underground_) * 0.04f;
    const float far = options_.farBlocks > int(nearBlocks) ? float(options_.farBlocks) : nearBlocks - 16.f;
    const float morning = smoothstep(0.30f, 0.05f, std::fabs(sky_.sun.y - 0.05f));
    const float haze = 0.85f / far * (1.f + 2.5f * s.rain + 1.2f * s.overcast);
    f.fog = {haze, (0.0012f + 0.0055f * morning + 0.004f * s.rain) * (1.f - underground_), float(kSeaLevel + 14) - float(s.eye.y), far};
    f.weather = {s.rain, s.wetness, s.snow, s.lightning};
    f.medium = vec4({std::pow(s.mediumColour.x, 2.2f) * 1.6f, std::pow(s.mediumColour.y, 2.2f) * 1.6f, std::pow(s.mediumColour.z, 2.2f) * 1.6f}, float(s.medium));
    f.medium.x = std::min(f.medium.x, 0.95f); f.medium.y = std::min(f.medium.y, 0.95f); f.medium.z = std::min(f.medium.z, 0.95f);
    f.hand = s.handLight;
    f.exposure = {exposure_, options_.gamma, underground_, options_.renderScale};
    f.near = {nearBlocks, options_.sway ? 1.f : 0.f, 0, 0};
    f.turn = {std::cos(sky_.turn), std::sin(sky_.turn), sky_.stars, options_.reflections ? 1.f : 0.f};
    const size_t at = stream_.write(&f, 1);
    glBindBufferRange(GL_UNIFORM_BUFFER, 0, stream_.id(), GLintptr(at), sizeof f);
}

// --- shadows ---------------------------------------------------------------------------------------------------------

namespace {
constexpr float kReach[4] = {13.f, 42.f, 125.f, 420.f};           // blocks
constexpr float kTurn[4] = {0.002f, 0.003f, 0.006f, 0.012f};      // how far the light may turn before a map is drawn anew, radians
constexpr float kStray[4] = {0.9f, 0.4f, 0.35f, 0.35f};           // how much of its margin the player may use up before
constexpr uint32_t kPieces[4] = {1, 3, 8, 12};                    // frames it takes to draw one
}  // namespace

void Renderer::planShadows(const Scene& s) {
    const bool jump = std::fabs(s.time - lastTime_) > 0.002, dark = !options_.shadows || sky_.strength <= 0.f, atOnce = fresh_ || jump;
    lastTime_ = s.time;
    if (dark || atOnce) growing_.index = -1;
    if (growing_.index >= 0 && growing_.casters.done()) {         // finished with the last frame
        Cascade& old = cascades_[size_t(growing_.index)];
        spare_ = old.layer;
        old = growing_.map;
        growing_.index = -1;
    }
    int next = -1;                                                // the map that needs it most
    float most = 1.f;
    for (int i = 0; i < 4; ++i) {
        Cascade& c = cascades_[size_t(i)];
        const float reach = std::min(kReach[i], float(options_.nearChunks * kChunk));
        c.due = false;
        if (dark || (i > 0 && reach < kReach[i - 1] * 1.05f)) { c.valid = false; continue; }
        float need = 1e9f - float(i);
        if (c.valid && c.reach == reach && !atOnce) {
            const Vec3 moved = s.eye - c.eye;
            need = std::max(length(moved) / (kStray[i] * (c.radius - c.reach)), length(sky_.light - c.light) / kTurn[i]);
            if (chunks_.changedSince(c.version, view_, sky_.light, c.radius)) need = std::max(need, i < 2 ? 1e6f : std::fabs(s.seconds - c.time));   // far away once a second will do
        }
        if (need < 1.f) continue;
        if (atOnce || i == 0) { aim(c, i, reach, s); c.due = true; }
        else if (growing_.index < 0 && need >= most) { most = need; next = i; }
    }
    if (next >= 0) {
        growing_.index = next;
        growing_.map = {};
        growing_.map.layer = spare_;
        aim(growing_.map, next, std::min(kReach[next], float(options_.nearChunks * kChunk)), s);
        chunks_.findCasters(growing_.casters, view_, sky_.light, growing_.map.radius);
        growing_.piece = std::max(growing_.casters.quads / kPieces[next] + 1, 20000u);
        glClearTexSubImage(shadow_.id(), 0, 0, 0, spare_, shadow_.width, shadow_.width, 1, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    }
    for (size_t i = 0; i < 2; ++i) {
        const bool due = cascades_[i].valid && (i == 0 || atOnce || frame_ % 2 == 0);
        if (due || !cascades_[i].valid) live_[i] = cascades_[i];
        live_[i].layer = kLive + int(i);
        live_[i].due = due;
    }
}

// The square of the world that a map shows, seen from the light. It moves by whole texels, so that edges do not swim.
void Renderer::aim(Cascade& c, int index, float reach, const Scene& s) const {
    c.reach = reach;
    c.eye = s.eye;
    c.light = sky_.light;
    c.time = s.seconds;
    c.version = chunks_.meshVersion();
    c.radius = reach * 1.08f + 2.f + float(index);                // with a margin for moving on until the next one
    c.valid = true;
    c.texel = 2.f * c.radius / float(shadow_.width);
    const Vec3 right = normalize(cross(Vec3{0, 0, 1}, sky_.light)), up = cross(sky_.light, right);
    auto snapped = [&](Vec3 a) { const double d = s.eye.x * a.x + s.eye.y * a.y + s.eye.z * a.z, t = double(c.texel); return float(std::floor(d / t) * t - d); };
    const Vec3 axis[3] = {right / c.radius, up / c.radius, sky_.light * (0.5f / (c.radius + 40.f))};
    c.matrix = {};
    for (int r = 0; r < 3; ++r) { c.matrix.at(0, r) = axis[r].x; c.matrix.at(1, r) = axis[r].y; c.matrix.at(2, r) = axis[r].z; }
    c.matrix.m[12] = -snapped(right) / c.radius;
    c.matrix.m[13] = -snapped(up) / c.radius;
    c.matrix.m[14] = 0.5f;
}

void Renderer::drawShadows() {
    if (!options_.shadows || !world_) return;
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_GEQUAL);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.6f, -2.f);
    glClearDepth(0.0);
    for (int i = 0; i < 4; ++i) {
        const Cascade& c = cascades_[size_t(i)];
        if (!c.due) continue;
        shadowTarget_[c.layer].bind(shadow_.width, shadow_.width);
        glClear(GL_DEPTH_BUFFER_BIT);
        chunks_.findCasters(casters_, view_, sky_.light, c.radius);
        drawShadow(c, i < 2, casters_, ~0u);
    }
    if (growing_.index >= 0 && !growing_.casters.done()) {
        shadowTarget_[growing_.map.layer].bind(shadow_.width, shadow_.width);
        drawShadow(growing_.map, growing_.index < 2, growing_.casters, growing_.piece);
    }
    for (size_t i = 0; i < 2; ++i) {
        const Cascade& c = live_[i];
        if (!c.due) continue;
        glCopyImageSubData(shadow_.id(), GL_TEXTURE_2D_ARRAY, 0, 0, 0, cascades_[i].layer, shadow_.id(), GL_TEXTURE_2D_ARRAY, 0, 0, 0, c.layer, shadow_.width, shadow_.width, 1);
        shadowTarget_[c.layer].bind(shadow_.width, shadow_.width);
        actors_.drawShadow(c.matrix * Mat4::translate(view_.eye - c.eye), textures_.colours());
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
}

// `detailed`: with light between the leaves, and plants.
void Renderer::drawShadow(const Cascade& c, bool detailed, ChunkRenderer::Casters& casters, uint32_t atMost) {
    using Pass = ChunkRenderer::Pass;
    const Mat4 matrix = c.matrix * Mat4::translate(view_.eye - c.eye);
    const size_t from = casters.next;
    shadowSolid_.use().set("uCascade", matrix);
    glEnable(GL_CULL_FACE);
    chunks_.drawShadow(detailed ? Pass::Solid : Pass::Canopy, casters, view_, c.light, atMost, stream_);
    glDisable(GL_CULL_FACE);
    if (!detailed) return;
    casters.next = from;                                          // the same ones again
    textures_.colours().bind(0);
    shadowCutout_.use().set("uCascade", matrix);
    chunks_.drawShadow(Pass::Cutout, casters, view_, c.light, atMost, stream_);
}

// --- passes ----------------------------------------------------------------------------------------------------------

void Renderer::drawGeometry() {
    geometry_.bind(width_, height_);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_GEQUAL);
    glClearDepth(0.0);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_BLEND);
    if (!world_) return;
    textures_.bind();
    occlusion_.begin(chunks_.pieces() + distant_.pieces(), options_.skipHidden);
    chunks_.collect(view_, occlusion_, stream_);
    if (options_.farBlocks > 0) distant_.collect(view_, *world_, chunks_, chunks_.pieces(), occlusion_, stream_);
    occlusion_.upload(stream_);
    occlusion_.showKnown();
    drawLand();
    occlusion_.showNew();
    drawLand();
    glDisable(GL_CULL_FACE);
    actors_.draw();
    specks_.drawSolid(look_);
    actors_.drawCracks();
    actors_.drawHands();
}

void Renderer::drawLand() {
    using Pass = ChunkRenderer::Pass;
    const bool wire = options_.debugView & 4;
    if (wire) glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    glEnable(GL_CULL_FACE);
    solid_.use();
    chunks_.draw(Pass::Solid, occlusion_);
    fading_.use();
    chunks_.draw(Pass::Fading, occlusion_);
    canopy_.use();
    chunks_.draw(Pass::Canopy, occlusion_);
    glDisable(GL_CULL_FACE);
    cutout_.use();
    chunks_.draw(Pass::Cutout, occlusion_);
    glEnable(GL_CULL_FACE);
    distant_.draw(occlusion_);
    if (wire) glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
}

void Renderer::drawClouds() {
    noise_.bind(9);
    if (!options_.clouds) return;
    cloudTarget_[now_].bind(cloud_[0].width, cloud_[0].height);
    depth_.bind(0);
    cloud_[1 - now_].bind(1);
    clouds_.use().set("uSteps", options_.clouds > 1 ? 18 : 9);
    gl::drawFullscreen();
}

void Renderer::drawMist() {
    if (!options_.mist) return;
    volumeTarget_.bind(volume_.width, volume_.height);
    depth_.bind(0);
    shadow_.bind(7);
    mist_.use().set("uSteps", 10);
    gl::drawFullscreen();
}

void Renderer::drawLight() {
    lit_.bind(width_, height_);
    depth_.bind(0);
    colour_.bind(1);
    normal_.bind(2);
    material_.bind(3);
    lightmap_.bind(4);
    volume_.bind(5);
    cloud_[now_].bind(6);
    shadow_.bind(7);
    history_[1 - now_].bind(11);
    land_.bind(13);
    light_.use();
    gl::drawFullscreen();
}

void Renderer::drawWater() {
    if (!world_) return;
    glCopyImageSubData(scene_.id(), GL_TEXTURE_2D, 0, 0, 0, 0, sceneCopy_.id(), GL_TEXTURE_2D, 0, 0, 0, 0, width_, height_, 1);
    glCopyImageSubData(depth_.id(), GL_TEXTURE_2D, 0, 0, 0, 0, depthCopy_.id(), GL_TEXTURE_2D, 0, 0, 0, 0, width_, height_, 1);
    waterTarget_.bind(width_, height_);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_GEQUAL);
    glDepthMask(GL_TRUE);
    textures_.bind();
    sceneCopy_.bind(3);
    depthCopy_.bind(4);
    glDisable(GL_CULL_FACE);
    water_.use().set("uLiquids", 1);
    chunks_.draw(ChunkRenderer::Pass::Blended, occlusion_);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    water_.set("uLiquids", 0);
    chunks_.draw(ChunkRenderer::Pass::Blended, occlusion_);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
}

void Renderer::smooth() {
    historyTarget_[now_].bind(width_, height_);
    scene_.bind(0);
    history_[1 - now_].bind(1);
    depth_.bind(2);
    lightmap_.bind(4);
    taa_.use().set("uKeep", options_.smoothing && !fresh_ ? 0.93f : 0.f);
    gl::drawFullscreen();
    softTarget_.bind(width_, height_);
    glClearColor(0.f, 0.f, 0.f, 0.f);
    glClear(GL_COLOR_BUFFER_BIT);   // the depth copied aside stays: the lines still test against the world
    depth_.bind(14);
    specks_.drawSoft(look_);
    specks_.drawLines(height_);
}

void Renderer::drawBloom() {
    bloomDown_.use();
    const gl::Texture* from = &history_[now_];
    for (int i = 0; i < 6; ++i) {
        bloomTarget_[i].bind(bloom_[i].width, bloom_[i].height);
        from->bind(0);
        bloomDown_.set("uTexel", Vec2{1.f / float(from->width), 1.f / float(from->height)}).set("uFirst", i == 0 ? 1 : 0);
        gl::drawFullscreen();
        from = &bloom_[i];
    }
    measure();
    if (!options_.bloom) return;
    glEnable(GL_BLEND);
    glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
    glBlendColor(0, 0, 0, 0.58f);
    bloomUp_.use();
    for (int i = 4; i >= 0; --i) {
        bloomTarget_[i].bind(bloom_[i].width, bloom_[i].height);
        bloom_[i + 1].bind(0);
        bloomUp_.set("uTexel", Vec2{1.f / float(bloom_[i + 1].width), 1.f / float(bloom_[i + 1].height)});
        gl::drawFullscreen();
    }
    glDisable(GL_BLEND);
}

// Reads how bright the picture is, three frames late, and lets the eyes get used to it.
void Renderer::measure() {
    const int slot = frame_ % 3;
    gl::Texture& small = bloom_[5];
    const size_t pixels = size_t(small.width) * size_t(small.height);
    std::vector<Vec4>& values = meterValues_;
    if (metered_ >= 3 && values.size() == pixels) {
        glGetNamedBufferSubData(meter_[slot].id(), 0, GLsizeiptr(pixels * 16), values.data());
        double sum = 0, squares = 0, weight = 0;
        for (size_t i = 0; i < pixels; ++i) {
            const float x = (float(i % size_t(small.width)) + 0.5f) / float(small.width) - 0.5f, y = (float(i / size_t(small.width)) + 0.5f) / float(small.height) - 0.5f, k = std::exp(-(x * x + y * y) * 5.f);
            const float l = 0.2126f * values[i].x + 0.7152f * values[i].y + 0.0722f * values[i].z;
            if (std::isfinite(l)) { sum += double(k) * std::log(double(l) + 1e-4); squares += double(k * l * l); weight += double(k); }
        }
        // the usual mean of the logarithms, but not so far below its bright spots that lamps in the dark would burn out
        const float bright = weight > 0 ? float(std::max(std::exp(sum / weight), 0.35 * std::sqrt(squares / weight))) : 1.f;
        adapted_ += (bright - adapted_) * (settled_ < 12 ? 1.f : bright > adapted_ ? 0.06f : 0.025f);
        ++settled_;
        exposure_ = 0.30f * std::pow(std::clamp(adapted_, 0.08f, 12.f), -0.62f);   // floor raised from 0.008: max exposure was ~6x, which whites out a dark-adapted view of anything lit
    }
    if (values.size() != pixels) { values.assign(pixels, {}); for (gl::Buffer& b : meter_) b.storage(pixels * 16, nullptr, GL_CLIENT_STORAGE_BIT); metered_ = 0; }
    ++metered_;
    glBindBuffer(GL_PIXEL_PACK_BUFFER, meter_[slot].id());
    glGetTextureImage(small.id(), 0, GL_RGBA, GL_FLOAT, GLsizei(pixels * 16), nullptr);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
}

void Renderer::finish(int w, int h, GLuint target, float hurt) {
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glViewport(0, 0, w, h);
    history_[now_].bind(0);
    bloom_[0].bind(1);
    soft_.bind(2);
    final_.use().set("uBloom", options_.bloom ? 0.055f : 0.f).set("uSharpen", options_.smoothing ? 0.55f : 0.f).set("uHurt", hurt);
    gl::drawFullscreen();
}

float Renderer::prepare(const Scene& s, int width, int height) {
    if (!world_) return 1.f;
    view_.set(s.eye, Mat4::perspectiveReversed(s.fovY, float(width) / float(height), kNear) * Mat4::lookDir({}, lookDirection(s.yaw, s.pitch), {0, 1, 0}));
    chunks_.update(*world_, view_, stream_, options_.bushyLeaves, 1.f);
    distant_.update(view_, options_.nearChunks * kChunk, options_.farBlocks, options_.farDetail, stream_, 0.07f);   // crossfade tiles over ~15 frames; at 1.f the fade never existed and every LOD swap was a pop
    return 0.6f * chunks_.progress() + 0.4f * distant_.progress();
}

void Renderer::render(const Scene& scene, int width, int height, GLuint target) {
    const int w = std::max(16, int(float(width) * options_.renderScale + 0.5f)), h = std::max(16, int(float(height) * options_.renderScale + 0.5f));
    resize(w, h);
    now_ = frame_ & 1;
    fillFrame(scene, w, h);
    if (world_) {
        const float fade = fresh_ ? 1.f : std::clamp(scene.seconds - lastSeconds_, 0.f, 0.1f) / 0.6f;
        lastSeconds_ = scene.seconds;
        chunks_.update(*world_, view_, stream_, options_.bushyLeaves, fade);
        distant_.update(view_, options_.nearChunks * kChunk, options_.farBlocks, options_.farDetail, stream_, fade);
    }
    actors_.begin();
    if (const Session* game = scene.session) {
        actors_.addWorld(*game, view_, scene.between, scene.showPlayer);
        actors_.addHands(scene.hands, *game, view_, look_, scene.fovY);
        if (game->player.digging > 0 && game->player.target) actors_.addCrack(game->player.target->pos, game->player.target->state, game->player.digging, view_);
        actors_.upload(stream_);
        specks_.collect(*game, view_, scene, stream_);
    }
    noise_.bind(9);
    glDisable(GL_BLEND);
    timer.begin("sky"); skyRenderer_.update(sky_); timer.end();
    timer.begin("shadows"); drawShadows(); timer.end();
    timer.begin("geometry"); drawGeometry(); timer.end();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    skyRenderer_.bind();
    land_.bind(13);
    timer.begin("clouds"); drawClouds(); timer.end();
    timer.begin("mist"); drawMist(); timer.end();
    timer.begin("light"); drawLight(); timer.end();
    timer.begin("water"); drawWater(); timer.end();
    timer.begin("smoothing"); smooth(); timer.end();
    timer.begin("bloom"); drawBloom(); timer.end();
    timer.begin("finish"); finish(width, height, target, scene.hurt); timer.end();
    ++frame_;
    fresh_ = false;
}

}  // namespace bc
