// The settings window (Dear ImGui). Drawn into the finished picture before it is turned into HDR10, so it sits at menu brightness and the game behind it changes live.
#include <windows.h>
#include <d3d11.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include "imgui.h"
#include "backends/imgui_impl_dx11.h"
#include "menu.h"

static ID3D11DeviceContext *X; static HWND W; static bool ready, close_it; static float scale; static LARGE_INTEGER freq, last; static ImVec2 mouse; static POINT sys_last = { -99999, 0 };
extern "C" const char *key_name(int vk);

extern "C" int menu_init(void *dev, void *ctx, HWND w)
{
    IMGUI_CHECKVERSION(); ImGui::CreateContext(); ImGuiIO &io = ImGui::GetIO(); X = (ID3D11DeviceContext *)ctx; W = w;
    io.IniFilename = nullptr; io.LogFilename = nullptr; io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad; io.BackendFlags |= ImGuiBackendFlags_HasGamepad; io.ConfigNavCursorVisibleAuto = true; io.KeyRepeatDelay = .45f; io.KeyRepeatRate = .2f;   /* held: 16 steps of 5 in a second */
    io.Fonts->AddFontDefaultVector();
    QueryPerformanceFrequency(&freq); QueryPerformanceCounter(&last);
    return ready = ImGui_ImplDX11_Init((ID3D11Device *)dev, X);
}
static void style(float s)
{
    ImGuiStyle &t = ImGui::GetStyle(); t = ImGuiStyle(); ImGui::StyleColorsDark(&t);
    t.WindowRounding = 6; t.FrameRounding = 3; t.GrabRounding = 3; t.WindowPadding = ImVec2(16, 14); t.FramePadding = ImVec2(8, 5); t.ItemSpacing = ImVec2(8, 8); t.WindowBorderSize = 1; t.GrabMinSize = 14;
    ImVec4 *c = t.Colors; const ImVec4 gold(.80f, .62f, .30f, 1), dim(.42f, .33f, .18f, 1);
    c[ImGuiCol_WindowBg] = ImVec4(.055f, .05f, .045f, 1); c[ImGuiCol_Border] = ImVec4(.45f, .36f, .20f, .6f); c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = ImVec4(.16f, .12f, .07f, 1); c[ImGuiCol_Text] = ImVec4(.93f, .90f, .84f, 1); c[ImGuiCol_TextDisabled] = ImVec4(.62f, .58f, .50f, 1);
    c[ImGuiCol_FrameBg] = ImVec4(.17f, .15f, .12f, 1); c[ImGuiCol_FrameBgHovered] = ImVec4(.25f, .21f, .15f, 1); c[ImGuiCol_FrameBgActive] = ImVec4(.30f, .25f, .17f, 1); c[ImGuiCol_SliderGrab] = gold; c[ImGuiCol_SliderGrabActive] = ImVec4(.95f, .76f, .40f, 1); c[ImGuiCol_CheckMark] = gold;
    c[ImGuiCol_CheckboxSelectedBg] = ImVec4(.30f, .25f, .17f, 1); c[ImGuiCol_Button] = dim; c[ImGuiCol_ButtonHovered] = ImVec4(.55f, .43f, .22f, 1); c[ImGuiCol_ButtonActive] = gold; c[ImGuiCol_Header] = ImVec4(.24f, .19f, .11f, 1); c[ImGuiCol_HeaderHovered] = ImVec4(.34f, .27f, .15f, 1); c[ImGuiCol_HeaderActive] = dim; c[ImGuiCol_NavCursor] = gold;
    t.ScaleAllSizes(s); t.FontSizeBase = 17; t.FontScaleMain = s; scale = s;
}
static void feed(MenuInfo *mi, int open)
{
    ImGuiIO &io = ImGui::GetIO(); LARGE_INTEGER now; QueryPerformanceCounter(&now); float dt = (float)(now.QuadPart - last.QuadPart) / (float)freq.QuadPart; last = now;
    io.DeltaTime = dt < 1e-5f ? 1e-5f : dt > .25f ? .25f : dt; io.DisplaySize = ImVec2((float)mi->w, (float)mi->h); io.MouseDrawCursor = false;
    if (!open) { io.AddMousePosEvent(-1e6f, -1e6f); return; }
    MenuIn in; in_take(&in); POINT p; RECT r; bool fg = GetForegroundWindow() == W;
    static int stuck;           // the real cursor where Windows moves it; only if it stands still while the mouse reports movement (5 frames), that movement
    if (GetCursorPos(&p)) {
        if (p.x != sys_last.x || p.y != sys_last.y) { stuck = 0; sys_last = p; ScreenToClient(W, &p); if (GetClientRect(W, &r) && r.right > 0 && r.bottom > 0) mouse = ImVec2((float)p.x * mi->w / r.right, (float)p.y * mi->h / r.bottom); }
        else if ((in.dx || in.dy) && ++stuck > 5) { mouse.x += in.dx; mouse.y += in.dy; } }
    mouse.x = fminf(fmaxf(mouse.x, 0), (float)mi->w - 1); mouse.y = fminf(fmaxf(mouse.y, 0), (float)mi->h - 1);
    CURSORINFO ci = { sizeof ci, 0, nullptr, { 0, 0 } }; io.MouseDrawCursor = !(GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING));
    io.AddFocusEvent(fg); io.AddMousePosEvent(mouse.x, mouse.y); const bool swap = GetSystemMetrics(SM_SWAPBUTTON) != 0;     // GetAsyncKeyState tells the physical buttons
    io.AddMouseButtonEvent(0, fg && (GetAsyncKeyState(swap ? VK_RBUTTON : VK_LBUTTON) & 0x8000)); io.AddMouseButtonEvent(1, fg && (GetAsyncKeyState(swap ? VK_LBUTTON : VK_RBUTTON) & 0x8000)); if (in.wheel) io.AddMouseWheelEvent(0, in.wheel);
    static const struct { int vk; ImGuiKey k; } K[] = { { VK_UP, ImGuiKey_UpArrow }, { VK_DOWN, ImGuiKey_DownArrow }, { VK_LEFT, ImGuiKey_LeftArrow }, { VK_RIGHT, ImGuiKey_RightArrow }, { VK_RETURN, ImGuiKey_Enter }, { VK_SPACE, ImGuiKey_Space }, { VK_ESCAPE, ImGuiKey_Escape }, { VK_TAB, ImGuiKey_Tab }, { VK_BACK, ImGuiKey_Backspace }, { VK_DELETE, ImGuiKey_Delete }, { VK_HOME, ImGuiKey_Home }, { VK_END, ImGuiKey_End }, { VK_LCONTROL, ImGuiKey_LeftCtrl }, { VK_LSHIFT, ImGuiKey_LeftShift } };
    for (auto &k : K) io.AddKeyEvent(k.k, fg && (GetAsyncKeyState(k.vk) & 0x8000));
    io.AddKeyEvent(ImGuiMod_Ctrl, fg && (GetAsyncKeyState(VK_CONTROL) & 0x8000)); io.AddKeyEvent(ImGuiMod_Shift, fg && (GetAsyncKeyState(VK_SHIFT) & 0x8000));
    static const struct { UINT b; ImGuiKey k; } P[] = { { 0x1, ImGuiKey_GamepadDpadUp }, { 0x2, ImGuiKey_GamepadDpadDown }, { 0x4, ImGuiKey_GamepadDpadLeft }, { 0x8, ImGuiKey_GamepadDpadRight }, { 0x1000, ImGuiKey_GamepadFaceDown }, { 0x2000, ImGuiKey_GamepadFaceRight }, { 0x4000, ImGuiKey_GamepadFaceLeft }, { 0x8000, ImGuiKey_GamepadFaceUp }, { 0x100, ImGuiKey_GamepadL1 }, { 0x200, ImGuiKey_GamepadR1 } };
    for (auto &k : P) io.AddKeyEvent(k.k, (in.pad & k.b) != 0);
    auto ax = [&](ImGuiKey k, float v) { io.AddKeyAnalogEvent(k, v > .3f, v > .3f ? v : 0); };
    ax(ImGuiKey_GamepadLStickLeft, -in.lx / 32768.f); ax(ImGuiKey_GamepadLStickRight, in.lx / 32768.f); ax(ImGuiKey_GamepadLStickUp, in.ly / 32768.f); ax(ImGuiKey_GamepadLStickDown, -in.ly / 32768.f);
    for (int c; (c = in_char()) != 0;) if (c >= 32) io.AddInputCharacterUTF16((ImWchar16)c);
}
static void note(const char *t) { ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)); ImGui::TextWrapped("%s", t); ImGui::PopStyleColor(); }
// every slider moves in steps of 5: controller and arrow keys go on to the next one (RB or Shift: 25), mouse and typed values to the nearest
static float five(float v, float lo, float hi) { return fminf(fmaxf(roundf(v / 5) * 5, lo), hi); }
static bool nits(const char *id, float *v, float lo, float hi, const char *fmt = "%.0f nits")
{
    const float was = *v; ImGui::SetNextItemWidth(-1); if (!ImGui::SliderFloat(id, v, lo, hi, fmt, ImGuiSliderFlags_AlwaysClamp)) return false;
    auto down = [](ImGuiKey k) { return ImGui::IsKeyDown(k); };
    if (down(ImGuiKey_GamepadFaceRight) || down(ImGuiKey_Escape) || ImGui::IsMouseReleased(ImGuiMouseButton_Right)) return true;   // cancelled: the value from before, as it was
    if (!down(ImGuiKey_GamepadDpadLeft) && !down(ImGuiKey_GamepadDpadRight) && !down(ImGuiKey_LeftArrow) && !down(ImGuiKey_RightArrow)) { *v = five(*v, lo, hi); return true; }
    const float step = down(ImGuiKey_GamepadR1) || down(ImGuiMod_Shift) ? 25 : 5; *v = *v > was ? floorf((was + .01f) / step) * step + step : ceilf((was - .01f) / step) * step - step;
    *v = fminf(fmaxf(*v, lo), hi); return true;
}

