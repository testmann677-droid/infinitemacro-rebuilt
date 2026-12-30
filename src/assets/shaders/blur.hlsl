cbuffer C : register(b0) { float2 step; float2 pad; };
Texture2D t : register(t0); SamplerState s : register(s0);
struct V { float4 p : SV_Position; float2 uv : TEXCOORD; };
V vs(uint i : SV_VertexID) { V o; o.uv = float2((i << 1) & 2, i & 2); o.p = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1); return o; }
float4 ps(V i) : SV_Target { // 9-tap gaussian in 5 bilinear reads
    float3 c = t.Sample(s, i.uv).rgb * 0.2270270270;
    c += (t.Sample(s, i.uv + step * 1.3846153846).rgb + t.Sample(s, i.uv - step * 1.3846153846).rgb) * 0.3162162162;
    c += (t.Sample(s, i.uv + step * 3.2307692308).rgb + t.Sample(s, i.uv - step * 3.2307692308).rgb) * 0.0702702703;
    return float4(c, 1);
}
