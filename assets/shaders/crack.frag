// Cracks that spread over a block while it is being dug; darkens what is already there.
#include "common.glsl"
in Surface {
    vec3 position;
    vec2 uv;
    vec4 light;
    vec3 tint;
    float shade;
    flat vec3 normal, right, down;
    flat uint layer, style;
} i;
flat in vec4 oGlow;   // x = texture layer
layout(binding = 0) uniform sampler2DArray tColour;
layout(location = 0) out vec4 oColour;

void main() {
    if (textureLod(tColour, vec3((floor(fract(i.uv) * 16.0) + 0.5) / 16.0, oGlow.x), 0.0).a < 0.4) discard;
    oColour = vec4(vec3(0.30), 1.0);
}
