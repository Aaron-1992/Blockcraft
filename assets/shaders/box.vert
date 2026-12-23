// Boxes around pieces of land, to find out which of them show; see src/render/occlusion.h.
#include "common.glsl"
struct Box { vec3 low; uint piece; vec3 high; uint unused; };
layout(std430, binding = 2) readonly buffer Boxes { Box boxes[]; };
flat out uint vPiece;

void main() {
    // two triangles for each side, counter-clockwise from outside; bits of a corner: x 1, y 2, z 4
    const int corners[36] = int[36](0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5, 0, 1, 5, 0, 5, 4, 2, 6, 7, 2, 7, 3, 0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6);
    Box b = boxes[gl_InstanceID];
    int c = corners[gl_VertexID];
    vPiece = b.piece;
    gl_Position = uViewProj * vec4(mix(b.low, b.high, vec3(c & 1, c >> 1 & 1, c >> 2 & 1)), 1.0);
}
