// KCD's temporal anti-aliasing, sharpening and stretch for pictures that go above 1.0. Same inputs and constants as the stock shaders;
// the stock versions clamp to 1.0 or rely on 8-bit sRGB views, which a 16-bit float target does not have.
#include "common.hlsli"
// 0..1 stays, above that the range is folded into 1..2, so one very bright pixel does not rule the average
float3 Fold(float3 c)   { float m = Max3(c); return m > 1 ? c * ((2 - 1 / m) / m) : c; }
float3 Unfold(float3 c) { float m = min(Max3(c), 1.9999); return m > 1 ? c * (1 / (2 - m) / m) : c; }
float2 Motion(float2 e) { e -= 127.0 / 255.0; float2 s = e * 2; return s * s * (e > 0 ? 1 : -1); }
struct In { float4 pos : SV_Position; float4 tc : TEXCOORD0; float4 cam : TEXCOORD1; };

#ifdef TAA1
cbuffer PER_BATCH : register(b0) { float4 PrevVP[4]; float4 P; float4 CamPos; float4 pad6; float4 Screen; };
Texture2D cur : register(t0); SamplerState s0 : register(s0); Texture2D hist : register(t1); SamplerState s1 : register(s1);
Texture2D depthTex : register(t2); SamplerState s2 : register(s2); Texture2D velTex : register(t3); SamplerState s3 : register(s3);
float3 C(float2 t) { float3 c = max(cur.Sample(s0, t).rgb, 0); return Fold(c * c); }
float4 main(In i) : SV_Target
{
    float2 tc = i.tc.xy, px = Screen.zw * 2;
    float3 w = CamPos.xyz + i.cam.xyz * depthTex.Sample(s2, tc).x;
    float3 h = PrevVP[0].xyw * w.x + (PrevVP[1].xyw * w.y + (PrevVP[2].xyw * w.z + PrevVP[3].xyw));
    float2 o = velTex.Sample(s3, tc).xy, v = o.x == 0 ? h.xy / h.z - tc : Motion(o);
    float3 m = C(tc), tl = C(tc + px * float2(-.5, -.5)), tr = C(tc + px * float2(.5, -.5)), bl = C(tc + px * float2(-.5, .5)), br = C(tc + px * float2(.5, .5));
    float3 blur = (tl + tr + bl + br) * .25;
    m = clamp(lerp(blur, m, P.x), 0, 2);
    float3 lo = min(min(min(min(tl, tr), bl), br), m), hi = max(max(max(max(tl, tr), bl), br), m);
    float3 a = max(hist.Sample(s1, tc * i.tc.zw + v).rgb, 0); a = clamp(Fold(a * a), lo, hi);
    float3 k = saturate(rcp(lerp(P.z, P.w, sqrt(abs(blur - m)))));
    return float4(sqrt(Unfold(lerp(a, m, k))), 1 - k.x);
}
#endif
#ifdef TAA2
cbuffer PER_BATCH : register(b0) { float4 pad0; float4 Screen; float4 Rep[4]; };
Texture2D velTex : register(t3); SamplerState s3 : register(s3); Texture2D cur : register(t4); SamplerState s4 : register(s4);
Texture2D hist : register(t5); SamplerState s5 : register(s5); Texture2D depthTex : register(t16);
float3 C(float2 t) { return Fold(Dec(max(cur.Sample(s4, t).rgb, 0))); }
float3 H(float2 t) { return Fold(Dec(max(hist.SampleLevel(s5, t, 0).rgb, 0))); }
float4 main(In i) : SV_Target
{
    float2 tc = i.tc.xy, px = Screen.zw * 2;
    float d = depthTex.Load(int3(i.pos.xy, 0)).x;
    float3 h = tc.x * Rep[0].xyw + tc.y * Rep[1].xyw + d * Rep[2].xyw + Rep[3].xyw;
    float2 o = velTex.Sample(s3, tc).xy, v = o.x == 0 ? h.xy / h.z - tc : Motion(o), p = tc + v;
    float3 m = C(tc), tl = C(tc + px * float2(-1, -1)), tr = C(tc + px * float2(1, -1)), bl = C(tc + px * float2(-1, 1)), br = C(tc + px * float2(1, 1));
    float3 lo = min(min(min(min(tl, tr), bl), br), m), hi = max(max(max(max(tl, tr), bl), br), m);
    float3 a = H(p); float clip = 1;
    [branch] if (max(abs(p.x * 2 - 1), abs(p.y * 2 - 1)) < 1)
    {
        float3 dir = m - a, org = a - .5 * (lo + hi), ext = hi - .5 * (lo + hi);
        if (length(dir) >= 1e-6) { float3 r = rcp(dir), n = min((ext - org) * r, (-ext - org) * r); clip = saturate(max(n.x, max(n.y, n.z))); }
        float3 q0 = H(p + px * float2(-1, -1)), q1 = H(p + px * float2(1, -1)), q2 = H(p + px * float2(-1, 1)), q3 = H(p + px * float2(1, 1));
        if (length(clamp(q0, lo, hi) - q0) + length(clamp(q1, lo, hi) - q1) + length(clamp(q2, lo, hi) - q2) + length(clamp(q3, lo, hi) - q3) < .02) clip = 0;
    }
    float b = saturate(length(a - m) * 10);
    a = lerp(a, m, clip);
    return float4(Enc(Unfold(lerp(a, m, rcp(2.5 + 2.5 * b)))), 0);
}
#endif
#if defined(SHARPEN) || defined(LENS)
 #ifdef SHARPEN
