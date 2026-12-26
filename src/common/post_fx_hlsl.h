#pragma once

// HLSL of post_fx.cpp's passes, each run over a whole target
namespace game {

// FXAA in the manner of Timothy Lottes' quality variant: find the edge by luma, walk along it to its ends, and take the
// colour from as far across it as a true edge of that slope would cover; then a little of the neighbourhood for single
// pixels. t0: the frame's copy
inline constexpr const char* kFxaaHlsl = R"(
cbuffer P : register(b1) { float4 rect; };  // the view, in uv; the rest of the target stays
Texture2D img : register(t0);
SamplerState ls : register(s0);
struct O { float4 p : SV_Position; float2 uv : TEXCOORD0; };
O vs(uint id : SV_VertexID) {
    O o;
    o.uv = float2((id << 1) & 2, id & 2);
    o.p = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return o;
}
float luma(float3 c) { return dot(c, float3(0.299, 0.587, 0.114)); }
float at(float2 uv) { return luma(img.SampleLevel(ls, uv, 0).rgb); }
static const int kSteps = 12;
static const float kStep[kSteps] = {1, 1, 1, 1, 1, 1.5, 2, 2, 2, 2, 4, 8};
static const float kLeast = 0.02, kShare = 0.1, kSubpixel = 0.6;  // the least contrast, of 1 and of the brightest

float4 psmain(O i) : SV_Target {
    if (any(i.uv < rect.xy) || any(i.uv > rect.zw)) discard;
    float2 size;
    img.GetDimensions(size.x, size.y);
    float2 px = 1 / size;
    float4 centre = img.SampleLevel(ls, i.uv, 0);
    float m = luma(centre.rgb);
    float n = at(i.uv + float2(0, -px.y)), s = at(i.uv + float2(0, px.y));
    float w = at(i.uv + float2(-px.x, 0)), e = at(i.uv + float2(px.x, 0));
    float hi = max(m, max(max(n, s), max(w, e))), lo = min(m, min(min(n, s), min(w, e)));
    float contrast = hi - lo;
    if (contrast < max(kLeast, hi * kShare)) return centre;
    float nw = at(i.uv - px), se = at(i.uv + px);
    float ne = at(i.uv + float2(px.x, -px.y)), sw = at(i.uv + float2(-px.x, px.y));
    float across_y = abs(nw + sw - 2 * w) + 2 * abs(n + s - 2 * m) + abs(ne + se - 2 * e);
    float across_x = abs(nw + ne - 2 * n) + 2 * abs(w + e - 2 * m) + abs(sw + se - 2 * s);
    bool flat = across_y >= across_x;  // the edge runs along x
    float a = flat ? n : w, b = flat ? s : e;
    float ga = abs(a - m), gb = abs(b - m);
    float side = flat ? px.y : px.x;  // towards the edge
    if (ga >= gb) side = -side;
    float mean = 0.5 * ((ga >= gb ? a : b) + m);
    float limit = 0.25 * max(ga, gb);
    float2 on = i.uv + (flat ? float2(0, side * 0.5) : float2(side * 0.5, 0));
    float2 walk = flat ? float2(px.x, 0) : float2(0, px.y);
    float2 p0 = on, p1 = on;
    float d0 = 0, d1 = 0;
    bool end0 = false, end1 = false;
    for (int k = 0; k < kSteps && !(end0 && end1); k++) {
        if (!end0) {
            p0 -= walk * kStep[k];
            d0 = at(p0) - mean;
            end0 = abs(d0) >= limit;
        }
        if (!end1) {
            p1 += walk * kStep[k];
            d1 = at(p1) - mean;
            end1 = abs(d1) >= limit;
        }
    }
    float l0 = flat ? i.uv.x - p0.x : i.uv.y - p0.y, l1 = flat ? p1.x - i.uv.x : p1.y - i.uv.y;
    float nearest = min(l0, l1);
    bool ends = ((l0 < l1 ? d0 : d1) < 0) != (m - mean < 0);  // the near end turns to this pixel's side
    float shift = ends ? 0.5 - nearest / (l0 + l1) : 0;
    float around = (2 * (n + s + w + e) + nw + ne + sw + se) / 12;
    float lone = smoothstep(0, 1, saturate(abs(around - m) / contrast));
    shift = max(shift, lone * lone * kSubpixel);
    float2 from = i.uv + (flat ? float2(0, side * shift) : float2(side * shift, 0));
    return float4(img.SampleLevel(ls, from, 0).rgb, centre.a);
}
)";

