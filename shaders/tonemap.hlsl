// Replaces KCD's HDRFinalScenePS (same inputs, constants and slots). Up to HighlightStart the picture is the game's own; above it the film
// curve goes on instead of flattening out to 1.0. Two pictures are made of what lies above it and mixed at equal brightness (HighlightColor):
//  - "bleached": the SDR picture's colours, where each channel ends at 1.0 on its own and bright colours run to white;
//  - "own": the scene's colour, scaled by its brightest channel to the start of the highlights, through the game's curve, and back up. Its way
//    through the 0..1 colour chart is squeezed and undone by the same factor, so nothing is clipped (the idea is RenoDX's).
#include "common.hlsli"
cbuffer PER_BATCH : register(b0)
{
    float4 ColorBalance;    // rgb gain, a = saturation
    float4 SunShaftsCol;
    float4 EyeAdaptation;   // min EV, max EV, scene key compensation
    float4 FilmCurve;       // shoulder, mid, toe, white point
    float4 BloomColor;
};
Texture2D sceneTex : register(t0); SamplerState s0 : register(s0);
Texture2D lumTex   : register(t1); SamplerState s1 : register(s1);
Texture2D bloomTex : register(t2); SamplerState s2 : register(s2);
Texture2D vigTex   : register(t7); SamplerState s7 : register(s7);
Texture2D chartTex : register(t8); SamplerState s8 : register(s8);
Texture2D shaftTex : register(t9); SamplerState s9 : register(s9);

