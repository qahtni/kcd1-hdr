// KCDHDR shared maths. Pictures between the tone map and Present are sRGB-encoded, 1.0 = paper white, highlights go on above 1.0.
cbuffer KCDHDR : register(b13)
{
    float PaperWhite;      // nits of 1.0 in the picture as it is now
    float PeakNits;        // brightest the display can show
    float SceneScale;      // scene white / menu and HUD white, applied before the first HUD draw
    float Gamma22;         // 1: shadows decoded like a 2.2 display does, 0: exact sRGB
    float HighlightStart;  // linear SDR level where the stock film curve stops compressing
    float Highlights;      // strength of what lies above it
    float Mode;            // debug views of the last pass
    float Seed;
    float SdrOut;          // 1: Windows HDR is off, plain SDR goes out
    float Pattern;         // test pictures of the menu: 1 peak, 2 paper white, 3 shadows
    float ScenePaper;      // nits of the scene's white
    float HighlightColor;  // 0: bright parts keep the bleached colour of the SDR picture, 1: the colour the scene has there
    float WideColor;       // strong colours go beyond what SDR can show, up to P3
    float Glow;            // strength of the game's bloom, 1 = as in the original
    float Hold;            // analysis view: this frame has no 3D, the held picture counts
    float Unused;
};
static const float3 LUMA709 = float3(0.2126, 0.7152, 0.0722);
float3 Enc(float3 c) { return c < 0.0031308 ? 12.92 * c : 1.055 * pow(max(c, 1e-7), 1.0 / 2.4) - 0.055; }
float3 Dec(float3 c) { return c < 0.04045 ? c / 12.92 : pow(max((c + 0.055) / 1.055, 1e-7), 2.4); }
float Max3(float3 c) { return max(c.r, max(c.g, c.b)); }
