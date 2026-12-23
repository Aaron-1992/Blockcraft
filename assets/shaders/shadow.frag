#ifdef CUTOUT
layout(binding = 0) uniform sampler2DArray tColour;
in vec2 vUv;
flat in uint vLayer;
void main() { if (texture(tColour, vec3(vUv, vLayer)).a < 0.5) discard; }
#else
void main() {}
#endif
