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
float4 Finish(float3 n, float4 p)
{
    float m = max(Max3(n), 1e-4);
    n = lerp(n * (Roll(m.xxx).x / m), Roll(n), 0.5);     // half by brightest channel (keeps hue), half per channel (very bright = white)
    if (Mode == 1) { float v = dot(n, float3(0.2126, 0.7152, 0.0722)); n = v < ScenePaper ? v.xxx * 0.5 : v < 400 ? float3(0, 100, 0) : v < 700 ? float3(150, 150, 0) : float3(200, 0, 0); }
    if (Pattern > 0) { float2 sz; src.GetDimensions(sz.x, sz.y); if (p.x > max(0.5 * sz.y, 370)) n = Test((p.xy - sz * float2(0.64, 0.5)) / sz.y); }   // left of it: the menu
    float3 w = float3(dot(n, float3(0.6274039, 0.3292830, 0.0433131)), dot(n, float3(0.0690973, 0.9195404, 0.0113623)), dot(n, float3(0.0163914, 0.0880133, 0.8955953)));
    float hi = max(Max3(n), 1e-4), sat = 1 - min(n.r, min(n.g, n.b)) / hi;     // strong colours are read as P3, grey and pale ones stay
    float3 p3 = float3(dot(n, float3(0.7538330, 0.1985974, 0.0475696)), dot(n, float3(0.0457438, 0.9417772, 0.0124789)), dot(n, float3(-0.0012103, 0.0176017, 0.9836086)));
    w = lerp(w, max(p3, 0), WideColor * smoothstep(0.1, 0.8, sat));
    float3 e = PQ(w);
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
