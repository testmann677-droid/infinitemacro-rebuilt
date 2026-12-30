// Original Infinity render pipeline API: glass panels (glass_a / glass_b) and
// liquid geometry widgets (ui_geometry) drawn from the ImGui draw list.
#pragma once
#include "imgui.h"

struct UiGlassCfg {
    float radius = 16.0f;
    float height = 14.0f;     // >0: glass_b lens, 0: glass_a additive light
    float frost = 0.45f;      // 0..1 (rough)
    float lift = 0.0f, glow = 0.0f, dim = 0.35f;
    ImU32 tint = IM_COL32(14, 15, 17, 255);
    ImU32 accent = IM_COL32(242, 169, 126, 255);
    float alpha = 1.0f;
    bool hasBack = true;
    int shadows = 1;
    float shadowLift = 0.55f, shadowFrost = 15.0f, shadowGlow = 0.18f, shadowY = 8.0f, shadowAlpha = 0.6f;
    float lightLevel = 1.0f;
};

// Draw a glass panel (soft drop shadow pass + refractive body) over the current draw list order.
void ui_glass(ImDrawList* dl, float x0, float y0, float x1, float y1, const UiGlassCfg& c);

struct UiBlobDef {
    ImVec2 at{ 0, 0 }, size{ 0, 0 };   // centre, half extents (px)
    float press = 0.0f, fill = 0.0f, round = 0.0f, ink = 0.0f;
    ImVec2 from{ 0, 0 };
    float age = 0.0f, power = 0.0f;
    ImU32 tone = IM_COL32(255, 255, 255, 255);
    float cut = 0.0f;
};

// Liquid geometry batches. Call ui_blobs_style before a widget, ui_blob per shape, ui_blobs_flush before its text.
void ui_blobs_style(ImDrawList* dl, int style, int effect, ImU32 base, float flow = 6.0f, float glow = 0.35f, float opacity = 1.0f, float hullRound = 0.0f);
void ui_blob(const UiBlobDef& b);
void ui_blobs_flush(ImDrawList* dl);
