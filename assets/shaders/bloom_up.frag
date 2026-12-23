layout(binding = 0) uniform sampler2D tIn;
uniform vec2 uTexel;
in vec2 vUv;
out vec3 oColour;
vec3 at(float x, float y) { return textureLod(tIn, vUv + vec2(x, y) * uTexel, 0.0).rgb; }
void main() {
    oColour = at(0.0, 0.0) * 0.25 + (at(-1.0, 0.0) + at(1.0, 0.0) + at(0.0, -1.0) + at(0.0, 1.0)) * 0.125 + (at(-1.0, -1.0) + at(1.0, -1.0) + at(-1.0, 1.0) + at(1.0, 1.0)) * 0.0625;
}
