// Embedded copies of the original Infinity shaders (verbatim from src/assets/shaders).
#pragma once
static const char kShader_blur[] = R"SRC(cbuffer C : register(b0) { float2 step; float2 pad; };
Texture2D t : register(t0); SamplerState s : register(s0);
struct V { float4 p : SV_Position; float2 uv : TEXCOORD; };
V vs(uint i : SV_VertexID) { V o; o.uv = float2((i << 1) & 2, i & 2); o.p = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1); return o; }
float4 ps(V i) : SV_Target { // 9-tap gaussian in 5 bilinear reads
    float3 c = t.Sample(s, i.uv).rgb * 0.2270270270;
    c += (t.Sample(s, i.uv + step * 1.3846153846).rgb + t.Sample(s, i.uv - step * 1.3846153846).rgb) * 0.3162162162;
    c += (t.Sample(s, i.uv + step * 3.2307692308).rgb + t.Sample(s, i.uv - step * 3.2307692308).rgb) * 0.0702702703;
    return float4(c, 1);
}
)SRC";

static const char kShader_glass_a[] = R"SRC(cbuffer C : register(b0) { float2 size; float radius, height; float2 screen, light; float4 tint; float4 accent; float frost, lift, glow, dim, hasBack, pad0, pad1, pad2; };
Texture2D fx : register(t3); SamplerState s : register(s1);
struct V { float4 pos : SV_POSITION; float4 col : COLOR0; float2 uv : TEXCOORD0; };
float box(float2 p, float2 h, float r) { float2 q = abs(p) - h + r; return length(max(q, 0)) + min(max(q.x, q.y), 0) - r; }
float4 main(V i) : SV_Target {
    if (pad0 > 1.5) { // a soft shadow; nothing under the shape itself, because glass would show it
        float2 p = (i.uv - 0.5) * size; float d = max(box(p - float2(0, height), size * 0.5, radius), 0), own = box(p, size * 0.5, radius);
        float a = lift * exp(-d * d / (frost * frost)) * saturate(own + 0.5), halo = glow * exp(-max(own, 0) / (frost * 0.42)) * saturate(own + 0.5) * 0.34;
        float sum = a + halo * (1 - a); return float4(accent.rgb * halo / max(sum, 1e-4), sum * i.col.a);
    }
    float cover = saturate(0.5 - box((i.uv - 0.5) * size, size * 0.5, radius));
    float grain = frac(52.9829189 * frac(dot(i.pos.xy, float2(0.06711056, 0.00583715)))) - 0.5;
    float3 c = saturate(fx.SampleLevel(s, i.pos.xy / screen, 0).rgb + grain / 255);
    float a = max(max(c.r, c.g), max(c.b, 1e-4)); // additive light, written for the usual alpha blend
    return float4(c / a, a * cover * i.col.a);
}
)SRC";

