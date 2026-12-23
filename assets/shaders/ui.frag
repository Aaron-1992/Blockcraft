layout(binding = 0) uniform sampler2DArray tColour;
layout(binding = 3) uniform sampler2D tFont;
layout(binding = 4) uniform sampler2D tIcons;
layout(binding = 5) uniform sampler2D tImage0;
layout(binding = 6) uniform sampler2D tImage1;
layout(binding = 7) uniform sampler2D tImage2;
in vec2 vAt, vUv;
flat in vec2 vHalf;
flat in vec4 vColour, vSecond, vShape, vClip;
out vec4 oColour;

float boxDistance(vec2 p, vec2 size, float r) {
    r = min(r, min(size.x, size.y));
    vec2 q = abs(p) - size + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

void main() {
    if (any(lessThan(gl_FragCoord.xy, vClip.xy)) || any(greaterThan(gl_FragCoord.xy, vClip.zw))) discard;
    int mode = int(vShape.z + 0.5);
    vec4 c = vColour;
    if (mode == 0) {            // box or frame; two colours run from top to bottom
        float d = boxDistance(vAt, vHalf, vShape.x);
        if (vShape.y > 0.0) c.a *= clamp(0.5 - d, 0.0, 1.0) * clamp(d + vShape.y + 0.5, 0.0, 1.0);
        else { c = mix(vColour, vSecond, vAt.y / vHalf.y * 0.5 + 0.5); c.a *= clamp(0.5 - d, 0.0, 1.0); }
    } else if (mode == 1) {     // text
        vec2 size = vec2(textureSize(tFont, 0)), at = vUv * size, seam = floor(at + 0.5), wide = clamp(fwidth(at), 1e-4, 1.0);
        c.a *= texture(tFont, (seam + clamp((at - seam) / wide, -0.5, 0.5)) / size).r;
    } else if (mode == 2) {     // icon, already multiplied by its alpha
        oColour = texture(tIcons, vUv) * vec4(vColour.rgb, 1.0) * vColour.a;
        return;
    } else if (mode == 3) {     // picture from the texture arrays, texels crisp
        vec2 at = vUv * 16.0, seam = floor(at + 0.5), wide = clamp(fwidth(at), 1e-4, 1.0);
        at = clamp(seam + clamp((at - seam) / wide, -0.5, 0.5), 0.5, 15.5);
        vec4 t = texture(tColour, vec3(at / 16.0, vShape.w));
        c *= vec4(pow(t.rgb, vec3(1.0 / 2.2)), t.a);
    } else if (mode == 4) {
        c *= vShape.w < 0.5 ? texture(tImage0, vUv) : vShape.w < 1.5 ? texture(tImage1, vUv) : texture(tImage2, vUv);
    } else if (mode == 6) {     // face of a block; alpha says how much of the colour of the land a texel takes
        vec4 t = texture(tColour, vec3((floor(vUv * 16.0) + 0.5) / 16.0, vShape.w));
        vec3 rgb = pow(t.rgb, vec3(1.0 / 2.2));
        c = vec4(mix(rgb, rgb * vColour.rgb * 1.5, t.a * vShape.x) * vSecond.rgb, 1.0);
    } else {                    // soft shadow
        c.a *= 1.0 - smoothstep(-vShape.y, vShape.y, boxDistance(vAt, vHalf - vShape.y, vShape.x));
    }
    oColour = vec4(c.rgb * c.a, c.a);
}