// Ambient occlusion by horizons (GTAO: Jimenez et al., "Practical Realtime Strategies for Accurate Indirect Occlusion"):
// how much of the sky over each point the depth around it leaves open. distance: view distances at the passes' size;
// occlusion: the open share; smooth: over the pattern's 4 x 4 pixels along `along`, keeping to one surface; apply: at
// the frame's size, multiplied into it, less the fog.
inline constexpr const char* kAoHlsl = R"(
cbuffer P : register(b1) {
    float4 proj;   // the view's x and y scale, then distance = w / (depth + z)
    float4 rect;   // the view, in uv
    float4 size;   // the passes' size and its inverse
    float4 look;   // radius in the game's metres, strength as a power, directions, steps each way
    float4 fog;    // D3D's: start, end, density, table mode; mode 0 none
    float4 along;  // smooth's step, the share of the darkening kept
};
Texture2D<float> t0 : register(t0);
Texture2D<float> t1 : register(t1);
Texture2D<float> t2 : register(t2);
SamplerState ls : register(s0);
SamplerState ps : register(s1);
struct O { float4 p : SV_Position; float2 uv : TEXCOORD0; };
O vs(uint id : SV_VertexID) {
    O o;
    o.uv = float2((id << 1) & 2, id & 2);
    o.p = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return o;
}
static const float kPi = 3.14159265;
static const float kNothing = 1e4;  // the distance where nothing was drawn
bool outside(float2 uv) { return any(uv < rect.xy) || any(uv > rect.zw); }
float distance_of(float d) { return d <= 0 ? kNothing : proj.w / (d + proj.z); }

// at half the size every pixel lies between depth texels, where renderers round to different ones: a little before it
float distances(O i) : SV_Target { return distance_of(t0.SampleLevel(ps, i.uv - size.zw * 0.1, 0)); }

float3 place(float2 uv, float z) {
    float2 ndc = (uv - rect.xy) / (rect.zw - rect.xy) * 2 - 1;
    return float3(ndc.x / proj.x, -ndc.y / proj.y, 1) * z;
}
float3 place_at(float2 uv) { return place(uv, t0.SampleLevel(ps, uv, 0)); }

// how high what is at uv stands over p, as the cosine from v; low where it is past the radius, nearer or farther
float rise(float2 uv, float3 p, float3 v, float low) {
    if (outside(uv)) return low;
    float3 off = place_at(uv) - p;
    float away = length(off);
    // what stands off towards or from the eye is likely thin, leaves and stalks on flat cards: it counts as farther
    float reach = length(float3(off.xy, off.z * 1.8));
    return lerp(low, dot(off / max(away, 1e-5), v), saturate(2.5 * (1 - reach / look.x)));
}

