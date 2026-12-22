#pragma once

#include "omath/glow/glow.hpp"

// Embedded tinyglow sources, shared across shader profiles.
namespace omath::glow::shaders::source
{
    constexpr char blur[] = R"shader(#version 430 core

layout(binding = 0) uniform sampler2D input_texture;
uniform vec4 parameters;
in vec2 uv;
layout(location = 0) out vec4 color;

const float offsets[6] = float[6](1.3366, 3.4295, 5.4264, 7.4359, 9.4436, 11.4401);
const float weights[6] = float[6](0.2185, 0.0821, 0.0461, 0.0262, 0.0162, 0.0102);

void main()
{
    float coverage = texture(input_texture, uv).r * 0.2013;
    for (int i = 0; i < 6; ++i) {
        vec2 delta = parameters.xy * offsets[i];
        coverage += (texture(input_texture, uv + delta).r
                   + texture(input_texture, uv - delta).r) * weights[i];
    }
    color = vec4(vec3(coverage * parameters.z), 1.0);
    // For fire, also store the local column's mass and mean vertical offset in G and B.
    if (parameters.w > 0.0) {
        vec2 column = vec2(0);
        for (int i = 0; i < 48; ++i) {
            float t = (float(i) + 0.5) / 48.0;
            float y = uv.y - (0.84 * t - 0.28);
            float w = textureLod(input_texture, vec2(uv.x, y), 0.0).r * step(0.0, y) * step(y, 1.0);
            column += vec2(1.0, t) * (w * t * (1.0 - t));
        }
        color.gb = vec2(column.x / 8.0, column.y / max(column.x, 0.001));
    }
}
)shader";

    constexpr char classic[] = R"shader(// Shared by all Direct3D profiles. Tinyglow uses a single red coverage channel.
static const float offsets[6] = {1.3366, 3.4295, 5.4264, 7.4359, 9.4436, 11.4401};
static const float weights[6] = {0.2185, 0.0821, 0.0461, 0.0262, 0.0162, 0.0102};

#ifdef SHADER_MODEL_LEGACY

sampler2D input_texture : register(s0);
float4 parameters : register(c0);
#define SAMPLE_BLUR(uv) tex2D(input_texture, uv).r
#define SAMPLE_COMPOSITE(uv) tex2Dlod(input_texture, float4(uv, 0, 0)).r
#define PIXEL_OUTPUT COLOR0
#define PIXEL_INPUT float2 uv : TEXCOORD0

struct Vertex {
    float4 position : POSITION;
    float2 uv : TEXCOORD0;
};

Vertex legacy_vertex(Vertex vertex)
{
    return vertex;
}

#define BLUR_ENTRY legacy_blur
#define COMPOSITE_ENTRY legacy_composite

#else

Texture2D input_texture : register(t0);
SamplerState linear_clamp : register(s0);
cbuffer ClassicConstants : register(b0) { float4 parameters; }
#define SAMPLE_BLUR(uv) input_texture.Sample(linear_clamp, uv).r
#define SAMPLE_COMPOSITE(uv) input_texture.SampleLevel(linear_clamp, uv, 0).r
#define PIXEL_OUTPUT SV_Target0
#define PIXEL_INPUT float4 position : SV_Position, float2 uv : TEXCOORD0

struct Vertex {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

Vertex fullscreen_vertex(uint vertex : SV_VertexID)
{
    Vertex result;
    result.uv = float2((vertex << 1) & 2, vertex & 2);
    result.position = float4(result.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return result;
}

Vertex fullscreen_quad(uint vertex : SV_VertexID)
{
    Vertex result;
    result.uv = float2(vertex & 1, (vertex >> 1) & 1);
    result.position = float4(result.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return result;
}

#define BLUR_ENTRY blur_fragment
#define COMPOSITE_ENTRY composite_fragment

#endif

float4 BLUR_ENTRY(PIXEL_INPUT) : PIXEL_OUTPUT
{
    float coverage = SAMPLE_BLUR(uv) * 0.2013;
    [unroll] for (int i = 0; i < 6; ++i) {
        float2 delta = parameters.xy * offsets[i];
        coverage += (SAMPLE_BLUR(uv + delta) + SAMPLE_BLUR(uv - delta)) * weights[i];
    }
    float4 color = float4((coverage * parameters.z).xxx, 1);
    // For fire, also store the local column's mass and mean vertical offset in G and B.
    [branch] if (parameters.w > 0.0) {
        float2 column = float2(0, 0);
        [loop] for (int i = 0; i < 48; ++i) {
            float t = (float(i) + 0.5) / 48.0;
            float y = uv.y + (0.84 * t - 0.28);
            float w = SAMPLE_COMPOSITE(float2(uv.x, y)) * step(0.0, y) * step(y, 1.0);
            column += float2(1.0, t) * (w * t * (1.0 - t));
        }
        color.gb = float2(column.x / 8.0, column.y / max(column.x, 0.001));
    }
    return color;
}

float4 COMPOSITE_ENTRY(PIXEL_INPUT) : PIXEL_OUTPUT
{
    float coverage = SAMPLE_COMPOSITE(uv);
    return float4((parameters.rgb * coverage) * parameters.a, 0);
}
)shader";

    constexpr char composite[] = R"shader(#version 430 core

layout(binding = 0) uniform sampler2D input_texture;
uniform vec4 parameters;
in vec2 uv;
layout(location = 0) out vec4 color;

void main()
{
    float coverage = textureLod(input_texture, uv, 0.0).r;
    color = vec4((parameters.rgb * coverage) * parameters.a, 0.0);
}
)shader";

