cbuffer C : register(b0) { float2 size; float radius, height; float2 screen, light; float4 tint; float4 accent; float frost, lift, glow, dim, hasBack, pad0, pad1, pad2; };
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
