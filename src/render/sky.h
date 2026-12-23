// Sun, moon and the light they give, worked out from the time of day and the weather.
#pragma once
#include "render/gl.h"

namespace bc {

struct SkyState {
    Vec3 sun, moon;             // directions
    float turn = 0;             // time of day as an angle, 0 = sunrise
    float day = 0;              // 0 night .. 1 day
    float phase = 1;            // of the moon, 0 new .. 1 full
    float overcast = 0;
    Vec3 light;                 // direction to the one that casts shadows
    float strength = 0;         // fades out while sun and moon change places
    Vec3 lightColour;           // on the ground
    Vec3 sunPower, moonPower;   // above the atmosphere
    float stars = 0;
};
// time in days: 0 = midnight, 0.25 = sunrise, 0.5 = noon
SkyState skyAt(double time, float overcast);

// Tables of light scattered in the air.
class SkyRenderer {
public:
    SkyRenderer();
    void update(const SkyState& s);   // needs the frame block to be bound
    void bind() const { view_.bind(8); ambient_.bind(10); }
    const gl::Texture& ambient() const { return ambient_; }

private:
    gl::Texture transmittance_, multiple_, view_, ambient_;
    gl::Target viewTarget_, ambientTarget_;
    gl::Shader viewShader_, ambientShader_;
};

}  // namespace bc