    constexpr char fullscreen[] = R"shader(#version 430 core

out vec2 uv;

void main()
{
    uv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
}
)shader";

    constexpr char fullscreen_quad[] = R"shader(#version 430 core

out vec2 uv;

void main()
{
    uv = vec2(gl_VertexID & 1, (gl_VertexID >> 1) & 1);
    gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
}
)shader";

    constexpr char style_resolve[] = R"shader(#version 430 core

layout(binding = 0) uniform sampler2D styled_color;
uniform vec4 parameters;
layout(location = 0) out vec4 fragment;

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    fragment = texelFetch(styled_color, ivec2(pixel.x, int(parameters.x) - 1 - pixel.y), 0);
}
)shader";

    constexpr char common[] = R"shader(#define TIME c1.x
#define TEXEL c1.yz
#define SIZE c2.y
#ifndef STYLE_GRID_CELL
#define STYLE_GRID_CELL(p, texel, spacing) floor((p) / (texel) / (spacing))
#endif

float glow_at(float2 p)
{
    return SAMPLE_GLOW(p);
}

float body_at(float2 p)
{
    return SAMPLE_BODY(p);
}

float3 hsv(float h, float s, float v)
{
    float3 k = float3(1.0, 2.0 / 3.0, 1.0 / 3.0);
    float3 p = abs(frac(h + k) * 6.0 - 3.0);
    return v * lerp(float3(1, 1, 1), saturate(p - 1.0), s);
}

// Every style's palette is built on the group's colour (c0 / c3):
// the group's colour with its hue turned by d (1 = a full turn), its saturation and value kept
float3 hue_turn(float d)
{
    return hsv(c3.x + d, c3.y, c3.z);
}

// the group's colour paled towards white by k
float3 tint(float k)
{
    return lerp(c0.rgb, float3(1, 1, 1), k);
}

// a fire's colours over the group's colour: its deep shade (the hue turned back a little), the colour, a pale tint of
// it, white-hot.  h = the heat, 0 .. ~1.5
float3 heat(float h)
{
    float k = h * 2.5;
    return hue_turn(-0.04) * 0.6 * saturate(k) + c0.rgb * 0.35 * saturate(k - 0.6) + tint(0.6) * 0.3 * saturate(k - 1.3)
         + 0.3 * saturate(k - 2.0);
}

#ifdef STYLE_RANGE_REDUCE
float hash_phase(float phase)
{
    // Shader Model 3's compiler emits this reduction before sincos. Tiny
    // phase differences are amplified by the hash multiplier.
    precise float reduced = STYLE_MAD(frac(STYLE_MAD(phase, 0.159154937, 0.5)), 6.28318548, -3.14159274);
    precise float value = sin(reduced) * 43758.5453;
    return frac(value);
}

float hash(float2 p)
{
    precise float phase = STYLE_MAD(p.y, 78.233, p.x * 12.9898);
    return hash_phase(phase);
}

// When one coordinate is constant, the legacy compiler folds its product
// into the addend before it evaluates the other coordinate.
float hash_fixed_row(float x, float y)
{
    precise float phase = STYLE_MAD(x, 12.9898, y * 78.233);
    return hash_phase(phase);
}
#else
float hash(float2 p)
{
    return frac(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453);
}
#define hash_fixed_row(x, y) hash(float2(x, y))
#endif

// value noise, smooth, 0 .. 1
float noise(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    float n0 = lerp(hash(i), hash(i + float2(1, 0)), f.x);
    float n1 = lerp(hash(i + float2(0, 1)), hash(i + float2(1, 1)), f.x);
    return lerp(n0, n1, f.y);
}

// two octaves of noise: turbulence
float fbm(float2 p)
{
    return noise(p) * 0.65 + noise(p * 2.1 + 17.3) * 0.35;
}

// screen-proportional coordinates (x scaled by width / height), so noise cells are square
float2 square(float2 uv)
{
    return uv * float2(c1.z / c1.y, 1.0);
}

// nothing of a model within the glow's reach: the cheap styles stop here
bool far_away(float2 uv, float g)
{
    return g < 0.002 && body_at(uv) < 0.5;
}

// the sharp silhouette grown by r mask pixels (8 directions, at r and r / 2): 1 on the model and within r of it
float grown(float2 uv, float r)
{
    float m = body_at(uv);
    STYLE_UNROLL for (int i = 0; i < 8; i++)
    {
        float a = i * 0.7853982;
        float2 d = float2(cos(a), sin(a)) * TEXEL;
        m = max(m, max(body_at(uv + d * r), body_at(uv + d * r * 0.5)));
    }
    return m;
}

