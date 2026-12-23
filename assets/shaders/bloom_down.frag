layout(binding = 0) uniform sampler2D tIn;
uniform vec2 uTexel;   // of the source
uniform int uFirst;
in vec2 vUv;
out vec3 oColour;
vec3 at(float x, float y) { vec3 c = min(textureLod(tIn, vUv + vec2(x, y) * uTexel, 0.0).rgb, vec3(300.0)); return uFirst == 1 ? c / (1.0 + max(c.r, max(c.g, c.b)) * 0.05) : c; }
void main() {
    vec3 c = at(0.0, 0.0) * 0.125;
    c += (at(-1.0, -1.0) + at(1.0, -1.0) + at(-1.0, 1.0) + at(1.0, 1.0)) * 0.125;
    c += (at(-2.0, 0.0) + at(2.0, 0.0) + at(0.0, -2.0) + at(0.0, 2.0)) * 0.0625;
    c += (at(-2.0, -2.0) + at(2.0, -2.0) + at(-2.0, 2.0) + at(2.0, 2.0)) * 0.03125;
    oColour = c;
}