static const float A = 0.22 * FilmCurve.x, B = 0.3 * FilmCurve.y, C = 0.1, D = 0.2, E = 0.01 * FilmCurve.z, F = 0.3;
static const float White = (FilmCurve.w * (A * FilmCurve.w + C * B) + D * E) / (FilmCurve.w * (A * FilmCurve.w + B) + D * F) - E / F;
float3 Film(float3 x) { return ((x * (A * x + C * B) + D * E) / (x * (A * x + B) + D * F) - E / F) / White; }
struct Knee { float x, slope; };        // where the curve reaches HighlightStart, and how steep it is there
Knee FindKnee()
{
    float t = HighlightStart * White + E / F, qa = A * (1 - t), qb = B * (C - t), qc = D * (E - t * F); Knee k;
    k.x = (-qb + sqrt(max(qb * qb - 4 * qa * qc, 0))) / (2 * qa);
    float N = k.x * (A * k.x + C * B) + D * E, M = k.x * (A * k.x + B) + D * F;
    k.slope = ((2 * A * k.x + C * B) * M - N * (2 * A * k.x + B)) / (M * M) / White; return k;
}
float3 FilmUp(float3 x, Knee k)         // Highlights 0.5: straight on from the knee; more: bright parts spread further apart (a sky is only 2-4 times the start)
{
    float3 up = k.x * pow(max(x / k.x, 1), 1 + 0.7 * max(Highlights - 0.5, 0)), s = min(Film(x), lerp(1, 4, saturate(2 * Highlights)));      // the film curve itself goes past 1.0 (to 1.96 with the game's numbers); at 0 % that is cut off like on an 8-bit screen
    return x > k.x ? max(HighlightStart + k.slope * (up - k.x) * min(2 * Highlights, 1), s) : s;
}
float3 Shafts(float3 c, float3 s, float stop) { return Enc(c) + s * (1 - min(Enc(c), stop)); }   // sun rays: laid over like in the original, but above "stop" they keep their strength
float3 Chart(float3 c)   // the game's 16x16x16 colour chart, unwrapped to 256x16
{
    float3 l = saturate(c) * (15.0 / 16.0) + float3(0.5 / 16.0, 0.5 / 16.0, 0);
    float slice = l.z * 16.0, f = frac(slice);
    l.x = (l.x + slice - f) / 16.0;
    float3 a = chartTex.Sample(s8, l.xy).rgb, b = chartTex.Sample(s8, l.xy + float2(1.0 / 16.0, 0)).rgb;
    return lerp(a, b, f);
}
bool3 Bad(float3 c) { return (asuint(c) & 0x7f800000) == 0x7f800000; }   // infinite or not a number
float3 Heal(float3 c) { return Bad(c) ? ((asuint(c) & 0x007fffff) ? 0 : 65504) : c; }
float3 Scene(float2 t)   // single pixels of the game's picture can be broken (the middle of the sun); in the maths below they would end as black dots
{
    float3 c = sceneTex.Sample(s0, t).rgb;
    [branch] if (any(Bad(c)))
    {
        float2 sz; sceneTex.GetDimensions(sz.x, sz.y); int2 p = t * sz; float4 sum = 0;
        [unroll] for (int i = 0; i < 9; i++) { float3 v = sceneTex.Load(int3(p + int2(i % 3, i / 3) - 1, 0)).rgb; if (!any(Bad(v))) sum += float4(v, 1); }
        c = sum.w > 0 ? sum.rgb / sum.w : Heal(sceneTex.Load(int3(p, 0)).rgb);
    }
    return c;
}
float4 main(float4 pos : SV_Position, float4 tc : TEXCOORD0, float4 tc1 : TEXCOORD1, float4 tcs : TEXCOORD2) : SV_Target
{
#ifdef LEGACYKEY
    float lum = lumTex.Sample(s1, tc.xy).x;
    float exposure = vigTex.Sample(s7, tc.xy).x * clamp((1.03 - 2.0 / (2.0 + log2(lum + 1.0))) / lum, EyeAdaptation.y, EyeAdaptation.z);
#else
    float lum = lumTex.Sample(s1, tc.xy).y;
    float ev = log2(lum * 10000.0 * 100.0 / 330.0);
    ev -= (clamp(log10(lum * 10000.0 + 1.0), 0.1, 5.2) - 3.0) / 2.0 * EyeAdaptation.z;
    ev = clamp(ev, EyeAdaptation.x, EyeAdaptation.y);
    float exposure = vigTex.Sample(s7, tc.xy).x / (1.2 * exp2(ev) / 10000.0);
#endif
    float3 c = lerp(Scene(tcs.xy), Heal(bloomTex.Sample(s2, tc.xy).rgb), saturate(BloomColor.rgb * Glow)) * exposure;
    float l = dot(c, LUMA709);
    c = max((l + ColorBalance.a * (c - l)) * ColorBalance.rgb, 0);
    if (Mode == 2) return pos.x < 256 && pos.y < 64 ? (pos.x < 64 ? FilmCurve : pos.x < 128 ? ColorBalance : pos.x < 192 ? EyeAdaptation : float4(exposure, lum, 0, 0)) : float4(c, 0);   // tests: the scene as it comes in
    Knee k = FindKnee(); c = min(c, 1e5); float3 ray = Heal(shaftTex.Sample(s9, tcs.xy).rgb) * SunShaftsCol.rgb; float stop = Enc(HighlightStart).x;
    float3 sdr = saturate(Film(c)), base = Shafts(sdr, ray, 1), hdr = Shafts(FilmUp(c, k), ray, stop);
    float gain = max(dot(Dec(hdr), LUMA709) / max(dot(Dec(base), LUMA709), 1e-5), 1);
    float m = Max3(c); float3 own = Film(c * min(k.x / max(m, 1e-6), 1)) * (m > k.x ? FilmUp(m, k).x / HighlightStart : 1);
    own = Dec(Shafts(own, ray, stop));
    m = Max3(own); float t = (m - HighlightStart) / (1 - HighlightStart), squeeze = m > HighlightStart ? (HighlightStart + (1 - HighlightStart) * t / (1 + t)) / m : 1;
    own = Enc(own * squeeze);
#ifndef NOCHART
    base = Chart(base); own = Chart(own);
#endif
    c = Dec(base) * gain; own = Dec(own) / squeeze;
    own *= dot(c, LUMA709) / max(dot(own, LUMA709), 1e-6);
    c = Enc(lerp(c, own, HighlightColor));
#ifdef LUMA
    return float4(c, dot(saturate(c), float3(0.299, 0.587, 0.114)));
#else
    return float4(c, 0);
#endif
}