// how much of the ring of radius r (mask pixels) around the pixel is off the model: 0 deep inside, ~0.5 on the edge
float openness(float2 uv, float r)
{
    float open = 0.0;
    STYLE_UNROLL for (int i = 0; i < 8; i++)
    {
        float a = i * 0.7853982;
        open += 1.0 - body_at(uv + float2(cos(a), sin(a)) * TEXEL * r);
    }
    return open / 8.0;
}

// Smooth value noise. Hash all four corners together to keep several octaves affordable on ps_3_0.
float flame_noise(float2 p)
{
    float2 i = floor(p);
    float2 f = p - i;
    f = f * f * (3.0 - 2.0 * f);
    float4 cell = frac(float4(i, i + 1.0) * float4(0.1031, 0.11369, 0.1031, 0.11369));
    float4 x = cell.xzxz;
    float4 y = cell.yyww;
    float4 h = (x + 19.19) * (y + 3.17) + x * x;
    float4 v = frac(h * (h + 0.53));
    float2 row = lerp(v.xz, v.yw, f.x);
    return lerp(row.x, row.y, f.y);
}

// Finish the weighted centroid across columns. Narrow the window for small silhouettes
// so neighbours have less influence. Only noise uses this origin. Mask reads stay in UV space.
float2 flame_position(float2 uv)
{
    float aspect = TEXEL.x / TEXEL.y;
    float2 dx = float2(0.048 * aspect, 0);
    float mass = max(SAMPLE_FIELD(uv).x, max(SAMPLE_FIELD(uv + dx).x, SAMPLE_FIELD(uv - dx).x));
    STYLE_BRANCH if (mass == 0.0)
        return float2(0, 0);

    float radius = lerp(0.076, 0.48, smoothstep(0.16, 0.31, mass));
    float3 moment = float3(0, 0, 0);
    STYLE_LOOP for (int i = 0; i < 40; ++i)
    {
        float d = (float(i) + 0.5) / 20.0 - 1.0;
        // Interleave eight substeps of the vertical filter to avoid horizontal bands.
        float jitter = (frac(float(i) * 0.375) - 0.4375) * (0.84 / 48.0);
        float x = uv.x + radius * d * aspect;
        float2 column = SAMPLE_FIELD(float2(x, uv.y + jitter));
        float w = column.x * (1.0 - d * d) * step(0.0, x) * step(x, 1.0);
        moment += float3(radius * d, column.y * 0.84 - 0.28 + jitter, 1.0) * w;
    }
    return -moment.xy / max(moment.z, 0.1) * float2(1.4, 1.3) / SIZE;
}

// X is local heat, Y the soft envelope, Z the drifting turbulence.
float3 flames(float2 uv, float2 p, float g, float speed, float reach)
{
    float t = TIME * speed;
    float2 rising = p + float2(0, t * 0.32);
    float gust = flame_noise(rising * float2(9, 7) - float2(0, t * 1.15)) - 0.5;
    float curl = flame_noise(rising * float2(19, 13) + float2(gust, t * 0.6)) - 0.5;
    float eddy = flame_noise(rising * float2(39, 28) + float2(curl, gust - t * 1.3)) - 0.5;
    float bend = gust * 0.072 + curl * 0.035 + eddy * 0.014;

    // Integrate the blurred silhouette below each pixel. Closer fuel contributes more heat.
    // Offset the taps with the flow to break up parallel bands at long reaches.
    float2 unit = float2(TEXEL.x / TEXEL.y, 1.0) * SIZE;
    float2 drift = float2(bend, reach) * unit * 1.2;
    float fuel = 0.0;
    float coverage = 0.0;
    STYLE_LOOP for (int i = 0; i < 24; ++i)
    {
        float k = (float(i) + 0.5 + eddy) / 24.0;
        // Ignore missing taps instead of changing their spacing near the bottom of the frame.
        float2 tap = uv + drift * k;
        float sample_heat = glow_at(tap) * step(tap.y, 1.0);
        fuel += sample_heat * (1.88 - 1.76 * k);
        coverage += sample_heat;
    }
    fuel *= 1.0 / 24.0;
    // Thin silhouettes only feed the short flares. Fade in the plume as more of the ray is covered.
    float plume_weight = smoothstep(0.44, 0.70, coverage / 24.0);

    // Limit local flicker to about 24 mask pixels even on tall displays.
    float2 flicker = float2(bend * 0.36, 0.014 + 0.020 * eddy) * min(unit, TEXEL * 600.0);
    float fringe = 0.45 * glow_at(uv + flicker * 0.6) + 0.35 * glow_at(uv + flicker * 1.15)
                 + 0.20 * glow_at(uv + flicker * 1.7);
    float envelope = max(max(g, fuel * plume_weight), fringe * 0.72);
    STYLE_BRANCH if (envelope < 0.002)
        return float3(0, 0, 0);

    // Advect tall cells upwards, folding smaller ripples into their edges.
    float2 q = rising + float2(bend, curl * 0.027 + eddy * 0.014);
    float plume = flame_noise(q * float2(27, 8) - float2(0, t * 0.48));
    float ripple = flame_noise(q * float2(53, 24) + float2(plume * 2.2, t * 0.65));
    float fine = flame_noise(q * float2(125, 56) + float2(ripple * 1.4, -t));
    float detail = flame_noise(q * float2(210, 115) + float2(fine, t * 2.2));
    float n = plume * 0.49 + ripple * 0.26 + fine * 0.17 + detail * 0.08;
    float h = (fuel * 0.96 + (n - 0.5) * 2.15 - 0.43) * 1.38;
    h *= plume_weight;
    float rim = g * (0.13 + n * 0.38) + fringe * (0.08 + n * 0.58);
    rim += fringe * (1.0 - plume_weight) * (ripple * 0.48 + fine * 0.45);
    return float3(max(h + g * 0.32, rim), envelope, n);
}

