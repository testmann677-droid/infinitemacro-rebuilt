struct Blob { float2 at, size; float press, fill, round, ink; float2 from; float age, power; float3 tone; float cut; };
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
