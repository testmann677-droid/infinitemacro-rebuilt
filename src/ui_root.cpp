// UI root: ImGui style, font loading (Inter, original sizes), ui_init and ui_wants_mouse.
#include "ui_internal.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <algorithm>

static ImFont* load_res_font(int res, float px) {
    HRSRC r = FindResourceW(nullptr, (LPCWSTR)(uintptr_t)res, RT_RCDATA);
    if (!r) return nullptr;
    DWORD sz = SizeofResource(nullptr, r);
    if (!sz) return nullptr;
    HGLOBAL h = LoadResource(nullptr, r);
    void* d = LockResource(h);
    if (!d) return nullptr;
    void* cp = malloc(sz);
    if (!cp) return nullptr;
    memcpy(cp, d, sz);
    ImFontConfig fc;
    fc.FontDataOwnedByAtlas = true;
    fc.OversampleH = 2;
    fc.OversampleV = 2;
    return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(cp, (int)sz, px, &fc);
}

void ui_apply_style(App& app) {
    (void)app;
    ImGuiStyle& st = ImGui::GetStyle();
    ImGui::StyleColorsDark(&st);
    st.WindowPadding = ImVec2(0, 0);
    st.WindowBorderSize = 0;
    st.WindowRounding = 0;
    st.FrameBorderSize = 1;
    st.FrameRounding = 8;
    st.PopupRounding = 10;
    st.ScrollbarSize = 8;
    st.GrabMinSize = 8;
    st.ItemSpacing = ImVec2(0, 0);
    st.FramePadding = ImVec2(10, 6);
    st.AntiAliasedLines = true;
    st.AntiAliasedFill = true;
    st.CircleTessellationMaxError = 0.25f;
    st.Colors[ImGuiCol_PopupBg] = ImVec4(0.11f, 0.115f, 0.137f, 1.0f);
    st.Colors[ImGuiCol_Border] = ImVec4(0.18f, 0.19f, 0.22f, 1.0f);
    st.Colors[ImGuiCol_Text] = ImVec4(0.925f, 0.929f, 0.937f, 1.0f);
}

void ui_init(App& app) {
    gU = std::max(0.8f, std::min(1.5f, app.cfg.scale / 100.0f));
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    // Original Infinity typography: Inter Regular / Medium at the measured sizes.
    g_fonts.regular = load_res_font(101, 14.0f * gU);
    g_fonts.medium = load_res_font(102, 14.0f * gU);
    if (!g_fonts.regular) g_fonts.regular = io.Fonts->AddFontDefault();
    if (!g_fonts.medium) g_fonts.medium = g_fonts.regular;
    g_fonts.small = load_res_font(101, 12.5f * gU);
    if (!g_fonts.small) g_fonts.small = g_fonts.regular;
    g_fonts.smallMed = load_res_font(102, 12.0f * gU);
    if (!g_fonts.smallMed) g_fonts.smallMed = g_fonts.regular;
    g_fonts.serif = load_res_font(102, 16.5f * gU);
    if (!g_fonts.serif) g_fonts.serif = g_fonts.medium;
    g_fonts.title = load_res_font(102, 22.0f * gU);
    if (!g_fonts.title) g_fonts.title = g_fonts.medium;
    g_fonts.big = load_res_font(102, 34.0f * gU);
    if (!g_fonts.big) g_fonts.big = g_fonts.medium;
    g_fonts.tiny = load_res_font(102, 11.5f * gU);
    if (!g_fonts.tiny) g_fonts.tiny = g_fonts.regular;
    g_fonts.body = load_res_font(101, 14.0f * gU);
    if (!g_fonts.body) g_fonts.body = g_fonts.regular;
    g_fonts.hero = load_res_font(102, 28.0f * gU);
    if (!g_fonts.hero) g_fonts.hero = g_fonts.big;
    ui_apply_style(app);
    ui_theme_update(app);
}

bool ui_wants_mouse(const App& app) { return app.menuOpen && app.capturing < 0; }