// Each rising cell carries a short spark. Its path, brightness and size vary independently.
float embers(float2 pos, float area)
{
    float2 p = pos * float2(43, 26);
    p.y += TIME * 7.0;
    p.x += sin(p.y * 0.6 - TIME * 2.0) * 0.36;
    float2 cell = floor(p);
    float seed = hash(cell);
    float2 d = frac(p) - 0.5 - (float2(frac(seed * 13.0), frac(seed * 71.0)) - 0.5) * 0.62;
    d.x += d.y * 0.44 * cos(p.y * 0.6 - TIME * 2.0);
    float spark = 1.0 - smoothstep(0.0, 0.06 + 0.11 * frac(seed * 17.0), length(d * float2(1.95, 1.0)));
    return area * spark * smoothstep(0.66, 0.92, seed) * (0.7 + 0.3 * sin(TIME * 12.0 + seed * 31.0));
}

// Smoke above a fire: a domain-warped noise that drifts up, fed by the glow below the pixel.  0 .. 1 (the density).
float smoke(float2 uv, float g, float reach)
{
    reach *= SIZE;
    float source = max(g, max(glow_at(uv + float2(0.0, reach)), glow_at(uv + float2(0.012, reach * 1.8))));
    STYLE_BRANCH if (source < 0.003)
        return 0.0;
    float2 p = square(uv) * 4.5 / SIZE + float2(0.0, TIME * 0.5);
    float n = fbm(p + fbm(p * 0.7 - TIME * 0.2) * 1.5);
    return saturate(source * 1.4) * saturate(n * 1.6 - 0.35);
}
)shader";

    constexpr char d3d9[] = R"shader(sampler2D s0 : register(s0);
sampler2D s1 : register(s1);
float4 c0 : register(c0);
float4 c1 : register(c1);
float4 c2 : register(c2);
float4 c3 : register(c3);

#define SAMPLE_GLOW(p) tex2Dlod(s0, float4(p, 0, 0)).r
#define SAMPLE_FIELD(p) tex2Dlod(s0, float4(p, 0, 0)).gb
#define SAMPLE_BODY(p) tex2Dlod(s1, float4(p, 0, 0)).r
#define STYLE_BRANCH [branch]
#define STYLE_LOOP [loop]
#define STYLE_UNROLL [unroll]
)shader";

    constexpr char main[] = R"shader(
float4 composite_style(float2 uv)
{
    float4 o = style(uv, glow_at(uv));
    return float4(o.rgb * c2.x, saturate(o.a * min(c2.x, 1.0)));
}
)shader";

    constexpr char modern[] = R"shader(Texture2D<float4> blurred : register(t0);
Texture2D<float4> silhouette : register(t1);
SamplerState linear_clamp : register(s0);
cbuffer StyleConstants : register(b0) {
    float4 c0;
    float4 c1;
    float4 c2;
    float4 c3;
};

#define SAMPLE_GLOW(p) blurred.SampleLevel(linear_clamp, p, 0).r
#define SAMPLE_FIELD(p) blurred.SampleLevel(linear_clamp, p, 0).gb
#define SAMPLE_BODY(p) silhouette.SampleLevel(linear_clamp, p, 0).r
#define STYLE_BRANCH [branch]
#define STYLE_LOOP [loop]
#define STYLE_UNROLL [unroll]
#define STYLE_RANGE_REDUCE
#define STYLE_MAD mad
)shader";

    constexpr char opengl[] = R"shader(#version 430 core

in vec2 uv;
layout(location = 0) out vec4 fragment;
layout(binding = 0) uniform sampler2D blurred;
layout(binding = 1) uniform sampler2D silhouette;
uniform vec4 parameters[4];

#define c0 parameters[0]
#define c1 parameters[1]
#define c2 parameters[2]
#define c3 parameters[3]
#define float2 vec2
#define float3 vec3
#define float4 vec4
#define frac fract
#define lerp mix
#define STYLE_BRANCH
#define STYLE_LOOP
#define STYLE_UNROLL
#define STYLE_RANGE_REDUCE
#define STYLE_MAD fma

