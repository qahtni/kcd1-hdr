// Last pass: the game's finished picture (scene + UI) to HDR10. Also the 8-bit -> 16-bit copy used when a target is taken over half way.
#include "common.hlsli"
Texture2D src : register(t0), held : register(t1);
float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }
float4 copyps(float4 p : SV_Position) : SV_Target { return src.Load(int3(p.xy, 0)); }
float3 PQ(float3 nits)
{
    float3 y = pow(max(nits, 0) / 10000.0, 0.1593017578125);
    return pow((0.8359375 + 18.8515625 * y) / (1 + 18.6875 * y), 78.84375);
}
float3 UnPQ(float3 e) { float3 p = pow(max(e, 0), 1 / 78.84375); return 10000.0 * pow(max(p - 0.8359375, 0) / (18.8515625 - 18.6875 * p), 1 / 0.1593017578125); }
float3 Roll(float3 nits)   // display peak: untouched up to the knee, then eases into the peak (on the PQ scale, i.e. by eye)
{
    float pk = PQ(PeakNits.xxx).x, k = lerp(min(PQ(ScenePaper.xxx).x, 0.95 * pk), pk, 0.5);   // half way (by eye) between white and peak
    float3 e = PQ(nits);
    e = e < k ? e : k + (pk - k) * (1 - exp(-(e - k) / (pk - k)));
    return UnPQ(e);
}
float3 Light(float3 c) { return Gamma22 > 0 ? (c < 1 ? pow(max(c, 1e-7), 2.2) : Dec(c)) : Dec(c); }
float3 Unlight(float3 l) { return Gamma22 > 0 ? (l < 1 ? pow(max(l, 1e-9), 1 / 2.2) : Enc(l)) : Enc(l); }
float4 uips(float4 p : SV_Position) : SV_Target { float4 c = src.Load(int3(p.xy, 0)); return float4(Unlight(Light(max(c.rgb, 0)) * SceneScale), c.a); }
// the finished picture as the game's own 8-bit screen would hold it (HUD at its set brightness)
float3 Back(float3 c) { return saturate(Unlight(Light(max(c, 0)) * PaperWhite / ScenePaper)); }
float4 backps(float4 p : SV_Position) : SV_Target { float4 c = src.Load(int3(p.xy, 0)); return float4(Back(c.rgb), c.a); }
float3 Test(float2 q)       // q: from the middle of the free area, in picture heights
{
    float2 a = abs(q); float r = max(a.x, a.y);
    if (Pattern < 1.5) return r < 0.07 ? 10000 : r < 0.14 ? PeakNits : 0;                              // outer square = the peak set in the menu, inner one = more than any display can do
    if (Pattern < 2.5) {                                                                               // a page with lines of text, four greys below it, on the grey of a normal picture
        float3 bg = Light(0.35) * ScenePaper; if (a.x > 0.28 || a.y > 0.36) return bg;
        if (q.y > 0.24) return Light(0.8 - 0.2 * floor((q.x + 0.28) / 0.14)) * ScenePaper;
        if (max(abs(q.x - 0.2), abs(q.y + 0.28)) < 0.035) return PeakNits;
        return a.x < 0.22 && q.y > -0.2 && q.y < 0.2 && frac(q.y * 20) < 0.3 ? Light(0.15) * ScenePaper : ScenePaper; }
    float i = floor((q.x + 0.32) / 0.08); if (a.x > 0.32 || a.y > 0.2 || frac((q.x + 0.32) / 0.08) > 0.8) return 0;
    return Light((i + 1) * 4 / 255.0) * ScenePaper;                                                    // eight bars: levels 4, 8 ... 32 of 255
}
float3 Shown(float3 n)      // what the display can show of it
{
    float m = max(Max3(n), 1e-4);
    // half by brightest channel (keeps hue), half per channel; from the peak to 4 times the peak all per channel: far too bright = white, like in the
    // original (the game's sun is blue, 6 : 13 : 32, and only clipping made it white; with half its hue kept it stopped at 590 of 800 nits)
    return lerp(n * (Roll(m.xxx).x / m), Roll(n), 0.5 + 0.5 * saturate(0.5 * log2(m / PeakNits)));
}
float3 Wide(float3 n)       // BT.709 -> BT.2020, strong colours are read as P3, grey and pale ones stay
{
    float3 w = float3(dot(n, float3(0.6274039, 0.3292830, 0.0433131)), dot(n, float3(0.0690973, 0.9195404, 0.0113623)), dot(n, float3(0.0163914, 0.0880133, 0.8955953)));
    float hi = max(Max3(n), 1e-4), sat = 1 - min(n.r, min(n.g, n.b)) / hi;
    float3 p3 = float3(dot(n, float3(0.7538330, 0.1985974, 0.0475696)), dot(n, float3(0.0457438, 0.9417772, 0.0124789)), dot(n, float3(-0.0012103, 0.0176017, 0.9836086)));
    return lerp(w, max(p3, 0), WideColor * smoothstep(0.1, 0.8, sat));
}
float4 Finish(float3 n, float4 p)
{
    n = Shown(n);
    if (Mode == 1) { float v = dot(n, float3(0.2126, 0.7152, 0.0722)); n = v < ScenePaper ? v.xxx * 0.5 : v < 400 ? float3(0, 100, 0) : v < 700 ? float3(150, 150, 0) : float3(200, 0, 0); }
    if (Pattern > 0) { float2 sz; src.GetDimensions(sz.x, sz.y); if (p.x > max(0.5 * sz.y, 370)) n = Test((p.xy - sz * float2(0.64, 0.5)) / sz.y); }   // left of it: the menu
    float3 e = PQ(Wide(n));
    float2 q = p.xy + Seed * 61.7;
    float d = frac(52.9829189 * frac(dot(q, float2(0.06711056, 0.00583715)))) - 0.5;
    return float4(saturate(e + d / 1023.0), 1);
}
float4 ps(float4 p : SV_Position) : SV_Target
{
    float3 c = max(src.Load(int3(p.xy, 0)).rgb, 0);
    if (SdrOut > 0) return float4(saturate(c), 1);
    return Finish(Light(c) * PaperWhite, p);
}
// A frame without 3D (saving, waiting): the game leaves the last picture on its screen and draws on into it. src = that 8-bit screen, held = the last HDR
// picture: where the game changed nothing, the HDR picture stays.
float4 holdps(float4 p : SV_Position) : SV_Target
{
    float3 b = src.Load(int3(p.xy, 0)).rgb, h = max(held.Load(int3(p.xy, 0)).rgb, 0);
    if (SdrOut > 0) return float4(b, 1);
    return Finish(all(abs(b - Back(h)) < 0.75 / 255) ? Light(h) * PaperWhite : Light(b) * ScenePaper, p);
}
#ifdef MEASURE
// The analysis view: measures the picture that goes to the display (after the roll-off, in nits), without this mod's own windows.
// Layout of the numbers: Analysis in src/menu.h. The idea and the choice of readings are Lilium's (THIRD_PARTY.md); the code is our own.
#define WAVE_W 480
#define WAVE_H 160
#define CIE_W 150
#define CIE_H 170
RWByteAddressBuffer Out : register(u0);
groupshared float gY[64]; groupshared uint gC[64];     // brightness (below 0: outside the picture); colour range 0 BT.709, 1 P3, 2 BT.2020
uint Range(float3 w)
{
    float e = -0.002 * Max3(w) - 0.01;
    if (min(dot(w, float3(1.660491, -0.587641, -0.072850)), min(dot(w, float3(-0.124550, 1.132900, -0.008349)), dot(w, float3(-0.018151, -0.100579, 1.118730)))) >= e) return 0;
    return min(dot(w, float3(1.343578, -0.282180, -0.061399)), min(dot(w, float3(-0.065297, 1.075788, -0.010490)), dot(w, float3(0.002822, -0.019598, 1.016777)))) >= e ? 1 : 2;
}
[numthreads(8, 8, 1)] void measure(uint3 id : SV_DispatchThreadID, uint i : SV_GroupIndex)
{
    uint2 sz; src.GetDimensions(sz.x, sz.y); gY[i] = -1; gC[i] = 0;
    if (all(id.xy < sz))
    {
        float3 b = max(src.Load(int3(id.xy, 0)).rgb, 0), n = Light(b) * PaperWhite;
        if (Hold > 0) { float3 h = max(held.Load(int3(id.xy, 0)).rgb, 0); n = all(abs(b - Back(h)) < 0.75 / 255) ? Light(h) * PaperWhite : Light(b) * ScenePaper; }
        float3 w = Wide(Shown(n)); float Y = dot(w, float3(0.2627, 0.6780, 0.0593)); gY[i] = Y; gC[i] = Range(w);
        if (all(id.xy == sz / 2)) Out.Store(28, asuint(Y));
        uint every = sz.x > 2200 ? 2 : 1;               // the two graphs: every second pixel both ways is plenty at 4K
        if (all(id.xy % every == 0))
        {
            uint2 a = uint2(id.x * WAVE_W / sz.x, min(PQ(Y.xxx).x / 0.9026 * WAVE_H, WAVE_H - 1));          // 0.9026 = 4000 nits
            Out.InterlockedAdd(32 + 4 * (a.y * WAVE_W + a.x), 1);
            if (Y > 0.1)
            {
                float X = dot(w, float3(0.636958, 0.144617, 0.168881)), Z = dot(w, float3(0, 0.028073, 1.060985)), t = X + Y + Z;
                uint2 c = min(uint2(X / t * 200, Y / t * 200), uint2(CIE_W - 1, CIE_H - 1)); Out.InterlockedAdd(32 + 4 * (WAVE_W * WAVE_H + c.y * CIE_W + c.x), 1);
            }
        }
    }
    GroupMemoryBarrierWithGroupSync();
    if (i) return;
    float hi = 0, lo = 1e9, sum = 0; uint3 n = 0; uint k, o;
    [loop] for (k = 0; k < 64; k++) if (gY[k] >= 0) { hi = max(hi, gY[k]); lo = min(lo, gY[k]); sum += gY[k]; n += uint3(gC[k] == 0, gC[k] == 1, gC[k] == 2); }
    if (!any(n)) return;
    Out.InterlockedMax(0, asuint(hi)); Out.InterlockedMax(4, ~asuint(lo));
    uint v = sum * 4 + 0.5; Out.InterlockedAdd(8, v, o); if (o + v < o) Out.InterlockedAdd(12, 1);
    Out.InterlockedAdd(16, n.x); Out.InterlockedAdd(20, n.y); Out.InterlockedAdd(24, n.z);
}
#endif