static const char kShader_glass_b[] = R"SRC(cbuffer C : register(b0) { float2 size; float radius, height; float2 screen, light; float4 tint; float4 accent; float frost, lift, glow, dim, hasBack, pad0, pad1, pad2; };
Texture2D soft : register(t1); Texture2D sharp : register(t2); Texture2D fx : register(t3); SamplerState s : register(s1);
struct V { float4 pos : SV_POSITION; float4 col : COLOR0; float2 uv : TEXCOORD0; };
float box(float2 p, float2 h, float r) { float2 q = abs(p) - h + r; return length(max(q, 0)) + min(max(q.x, q.y), 0) - r; }
float shoulder() { return min(min(size.x, size.y) * 0.5, max(8, height * 2.1)); }
// xy: slope, z: height
float3 cap(float2 p) {
    float2 h = size * 0.5; float w = shoulder(); float2 e = float2(0.5, 0);
    float d = box(p, h, radius);
    float2 g = float2(box(p + e.xy, h, radius) - box(p - e.xy, h, radius), box(p + e.yx, h, radius) - box(p - e.yx, h, radius));
    float q = saturate(1 + d / w), eps = 0.14;
    float root = sqrt(max(1e-6, 1 - q * q * q + eps * eps)), norm = sqrt(1 + eps * eps) - eps;
    float slope = -1.5 * q * q / (root * norm);
    return float3(g * slope * height / w, height * (root - eps) / norm);
}
float fresnel(float c, float eta) { // exact, unpolarised; eta = n1 / n2
    float k = 1 - eta * eta * (1 - c * c);
    if (k <= 0) return 1;
    float t = sqrt(k), a = (eta * c - t) / (eta * c + t);
    float p = (c - eta * t) / (c + eta * t);
    return saturate((a * a + p * p) * 0.5);
}
float3 back(float2 at, float2 spread, float rough) {
    // Frost reads smaller and smaller copies of the picture, then hands over to the wide blur. Four reads hide the texels.
    float lod = min(rough * 7, 3.4), o4 = 0.6 * (exp2(lod) - 1); float3 a = 0, b = soft.SampleLevel(s, at / screen, 0).rgb;
    [unroll] for (int k = 0; k < 4; k++) {
        float2 q = at + float2(k & 1 ? 1 : -1, k & 2 ? 1 : -1) * o4;
        a += float3(sharp.SampleLevel(s, (q + spread) / screen, lod).r, sharp.SampleLevel(s, q / screen, lod).g, sharp.SampleLevel(s, (q - spread) / screen, lod).b) * 0.25;
    }
    float3 c = lerp(a, b, smoothstep(0.30, 0.75, rough));
    float lum = dot(c, float3(0.3, 0.59, 0.11));
    c *= (1 - dim) / (1 + 1.7 * lum); // bright pages are held back so light text stays readable
    float4 f = 0; float o = rough * 7;
    f += fx.SampleLevel(s, (at + float2(o, o * 0.4)) / screen, 0); f += fx.SampleLevel(s, (at - float2(o, o * 0.4)) / screen, 0);
    f += fx.SampleLevel(s, (at + float2(-o * 0.4, o)) / screen, 0); f += fx.SampleLevel(s, (at - float2(-o * 0.4, o)) / screen, 0);
    return c + f.rgb * 0.25;
}
float3 sky(float3 d, float2 at) { // what the surface mirrors: a wide soft light above, and the cursor
    float up = saturate(-d.y * 0.8 + d.z * 0.25);
    float2 l = (light - at) / 240; float near = exp(-dot(l, l)), aim = saturate(dot(d.xy, l / (length(l) + 0.15)));
    return 0.9 * up * up * float3(0.95, 0.98, 1) + near * aim * accent.rgb * 1.5;
}
float4 main(V i) : SV_Target {
    float2 p = (i.uv - 0.5) * size, h = size * 0.5;
    float d = box(p, h, radius), cover = saturate(0.5 - d);
    if (cover <= 0) discard;
    float3 c = cap(p);
    float ior = 1.48;
    float3 n = normalize(float3(-c.xy, 1)), in0 = float3(0, 0, -1);
    float f0 = fresnel(n.z, 1 / ior);
    float3 r1 = refract(in0, n, 1 / ior);
    float travel = c.z * 1.3 / max(0.18, -r1.z);
    float3 c2 = cap(p + r1.xy * travel);
    float3 n2 = normalize(float3(-0.3 * c2.xy, -1));          // the shallow rear face, pointing away from the viewer
    float f1 = fresnel(saturate(dot(r1, n2)), ior);
    float3 out1 = refract(r1, -n2, ior);
    if (dot(out1, out1) < 0.01) out1 = r1;
    float2 off = r1.xy * travel + out1.xy * (height * 0.9 / max(0.18, -out1.z));
    float limit = min(26, min(size.x, size.y) * 0.42);
    off *= limit / sqrt(limit * limit + dot(off, off));
    float2 at = i.pos.xy + off;
    float3 light0 = sky(reflect(in0, n), i.pos.xy), light1 = sky(reflect(r1, n2), i.pos.xy);
    // The room it mirrors is the scene itself, softened: without it the steep edge would reflect plain black.
    float3 room = hasBack > 0.5 ? soft.SampleLevel(s, (i.pos.xy - c.xy * 60) / screen, 0).rgb * (0.45 - dim * 0.3) + 0.05 : 0.08;
    light0 += room; light1 = light1 * 0.45 + room;
    float series = max(1e-3, 1 - f0 * f1), through = (1 - f1) / series, ret = f1 * (1 - f0) / series;
    float3 b = hasBack > 0.5 ? back(at, off * 0.05, saturate(frost)) : tint.rgb;
    b = lerp(b, tint.rgb, tint.a);
    b += lift * 0.045;
    float3 col = f0 * light0 + (1 - f0) * (through * b + ret * light1);
    // The edge: lit from the upper left, with the light that crossed the pane leaving again at the opposite corner.
    float2 away = n.xy / max(length(n.xy), 1e-3); float facing = dot(away, float2(-0.55, -0.835));
    float rim = saturate(1 - abs(d + 0.9) / 0.95), band = exp(d / 5) * saturate(-d);
    float shine = facing > 0 ? 0.40 * facing * facing : 0.20 * facing * facing;
    col += rim * (0.035 + shine) + band * shine * 0.16;
    col += accent.rgb * glow * exp(d / 7) * 0.55;
    float grain = frac(52.9829189 * frac(dot(i.pos.xy, float2(0.06711056, 0.00583715)))) - 0.5;
    return float4(saturate(col + grain / 255), cover * i.col.a);
}
)SRC";