// Style coordinates follow Direct3D's upper-left origin.
vec2 texture_uv(vec2 p) { return vec2(p.x, 1.0 - p.y); }
#define SAMPLE_GLOW(p) textureLod(blurred, texture_uv(p), 0.0).r
#define SAMPLE_FIELD(p) textureLod(blurred, texture_uv(p), 0.0).gb
#define SAMPLE_BODY(p) textureLod(silhouette, texture_uv(p), 0.0).r

float saturate(float x) { return clamp(x, 0.0, 1.0); }
vec3 saturate(vec3 x) { return clamp(x, 0.0, 1.0); }
vec2 fmod(vec2 x, vec2 y) { return x - y * trunc(x / y); }

// Keep a division that rounded up to an integer from putting a pixel into
// the next grid cell when its position still falls short of that boundary.
float grid_cell(float p, float texel, float spacing)
{
    precise float pixel = p / texel;
    precise float cell = floor(pixel / spacing);
    precise float residual = fma(-cell, spacing, pixel);
    return cell - float(residual < 0.0);
}
#define STYLE_GRID_CELL grid_cell
)shader";

    constexpr std::array styles{// neon
                                R"shader(
float4 style(float2 uv, float g)
{
    return float4(c0.rgb * pow(g, 0.6) * 1.2 + g * g * g * 0.7, 0);
})shader",
                                // rainbow
                                R"shader(
float4 style(float2 uv, float g)
{
    float h = frac((uv.x * 1.5 + uv.y * 0.5) / SIZE - TIME * 0.3);
    return float4(hue_turn(h) * saturate(g * 1.5), 0);
})shader",
                                // rainbow_contour
                                R"shader(
float4 style(float2 uv, float g)
{
    float h = frac(g * 1.2 / SIZE - TIME * 0.4);
    return float4(hue_turn(h) * saturate(g * 1.4), 0);
})shader",
                                // pulse_wave
                                R"shader(
float4 style(float2 uv, float g)
{
    float w = 0.5 + 0.5 * sin(g * 18.0 / SIZE - TIME * 6.0);
    return float4(c0.rgb * g * (0.25 + 0.9 * w), 0);
})shader",
                                // flicker
                                R"shader(
float4 style(float2 uv, float g)
{
    float n = hash(floor(uv * float2(160, 90) / SIZE) + floor(TIME * 14.0));
    return float4(c0.rgb * g * (0.55 + 0.7 * n), 0);
})shader",
                                // scanline
                                R"shader(
float4 style(float2 uv, float g)
{
    float s = 0.5 + 0.5 * sin(uv.y * 900.0 / SIZE - TIME * 12.0);
    return float4(c0.rgb * g * (0.35 + 0.9 * s), 0);
})shader",
                                // hot_core
                                R"shader(
float4 style(float2 uv, float g)
{
    return float4(lerp(c0.rgb, float3(1, 1, 1), saturate(g * g * 1.5)) * g * 1.3, 0);
})shader",
                                // sharp
                                R"shader(
float4 style(float2 uv, float g)
{
    return float4(c0.rgb * smoothstep(0.1, 0.16, g), 0);
})shader",
                                // electric
                                R"shader(
float4 style(float2 uv, float g)
{
    STYLE_BRANCH if (g < 0.002)
        return float4(0, 0, 0, 0);
    float n = noise(uv * float2(60, 34) / SIZE + float2(TIME * 4.0, -TIME * 3.0));
    float arc = 1.0 - saturate(abs(n - 0.5) * 12.0);
    return float4((c0.rgb * 0.6 + 0.4) * arc * saturate(g * 2.5) * 2.0 + c0.rgb * g * 0.4, 0);
})shader",
                                // plasma
                                R"shader(
float4 style(float2 uv, float g)
{
    float2 p = uv / SIZE;
    float v = sin(p.x * 20.0 + TIME * 2.0) + sin(p.y * 16.0 - TIME * 1.7) + sin((p.x + p.y) * 14.0 + TIME * 1.3);
    return float4(hsv(c3.x + frac(v * 0.15 + TIME * 0.1), c3.y * 0.8, c3.z) * saturate(g * 1.4), 0);
})shader",
                                // fire
                                R"shader(
float4 style(float2 uv, float g)
{
    float2 pos = flame_position(uv);
    float3 f = flames(uv, pos, g, 1.0, 0.20);
    float h = f.x;
    float spark = embers(pos, saturate(f.y * 7.0) * (1.0 - saturate(h * 2.0)));
    float3 fire = float3(1.0, 0.115, 0.003) * smoothstep(0.0, 0.22, h)
                + float3(0.18, 0.56, 0.016) * smoothstep(0.12, 0.64, h)
                + float3(0.0, 0.32, 0.38) * smoothstep(0.4, 0.93, h)
                + tint(0.6) * 0.56 * smoothstep(0.70, 1.28, h);
    float3 bloom = float3(0.48, 0.072, 0.006) * f.y * (0.35 + f.z);
    float opacity = smoothstep(0.0, 0.4, h) * 0.82;
    return float4(fire + bloom + float3(1.8, 0.86, 0.18) * spark, opacity);
})shader",
                                // shimmer
                                R"shader(