// looks: only what the picture does with the scene; brightness, peak and menus belong to the display and stay
static const struct { const char *name, *what; float high, hcol, wide, glow, start; } LOOKS[] = {
    { "Neutral", "Close to the original: highlights go on above white, normal colours, the game's full glow.", .5f, .5f, 0, 1, .3f },
    { "Balanced", "Brighter sky, sun and fire with their own colour, wide colours, a little less glow.", 1, .7f, 1, .75f, .3f },
    { "Strong", "Strongest highlights and colours, little glow. Best on a very bright display.", 1.4f, .9f, 1, .5f, .3f } };
static void looks(void)
{
    const float w = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3; const char *what = "Your own mix of the sliders below.";
    for (int i = 0; i < 3; i++) { auto &l = LOOKS[i]; auto eq = [](float a, float b) { return fabsf(a - b) < .006f; }; if (i) ImGui::SameLine();
        bool on = eq(C.high, l.high) && eq(C.hcol, l.hcol) && eq(C.wide, l.wide) && eq(C.glow, l.glow) && eq(C.start, l.start); if (on) { what = l.what; ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.62f, .47f, .22f, 1)); }
        if (ImGui::Button(l.name, ImVec2(w, 0))) { C.high = l.high; C.hcol = l.hcol; C.wide = l.wide; C.glow = l.glow; C.start = l.start; }
        if (on) ImGui::PopStyleColor(); }
    note(what);
}
// the three test pictures, one after the other; the picture itself comes from present.hlsl, right of this window
static void setup(MenuInfo *mi, float s)
{
    static const char *T[] = { "Step 1 of 3: brightest white", "Step 2 of 3: paper white", "Step 3 of 3: shadows" }; int &p = mi->pattern;
    ImGui::SeparatorText(T[p - 1]);
    if (p == 1) { bool a = C.peak <= 0; char t[80]; snprintf(t, sizeof t, mi->guess ? "Unknown display: assume %.0f nits" : "From the display (%.0f nits)", mi->disp_peak); if (ImGui::Checkbox(t, &a)) C.peak = a ? 0 : five(mi->disp_peak, 250, 4000);
        if (!a) nits("##peak", &C.peak, 250, 4000);
        note("The display's own value is usually right. To check it: untick the box, lower the value until you see a second square inside the bright one, then raise it until that square just disappears."); }
    else if (p == 2) { nits("##paper", &C.paper, 80, 500); note("The page should look like paper in a well-lit room: clearly white, but not like a lamp. The small square on it is a highlight and should stand out."); }
    else { ImGui::RadioButton("Gamma 2.2", &C.g22, 1); ImGui::SameLine(); ImGui::RadioButton("sRGB (lighter)", &C.g22, 0); note("The bars get lighter from left to right. The first one or two may be lost in black, from the third on you should see them. If not, take sRGB."); }
    ImGui::Spacing(); const ImVec2 b(110 * s, 0);
    ImGui::BeginDisabled(p == 1); if (ImGui::Button("Back", b)) p--; ImGui::EndDisabled(); ImGui::SameLine();
    if (p < 3) { if (ImGui::Button("Next", b)) p++; ImGui::SameLine(); if (ImGui::Button("Stop", b)) p = 0; } else if (ImGui::Button("Done", b)) p = 0;
}
static void window(MenuInfo *mi)
{
    const float s = scale; ImGui::SetNextWindowPos(ImVec2(40 * s, mi->h * .5f), ImGuiCond_Appearing, ImVec2(0, .5f)); ImGui::SetNextWindowSize(ImVec2(470 * s, 0)); ImGui::SetNextWindowSizeConstraints(ImVec2(470 * s, 0), ImVec2(470 * s, mi->h - 40 * s));
    bool open = true;
    if (ImGui::Begin("KCD HDR", &open, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
        ImVec2 at = ImGui::GetWindowPos(); const float over = at.y + ImGui::GetWindowHeight() - (mi->h - 20 * s); if (over > 0 && at.y > 20 * s) ImGui::SetWindowPos(ImVec2(at.x, fmaxf(at.y - over, 20 * s)));   // "Advanced" opened: stay on the screen
        if (mi->hdr_out) ImGui::TextColored(ImVec4(.55f, .85f, .45f, 1), mi->guess ? "HDR10 on" : "HDR10 on, display peak %.0f nits", mi->disp_peak);
        else {
            ImGui::TextColored(ImVec4(.95f, .65f, .30f, 1), mi->wine ? "HDR is off, so this is the normal picture" : "Windows HDR is off, so this is the normal picture");
            if (mi->wine) note("Steam Deck OLED and Linux: play in Steam's Game Mode with HDR switched on in its display settings. There is no HDR on a Mac.");
            else { if (ImGui::Button("Turn on Windows HDR", ImVec2(-1, 0))) win_hdr_set(1);
                note("Stays on after the game; same switch as in Windows' display settings."); } }
        if (mi->hdr_out && !mi->scene && !mi->stock) note("This screen has no HDR scene (video, loading or a picture the mod does not know).");
        if (mi->pattern && mi->hdr_out) setup(mi, s); else {
        ImGui::Spacing(); ImGui::BeginDisabled(!mi->hdr_out);
        bool cmp = mi->stock != 0; char ct[80]; snprintf(ct, sizeof ct, C.cmp ? "Show the original picture (%s)" : "Show the original picture", key_name(C.cmp)); if (ImGui::Checkbox(ct, &cmp)) mi->stock = cmp;
        if (ImGui::Button("Set up for your display...", ImVec2(-1, 0))) { mi->pattern = 1; mi->stock = 0; }
        ImGui::SeparatorText("Look"); looks();
        ImGui::SeparatorText("Brightness"); nits("##paper", &C.paper, 80, 500);
        note("Everything that is not a highlight. Set it so that the picture looks right without the sun in view.");
        ImGui::SeparatorText("Highlights"); float h = C.high * 100; if (nits("##high", &h, 0, 150, "%.0f %%")) C.high = h / 100;
        note("How far sun, fire and sky go above it. 0 % = no more than in the original.");
        ImGui::TextUnformatted("Glow around bright things"); float gl = C.glow * 100; if (nits("##glow", &gl, 0, 150, "%.0f %% of the game's")) C.glow = gl / 100;
        ImGui::SeparatorText("Colours"); float hc = C.hcol * 100, wc = C.wide * 100;
        ImGui::TextUnformatted("In bright parts"); if (nits("##hcol", &hc, 0, 100, "%.0f %%")) C.hcol = hc / 100;
        note("The original bleaches sky and fire towards white. 0 % = as there, 100 % = all the colour the scene has.");
        ImGui::TextUnformatted("Wide colours"); if (nits("##wide", &wc, 0, 100, "%.0f %%")) C.wide = wc / 100;
        note("Strong colours go beyond what SDR can show. Grey and skin stay as they are.");
        ImGui::SeparatorText("Game menus and HUD"); nits("##ui", &C.ui, 20, 150, "%.0f %% of the picture");
        note("Dims texts, icons and maps without touching the scene.");
        ImGui::Spacing();
        if (ImGui::CollapsingHeader("Advanced")) {
            float st = C.start * 100; ImGui::TextUnformatted("Highlights start at"); if (nits("##start", &st, 10, 80, "%.0f %% of white")) C.start = st / 100;
            ImGui::TextUnformatted("Shadows"); ImGui::SameLine(); ImGui::RadioButton("Gamma 2.2", &C.g22, 1); ImGui::SameLine(); ImGui::RadioButton("sRGB (lighter)", &C.g22, 0);
            bool m = C.mode == 1; if (ImGui::Checkbox("Brightness map", &m)) C.mode = m;
            if (m) note("Grey: normal picture. Green: highlights to 400 nits. Yellow: to 700. Red: brighter.");
            bool a = C.analysis != 0; if (ImGui::Checkbox("HDR analysis", &a)) C.analysis = a;
            if (a) note("Measures the picture as it goes to the display. For testing: it stays on when this window is closed, and off after a restart. Modelled on Lilium's HDR analysis, the one in Steam's Game Mode."); }
        ImGui::EndDisabled(); ImGui::Spacing(); ImGui::Separator();
        if (ImGui::Button("Defaults", ImVec2(110 * s, 0))) { cfg_defaults(); mi->stock = mi->pattern = 0; }
        ImGui::SameLine(); if (ImGui::Button("Close", ImVec2(110 * s, 0))) open = false;
        ImGui::SameLine(); ImGui::TextDisabled("saved automatically");
    }}
    ImGui::End();
    static bool edited; const bool was = edited; edited = ImGui::IsAnyItemActive() || ImGui::GetIO().WantTextInput;      // B or Esc that leaves a slider does only that
    if (!open || (!edited && !was && (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)))) close_it = true;
}
static void hint(MenuInfo *mi)
{
    static float t; t += ImGui::GetIO().DeltaTime; const float len = 12; if (t > len) { hint_done(); return; }
    float a = fminf(1, fminf(t, len - t)); ImGui::PushStyleVar(ImGuiStyleVar_Alpha, a); ImGui::SetNextWindowPos(ImVec2(24 * scale, 24 * scale));
    ImGui::Begin("##hint", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::Text("KCD HDR: %s%s for settings", key_name(C.key), C.pad ? " or both sticks pressed" : ""); if (C.cmp && mi->hdr_out) ImGui::Text("%s switches between HDR and the original", key_name(C.cmp)); if (!mi->hdr_out) ImGui::TextColored(ImVec4(.95f, .65f, .30f, 1), mi->wine ? "HDR is off" : "Windows HDR is off"); ImGui::End(); ImGui::PopStyleVar();
}
static void label(MenuInfo *mi)   // after the compare key
{
    ImGui::SetNextWindowPos(ImVec2(mi->w * .5f, 90 * scale), 0, ImVec2(.5f, 0)); ImGui::Begin("##label", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::TextUnformatted(mi->stock ? "Original picture" : "KCD HDR"); ImGui::End();
}
// ---- the analysis view (numbers: Analysis in menu.h). Idea and choice of readings: Lilium's HDR analysis; the code is our own ----
static ID3D11ShaderResourceView *tex_make(ID3D11Texture2D **t, UINT w, UINT h)
{
    ID3D11Device *d = nullptr; ID3D11ShaderResourceView *v = nullptr; X->GetDevice(&d); D3D11_TEXTURE2D_DESC e = {}; e.Width = w; e.Height = h; e.MipLevels = e.ArraySize = 1; e.Format = DXGI_FORMAT_R8G8B8A8_UNORM; e.SampleDesc.Count = 1; e.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (SUCCEEDED(d->CreateTexture2D(&e, nullptr, t)) && FAILED(d->CreateShaderResourceView(*t, nullptr, &v))) v = nullptr;
    d->Release(); return v;
}
static float pq(float n) { float y = powf(fmaxf(n, 0) / 10000, .1593017578f); return powf((.8359375f + 18.8515625f * y) / (1 + 18.6875f * y), 78.84375f); }
static float unpq(float e) { float p = powf(e, 1 / 78.84375f); return 10000 * powf(fmaxf(p - .8359375f, 0) / (18.8515625f - 18.6875f * p), 1 / .1593017578f); }
static ImU32 dot(float r, float g, float b, float a) { return IM_COL32((int)(r * 255 * a), (int)(g * 255 * a), (int)(b * 255 * a), 255); }
static void analysis(MenuInfo *mi)
{
    static ID3D11Texture2D *tw, *tc; static ID3D11ShaderResourceView *vw = tex_make(&tw, WAVE_W, WAVE_H), *vc = tex_make(&tc, CIE_W, CIE_H); struct Pix { ImU32 w[WAVE_H][WAVE_W], c[CIE_H][CIE_W], tint[CIE_H][CIE_W]; }; static Pix *px = (Pix *)calloc(1, sizeof(Pix)); static float rows[WAVE_H];
    static struct { float hi, avg, lo, mid, r[3]; } t; static float age = 1; const Analysis &a = *mi->an; const float s = scale, top = .9026f;     // 4000 nits
    if (!vw || !vc || !px) return;
    auto &w = px->w; auto &c = px->c; auto &tint = px->tint; const float paper = C.paper;
    if (!rows[1]) { for (int y = 0; y < WAVE_H; y++) rows[y] = unpq((y + .5f) / WAVE_H * top);
        for (int y = 0; y < CIE_H; y++) for (int x = 0; x < CIE_W; x++) { float u = (x + .5f) / 200, v = (y + .5f) / 200, Xx = u / v, Z = fmaxf(1 - u - v, 0) / v, r = 3.2410f * Xx - 1.5374f - .4986f * Z, g = -.9692f * Xx + 1.8760f + .0416f * Z, b = .0556f * Xx - .2040f + 1.0570f * Z;
            r = fmaxf(r, 0); g = fmaxf(g, 0); b = fmaxf(b, 0); float m = fmaxf(r, fmaxf(g, b)); m = m > 0 ? m : 1; auto e = [&](float q) { return (int)(powf(q / m, 1 / 2.2f) * 255 + .5f); }; tint[y][x] = IM_COL32(e(r), e(g), e(b), 255); } }
    // the graphs follow every frame, the numbers four times a second
    age += ImGui::GetIO().DeltaTime; UINT all = a.range[0] + a.range[1] + a.range[2];
    if (age > .25f && all) { age = 0; UINT lo = ~a.lo_not; t.hi = a.hi; memcpy(&t.lo, &lo, 4); t.avg = (float)((a.sum4_high * 4294967296.0 + a.sum4) / 4 / all); t.mid = a.centre; for (int i = 0; i < 3; i++) t.r[i] = 100.f * a.range[i] / all; }
    const float full = logf(1 + (float)mi->w * mi->h / (mi->w > 2200 ? 4 : 1) / WAVE_W / 6);
    for (int y = 0; y < WAVE_H; y++) { const float n = rows[y]; const bool g = n > paper, ye = n > 400 && g, r = n > 700 && g; UINT hits;
        for (int x = 0; x < WAVE_W; x++) w[WAVE_H - 1 - y][x] = (hits = a.wave[y][x]) ? dot(r ? 1 : ye ? 1 : g ? .35f : .75f, r ? .3f : ye ? .85f : g ? .9f : .75f, r ? .25f : ye ? .2f : g ? .4f : .75f, fminf(.35f + .65f * logf(1 + (float)hits) / full, 1)) : IM_COL32(8, 8, 8, 255); }
    for (int y = 0; y < CIE_H; y++) for (int x = 0; x < CIE_W; x++) c[CIE_H - 1 - y][x] = a.cie[y][x] ? tint[y][x] : IM_COL32(8, 8, 8, 255);
    X->UpdateSubresource(tw, 0, nullptr, w, WAVE_W * 4, 0); X->UpdateSubresource(tc, 0, nullptr, c, CIE_W * 4, 0);

    ImGui::SetNextWindowPos(ImVec2(mi->w - 24 * s, mi->h * .5f), 0, ImVec2(1, .5f)); ImGui::SetNextWindowSize(ImVec2(560 * s, 0));
    ImGui::Begin("##analysis", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    auto line = [&](const char *what, const char *fmt, float v) { ImGui::TextDisabled("%s", what); ImGui::SameLine(190 * s); ImGui::Text(fmt, v); };
    ImGui::BeginGroup(); ImGui::TextUnformatted(mi->stock ? "Analysis: original picture" : "Analysis: KCD HDR"); ImGui::Spacing();
    line("Brightest", "%.0f nits", t.hi); line("Average", "%.0f nits", t.avg); line("Darkest", t.lo < 1 ? "%.3f nits" : "%.1f nits", t.lo); line("Middle of the screen", t.mid < 10 ? "%.2f nits" : "%.0f nits", t.mid); line("Peak setting", "%.0f nits", mi->peak);
    ImGui::Spacing(); line("Normal (BT.709)", "%.2f %%", t.r[0]); line("Wide, up to P3", "%.2f %%", t.r[1]); line("Beyond P3", "%.2f %%", t.r[2]); ImGui::EndGroup();
    ImDrawList *d = ImGui::GetWindowDrawList();
    ImGui::SameLine(315 * s); const float k = (ImGui::GetContentRegionAvail().x) / CIE_W; ImVec2 o = ImGui::GetCursorScreenPos(); ImGui::Image((ImTextureID)(intptr_t)vc, ImVec2(CIE_W * k, CIE_H * k));
    auto xy = [&](float x, float y) { return ImVec2(o.x + x * 200 * k, o.y + (CIE_H - y * 200) * k); };
    d->AddTriangle(xy(.708f, .292f), xy(.170f, .797f), xy(.131f, .046f), IM_COL32(120, 120, 120, 255), s); d->AddTriangle(xy(.680f, .320f), xy(.265f, .690f), xy(.150f, .060f), IM_COL32(170, 150, 100, 255), s); d->AddTriangle(xy(.640f, .330f), xy(.300f, .600f), xy(.150f, .060f), IM_COL32(230, 230, 230, 255), s);
    ImFont *f = ImGui::GetFont(); const float fs = 13 * s; d->AddText(f, fs, xy(.35f, .84f), IM_COL32(230, 230, 230, 255), "inner: BT.709"); d->AddText(f, fs, xy(.35f, .80f), IM_COL32(170, 150, 100, 255), "middle: P3"); d->AddText(f, fs, xy(.35f, .76f), IM_COL32(120, 120, 120, 255), "outer: BT.2020");
    ImGui::Spacing(); ImGui::TextDisabled("Brightness from the left to the right edge of the picture");
    const float lw = 46 * s, W2 = ImGui::GetContentRegionAvail().x - lw, H2 = 230 * s; o = ImGui::GetCursorScreenPos(); ImGui::SetCursorPosX(ImGui::GetCursorPosX() + lw); ImGui::Image((ImTextureID)(intptr_t)vw, ImVec2(W2, H2));
    static const float at[] = { .1f, 1, 10, 50, 100, 200, 400, 1000, 2000, 4000 };
    for (float n : at) { float y = o.y + H2 * (1 - pq(n) / top); char b[16]; snprintf(b, sizeof b, "%g", n); d->AddLine(ImVec2(o.x + lw, y), ImVec2(o.x + lw + W2, y), IM_COL32(255, 255, 255, 40), s); ImVec2 z = f->CalcTextSizeA(fs, 1e6f, 0, b); d->AddText(f, fs, ImVec2(o.x + lw - z.x - 6 * s, y - z.y * .5f), IM_COL32(160, 150, 130, 255), b); }
    { float y = o.y + H2 * (1 - fminf(pq(mi->peak) / top, 1)); d->AddLine(ImVec2(o.x + lw, y), ImVec2(o.x + lw + W2, y), IM_COL32(230, 180, 80, 255), 1.5f * s); d->AddText(f, fs, ImVec2(o.x + lw + 6 * s, y - 16 * s), IM_COL32(230, 180, 80, 255), "peak setting"); }
    ImGui::End();
}
extern "C" void menu_frame(void *rtv, MenuInfo *mi, int open)
{
    if (!ready) return;
    float s = mi->h / 1080.f; s = s < .7f ? .7f : s; if (s != scale) style(s);
    feed(mi, open); ImGui_ImplDX11_NewFrame(); ImGui::NewFrame();
    if (mi->an) analysis(mi);
    if (open) window(mi); else if (mi->say) label(mi); else if (mi->hint) hint(mi);
    ImGui::Render(); ID3D11RenderTargetView *r = (ID3D11RenderTargetView *)rtv; X->OMSetRenderTargets(1, &r, nullptr); ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData()); r = nullptr; X->OMSetRenderTargets(1, &r, nullptr);
}
extern "C" int menu_wants_close(void) { int r = close_it; close_it = false; return r; }
