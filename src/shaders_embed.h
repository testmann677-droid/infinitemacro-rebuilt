// Generated from src/assets/shaders/background.hlsl (exact shader source extracted from Infinity.exe).
#pragma once
static const char kShader_background[] = R"SHDR(cbuffer C : register(b0) { float2 centre; float scale, time; float2 mouse; float level, pixel; float4 accent; float4 ripple; };
float hash(float2 p) { p = frac(p * float2(123.34, 456.21)); p += dot(p, p + 45.32); return frac(p.x * p.y); }
float noise(float2 p) { float2 i = floor(p), f = saturate(p - i); f = f * f * f * (f * (f * 6 - 15) + 10);
    return lerp(lerp(hash(i), hash(i + float2(1, 0)), f.x), lerp(hash(i + float2(0, 1)), hash(i + 1), f.x), f.y); }
float fbm(float2 p) { float v = 0, a = 0.5; [unroll] for (int i = 0; i < 4; i++) { v += a * noise(p); p = mul(float2x2(1.6, 1.2, -1.2, 1.6), p); a *= 0.5; } return v; }
static const float3 COOL = float3(0.62, 0.68, 0.78);
float3 warm() { return accent.rgb; }
float3 other() { return lerp(lerp(accent.rgb, accent.gbr, 0.55), COOL, 0.18); } // a neighbour of whatever accent is chosen, so the two never clash
float2 curve(float u) { float s, k; sincos(u * 6.2831853, s, k); return float2(k, s * k * 1.15) / (1 + s * s) * 0.78; }
float wake(float u, int n) { float tail = frac(time * 0.07 + n * 0.5 - u); return pow(1 - tail, 6) * smoothstep(0, 0.012, tail); }
float3 shade(float2 p, float2 m, float t) {
#if FX == 1 // aurora: three curtains with soft tails
    float3 c = 0;
    [unroll] for (int i = 0; i < 3; i++) {
        float fi = i, bend = fbm(float2(p.x * (0.9 + fi * 0.35) + t * 0.05 * (1 + fi * 0.4) + fi * 7, t * 0.04 + fi));
        float y = p.y + 0.42 - bend * 0.75 + fi * 0.09;
        float ray = 0.45 + 0.55 * noise(float2(p.x * (9 + fi * 5) + bend * 6 + t * 0.25, fi * 3));
        float v = (y > 0 ? exp(-y * 16) : exp(y * (2.6 + fi))) * ray;
        c += v * lerp(warm(), other(), fi * 0.5) * (0.62 - fi * 0.13);
    }
    return c;
#elif FX == 2 // silk: folded cloth, lit from one side
    float2 q = p * 1.5;
    [unroll] for (int i = 1; i < 6; i++) { q.x += 0.55 / i * sin(i * 1.3 * q.y + t * 0.22 + i); q.y += 0.5 / i * cos(i * 1.2 * q.x + t * 0.17); }
    float fold = 0.5 + 0.5 * sin(q.x * 2.1 + q.y * 1.4), sheen = pow(fold, 7), body = fold * fold * 0.16;
    return body * COOL * 0.6 + sheen * lerp(warm(), other(), 0.5 + 0.5 * sin(q.y * 1.3)) * 0.42;
#elif FX == 3 // contours: a slow map; lines near the cursor warm up
    float g = fbm(p * 1.7 + float2(t * 0.022, -t * 0.015)) * 13, w = fwidth(g), l = abs(frac(g) - 0.5) / max(w, 1e-4);
    float major = step(frac(floor(g) / 4 + 0.01), 0.1), v = saturate(1.15 - l) * (0.16 + 0.24 * major), near = exp(-dot(p - m, p - m) * 9);
    return v * lerp(COOL, warm(), saturate(near + major * 0.55)) * (1 + near * 1.6);
#elif FX == 4 // dot field: a wave runs through it and it leans away from the cursor
    float cell = 26 * pixel; float2 id = floor(p / cell), f = (frac(p / cell) - 0.5) * cell, c = (id + 0.5) * cell, away = c - m;
    float near = exp(-dot(away, away) * 14), wave = 0.5 + 0.5 * sin(length(c + float2(0.7, 0.4)) * 7 - t * 0.9 + fbm(c * 2) * 5);
    float r = (0.9 + 1.5 * wave * wave + 2.2 * near) * pixel, d = length(f - normalize(away + 1e-4) * near * cell * 0.22);
    return saturate((r - d) / pixel + 0.5) * lerp(COOL * (0.16 + 0.34 * wave * wave), warm(), saturate(near * 1.3 + pow(wave, 6) * 0.35)) * (0.8 + near * 0.5);
#elif FX == 5 // ribbons: one band of fine lines twisting
    float3 c = 0; float env = exp(-p.x * p.x * 0.55);
    [loop] for (int i = 0; i < 26; i++) {
        float k = i / 25.0, y = sin(p.x * 1.7 + t * 0.28 + k * 1.5) * 0.20 + sin(p.x * 3.1 - t * 0.19 + k * 3.4) * 0.09 * (0.4 + k) + (k - 0.5) * 0.2 * sin(p.x * 1.1 + t * 0.14);
        float d = abs(p.y - y) / pixel; c += saturate(1.25 - d) * lerp(warm(), other(), k) * (0.10 + 0.34 * k * (1 - k) * 2) + exp(-d * 0.10) * warm() * 0.004;
    }
    return c * (0.35 + env * 0.75);
#elif FX == 6 // stars: three depths
    float3 c = 0;
    [unroll] for (int i = 0; i < 3; i++) {
        float z = 1 + i * 0.8; float2 q = (p + m * 0.025 * (3 - i)) * 9 * z + float2(t * 0.06 * (3 - i), i * 17.3), id = floor(q), f = frac(q) - 0.5;
        float a = hash(id + i), b = hash(id + 31.7); float2 at = (float2(a, b) - 0.5) * 0.8; float d = length(f - at) / (9 * z * pixel);
        float on = step(0.62, hash(id + 7.7)), tw = 0.55 + 0.45 * sin(t * (0.6 + a * 1.6) + b * 40), size = 0.55 + 0.9 * a * a * (1 - i * 0.2);
        c += on * tw * (saturate(size - d + 0.5) + exp(-d * 0.55) * 0.20 * a) * lerp(COOL, warm(), step(0.86, b)) * (1.5 - i * 0.34);
    }
    return c + warm() * 0.05 * fbm(p * 1.3 + t * 0.01) * fbm(p * 2.1 + 4);
#elif FX == 7 // caustics: light through water
    float2 q = p * 2.6 + fbm(p * 1.5 + t * 0.05) * 0.8; float v = 1; // bright seams between drifting cells, two layers
    [unroll] for (int l = 0; l < 2; l++) {
        float2 g = q * (1 + l * 0.7) + l * 5.3, id = floor(g), f = frac(g); float a = 9, b = 9;
        [unroll] for (int y = -1; y <= 1; y++) [unroll] for (int x = -1; x <= 1; x++) {
            float2 o = float2(x, y), h = float2(hash(id + o), hash(id + o + 17.1)); float d = length(o + 0.5 + 0.42 * sin(t * 0.45 + 6.283 * h) - f);
            if (d < a) { b = a; a = d; } else if (d < b) b = d; }
        v *= 0.25 + 1.5 * exp(-(b - a) * (9 - l * 2));
    }
    return pow(max(v - 0.06, 0), 1.25) * lerp(COOL, warm(), 0.6) * 0.30;
#elif FX == 8 // infinity: a light running the curve from the logo
    float best = 9, at = 0; float2 prev = curve(0); float3 c = 0;
    [loop] for (int i = 1; i <= 36; i++) { // coarse pass: the soft glow, and roughly where the line is nearest
        float u = i / 36.0; float2 q = curve(u), e = q - prev, w = p - prev; float h = saturate(dot(w, e) / dot(e, e)), d = length(w - e * h);
        if (d < best) { best = d; at = (i - 1 + h) / 36.0; }
        [unroll] for (int n = 0; n < 2; n++) c += wake(u, n) * (exp(-d * 26) * 0.22 + exp(-d * 7) * 0.04) * (n ? other() : warm());
        prev = q;
    }
    [unroll] for (int k = 0; k < 3; k++) { // then exactly
        float2 q = curve(at), e = (curve(at + 0.002) - q) / 0.002; at += clamp(dot(p - q, e) / dot(e, e), -0.03, 0.03);
    }
    best = min(best, length(p - curve(at))); at = frac(at);
    float thin = exp(-best * best / (pixel * pixel * 2.2));
    return c + thin * (COOL * 0.13 + 1.3 * (wake(at, 0) * warm() + wake(at, 1) * other()));
#elif FX == 9 // glow: big soft lights drifting
    float3 c = 0;
    [unroll] for (int i = 0; i < 4; i++) { float fi = i; float2 at = float2(sin(t * (0.09 + fi * 0.023) + fi * 2.1) * 0.75, cos(t * (0.075 + fi * 0.031) + fi * 1.3) * 0.42); float d = length((p - at) * float2(1, 1.25));
        c += exp(-d * d * (3.4 + fi)) * (i % 2 ? other() : warm()) * 0.21; }
    return c;
#elif FX == 11 // ink: smoke folding into itself, with bright seams where it creases
    float2 q = p * 1.25, a = float2(fbm(q + t * 0.030), fbm(q + float2(5.2, 1.3) - t * 0.024));
    float2 b = float2(fbm(q + 3.0 * a + float2(1.7, 9.2) + t * 0.018), fbm(q + 3.0 * a + float2(8.3, 2.8) - t * 0.014));
    float v = fbm(q + 3.2 * b), seam = saturate(1 - abs(v - 0.47) * 11);
    return v * v * lerp(COOL, other(), a.x) * 0.24 + pow(seam, 5) * lerp(other(), warm(), saturate(b.x * 2 - 0.4)) * 0.46 * saturate(b.y * 1.6);
#elif FX == 12 // orbits: rings with a light travelling along each
    float2 q = p - (m.y < -3 ? 0 : m * 0.03); float r = length(q), a = atan2(q.y, q.x) / 6.2831853; float3 c = 0;
    [unroll] for (int i = 0; i < 11; i++) {
        float fi = i, R = 0.10 + fi * 0.088, turn = (i % 2 ? -1 : 1) * t * 0.060 / (0.6 + fi * 0.16) + hash(float2(fi, 4.7));
        float along = frac((i % 2 ? -a : a) - (i % 2 ? -turn : turn)), tail = pow(1 - along, 9), d = abs(r - R) / pixel;
        c += saturate(1.15 - d) * (COOL * 0.075 + tail * lerp(warm(), other(), fi / 10) * 0.75) + exp(-d * 0.16) * tail * tail * lerp(warm(), other(), fi / 10) * 0.06;
        float2 at = float2(cos(turn * 6.2831853), sin(turn * 6.2831853)) * R; float e = length(q - at) / pixel;
        c += (saturate(2.6 - e) * 0.9 + exp(-e * 0.22) * 0.16) * lerp(warm(), other(), fi / 10);
    }
    return c;
#elif FX == 13 // rain: thin lights falling at their own pace
    float3 c = 0;
    [unroll] for (int i = 0; i < 3; i++) {
        float z = 26 + i * 17, x = p.x * z + i * 7.7, id = floor(x), h = hash(float2(id, i + 1.3)), g = hash(float2(id, i + 8.1)), f = abs(frac(x) - 0.5) / z / pixel;
        float y = frac(p.y * (0.42 + 0.2 * h) - t * (0.05 + 0.11 * g) - h * 9), tail = pow(y, 7) * step(y, 0.995), on = step(0.45, g);
        c += on * (saturate(1.1 - f) * tail * 0.55 + exp(-f * 0.35) * pow(y, 26) * 0.20) * lerp(COOL, warm(), step(0.72, h) * 0.9 + 0.1) * (1 - i * 0.24);
    }
    return c;
#elif FX == 14 // tide: ridges sliding past each other, each with a lit crest
    float3 c = exp(-abs(p.y + 0.20) * 5) * other() * 0.07;
    [unroll] for (int i = 0; i < 6; i++) {
        float fi = i, near = fi / 5, y = -0.16 + fi * 0.115 + sin(p.x * (2.3 - near * 0.9) + t * (0.10 + 0.05 * fi) + fi * 1.9) * (0.035 + 0.035 * near) + sin(p.x * (5.1 - near) - t * 0.13 + fi * 2.7) * 0.013;
        float d = p.y - y; float3 tone = lerp(other(), warm(), near);
        c *= lerp(1, 0.38, saturate(d / pixel + 0.5));
        c += (saturate(1.2 - abs(d) / pixel) * 0.60 + (d > 0 ? exp(-d * 11) * 0.20 : 0)) * tone * (0.35 + 0.65 * near) * (0.6 + 0.4 * sin(p.x * 1.7 + fi * 2.1 + t * 0.21));
    }
    return c;
#else // horizon: a perspective grid under a thin sun line
    float y = p.y - 0.08; float3 c = exp(-abs(y) / (pixel * 1.3)) * warm() * 0.7 + exp(-abs(y) * 9) * warm() * (y < 0 ? 0.20 : 0.12);
    if (y > 0.002) { float z = 0.16 / y; float2 g = float2(p.x * z * 3.2, z * 2.6 + t * 0.35), w = fwidth(g), l = abs(frac(g - 0.5) - 0.5) / max(w, 1e-4); float v = max(saturate(1.2 - l.x), saturate(1.2 - l.y)); c += v * saturate(y * 4.5) * exp(-z * 0.10) * lerp(COOL, warm(), 0.55) * 0.30; }
    else { float2 q = p * 11; float2 id = floor(q); float d = length(frac(q) - 0.5 - (hash(id) - 0.5) * 0.7) / (11 * pixel); c += step(0.8, hash(id + 3)) * saturate(1.1 - d) * COOL * 0.5 * saturate(-y * 3); }
    return c;
#endif
}
// A ripple passes under every background alike: it bends the picture and lights it up where it runs.
float4 main(float4 pos : SV_POSITION) : SV_Target {
    float2 p = (pos.xy - centre) / scale, d = p - (ripple.xy - centre) / scale; float r = length(d), x = (r - ripple.z) * 8, ring = ripple.w * exp(-x * x);
    float3 c = max(shade(p - d / max(r, 1e-3) * ring * 0.045, (mouse - centre) / scale, time), 0);
    return float4((c * (1 + ring * 2.2) + accent.rgb * ring * 0.045) * level, 1);
}
)SHDR";