float4 style(float2 uv, float g)
{
    float d = abs(frac((uv.x * 0.7 + uv.y * 0.4) / SIZE - TIME * 0.35) - 0.5);
    float sweep = 1.0 - smoothstep(0.0, 0.08, d);
    return float4(c0.rgb * g + sweep * g * 1.5, 0);
})shader",
                                // breathe
                                R"shader(
float4 style(float2 uv, float g)
{
    float k = 0.15 + 0.85 * (0.5 + 0.5 * sin(TIME * 2.5));
    return float4(c0.rgb * g * k * 1.2, 0);
})shader",
                                // strobe
                                R"shader(
float4 style(float2 uv, float g)
{
    float on = step(0.5, frac(TIME * 4.0));
    return float4(lerp(c0.rgb, hue_turn(0.5), on) * g * 1.2, 0);
})shader",
                                // double_outline
                                R"shader(
float4 style(float2 uv, float g)
{
    float a = smoothstep(0.08, 0.12, g) * (1.0 - smoothstep(0.2, 0.24, g));
    float b = smoothstep(0.4, 0.45, g) * (1.0 - smoothstep(0.55, 0.6, g));
    return float4(c0.rgb * (a + b) * 1.2, 0);
})shader",
                                // chromatic
                                R"shader(
float4 style(float2 uv, float g)
{
    float2 o = TEXEL * 6.0 * SIZE;
    float3 split = hue_turn(1.0 / 3.0) * glow_at(uv + o) + c0.rgb * g + hue_turn(2.0 / 3.0) * glow_at(uv - o);
    return float4(split * 0.7, 0);
})shader",
                                // glitch
                                R"shader(
float4 style(float2 uv, float g)
{
    float row = floor(uv.y * 40.0 / SIZE);
    float t = floor(TIME * 10.0);
    float shift = (hash(float2(row, t)) - 0.5) * step(0.8, hash(float2(t, row * 0.37))) * 0.03 * SIZE;
    float s = glow_at(uv + float2(shift, 0));
    return float4(c0.rgb * s * 1.1 + hue_turn(0.5) * 0.4 * abs(shift / SIZE) * 30.0 * s, 0);
})shader",
                                // topographic
                                R"shader(
float4 style(float2 uv, float g)
{
    STYLE_BRANCH if (far_away(uv, g))
        return float4(0, 0, 0, 0);
    float l = abs(frac(g * 8.0 / SIZE - TIME * 0.5) - 0.5);
    float lines = (1.0 - smoothstep(0.0, 0.12, l)) * smoothstep(0.0, 0.03, g);
    return float4(c0.rgb * (lines * 1.2 + g * 0.25), 0);
}
)shader",
                                // aurora
                                R"shader(
float4 style(float2 uv, float g)
{
    float2 p = uv / SIZE;
    float h = (frac(p.y * 0.8 + sin(p.x * 6.0 + TIME) * 0.1 + TIME * 0.05) - 0.5) * 0.3;
    float ripple = 0.7 + 0.3 * sin(p.x * 30.0 + TIME * 3.0);
    return float4(hsv(c3.x + h, c3.y * 0.85, c3.z) * saturate(g * 1.5) * ripple, 0);
})shader",
                                // colored_flame
                                R"shader(
float4 style(float2 uv, float g)
{
    float2 pos = flame_position(uv);
    float3 f = flames(uv, pos, g, 1.0, 0.20);
    float spark = embers(pos, saturate(f.y * 6.0) * (1.0 - saturate(f.x * 2.0)));
    float3 fire = hue_turn(-0.06) * (0.29 * f.y + 0.48 * smoothstep(0.0, 0.25, f.x))
                + c0.rgb * 0.65 * smoothstep(0.12, 0.55, f.x)
                + tint(0.8) * 0.86 * smoothstep(0.56, 1.24, f.x);
    return float4(fire + tint(0.4) * spark * 1.5, 0.7 * smoothstep(0.0, 0.4, f.x));
})shader",
                                // ghost_fire
                                R"shader(
float4 style(float2 uv, float g)
{
    float2 pos = flame_position(uv);
    float3 f = flames(uv, pos, g, 0.50, 0.24);
    float veil = smoothstep(0.0, 0.18, f.x) * (1.0 - smoothstep(0.18, 0.44, f.x));
    float3 ghost = hue_turn(0.13) * f.y * (0.18 + 0.69 * f.z)
                 + c0.rgb * (0.50 * veil + 0.42 * smoothstep(0.1, 0.66, f.x))
                 + tint(0.64) * 0.89 * smoothstep(0.42, 1.14, f.x);
    return float4(ghost, 0.24 * saturate(f.x + veil));
})shader",
                                // storm
                                R"shader(
