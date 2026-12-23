layout(location = 0) in vec4 aRect;      // pixels, from the upper left
layout(location = 1) in vec4 aUv;
layout(location = 2) in vec4 aClip;
layout(location = 3) in vec4 aColour;
layout(location = 4) in vec4 aSecond;
layout(location = 5) in vec4 aShape;     // corner radius, border, mode, texture layer
uniform vec2 uSize;
out vec2 vAt, vUv;
flat out vec2 vHalf;
flat out vec4 vColour, vSecond, vShape, vClip;

void main() {
    int corner = gl_VertexID & 3;
    vec2 at = vec2(corner == 1 || corner == 2, corner >= 2), p = aRect.xy + at * aRect.zw;
    vAt = (at - 0.5) * aRect.zw;
    vHalf = aRect.zw * 0.5;
    vUv = aUv.xy + at * aUv.zw;
    vColour = aColour;
    vSecond = aSecond;
    vShape = aShape;
    vClip = vec4(aClip.x, uSize.y - aClip.w, aClip.z, uSize.y - aClip.y);
    gl_Position = vec4(p / uSize * vec2(2.0, -2.0) + vec2(-1.0, 1.0), 0.0, 1.0);
}