static const char kShader_ui_geometry[] = R"SRC(struct Blob { float2 at, size; float press, fill, round, ink; float2 from; float age, power; float3 tone; float cut; };
cbuffer C : register(b0) { float4 area; float style, effect, unit, opacity; float flow, glow, count, hullRound; float4 base, hull; Blob blob[64]; };
struct V { float4 pos : SV_POSITION; float4 col : COLOR0; float2 uv : TEXCOORD0; };
// x: distance, yz: which way is out
float3 box(float2 p, float2 h, float r) {
    float2 s = float2(p.x < 0 ? -1 : 1, p.y < 0 ? -1 : 1), q = abs(p) - h + r;
    if (q.x > 0 && q.y > 0) { float l = max(length(q), 1e-4); return float3(l - r, s * q / l); }
    return q.x > q.y ? float3(q.x - r, s.x, 0) : float3(q.y - r, 0, s.y);
}
float3 join(float3 a, float3 b, float k) {
    k = max(k, 1e-3); float h = saturate(0.5 + 0.5 * (b.x - a.x) / k);
    return lerp(b, a, h) - float3(k * h * (1 - h), 0, 0);
}
float3 inside(float3 d, float2 p, float in_) { // the top of the hull is a little squarer than the bottom
    if (hull.z <= 0) return d;
    float3 h = box(p - hull.xy, hull.zw - in_, max((p.y < hull.y ? 0.88 : 1) * hullRound - in_, 0)); return h.x > d.x ? h : d;
}
float4 over(float4 under, float3 c, float a) { a = saturate(a); return float4(c * a, a) + under * (1 - a); }
float4 main(V i) : SV_Target {
    float2 p = area.xy + i.uv * area.zw;
    float3 f = float3(1e4, 0, 0), body = f, ink = f, spray = f, top = f, own = 0, lit = 0, wet = 0; float sum = 1e-9, on = 0, wetSum = 1e-9, wave = 0;
    float pull = hull.z > 0 ? 0 : flow;
    [loop] for (int n = 0; n < (int)count; n++) {
        Blob b = blob[n]; float2 q = p - b.at; float r = min(b.round, min(b.size.x, b.size.y)); float3 d = box(q, b.size, r);
        if (b.power > 0) { float x = (length(p - b.from) - b.age * 330 * unit) / (11 * unit); wave += b.power * cos(x * 1.5) * exp(-x * x * 0.30); }
        if (b.cut > 0.5) { d = -d; if (d.x > f.x) f = d; if (d.x > body.x) body = d; if (d.x > top.x) top = d; continue; }
        if (b.ink > 0.5) {
            float w = exp(-max(d.x, -12 * unit) / (3 * unit)); wet += w * b.tone; wetSum += w;
            if (b.ink > 1.5) spray = join(spray, d, 9 * unit); else ink = join(ink, d, 9 * unit);
            f = join(f, d, flow * 1.2); continue;
        }
        d = inside(d, p, 0); f = join(f, d, pull * (1 + b.press * 0.9)); body = join(body, d, pull * (1 + b.press * 0.9));
        if (style == 3) { float2 up4 = float2(0, 4 * unit * (1 - saturate(b.press))); float3 t = inside(box(q + up4, b.size - (hull.z > 0 ? 1 : 2.5) * unit, max(r - 2 * unit, 0)), p + up4, 2.5 * unit); if (t.x < top.x) top = t; }
        float a = b.fill, w = exp(-max(d.x, -16 * unit) / (3 * unit));
        if (effect == 1) { // a level with a swell on it that calms down
            float s = b.at.y + b.size.y - b.fill * (2 * b.size.y + 3 * unit) + 1 * unit + sin(q.x / (5 * unit) + b.age * 13) * 2.4 * unit * exp(-b.age * 2.6);
            a = saturate((clamp(p.y, b.at.y - b.size.y, b.at.y + b.size.y) - s) / unit + 0.5) * saturate(b.fill * 12);
        } else if (effect == 2) a *= saturate((b.age * 210 * unit - length(p - b.from)) / (9 * unit) + 0.3);
        own += w * b.tone; lit += w * a * b.tone; on += w * a; sum += w;
    }
    own /= sum; float L = saturate(on / sum); float3 tone = on > 1e-7 ? lit / on : own;
    float drop = max(saturate(0.5 - ink.x), saturate(0.5 - spray.x) * saturate(body.x / (2 * unit))); tone = lerp(tone, wet / wetSum, drop); L = max(L, drop);
    float d = f.x - wave * 2.3 * unit, cover = saturate(0.5 - d), q = saturate(1 + d / (9 * unit)), edge = q * q; float2 g = f.yz / max(length(f.yz), 1e-3);
    float up = saturate(dot(g, float2(-0.42, -0.91))), down = saturate(dot(g, float2(0.42, 0.91))), rim = saturate(1.1 - abs(d + 0.9 * unit) / unit), away = max(d, 0);
    float4 o = 0;
    o = over(o, 0, (1 - cover) * (style == 2 ? 0.16 : 0.32) * opacity * exp(-pow(max(body.x, 0), 2) / (80 * unit * unit)));
    o = over(o, tone, (1 - cover) * glow * L * 0.75 * exp(-away / (8 * unit)));
    if (style == 0) { // a drop: a lit shoulder, one highlight, light leaving at the far side
        float3 n3 = normalize(float3(g * edge * 1.7, 1)); float shine = pow(saturate(dot(n3, normalize(float3(-0.42, -0.80, 1)))), 48);
        float3 c = lerp(base.rgb, tone * (0.86 + 0.14 * (1 - q)), L);
        c = c * (1 - 0.30 * edge * down) + edge * up * (0.10 + 0.16 * L) + shine * (0.30 + 0.45 * L) + rim * (0.07 + 0.22 * up + 0.10 * down) + tone * L * edge * down * 0.35;
        o = over(o, saturate(c), cover * saturate(lerp(opacity, max(opacity, 0.94), L) + shine * 0.4 + rim * 0.18));
    } else if (style == 1) { // clear glass: hardly any body, all edge
        float3 c = lerp(lerp(base.rgb, 1, 0.14), tone, L) + edge * up * 0.20 + rim * (0.25 + 0.75 * up + 0.35 * down);
        o = over(o, saturate(c), cover * saturate(opacity * (0.42 + 0.10 * edge) + L * 0.42 + rim * (0.22 + 0.5 * up + 0.22 * down)));
    } else if (style == 2) { // neon tube
        o = over(o, lerp(base.rgb, tone, L * 0.30), cover * saturate(opacity * 0.85 + L * 0.1));
        o = over(o, lerp(own, tone, saturate(L * 4)), cover * exp(min(d, 0) / (5 * unit)) * (0.10 + 0.55 * L) * (0.35 + glow));
        o = over(o, lerp(own * 0.62, lerp(tone, 1, 0.45), L), saturate(1.35 - abs(d + 0.8 * unit) / (0.95 * unit)) * (0.75 + 0.25 * L));
    } else if (style == 3) { // a key cap that travels
        o = over(o, lerp(base.rgb * 0.45, tone * 0.42, L), cover * max(opacity, 0.35));
        float face = saturate(0.5 - top.x), lip = saturate(1.1 - abs(top.x + 0.9 * unit) / unit), high = saturate(-top.z);
        o = over(o, saturate(lerp(base.rgb * 1.25 + 0.055, tone, L) + lip * (0.05 + 0.16 * high)), face * max(opacity, 0.35));
    } else o = over(o, lerp(base.rgb, tone, L), cover * lerp(opacity, max(opacity, 0.94), L));
    if (style == 2 || style == 3) o = over(o, tone, drop * 0.9);
    return float4(o.rgb / max(o.a, 1e-4), o.a * i.col.a);
}
)SRC";

