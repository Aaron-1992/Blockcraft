// Runs only where a box is not hidden: marks its piece as visible in this frame.
#include "common.glsl"
layout(early_fragment_tests) in;
layout(std430, binding = 3) buffer Visible { uint visible[]; };
flat in uint vPiece;

void main() { if (visible[vPiece] != uint(uCamera.w)) visible[vPiece] = uint(uCamera.w); }
