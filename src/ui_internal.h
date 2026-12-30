// Shared UI internals: theme colours, drawing primitives, custom widgets and page entry points.
#pragma once
double engine_resp_us();   // measured engine loop time in microseconds
#include "app.h"
#include "imgui.h"
#include <string>
#include <vector>
#include <functional>
#include <unordered_map>

struct UiTheme {
    ImU32 text = 0, dim = 0, faint = 0, accent = 0, accentSoft = 0, second = 0;
    ImU32 card = 0, cardLine = 0, line = 0, track = 0, white = 0, bg = 0;
    ImVec4 accentV;
    float accentRgb[3] = { 0.949f, 0.663f, 0.494f };
};
extern UiTheme T;
extern float gU;   // UI scale factor (from cfg.scale)

struct RowGeom { float rowH; ImVec2 labelPos; ImVec2 ctrlPos; float ctrlW; float ctrlH; };

struct UiFrame {
    App* app = nullptr;
    ImDrawList* dl = nullptr;
    ImVec2 size;
    float dt = 0.016f;
    ImVec2 mouse;
    int popupId = -1;
    ImVec2 popupPos;
    float popupW = 0;
    std::vector<std::string> popupItems;
    int* popupDest = nullptr;
    int popupCur = 0;
    bool popupSet = false;
};
extern UiFrame* U;

inline ImU32 A(ImU32 c, int a) { return (c & 0x00FFFFFFu) | ((ImU32)(a < 0 ? 0 : (a > 255 ? 255 : a)) << 24); }
ImU32 Mix(ImU32 a, ImU32 b, float t);
std::string Sf(const char* fmt, ...);
ImFont* FnRegular();
ImFont* FnMedium();
ImFont* FnSmall();
ImFont* FnSmallMed();
ImFont* FnTitle();
ImFont* FnBig();
ImFont* FnSerif();
ImFont* FnTiny();
ImFont* FnBody();
ImFont* FnHero();

// Original Infinity glass panels + liquid geometry widgets (glass_a / glass_b / ui_geometry shaders)
void glass(ImDrawList* dl, float x0, float y0, float x1, float y1, float radius, float height = 14.0f, float alpha = 0.95f,
           float glow = 0.0f, float frost = 0.45f, float dim = 0.35f, int shadows = 1);
void blob_panel(ImDrawList* dl, float x0, float y0, float x1, float y1, float radius, ImU32 base, float alpha = 0.92f, float glow = 0.22f, int style = 0);
void blob_toggle(ImDrawList* dl, float x, float y, float w, float h, float t, bool hov);
void blob_key(ImDrawList* dl, float x, float y, float w, float h, ImU32 base, float alpha = 0.8f, bool active = false, float round = 8.0f);
void blob_bar(ImDrawList* dl, float x, float y, float w, float h, float fill, ImU32 base, ImU32 accent, float alpha = 0.95f);

void ui_theme_update(const App& app);

// primitives
void rrect(ImDrawList* dl, ImVec2 a, ImVec2 b, float r, ImU32 fill, ImU32 border = 0, float bw = 1.0f);
void txt(ImDrawList* dl, ImFont* f, float px, ImVec2 pos, ImU32 col, const std::string& s);
float txt_w(ImFont* f, float px, const std::string& s);
ImVec2 txt_size(ImFont* f, float px, const std::string& s, float wrap);
void txt_wrapped(ImDrawList* dl, ImFont* f, float px, ImVec2 pos, ImU32 col, const std::string& s, float wrap);
void circ(ImDrawList* dl, ImVec2 c, float r, ImU32 col, float th = 0.0f);
bool hit(int id, ImVec2 pos, ImVec2 sz);
bool inside(ImVec2 p, ImVec2 a, ImVec2 sz);
void ui_logo(ImDrawList* dl, ImVec2 c, float r, ImU32 col, float th);
void ui_switch_style(ImDrawList* dl, float x, float y, float t, int style);
void ui_icon(ImDrawList* dl, int idx, ImVec2 c, ImU32 col);

// widgets
bool w_toggle(int id, ImVec2 pos, bool* v, float sc = 1.0f);
bool w_slider(int id, ImVec2 pos, float w, float* v, float mn, float mx, float step, const std::string& unit, bool whole);
bool w_button(int id, ImVec2 pos, float w, float h, const std::string& label, int kind);
bool w_keycap(int id, ImVec2 pos, float w, float h, int bindIdx);
bool w_dropdown(int id, ImVec2 pos, float w, float h, const std::vector<std::string>& opts, int* value);
bool w_colour(int id, ImVec2 pos, float w, float* v);
bool w_swatch(int id, ImVec2 pos, ImU32 col, bool selected);
void w_input(App& app, const char* idstr, ImVec2 pos, float w, const char* hint, std::string* value, bool* enter = nullptr);
void w_input_buf(const char* idstr, ImVec2 pos, float w, char* buf, size_t cap, const char* hint, bool* enter = nullptr);

// rows used by feature cards and the simple pages
RowGeom row_layout(ImDrawList* dl, ImVec2 o, float width, float y, const std::string& label, const std::string& desc, float ctrlW, float ctrlH);
void row_text(ImDrawList* dl, const RowGeom& g, ImVec2 o, const std::string& label, const std::string& desc, float y);
void group_header(ImDrawList* dl, ImVec2 o, float width, float y, const std::string& title, const std::string& desc, float& outH);
float panel_card(ImDrawList* dl, ImVec2 o, float width, float y, float height, float clipTop, float clipBottom);

float feature_card(App& app, ImDrawList* dl, ImVec2 o, float width, float y, int fi, float clipTop, float clipBottom);
void draw_dropdown_popup(UiFrame& f);
void draw_capture_overlay(App& app, ImDrawList* dl, float W, float H);
void ui_finish_capture(App& app, int code);
bool is_macro_key(int bindIdx);

// pages (ui_pages.cpp)
float page_settings(App& app, ImDrawList* dl, ImVec2 o, float width, float y, float clipTop, float clipBottom);
float page_colours(App& app, ImDrawList* dl, ImVec2 o, float width, float y, float clipTop, float clipBottom);
float page_profiles(App& app, ImDrawList* dl, ImVec2 o, float width, float y, float clipTop, float clipBottom);
float page_visuals(App& app, ImDrawList* dl, ImVec2 o, float width, float y, float clipTop, float clipBottom);
void draw_tutorial(App& app, ImDrawList* dl, float W, float H);
void draw_infinity_popup(App& app, ImDrawList* dl, float W, float H);
void ui_tutorial_finish(App& app);
void draw_look_popover(App& app, ImDrawList* dl, float cx, float cy);
void draw_tuning_modal(App& app, ImDrawList* dl, float W, float H, float cx, float cy);
void draw_profiles_popover(App& app, ImDrawList* dl, float cx, float cy);