float4 style(float2 uv, float g)
{
    STYLE_BRANCH if (g < 0.002)
        return float4(0, 0, 0, 0);
    float n = fbm(square(uv) * 14.0 / SIZE + float2(floor(TIME * 12.0) * 7.13, 0.0));
    float bolt = 1.0 - saturate(abs(n - 0.5) * 28.0);
    float ring = saturate(g * 3.0) * (1.0 - saturate(g * 1.6 - 0.4));
    float flash = step(0.88, hash(float2(floor(TIME * 6.0), 1.7)));
    return float4(lerp(c0.rgb, float3(1, 1, 1), 0.6) * (bolt * ring * 2.5 + g * (0.25 + flash * 0.9)), 0);
})shader",
                                // hologram
                                R"shader(
float4 style(float2 uv, float g)
{
    float tear = (hash(float2(floor(TIME * 20.0), floor(uv.y * 60.0))) - 0.5) * 0.006
               * step(0.9, hash(float2(floor(TIME * 8.0), 3.0)));
    float m = glow_at(uv + float2(tear, 0.0));
    float lines = 0.6 + 0.4 * sin(uv.y / TEXEL.y * 1.6 / SIZE);
    float band = 1.0 - smoothstep(0.0, 0.05, abs(frac(uv.y * 0.6 - TIME * 0.25) - 0.5));
    float hum = 0.88 + 0.12 * sin(TIME * 50.0);
    return float4(tint(0.25) * m * (lines + band * 1.3) * hum, 0);
})shader",
                                // frost
                                R"shader(
float4 style(float2 uv, float g)
{
    STYLE_BRANCH if (g < 0.002)
        return float4(0, 0, 0, 0);
    float2 p = square(uv) * 26.0 / SIZE;
    float crystal = noise(p + hash(floor(p)) * 4.0);
    float glint = step(0.985, hash(floor(uv / TEXEL * 0.5 / SIZE) + floor(TIME * 3.0)));
    float3 ice = lerp(tint(0.3), float3(1, 1, 1), crystal);
    float edge = smoothstep(0.05, 0.25, g);
    return float4(ice * (g * 0.7 + edge * crystal * 0.6) + glint * saturate(g * 3.0) * 2.0, 0);
})shader",
                                // glitter
                                R"shader(
float4 style(float2 uv, float g)
{
    float r = hash(floor(uv / TEXEL / (3.0 * SIZE)));
    float twinkle = pow(0.5 + 0.5 * sin(TIME * 6.0 + r * 40.0), 4.0);
    float star = step(0.965, r) * twinkle;
    return float4(c0.rgb * g * 0.5 + lerp(c0.rgb, float3(1, 1, 1), 0.7) * star * saturate(g * 3.0) * 3.0, 0);
})shader",
                                // matrix
                                R"shader(
float4 style(float2 uv, float g)
{
    float col = STYLE_GRID_CELL(uv.x, TEXEL.x, 10.0 * SIZE);
    float speed = 0.3 + hash_fixed_row(col, 1.0) * 0.7;
    float d = frac(TIME * speed * 0.5 + hash_fixed_row(col, 2.0) - uv.y * 1.2);
    float trail = pow(1.0 - d, 8.0);
    float row = STYLE_GRID_CELL(uv.y, TEXEL.y, 12.0 * SIZE);
    float cell = step(0.45, hash(float2(col, row) + floor(TIME * 8.0)));
    return float4(c0.rgb * (trail * (0.4 + 0.6 * cell) * saturate(g * 2.5) * 1.6 + g * 0.15)
                  + tint(0.7) * pow(trail, 6.0) * cell * saturate(g * 2.5) * 0.6, 0);
}
)shader",
                                // god_rays
                                R"shader(
float4 style(float2 uv, float g)
{
    float2 step_uv = (uv - float2(0.5, 0.45)) * 0.035 * SIZE;
    float2 p = uv;
    float rays = 0.0;
    float w = 1.0;
    STYLE_UNROLL for (int i = 0; i < 8; i++)
    {
        p -= step_uv;
        rays += glow_at(p) * w;
        w *= 0.85;
    }
    return float4(lerp(c0.rgb, float3(1, 1, 1), 0.3) * (rays * 0.22 + g * 0.4), 0);
})shader",
                                // toxic
                                R"shader(
float4 style(float2 uv, float g)
{
    STYLE_BRANCH if (g < 0.002)
        return float4(0, 0, 0, 0);
    float2 p = square(uv) * 18.0 / SIZE + float2(0.0, TIME * 0.8);
    float sludge = noise(p);
    float bubbles = smoothstep(0.62, 0.68, noise(p * 1.8 + TIME * 0.5));
    return float4(c0.rgb * g * (0.5 + 0.7 * sludge) + tint(0.5) * bubbles * saturate(g * 3.0) * 0.8, 0);
})shader",
                                // sonar
                                R"shader(
float4 style(float2 uv, float g)
{
    float ping = frac(TIME * 0.6);
    float ring = (1.0 - smoothstep(0.0, 0.06 * SIZE, abs(g - (1.0 - ping)))) * (1.0 - ping) * step(0.02, g);
    return float4(c0.rgb * (ring * 1.8 + g * 0.3), 0);
})shader",
                                // rim_light
                                R"shader(
