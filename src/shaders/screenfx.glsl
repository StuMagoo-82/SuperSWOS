//------------------------------------------------------------------------------
// screenfx.glsl -- Screen FX (SuperSWOS, src/mod_screenfx.c): the finished window through an old
// television. Compiled by scripts/gen_shaders.sh into screenfx.glsl.h, committed.
// Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
//
// The whole frame (the picture at the window's size, everything drawn over it) is `win`; this is
// one pass of it onto the screen: a bent tube's glass, a glow round what is bright, scan lines
// (one to each row of the game's pixels), colour or grey, the edges darker, round corners. The
// picture is never blurred: the glow is added to it as it is.
//------------------------------------------------------------------------------

@vs vs_screenfx
out vec2 at;        // 0..1 over the window, from its top left
void main() {
    vec2 c = vec2(float(gl_VertexIndex & 1), float((gl_VertexIndex >> 1) & 1));
    gl_Position = vec4(c.x * 2.0 - 1.0, 1.0 - c.y * 2.0, 0.0, 1.0);
    at = c;
}
@end

@fs fs_screenfx
layout(binding=0) uniform texture2D win_tex;
layout(binding=0) uniform sampler win_smp;      // linear
layout(binding=0) uniform fs_screenfx_params {
    vec4 pic;       // the picture's place in the window, in its pixels: x, y, width, height
    vec4 win;       // the window's width, height; the game's rows in the picture; 1 = win_tex is bottom up (GL)
    vec4 tube;      // how bent (0 flat); the corners' radius, of the height; the edges' darkness; the scan lines' (0..1)
    vec4 look;      // the glow; colour (1 as it is, 0 grey); grain; a number that changes with it
};
in vec2 at;
out vec4 frag_color;

vec3 seen(vec2 q) {                             // the window's pixel q, from its top left
    vec2 t = q / win.xy;
    return textureLod(sampler2D(win_tex, win_smp), vec2(t.x, win.w > 0.5 ? 1.0 - t.y : t.y), 0.0).rgb;
}
float lower_halves(float v) {                   // (src/crt_effects.c: of the rows from 0 to v)
    return floor(v) * 0.5 + max(fract(v) - 0.5, 0.0);
}
float noise(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }

void main() {
    vec2 c = (at * win.xy - pic.xy) / pic.zw * 2.0 - 1.0;
    c *= 1.0 + tube.x * c.yx * c.yx;
    vec2 p = c * 0.5 + 0.5, q = p * pic.zw;     // where on the glass: 0..1, and in pixels
    float row = pic.w / max(win.z, 1.0);        // the window's pixels to a row of the game's
    float y = q.y / row, h = max(fwidth(y), 0.0001) * 0.5;
    // the round corners (their edge a pixel and a half soft), and nothing beyond the glass
    float r = tube.y * pic.w;
    vec2 d = max(abs(q - pic.zw * 0.5) - (pic.zw * 0.5 - vec2(r)), vec2(0.0));
    float glass = clamp((r - length(d)) / 1.5 + 0.5, 0.0, 1.0);
    if (glass <= 0.0 || p.x < 0.0 || p.y < 0.0 || p.x > 1.0 || p.y > 1.0) {
        frag_color = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    vec3 s = seen(pic.xy + q);
    if (look.x > 0.0) {
        vec3 g = vec3(0.0);
        float all = 0.0;
        for (int i = 0; i < 20; i++) {
            float f = (float(i) + 0.5) / 20.0, a = float(i) * 2.3999632, w = exp(-3.0 * f);
            vec2 o = vec2(cos(a), sin(a)) * sqrt(f) * row * 5.0;
            g += max(seen(clamp(pic.xy + q + o, pic.xy + 0.5, pic.xy + pic.zw - 0.5)) - vec3(0.55), vec3(0.0)) * w;
            all += w;
        }
        s += g / all / 0.45 * look.x;
    }
    float grey = dot(s, vec3(0.35, 0.55, 0.10));
    s = look.y > 0.0 ? mix(vec3(dot(s, vec3(0.30, 0.59, 0.11))), s, look.y) * vec3(1.03, 1.0, 0.97)
                     : pow(vec3(clamp((grey - 0.04) * 1.22, 0.0, 1.0)), vec3(0.92)) * vec3(0.97, 1.0, 1.0);
    if (look.z > 0.0)
        s += vec3((noise(floor(q / max(row * 0.5, 1.0)) + vec2(look.w, look.w * 1.7)) - 0.5) * look.z);
    // the scan lines: how much of this pixel lies in the lower half of a row; none below twice the size
    float dark = (lower_halves(y + h) - lower_halves(y - h)) / (h * 2.0);
    float lines = tube.w * clamp(row - 1.0, 0.0, 1.0);
    s *= (1.0 + 0.55 * lines) * (1.0 - lines * clamp(dark, 0.0, 1.0));
    vec2 m = p - 0.5;
    s *= 1.0 - tube.z * pow(dot(m, m) * 2.0, 1.4);
    frag_color = vec4(clamp(s, 0.0, 1.0) * glass, 1.0);
}
@end

@program screenfx vs_screenfx fs_screenfx
