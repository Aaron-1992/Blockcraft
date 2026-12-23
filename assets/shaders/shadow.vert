#include "common.glsl"
#include "quad.glsl"
uniform mat4 uCascade;
#ifdef CUTOUT
out vec2 vUv;
flat out uint vLayer;
#endif

void main() {
    Vertex v = unpackVertex();
#ifdef CUTOUT
    vUv = v.uv;
    vLayer = v.layer;
#endif
    gl_Position = uCascade * vec4(v.position, 1.0);
    gl_Position.z = min(gl_Position.z, 1.0);   // what stands before the near plane still casts its shadow
}