float4 style(float2 uv, float g)
{
    STYLE_BRANCH if (far_away(uv, g))
        return float4(0, 0, 0, 0);
    float inside = body_at(uv);
    float rim = inside * saturate(openness(uv, 3.0 * SIZE) * 2.5);
    return float4(lerp(c0.rgb, float3(1, 1, 1), 0.35) * rim * 1.4 + c0.rgb * (1.0 - inside) * g * 0.6, 0);
})shader",
                                // crisp_outline
                                R"shader(
float4 style(float2 uv, float g)
{
    STYLE_BRANCH if (far_away(uv, g))
        return float4(0, 0, 0, 0);
    float ring = saturate(grown(uv, 2.0 * SIZE) - body_at(uv));
    return float4(c0.rgb * ring, ring);
})shader",
                                // comic
                                R"shader(
float4 style(float2 uv, float g)
{
    STYLE_BRANCH if (far_away(uv, g))
        return float4(0, 0, 0, 0);
    float inside = body_at(uv);
    float ink = saturate(grown(uv, 3.0 * SIZE) - inside);
    float inner = inside * saturate(openness(uv, 2.0 * SIZE) * 3.0);
    float2 cell = frac(uv / TEXEL / (6.0 * SIZE)) - 0.5;
    float dots = inside * (1.0 - smoothstep(0.2, 0.28, length(cell))) * 0.18;
    return float4(c0.rgb * (inner * 1.2 + dots), ink);
})shader",
                                // smoke
                                R"shader(
float4 style(float2 uv, float g)
{
    float s = smoke(uv, g, 0.06);
    return float4(c0.rgb * 0.12 * s + c0.rgb * g * 0.15, s * 0.75);
})shader",
                                // energy_shield
                                R"shader(
float4 style(float2 uv, float g)
{
    STYLE_BRANCH if (far_away(uv, g))
        return float4(0, 0, 0, 0);
    float inside = body_at(uv);
    float2 p = square(uv) * 45.0 / SIZE;
    float2 r = float2(1.0, 1.7320508);
    float2 a = fmod(p, r) - r * 0.5;
    float2 b = fmod(p - r * 0.5, r) - r * 0.5;
    float2 cell = dot(a, a) < dot(b, b) ? a : b;
    float hex = max(abs(cell.x), dot(abs(cell), float2(0.5, 0.8660254)));
    float lines = smoothstep(0.40, 0.48, hex);
    float scan = 1.0 - smoothstep(0.0, 0.06, abs(frac(uv.y * 0.8 - TIME * 0.35) - 0.5));
    float rim = saturate(openness(uv, 3.0 * SIZE) * 2.5);
    float shell = inside * (lines * (0.35 + scan * 0.9) + rim * 0.9 + 0.06) + (1.0 - inside) * g * 0.5;
    return float4(tint(0.3) * shell, 0);
})shader",
                                // x_ray
                                R"shader(
float4 style(float2 uv, float g)
{
    STYLE_BRANCH if (far_away(uv, g))
        return float4(0, 0, 0, 0);
    float inside = body_at(uv);
    float lines = 0.75 + 0.25 * sin(uv.y / TEXEL.y * 1.5 / SIZE);
    float rim = saturate(openness(uv, 2.5 * SIZE) * 2.5);
    float fill = inside * (0.18 + rim * 0.9) * lines;
    float flick = 0.92 + 0.08 * sin(TIME * 30.0);
    return float4(c0.rgb * (fill * flick + (1.0 - inside) * g * 0.35), 0);
})shader",
                                // neon_tube
                                R"shader(
float4 style(float2 uv, float g)
{
    STYLE_BRANCH if (far_away(uv, g))
        return float4(0, 0, 0, 0);
    float inside = body_at(uv);
    float tube1 = saturate(grown(uv, 2.0 * SIZE) - inside);
    float tube2 = saturate(grown(uv, 7.0 * SIZE) - grown(uv, 5.0 * SIZE));
    float hum = 0.9 + 0.1 * sin(TIME * 40.0);
    float3 hot = lerp(c0.rgb, float3(1, 1, 1), 0.55);
    return float4((hot * (tube1 + tube2 * 0.8) * 1.4 + c0.rgb * g * 0.35) * hum, 0);
})shader",
                                // burn
                                R"shader(
float4 style(float2 uv, float g)
{
    STYLE_BRANCH if (far_away(uv, g))
        return float4(0, 0, 0, 0);
    float inside = body_at(uv);
    float progress = frac(TIME * 0.09) * 1.25;
    float n = fbm(square(uv) * 9.0 / SIZE);
    float edge = 1.0 - smoothstep(0.0, 0.05, abs(n - progress));
    float burnt = step(n, progress);
    float3 ember = heat(0.9) * edge * 2.0;
    return float4(ember * inside + c0.rgb * g * 0.2 * (1.0 - inside), burnt * inside * 0.85);
})shader"};
    static_assert(styles.size() == all_styles.size());
} // namespace omath::glow::shaders::source
