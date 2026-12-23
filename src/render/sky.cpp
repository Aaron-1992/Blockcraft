#include "render/sky.h"

#include <cmath>

namespace bc {

namespace {

// The same air as in atmosphere.glsl.
Vec3 transmittance(Vec3 dir) {
    constexpr float kGround = 6360.f, kTop = 6460.f;
    const Vec3 from{0, kGround + 0.35f, 0};
    const float b = dot(from, dir), c = dot(from, from) - kTop * kTop, len = -b + std::sqrt(std::max(0.f, b * b - c));
    Vec3 depth;
    constexpr int kSteps = 24;
    for (int i = 0; i < kSteps; ++i) {
        const float a = (float(i) + 0.5f) / kSteps, t = len * a * a, dt = len * 2.f * a / kSteps, h = std::max(length(from + dir * t) - kGround, 0.f);
        const float ray = std::exp(-h / 8.f), mie = std::exp(-h / 1.2f) * (3.996e-3f + 4.4e-3f), ozone = std::max(0.f, 1.f - std::fabs(h - 25.f) / 15.f);
        depth += Vec3{5.802e-3f * ray + mie + 0.650e-3f * ozone, 13.558e-3f * ray + mie + 1.881e-3f * ozone, 33.1e-3f * ray + mie + 0.085e-3f * ozone} * dt;
    }
    return {std::exp(-depth.x), std::exp(-depth.y), std::exp(-depth.z)};
}

}  // namespace

SkyState skyAt(double time, float overcast) {
    SkyState s;
    const double t = time - std::floor(time);
    s.turn = float((t - 0.25) * 2.0 * 3.14159265358979);
    constexpr float kTilt = 0.42f;   // the sun passes south of the zenith
    auto on = [&](float a, float tilt) { return normalize(Vec3{std::cos(a), std::sin(a) * std::cos(tilt), std::sin(a) * std::sin(tilt)}); };
    s.sun = on(s.turn, kTilt);
    s.moon = on(s.turn + kPi, -0.25f);
    s.overcast = overcast;
    s.phase = 0.5f - 0.5f * std::cos(float(std::fmod(std::floor(time) + 4.0, 8.0) / 8.0) * kTau);
    s.day = smoothstep(-0.10f, 0.16f, s.sun.y);
    s.stars = smoothstep(-0.05f, -0.22f, s.sun.y);
    s.sunPower = Vec3{1.f, 0.97f, 0.93f} * 21.f;
    s.moonPower = Vec3{0.72f, 0.84f, 1.10f} * (0.045f + 0.15f * s.phase);
    const float bySun = smoothstep(-0.015f, 0.045f, s.sun.y), byMoon = smoothstep(-0.02f, 0.10f, s.moon.y) * smoothstep(-0.06f, -0.14f, s.sun.y);
    const bool sunRules = s.sun.y > -0.03f;
    s.light = sunRules ? s.sun : s.moon;
    if (s.light.y < 0.045f) { s.light.y = 0.045f; s.light = normalize(s.light); }   // shadows stop growing just before sunset
    s.strength = (sunRules ? bySun : byMoon) * (1.f - 0.94f * overcast);
    s.lightColour = sunRules ? s.sunPower * transmittance(s.light) : s.moonPower * transmittance(s.light);
    return s;
}

SkyRenderer::SkyRenderer() : viewShader_("screen.vert", "sky_view.frag"), ambientShader_("screen.vert", "sky_ambient.frag") {
    transmittance_.make2D(GL_RGBA16F, 256, 64);
    multiple_.make2D(GL_RGBA16F, 32, 32);
    view_.make2D(GL_RGBA16F, 256, 160);
    glTextureParameteri(view_.id(), GL_TEXTURE_WRAP_S, GL_REPEAT);
    ambient_.make2D(GL_RGBA16F, 16, 16);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    gl::Target once;
    once.attach({&transmittance_});
    once.bind(256, 64);
    {
        const gl::Shader s("screen.vert", "sky_transmittance.frag");
        s.use();
        gl::drawFullscreen();
    }
    gl::Target second;
    second.attach({&multiple_});
    second.bind(32, 32);
    {
        const gl::Shader s("screen.vert", "sky_multiple.frag");
        transmittance_.bind(0);
        s.use();
        gl::drawFullscreen();
    }
    viewTarget_.attach({&view_});
    ambientTarget_.attach({&ambient_});
}

void SkyRenderer::update(const SkyState& s) {
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    viewTarget_.bind(256, 160);
    transmittance_.bind(0);
    multiple_.bind(1);
    viewShader_.use().set("uSunPower", s.sunPower).set("uMoonPower", s.moonPower);
    gl::drawFullscreen();
    ambientTarget_.bind(16, 16);
    view_.bind(8);
    ambientShader_.use();
    gl::drawFullscreen();
}

}  // namespace bc
