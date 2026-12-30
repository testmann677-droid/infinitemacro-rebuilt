cbuffer C : register(b0) { float2 size; float radius, height; float2 screen, light; float4 tint; float4 accent; float frost, lift, glow, dim, hasBack, pad0, pad1, pad2; };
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