cbuffer PER_BATCH : register(b0) { float4 P; float4 Eye; float4 HdrP; float4 Screen; float4 Time; };
 #else
cbuffer PER_BATCH : register(b0) { float4 Eye; float4 HdrP; float4 Screen; float4 LensP; float4 Time; };
Texture2D lensTex : register(t5); SamplerState s5 : register(s5);
 #endif
Texture2D cur : register(t0); SamplerState s0 : register(s0); Texture3D grainTex : register(t6); SamplerState s6 : register(s6); Texture2D lumTex : register(t7); SamplerState s7 : register(s7);
float3 C(float2 t) { float3 c = max(cur.Sample(s0, t).rgb, 0); return Fold(c * c); }
float4 main(In i) : SV_Target
{
    float2 tc = i.tc.xy, px = Screen.zw; float4 c = cur.Sample(s0, tc);
 #ifdef SHARPEN
    float3 f = (C(tc - px) + C(tc + px * float2(1, -1)) + C(tc + px * float2(-1, 1)) + C(tc + px)) * .25;
    c.rgb = sqrt(Unfold(clamp(lerp(f, C(tc), P.x), 0, 1.98)));
 #endif
    float lum = lumTex.Sample(s7, tc).x, ex = clamp((1.03 - 2 / (2 + log2(lum + 1))) / lum, Eye.y, Eye.z);
    float g = grainTex.Sample(s6, float3(tc * 4 * float2(Screen.x / Screen.y, 1), Time.x * 3)).x;
    g = lerp(lerp(.5, g, HdrP.w), .5, sqrt(ex));
    float3 l = saturate(c.rgb), n = l < .5 ? l * g * 2 : 1 - 2 * (1 - l) * (1 - g);
    c.rgb = n + (c.rgb - l);
 #ifdef LENS
    float3 z = lensTex.Sample(s5, tc).rgb; z.r = lensTex.Sample(s5, (tc - .5) * (1 + 2 * Screen.zw * LensP.w) + .5).r;
    c.rgb += z * saturate(1 - c.rgb);
 #endif
    return c;
}
#endif
#ifdef STRETCH
cbuffer PER_BATCH : register(b0) { float4 P; };
Texture2D cur : register(t0); SamplerState s0 : register(s0);
float4 main(In i) : SV_Target { float2 t = i.tc.xy * P.xy + .5, n = floor(t), f = t - n; f = f * f * (3 - 2 * f); return cur.Sample(s0, (n + f - .5) / P.xy); }   // already encoded
#endif