float occlusion(O i) : SV_Target {
    if (outside(i.uv)) return 1;
    float z = t0.SampleLevel(ps, i.uv, 0);
    if (z >= kNothing) return 1;
    float3 p = place(i.uv, z);
    // the surface's normal, each way from the neighbour that lies nearer in depth
    float2 dx = float2(size.z, 0), dy = float2(0, size.w);
    float3 r = place_at(i.uv + dx) - p, l = p - place_at(i.uv - dx);
    float3 u = place_at(i.uv - dy) - p, d = p - place_at(i.uv + dy);
    float3 n = normalize(cross(abs(r.z) < abs(l.z) ? r : l, abs(u.z) < abs(d.z) ? u : d));
    float3 v = normalize(-p);
    if (dot(n, v) < 0) n = -n;
    p *= 0.999;  // off its own surface
    // the radius on screen, in uv; steps shorter than a pixel see nothing
    float2 reach = look.x * 0.5 * proj.xy * (rect.zw - rect.xy) / z;
    float most = 0.25 * (rect.w - rect.y);
    reach *= min(1, most / reach.y);
    float pixels = reach.y * size.y;
    if (pixels < 2) return 1;
    uint2 at = (uint2)i.p.xy;
    // directions and steps turned and shifted over 4 x 4 pixels, which smooth averages
    static const float kTurn[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    float turn = (kTurn[(at.y & 3) * 4 + (at.x & 3)] + 0.5) / 16;
    float shift = frac(turn * 7 + 0.25 * (at.x + at.y));
    int directions = (int)look.z, steps = (int)look.w;
    float open = 0;
    [loop] for (int k = 0; k < directions; k++) {
        float phi = (k + turn) * kPi / directions;
        float2 way = float2(cos(phi), sin(phi));
        float3 in_view = float3(way.x, way.y, 0);
        float3 ortho = in_view - dot(in_view, v) * v;
        float3 axis = normalize(cross(ortho, v));
        float3 pn = n - axis * dot(n, axis);
        float len = max(length(pn), 1e-4);
        float cos_n = clamp(dot(pn, v) / len, -1, 1);
        float tilt = (dot(ortho, pn) < 0 ? -1 : 1) * acos(cos_n);
        float2 low = float2(cos(tilt + kPi / 2), cos(tilt - kPi / 2));
        float2 horizon = low;
        [loop] for (int j = 0; j < steps; j++) {
            float t = (j + shift) / steps;
            float2 to = float2(way.x, -way.y) * reach * max(t * t, 1.3 / pixels);
            horizon.x = max(horizon.x, rise(i.uv + to, p, v, low.x));
            horizon.y = max(horizon.y, rise(i.uv - to, p, v, low.y));
        }
        float h0 = -acos(clamp(horizon.y, -1, 1)), h1 = acos(clamp(horizon.x, -1, 1));
        h0 = tilt + clamp(h0 - tilt, -kPi / 2, kPi / 2);
        h1 = tilt + clamp(h1 - tilt, -kPi / 2, kPi / 2);
        float s = sin(tilt);
        open += len * 0.25 * ((cos_n + 2 * h0 * s - cos(2 * h0 - tilt)) + (cos_n + 2 * h1 * s - cos(2 * h1 - tilt)));
    }
    open = saturate(open / directions);
    // gone by the size where steps are too short
    return lerp(1, open, saturate((pixels - 2) / 4));
}

// t0: the open share, t1: distances
float smooth(O i) : SV_Target {
    float z = t1.SampleLevel(ps, i.uv, 0);
    float sum = t0.SampleLevel(ps, i.uv, 0), total = 1;
    if (z >= kNothing) return 1;
    // the surface's slope this way, from the nearer neighbour
    float fore = t1.SampleLevel(ps, i.uv + along.xy, 0) - z, back = z - t1.SampleLevel(ps, i.uv - along.xy, 0);
    float slope = abs(fore) < abs(back) ? fore : back;
    if (abs(slope) > 0.05 * z) slope = 0;
    for (int k = -4; k <= 4; k++) {
        if (k == 0) continue;
        float2 uv = i.uv + along.xy * k;
        if (outside(uv)) continue;
        float gap = abs(t1.SampleLevel(ps, uv, 0) - z - slope * k);
        float weight = saturate(1 - gap / (0.01 * z + 0.02)) * (abs(k) == 4 ? 0.5 : 1);
        sum += t0.SampleLevel(ps, uv, 0) * weight;
        total += weight;
    }
    return sum / total;
}

float fog_left(float z) {
    if (fog.w == 3) return saturate((fog.y - z) / (fog.y - fog.x));
    if (fog.w == 1) return saturate(exp(-z * fog.z));
    if (fog.w == 2) return saturate(exp(-(z * fog.z) * (z * fog.z)));
    return 1;
}

// t0: the frame's depth, t1: the open share, t2: distances
float4 apply(O i) : SV_Target {
    if (outside(i.uv)) discard;
    float z = distance_of(t0.SampleLevel(ps, i.uv, 0));
    if (z >= kNothing) discard;
    // of the four around, the ones on this surface
    float2 at = i.uv * size.xy - 0.5;
    float2 f = frac(at);
    float sum = 0, total = 0;
    for (int k = 0; k < 4; k++) {
        float2 c = float2(k & 1, k >> 1);
        float2 uv = (floor(at) + c + 0.5) * size.zw;
        float2 b = lerp(1 - f, f, c);
        float weight = (b.x * b.y + 1e-3) / (1e-3 + abs(t2.SampleLevel(ps, uv, 0) - z) / z);
        sum += t1.SampleLevel(ps, uv, 0) * weight;
        total += weight;
    }
    float shade = pow(saturate(sum / total), look.y);
    float shut = 1 - shade;
    shade += shut * shut * shut * 0.33;  // the darkest places keep a third of their light
    shade = lerp(1, shade, along.z * fog_left(z));
    return float4(shade.xxx, 1);
}
)";

}  // namespace game
