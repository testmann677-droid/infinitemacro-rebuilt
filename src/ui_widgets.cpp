// UI primitives and custom widgets: theme colours, drawing helpers, controls, rows, key capture overlay.
#include "ui_internal.h"
#include "ui_render.h"
#include "imgui_stdlib.h"
#include <cstdio>
#include <cstdarg>
#include <cmath>
#include <algorithm>

UiTheme T;
float gU = 1.0f;
UiFrame* U = nullptr;
Fonts g_fonts;

ImU32 Mix(ImU32 a, ImU32 b, float t) {
    t = std::max(0.0f, std::min(1.0f, t));
    float ar = (a & 255) / 255.f, ag = ((a >> 8) & 255) / 255.f, ab = ((a >> 16) & 255) / 255.f, aa = ((a >> 24) & 255) / 255.f;
    float br = (b & 255) / 255.f, bg = ((b >> 8) & 255) / 255.f, bb = ((b >> 16) & 255) / 255.f, ba = ((b >> 24) & 255) / 255.f;
    return IM_COL32((int)((ar + (br - ar) * t) * 255 + 0.5f), (int)((ag + (bg - ag) * t) * 255 + 0.5f),
                    (int)((ab + (bb - ab) * t) * 255 + 0.5f), (int)((aa + (ba - aa) * t) * 255 + 0.5f));
}

std::string Sf(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return std::string(buf);
}

static ImFont* fn(void* p) { return (ImFont*)p; }
ImFont* FnRegular() { return fn(g_fonts.regular); }
ImFont* FnMedium() { return fn(g_fonts.medium); }
ImFont* FnSmall() { return fn(g_fonts.small); }
ImFont* FnSmallMed() { return fn(g_fonts.smallMed); }
ImFont* FnTitle() { return fn(g_fonts.title); }
ImFont* FnBig() { return fn(g_fonts.big); }
ImFont* FnSerif() { return fn(g_fonts.serif); }
ImFont* FnTiny() { return fn(g_fonts.tiny); }
ImFont* FnBody() { return fn(g_fonts.body); }
ImFont* FnHero() { return fn(g_fonts.hero); }

// ---------------------------------------------------------------- original glass + liquid geometry
float ui_glass_tint_rgb[3] = { 0.05f, 0.053f, 0.063f };

void glass(ImDrawList* dl, float x0, float y0, float x1, float y1, float radius, float height, float alpha, float glow, float frost, float dim, int shadows) {
    UiGlassCfg c;
    c.radius = radius;
    c.height = height;
    c.alpha = alpha;
    c.frost = std::max(0.05f, std::min(0.95f, frost + (T.accent != IM_COL32(242, 169, 126, 255) ? 0.0f : 0.0f)));
    c.dim = dim;
    c.glow = glow;
    c.lift = 0.0f;
    c.tint = IM_COL32(12, 13, 16, 232);
    c.accent = T.accent;
    c.shadows = shadows;
    c.shadowLift = 0.62f;
    c.shadowFrost = radius > 14.0f ? 16.0f : 11.0f;
    c.shadowGlow = 0.12f;
    c.shadowY = radius > 14.0f ? 9.0f : 5.0f;
    c.shadowAlpha = alpha > 0.6f ? 0.66f : 0.42f;
    c.hasBack = true;
    ui_glass(dl, x0, y0, x1, y1, c);
}

void blob_panel(ImDrawList* dl, float x0, float y0, float x1, float y1, float radius, ImU32 base, float alpha, float glow, int style) {
    (void)style; // original panels, rows and pills are dark liquid drops, nearly opaque
    ui_blobs_style(dl, 0, 0, base, 4.0f, glow, alpha);
    UiBlobDef b;
    b.at = ImVec2((x0 + x1) * 0.5f, (y0 + y1) * 0.5f);
    b.size = ImVec2((x1 - x0) * 0.5f, (y1 - y0) * 0.5f);
    b.round = radius;
    b.tone = base;
    b.fill = 0.84f;
    ui_blob(b);
    ui_blobs_flush(dl);
}

// Original switches: row style (dark pill, grey knob) and popup style (lighter pill, grey knob); ON is the accent pill with a dark hole.
void ui_switch_style(ImDrawList* dl, float x, float y, float t, int style) {
    const float w = 32 * gU, h = 18 * gU;
    ImU32 offTrack = style == 0 ? IM_COL32(29, 31, 36, 255) : IM_COL32(43, 46, 53, 255);
    ImU32 offKnob = style == 0 ? IM_COL32(34, 36, 41, 255) : IM_COL32(154, 157, 165, 255);
    if (t >= 0.999f) {
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), T.accent, 9 * gU);
        dl->AddCircleFilled(ImVec2(x + w - 9.5f * gU, y + h * 0.5f), 6.0f * gU, IM_COL32(14, 15, 17, 255), 24);
    } else {
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), Mix(offTrack, T.accent, t), 9 * gU);
        ImU32 kc = Mix(offKnob, IM_COL32(14, 15, 17, 255), t);
        dl->AddCircleFilled(ImVec2(x + (9.5f + 13.0f * t) * gU, y + h * 0.5f), 6.0f * gU, kc, 24);
    }
}

void blob_toggle(ImDrawList* dl, float x, float y, float w, float h, float t, bool hov) {
    ImU32 offBase = IM_COL32(58, 61, 68, 255), offTone = IM_COL32(119, 123, 132, 255);
    ImU32 onBase = T.accent, onTone = T.accent;
    ImU32 base = Mix(offBase, onBase, t);
    ImU32 tone = Mix(offTone, onTone, t);
    ui_blobs_style(dl, 0, 0, base, 3.0f, 0.10f + (hov ? 0.25f : 0.0f), 1.0f);
    UiBlobDef track;
    track.at = ImVec2(x + w * 0.5f, y + h * 0.5f);
    track.size = ImVec2(w * 0.5f, h * 0.5f);
    track.round = h * 0.5f;
    track.tone = base;
    track.fill = 0.85f;
    ui_blob(track);
    float kr = h * 0.5f - 2.2f;
    float kx = x + h * 0.5f + (w - h) * t;
    UiBlobDef knob;
    knob.at = ImVec2(kx, y + h * 0.5f);
    knob.size = ImVec2(kr, kr);
    knob.round = kr;
    knob.tone = Mix(IM_COL32(168, 171, 180, 255), IM_COL32(255, 246, 236, 255), t);
    knob.fill = 1.0f;
    ui_blob(knob);
    ui_blobs_flush(dl);
}

void blob_key(ImDrawList* dl, float x, float y, float w, float h, ImU32 base, float alpha, bool active, float round) {
    ui_blobs_style(dl, active ? 3 : 1, 0, base, 3.0f, active ? 0.35f : 0.15f, alpha);
    UiBlobDef b;
    b.at = ImVec2(x + w * 0.5f, y + h * 0.5f);
    b.size = ImVec2(w * 0.5f, h * 0.5f);
    b.round = round;
    b.tone = base;
    b.fill = active ? 0.9f : 0.0f;
    ui_blob(b);
    ui_blobs_flush(dl);
}

void blob_bar(ImDrawList* dl, float x, float y, float w, float h, float fill, ImU32 base, ImU32 accent, float alpha) {
    float cy = y + h * 0.5f;
    ui_blobs_style(dl, 0, 1, base, 2.0f, 0.05f, alpha);
    UiBlobDef tr;
    tr.at = ImVec2(x + w * 0.5f, cy);
    tr.size = ImVec2(w * 0.5f, h * 0.5f);
    tr.round = h * 0.5f;
    tr.tone = base;
    tr.fill = 0.6f;
    ui_blob(tr);
    float fw = std::max(h, w * std::max(0.0f, std::min(1.0f, fill)));
    UiBlobDef fl;
    fl.at = ImVec2(x + fw * 0.5f, cy);
    fl.size = ImVec2(fw * 0.5f, h * 0.5f);
    fl.round = h * 0.5f;
    fl.tone = accent;
    fl.fill = 1.0f;
    ui_blob(fl);
    ui_blobs_flush(dl);
}

void ui_theme_update(const App& app) {
    int r = (int)(std::max(0.0f, std::min(1.0f, app.cfg.accent[0])) * 255 + 0.5f);
    int g = (int)(std::max(0.0f, std::min(1.0f, app.cfg.accent[1])) * 255 + 0.5f);
    int b = (int)(std::max(0.0f, std::min(1.0f, app.cfg.accent[2])) * 255 + 0.5f);
    T.accentRgb[0] = r / 255.f; T.accentRgb[1] = g / 255.f; T.accentRgb[2] = b / 255.f;
    T.accent = IM_COL32(r, g, b, 255);
    T.accentV = ImVec4(r / 255.f, g / 255.f, b / 255.f, 1.0f);
    T.text = IM_COL32(236, 237, 239, 255);
    T.dim = IM_COL32(154, 157, 165, 255);
    T.faint = IM_COL32(112, 115, 124, 255);
    T.second = IM_COL32(230, 91, 95, 255);
    T.card = IM_COL32(25, 26, 31, 240);
    T.cardLine = IM_COL32(45, 48, 56, 255);
    T.line = IM_COL32(38, 41, 48, 255);
    T.white = IM_COL32(255, 255, 255, 255);
    T.accentSoft = A(T.accent, 40);
    T.track = A(T.white, 14);
    T.bg = IM_COL32(14, 15, 17, 255);
}

void rrect(ImDrawList* dl, ImVec2 a, ImVec2 b, float r, ImU32 fill, ImU32 border, float bw) {
    if (fill) dl->AddRectFilled(a, b, fill, r);
    if (border) dl->AddRect(a, b, border, r, 0, bw);
}

void txt(ImDrawList* dl, ImFont* f, float px, ImVec2 pos, ImU32 col, const std::string& s) {
    if (!f || s.empty()) return;
    dl->AddText(f, px, pos, col, s.c_str(), s.c_str() + s.size());
}

float txt_w(ImFont* f, float px, const std::string& s) {
    if (!f || s.empty()) return 0;
    return f->CalcTextSizeA(px, FLT_MAX, 0.0f, s.c_str(), s.c_str() + s.size()).x;
}

ImVec2 txt_size(ImFont* f, float px, const std::string& s, float wrap) {
    if (!f || s.empty()) return ImVec2(0, wrap > 0 ? px * 1.3f : 0);
    if (wrap > 0) return f->CalcTextSizeA(px, wrap, wrap, s.c_str(), s.c_str() + s.size());
    return f->CalcTextSizeA(px, FLT_MAX, 0.0f, s.c_str(), s.c_str() + s.size());
}

void txt_wrapped(ImDrawList* dl, ImFont* f, float px, ImVec2 pos, ImU32 col, const std::string& s, float wrap) {
    if (!f || s.empty()) return;
    dl->AddText(f, px, pos, col, s.c_str(), s.c_str() + s.size(), wrap);
}

void circ(ImDrawList* dl, ImVec2 c, float r, ImU32 col, float th) {
    if (th <= 0) dl->AddCircleFilled(c, r, col, 24);
    else dl->AddCircle(c, r, col, 24, th);
}

bool inside(ImVec2 p, ImVec2 a, ImVec2 sz) {
    return p.x >= a.x && p.y >= a.y && p.x < a.x + sz.x && p.y < a.y + sz.y;
}

bool hit(int id, ImVec2 pos, ImVec2 sz) {
    if (U && U->app && U->app->openDropdown >= 0) return false;
    if (U && U->app && U->app->menuPopupOpen && id < 800000) return false;
    ImGui::PushID(id);
    ImGui::SetCursorScreenPos(pos);
    bool c = ImGui::InvisibleButton("##h", ImVec2(sz.x < 1 ? 1.f : sz.x, sz.y < 1 ? 1.f : sz.y));
    ImGui::PopID();
    return c;
}

void ui_logo(ImDrawList* dl, ImVec2 c, float r, ImU32 col, float th) {
    float dx = r * 0.50f;
    dl->AddCircle(ImVec2(c.x - dx, c.y), r * 0.63f, col, 28, th);
    dl->AddCircle(ImVec2(c.x + dx, c.y), r * 0.63f, col, 28, th);
}

void ui_icon(ImDrawList* dl, int idx, ImVec2 c, ImU32 col) {
    float s = gU;
    float th = 1.8f * s;
    auto L = [&](float x1, float y1, float x2, float y2, float w = 0) {
        dl->AddLine(ImVec2(c.x + x1 * s, c.y + y1 * s), ImVec2(c.x + x2 * s, c.y + y2 * s), col, w > 0 ? w * s : th);
    };
    auto R = [&](float x1, float y1, float x2, float y2, float r, float w = 0) {
        dl->AddRect(ImVec2(c.x + x1 * s, c.y + y1 * s), ImVec2(c.x + x2 * s, c.y + y2 * s), col, r * s, 0, w > 0 ? w * s : th);
    };
    auto F = [&](float x1, float y1, float x2, float y2, float r) {
        dl->AddRectFilled(ImVec2(c.x + x1 * s, c.y + y1 * s), ImVec2(c.x + x2 * s, c.y + y2 * s), col, r * s);
    };
    switch (idx) {
    case 0: // drag edit: 2x2 tiles, bottom-left is an outline with a hole
        F(-9.5f, -9.5f, -1.5f, -1.5f, 2.0f); F(1.5f, -9.5f, 9.5f, -1.5f, 2.0f); F(1.5f, 1.5f, 9.5f, 9.5f, 2.0f);
        dl->AddRectFilled(ImVec2(c.x - 9.5f * s, c.y + 1.5f * s), ImVec2(c.x - 1.5f * s, c.y + 9.5f * s), col, 2.0f * s);
        dl->AddRectFilled(ImVec2(c.x - 6.6f * s, c.y + 4.4f * s), ImVec2(c.x - 4.4f * s, c.y + 6.6f * s), IM_COL32(14, 15, 17, 255), 0.8f * s);
        break;
    case 1: // single edit: square with a filled square inside
        R(-8.5f, -8.5f, 8.5f, 8.5f, 2.5f);
        F(-4.2f, -4.2f, 4.2f, 4.2f, 1.2f);
        break;
    case 2: // double edit: two overlapping squares
        R(-9.5f, -9.5f, 2.5f, 2.5f, 2.0f);
        F(-1.5f, -1.5f, 9.5f, 9.5f, 2.0f);
        break;
    case 3: // simple edit: rounded panel with dot and line
        R(-9.0f, -8.0f, 9.0f, 8.0f, 2.5f);
        dl->AddCircleFilled(ImVec2(c.x, c.y - 2.0f * s), 2.1f * s, col, 12);
        L(-4.5f, 3.6f, 4.5f, 3.6f);
        break;
    case 4: { // quick reset: circular arrow
        dl->PathArcTo(ImVec2(c.x, c.y + 0.5f * s), 8.3f * s, 0.7f, 5.6f, 20);
        dl->PathStroke(col, 0, th);
        L(-1.2f, -7.6f, 0.4f, -11.6f);
        L(-1.2f, -7.6f, -5.2f, -7.4f);
        break;
    }
    case 5: // edit assist: tiles + cursor
        R(-9.5f, -9.5f, -2.5f, -2.5f, 1.5f, 1.6f); R(1.5f, -9.5f, 8.5f, -2.5f, 1.5f, 1.6f); R(-9.5f, 1.5f, -2.5f, 8.5f, 1.5f, 1.6f);
        L(2.5f, 2.0f, 2.5f, 9.0f, 1.9f); L(2.5f, 9.0f, 4.6f, 7.2f, 1.9f); L(4.6f, 7.2f, 8.6f, 8.4f, 1.9f);
        break;
    case 6: // instant build: brick wall
        R(-9.0f, -6.5f, 9.0f, 6.5f, 1.4f, 1.9f);
        L(-9.0f, 0.0f, 9.0f, 0.0f, 1.7f);
        L(0.0f, -6.5f, 0.0f, 0.0f, 1.7f);
        L(-4.5f, 0.0f, -4.5f, 6.5f, 1.7f); L(4.5f, 0.0f, 4.5f, 6.5f, 1.7f);
        break;
    case 7: // prefire: crosshair
        dl->AddCircle(ImVec2(c.x, c.y), 5.8f * s, col, 20, th);
        L(0, -10.5f, 0, -7.2f); L(0, 7.2f, 0, 10.5f); L(-10.5f, 0, -7.2f, 0); L(7.2f, 0, 10.5f, 0);
        dl->AddCircleFilled(ImVec2(c.x, c.y), 1.9f * s, col, 12);
        break;
    case 8: // wall retake: door frame with arrow
        L(-7.0f, -9.0f, -2.5f, -9.0f); L(-2.5f, -9.0f, -2.5f, 9.0f); L(-2.5f, 9.0f, -7.0f, 9.0f);
        L(-9.0f, 0.0f, 1.0f, 0.0f); L(-2.0f, -3.2f, 1.2f, 0.0f); L(1.2f, 0.0f, -2.0f, 3.2f);
        L(4.0f, -7.0f, 4.0f, -2.5f, 1.9f); L(4.0f, -7.0f, 8.0f, -7.0f, 1.9f);
        L(4.0f, 2.5f, 4.0f, 7.0f, 1.9f); L(4.0f, 7.0f, 8.0f, 7.0f, 1.9f);
        L(7.5f, -1.5f, 9.5f, -1.5f, 1.9f); L(7.5f, 1.5f, 9.5f, 1.5f, 1.9f);
        break;
    case 9: // click sprint: double chevron
        L(-9.0f, -6.0f, -1.0f, 0.0f, 2.0f); L(-1.0f, 0.0f, -9.0f, 6.0f, 2.0f);
        L(0.5f, -6.0f, 8.5f, 0.0f, 2.0f); L(8.5f, 0.0f, 0.5f, 6.0f, 2.0f);
        break;
    case 10: // mantle: up arrow from a step
        L(0.0f, 6.5f, 0.0f, -8.0f); L(-4.0f, -4.0f, 0.0f, -8.2f); L(0.0f, -8.2f, 4.0f, -4.0f);
        L(-7.0f, 6.5f, 0.0f, 6.5f); L(0.0f, 8.5f, -9.0f, 8.5f, 1.6f); L(0.0f, 6.5f, 0.0f, 8.5f, 1.6f);
        L(0.0f, 8.5f, 8.0f, 8.5f, 1.6f); L(8.0f, 8.5f, 8.0f, 1.5f, 1.6f);
        break;
    case 11: // crouch peek: helmet
        dl->PathArcTo(ImVec2(c.x, c.y + 3.0f * s), 8.0f * s, 3.14159f, 6.28318f, 16);
        dl->PathStroke(col, 0, th);
        L(-9.5f, 3.0f, 9.5f, 3.0f, 1.7f); L(-4.5f, 6.5f, 4.5f, 6.5f, 1.7f);
        dl->AddCircleFilled(ImVec2(c.x, c.y - 1.5f * s), 1.7f * s, col, 12);
        break;
    case 12: // anti-aim: up and down arrows
        L(-3.5f, 7.0f, -3.5f, -6.5f, 1.8f); L(-7.0f, -3.0f, -3.5f, -6.8f, 1.8f); L(-3.5f, -6.8f, 0.0f, -3.0f, 1.8f);
        L(3.5f, -7.0f, 3.5f, 6.5f, 1.8f); L(0.0f, 3.0f, 3.5f, 6.8f, 1.8f); L(3.5f, 6.8f, 7.0f, 3.0f, 1.8f);
        break;
    case 13: // weapon pullout: pickaxe
        L(-7.5f, 8.5f, 2.0f, -4.0f, 1.9f);
        L(-3.5f, -7.5f, -1.0f, -6.2f, 1.8f); L(-1.0f, -6.2f, 2.5f, -5.6f, 1.8f); L(2.5f, -5.6f, 5.5f, -4.2f, 1.8f);
        L(5.5f, -4.2f, 8.5f, -2.2f, 1.8f); L(1.5f, -9.0f, 3.8f, -7.8f, 1.8f);
        break;
    case 14: { // quick fire: lightning bolt
        ImVec2 pts[7] = { ImVec2(c.x + 2.2f * s, c.y - 9.0f * s), ImVec2(c.x - 6.0f * s, c.y + 1.2f * s), ImVec2(c.x - 1.2f * s, c.y + 1.2f * s),
                          ImVec2(c.x - 5.0f * s, c.y + 9.0f * s), ImVec2(c.x + 7.0f * s, c.y - 2.2f * s), ImVec2(c.x + 1.4f * s, c.y - 2.2f * s),
                          ImVec2(c.x + 4.0f * s, c.y - 9.0f * s) };
        dl->AddConvexPolyFilled(pts, 7, col);
        break;
    }
    case 15: // fast heal: plus
        F(-9.0f, -2.8f, 9.0f, 2.8f, 1.2f); F(-2.8f, -9.0f, 2.8f, 9.0f, 1.2f);
        break;
    case 16: // pickup: arrow into tray
        L(0.0f, -8.5f, 0.0f, 1.5f); L(-4.0f, -2.0f, 0.0f, 2.0f); L(0.0f, 2.0f, 4.0f, -2.0f);
        L(-8.0f, 1.0f, -8.0f, 7.5f, 1.9f); L(-8.0f, 7.5f, 8.0f, 7.5f, 1.9f); L(8.0f, 7.5f, 8.0f, 1.0f, 1.9f);
        break;
    case 18: // dynamic aim
        dl->AddCircle(ImVec2(c.x, c.y), 6.2f * s, col, 20, th);
        dl->AddCircleFilled(ImVec2(c.x, c.y), 1.9f * s, col, 12);
        break;
    default: // combo / list
        for (int i = 0; i < 3; ++i) {
            float yy = c.y + (i - 1) * 5.4f * s;
            dl->AddCircleFilled(ImVec2(c.x - 6.0f * s, yy), 1.7f * s, col, 12);
            dl->AddLine(ImVec2(c.x - 1.5f * s, yy), ImVec2(c.x + (7.5f - i * 2.0f) * s, yy), col, 1.9f * s);
        }
        break;
    }
}

// ---------------------------------------------------------------- widgets
bool w_toggle(int id, ImVec2 pos, bool* v, float sc) {
    static std::unordered_map<int, float> anim;
    float w = 44.f * gU * sc, h = 24.f * gU * sc;
    bool clicked = hit(id, pos, ImVec2(w, h));
    bool hov = ImGui::IsItemHovered();
    if (clicked) *v = !*v;
    float& a = anim[id];
    float target = *v ? 1.f : 0.f;
    a += (target - a) * std::min(1.f, (U ? U->dt : 0.016f) * 18.f);
    ImDrawList* dl = U->dl;
    blob_toggle(dl, pos.x, pos.y, w, h, a, hov);
    return clicked;
}

bool w_slider(int id, ImVec2 pos, float w, float* v, float mn, float mx, float step, const std::string& unit, bool whole) {
    float h = 30 * gU;
    if (w < 40 * gU) w = 40 * gU;
    bool clicked = hit(id, pos, ImVec2(w, h));
    (void)clicked;
    ImDrawList* dl = U->dl;
    bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    if (act) {
        float trackW = w - 78 * gU;
        float t = (U->mouse.x - pos.x - 10 * gU) / (trackW - 20 * gU);
        t = std::max(0.f, std::min(1.f, t));
        float nv = mn + t * (mx - mn);
        if (step > 0) nv = mn + std::round((nv - mn) / step) * step;
        nv = std::max(mn, std::min(mx, nv));
        *v = nv;
    }
    bool released = ImGui::IsItemDeactivated();
    float t = (mx > mn) ? (*v - mn) / (mx - mn) : 0.f;
    t = std::max(0.f, std::min(1.f, t));
    blob_key(dl, pos.x, pos.y, w, h, A(T.white, hov || act ? 20 : 12), 0.9f, false, 9.0f * gU);
    float trackW = w - 78 * gU;
    float fx = pos.x + 10 * gU + (trackW - 20 * gU) * t;
    ui_blobs_style(dl, 0, 1, IM_COL32(52, 55, 62, 255), 2.0f, 0.05f, 0.95f);
    UiBlobDef tr; tr.at = ImVec2(pos.x + 10 * gU + (trackW - 20 * gU) * 0.5f, pos.y + h - 7 * gU); tr.size = ImVec2((trackW - 20 * gU) * 0.5f, 2.2f * gU); tr.round = 2.2f * gU; tr.tone = IM_COL32(52, 55, 62, 255); tr.fill = 0.7f; ui_blob(tr);
    float fw = std::max(4.4f * gU, (trackW - 20 * gU) * t);
    UiBlobDef fl; fl.at = ImVec2(pos.x + 10 * gU + fw * 0.5f, pos.y + h - 7 * gU); fl.size = ImVec2(fw * 0.5f, 2.2f * gU); fl.round = 2.2f * gU; fl.tone = T.accent; fl.fill = 1.0f; ui_blob(fl);
    ui_blobs_flush(dl);
    dl->AddCircleFilled(ImVec2(fx, pos.y + h - 7 * gU), 4.4f * gU, T.accent, 18);
    std::string vs = (whole || step >= 1.0f) ? Sf("%.0f%s", *v, unit.c_str()) : Sf("%.1f%s", *v, unit.c_str());
    float tw = txt_w(FnMedium(), 12.5f * gU, vs);
    txt(dl, FnMedium(), 12.5f * gU, ImVec2(pos.x + w - 10 * gU - tw, pos.y + h * 0.5f - 8.5f * gU), T.text, vs);
    return released;
}

bool w_colour(int id, ImVec2 pos, float w, float* v) {
    ImDrawList* dl = U->dl;
    unsigned orig = (unsigned)(std::max(0.0f, std::min(16777215.0f, *v)) + 0.5f);
    int out[3] = { (int)((orig >> 16) & 255), (int)((orig >> 8) & 255), (int)(orig & 255) };
    float h = 30 * gU;
    float sw = 44 * gU;
    ImVec2 sa(pos.x, pos.y + (h - 24 * gU) * 0.5f);
    rrect(dl, sa, ImVec2(sa.x + sw - 6 * gU, sa.y + 24 * gU), 7 * gU, IM_COL32(out[0], out[1], out[2], 255), A(T.white, 80), 1.2f * gU);
    const char* letters[3] = { "R", "G", "B" };
    float x0 = sa.x + sw;
    float fullW = pos.x + w - x0;
    float letterW = 14 * gU, valW = 30 * gU;
    float trackW = std::max(30.0f * gU, fullW - letterW - valW - 8 * gU);
    bool changed = false, anyRel = false;
    for (int c = 0; c < 3; ++c) {
        float yy = pos.y + 3 * gU + c * 9.0f * gU;
        float ty = yy + 2.5f * gU;
        ImVec2 ha(x0 + letterW, yy - 2 * gU);
        hit(id * 4 + c + 1, ha, ImVec2(trackW + 4 * gU, 9 * gU));
        bool act = ImGui::IsItemActive();
        anyRel = anyRel || ImGui::IsItemDeactivated();
        if (act) {
            float t = (U->mouse.x - ha.x) / std::max(1.0f, trackW);
            t = std::max(0.f, std::min(1.f, t));
            out[c] = (int)std::lround(t * 255.0f);
            changed = true;
        }
        float t = out[c] / 255.0f;
        txt(dl, FnSmallMed(), 10 * gU, ImVec2(x0, yy - 4.5f * gU), T.faint, letters[c]);
        dl->AddLine(ImVec2(ha.x, ty), ImVec2(ha.x + trackW, ty), A(T.white, 28), 2.0f * gU);
        float fx = ha.x + trackW * t;
        dl->AddLine(ImVec2(ha.x, ty), ImVec2(fx, ty), T.accent, 2.0f * gU);
        dl->AddCircleFilled(ImVec2(fx, ty), 2.8f * gU, T.accent, 14);
        char buf[8]; snprintf(buf, sizeof(buf), "%d", out[c]);
        txt(dl, FnSmall(), 10 * gU, ImVec2(x0 + fullW - valW + 4 * gU, yy - 4.5f * gU), T.dim, buf);
    }
    unsigned now = (unsigned)((out[0] << 16) | (out[1] << 8) | out[2]);
    if (changed) *v = (float)now;
    return anyRel && now != orig;
}

bool w_button(int id, ImVec2 pos, float w, float h, const std::string& label, int kind) {
    bool clicked = hit(id, pos, ImVec2(w, h));
    ImDrawList* dl = U->dl;
    bool hov = ImGui::IsItemHovered();
    float r = 10 * gU;
    ImU32 fill = 0, border = 0, tc = T.text;
    switch (kind) {
    case 0: fill = hov ? A(T.white, 16) : 0; tc = hov ? T.text : T.dim; break;
    case 2: fill = hov ? Mix(T.accent, T.white, 0.14f) : T.accent; tc = IM_COL32(24, 17, 12, 255); break;
    case 3: fill = A(T.second, hov ? 52 : 34); border = A(T.second, 120); tc = Mix(T.second, T.white, 0.4f); break;
    default: fill = A(T.white, hov ? 26 : 15); border = T.cardLine; break;
    }
    if (kind == 2) {
        ui_blobs_style(dl, 0, 0, T.accent, 4.0f, 0.30f, hov ? 1.0f : 0.96f);
        UiBlobDef b; b.at = ImVec2(pos.x + w * 0.5f, pos.y + h * 0.5f); b.size = ImVec2(w * 0.5f, h * 0.5f); b.round = r; b.tone = T.accent; b.fill = 0.95f; ui_blob(b);
        ui_blobs_flush(dl);
    } else if (fill) {
        blob_key(dl, pos.x, pos.y, w, h, fill, 0.9f, kind == 3, r);
        if (border) rrect(dl, pos, pos + ImVec2(w, h), r, 0, border);
    } else if (border) rrect(dl, pos, pos + ImVec2(w, h), r, 0, border);
    ImVec2 ts = txt_size(FnMedium(), 13.5f * gU, label, 0);
    txt(dl, FnMedium(), 13.5f * gU, ImVec2(pos.x + (w - ts.x) * 0.5f, pos.y + (h - ts.y) * 0.5f - 0.5f * gU), tc, label);
    return clicked;
}

bool w_keycap(int id, ImVec2 pos, float w, float h, int bindIdx) {
    App& app = *U->app;
    bool capturing = app.capturing == bindIdx;
    bool clicked = hit(id, pos, ImVec2(w, h));
    if (clicked) app_begin_capture(app, bindIdx);
    ImDrawList* dl = U->dl;
    bool hov = ImGui::IsItemHovered();
    int code = bindIdx == B_COUNT ? app.menuKey : ((bindIdx >= 0 && bindIdx < B_COUNT) ? app.binds[bindIdx] : 0);
    std::string s = capturing ? "Press a key" : (code ? key_name(code) : "Not set");
    ImU32 border = capturing ? T.accent : (hov ? Mix(T.cardLine, T.accent, 0.4f) : T.cardLine);
    blob_key(dl, pos.x, pos.y, w, h, capturing ? Mix(T.accent, IM_COL32(30, 30, 34, 255), 0.55f) : (code ? IM_COL32(64, 67, 76, 255) : IM_COL32(44, 46, 53, 255)), capturing ? 0.95f : (hov ? 0.95f : 0.78f), capturing, 8.0f * gU);
    if (border) rrect(dl, pos, pos + ImVec2(w, h), 8.0f * gU, 0, border, capturing ? 1.6f : 0.8f);
    ImVec2 ts = txt_size(FnMedium(), 12.5f * gU, s, 0);
    ImU32 tc = capturing ? T.accent : (code ? T.text : T.faint);
    txt(dl, FnMedium(), 12.5f * gU, ImVec2(pos.x + (w - ts.x) * 0.5f, pos.y + (h - ts.y) * 0.5f - 0.5f * gU), tc, s);
    return clicked;
}

bool w_dropdown(int id, ImVec2 pos, float w, float h, const std::vector<std::string>& opts, int* value) {
    App& app = *U->app;
    bool clicked = hit(id, pos, ImVec2(w, h));
    ImDrawList* dl = U->dl;
    bool hov = ImGui::IsItemHovered();
    bool open = app.openDropdown == id;
    blob_key(dl, pos.x, pos.y, w, h, A(T.white, hov || open ? 34 : 22), 0.85f, false, 9.0f * gU);
    rrect(dl, pos, pos + ImVec2(w, h), 9 * gU, 0, open ? T.accent : A(T.white, hov ? 46 : 28), 0.9f);
    int cur = *value;
    if (cur < 0 || cur >= (int)opts.size()) cur = 0;
    if (open && !U->popupSet) {
        U->popupSet = true; U->popupId = id;
        U->popupPos = ImVec2(pos.x, pos.y + h + 4 * gU); U->popupW = w;
        U->popupItems = opts; U->popupDest = value; U->popupCur = cur;
    }
    std::string s = opts.empty() ? std::string() : opts[cur];
    float maxW = w - 40 * gU;
    if (txt_w(FnRegular(), 13.5f * gU, s) > maxW) {
        while (s.size() > 3 && txt_w(FnRegular(), 13.5f * gU, s + "...") > maxW) s.pop_back();
        s += "...";
    }
    txt(dl, FnRegular(), 13.5f * gU, ImVec2(pos.x + 12 * gU, pos.y + (h - 18 * gU) * 0.5f - 1 * gU), T.text, s);
    ImVec2 cc(pos.x + w - 16 * gU, pos.y + h * 0.5f);
    dl->AddLine(ImVec2(cc.x - 4 * gU, cc.y - 2 * gU), ImVec2(cc.x, cc.y + 2.5f * gU), T.dim, 1.6f);
    dl->AddLine(ImVec2(cc.x, cc.y + 2.5f * gU), ImVec2(cc.x + 4 * gU, cc.y - 2 * gU), T.dim, 1.6f);
    if (clicked) {
        if (open) app.openDropdown = -1;
        else {
            app.openDropdown = id;
            U->popupSet = true; U->popupId = id;
            U->popupPos = ImVec2(pos.x, pos.y + h + 4 * gU); U->popupW = w;
            U->popupItems = opts; U->popupDest = value; U->popupCur = cur;
        }
    }
    return clicked;
}

void draw_dropdown_popup(UiFrame& f) {
    if (!f.popupSet || f.popupId < 0) return;
    App& app = *f.app;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { app.openDropdown = -1; f.popupSet = false; return; }
    ImDrawList* dl = f.dl;
    int n = (int)f.popupItems.size();
    if (n <= 0) { app.openDropdown = -1; f.popupSet = false; return; }
    float ih = 32 * gU, pad = 6 * gU;
    ImVec2 a = f.popupPos;
    ImVec2 b(a.x + f.popupW, a.y + pad * 2 + n * ih);
    dl->AddRectFilled(ImVec2(a.x - 1, a.y + 2 * gU), ImVec2(b.x + 1, b.y + 5 * gU), IM_COL32(0, 0, 0, 120), 12 * gU);
    glass(dl, a.x, a.y, b.x, b.y, 12 * gU, 10.0f, 0.985f, 0.0f, 0.45f, 0.5f, 0);
    rrect(dl, a, b, 11 * gU, IM_COL32(29, 30, 36, 120), T.cardLine);
    bool hitItem = false;
    for (int i = 0; i < n; ++i) {
        ImVec2 ia(a.x + pad, a.y + pad + i * ih);
        ImVec2 is(f.popupW - pad * 2, ih - 2 * gU);
        bool hov = inside(f.mouse, ia, is);
        if (hov) rrect(dl, ia, ia + is, 7 * gU, A(T.white, 16));
        ImU32 c = (i == f.popupCur) ? T.accent : T.text;
        txt(dl, (i == f.popupCur) ? FnMedium() : FnRegular(), 13.5f * gU, ImVec2(ia.x + 11 * gU, ia.y + (is.y - 18 * gU) * 0.5f - 1 * gU), c, f.popupItems[i]);
        if (hov && ImGui::IsMouseClicked(0)) {
            if (f.popupDest) *f.popupDest = i;
            app.openDropdown = -1;
            f.popupSet = false;
            hitItem = true;
            app_save_profile(app);
        }
    }
    if (!hitItem && app.openDropdown >= 0 && inside(f.mouse, ImVec2(0, 0), f.size) && ImGui::IsMouseClicked(0) && !inside(f.mouse, a, ImVec2(b.x - a.x, b.y - a.y))) {
        app.openDropdown = -1;
        f.popupSet = false;
    }
    if (app.openDropdown < 0) f.popupSet = false;
}

bool w_swatch(int id, ImVec2 pos, ImU32 col, bool selected) {
    bool clicked = hit(id, pos, ImVec2(32 * gU, 32 * gU));
    ImDrawList* dl = U->dl;
    bool hov = ImGui::IsItemHovered();
    ImVec2 c(pos.x + 16 * gU, pos.y + 16 * gU);
    if (selected) dl->AddCircle(c, 14.5f * gU, T.text, 28, 1.8f);
    dl->AddCircleFilled(c, 10 * gU, col, 28);
    if (hov && !selected) dl->AddCircle(c, 13 * gU, A(T.white, 130), 28, 1.2f);
    return clicked;
}

static void push_input_style() {
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(11 * gU, 6 * gU));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10 * gU);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImGui::ColorConvertU32ToFloat4(A(T.white, 12)));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImGui::ColorConvertU32ToFloat4(A(T.white, 18)));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImGui::ColorConvertU32ToFloat4(A(T.white, 22)));
    ImGui::PushStyleColor(ImGuiCol_Border, ImGui::ColorConvertU32ToFloat4(T.cardLine));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(T.text));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, ImGui::ColorConvertU32ToFloat4(T.faint));
    ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, ImGui::ColorConvertU32ToFloat4(A(T.accent, 80)));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImGui::ColorConvertU32ToFloat4(A(T.white, 18)));
}
static void pop_input_style() {
    ImGui::PopStyleColor(8);
    ImGui::PopStyleVar(3);
}

void w_input(App& app, const char* idstr, ImVec2 pos, float w, const char* hint, std::string* value, bool* enter) {
    (void)app;
    push_input_style();
    ImGui::SetCursorScreenPos(pos);
    ImGui::SetNextItemWidth(w);
    bool changed = ImGui::InputTextWithHint(idstr, hint, value, ImGuiInputTextFlags_EnterReturnsTrue);
    if (enter) *enter = changed;
    pop_input_style();
}

void w_input_buf(const char* idstr, ImVec2 pos, float w, char* buf, size_t cap, const char* hint, bool* enter) {
    push_input_style();
    ImGui::SetCursorScreenPos(pos);
    ImGui::SetNextItemWidth(w);
    bool changed = ImGui::InputTextWithHint(idstr, hint, buf, cap, ImGuiInputTextFlags_EnterReturnsTrue);
    if (enter) *enter = changed;
    pop_input_style();
}

// ---------------------------------------------------------------- rows
RowGeom row_layout(ImDrawList* dl, ImVec2 o, float width, float y, const std::string& label, const std::string& desc, float ctrlW, float ctrlH) {
    (void)dl;
    float pad = 18 * gU;
    float leftW = width - pad * 2 - ctrlW - 22 * gU;
    if (leftW < 90 * gU) leftW = 90 * gU;
    ImVec2 ds = desc.empty() ? ImVec2(0, 0) : txt_size(FnSmall(), 12.5f * gU, desc, leftW);
    float rowH = 6 * gU + 21 * gU + (desc.empty() ? 0 : ds.y + 2 * gU) + 11 * gU;
    if (rowH < 50 * gU) rowH = 50 * gU;
    RowGeom g;
    g.rowH = rowH; g.ctrlW = ctrlW; g.ctrlH = ctrlH;
    g.labelPos = ImVec2(o.x + pad, y + 7 * gU);
    g.ctrlPos = ImVec2(o.x + width - pad - ctrlW, y + (rowH - ctrlH) * 0.5f);
    return g;
}

void row_text(ImDrawList* dl, const RowGeom& g, ImVec2 o, const std::string& label, const std::string& desc, float y) {
    (void)o; (void)y;
    txt(dl, FnMedium(), 14 * gU, g.labelPos, T.text, label);
    if (!desc.empty()) {
        float wrap = g.ctrlPos.x - g.labelPos.x - 20 * gU;
        if (wrap < 80 * gU) wrap = 80 * gU;
        txt_wrapped(dl, FnSmall(), 12.5f * gU, ImVec2(g.labelPos.x, g.labelPos.y + 21 * gU), T.dim, desc, wrap);
    }
}

void group_header(ImDrawList* dl, ImVec2 o, float width, float y, const std::string& title, const std::string& desc, float& outH) {
    float pad = 18 * gU;
    txt(dl, FnMedium(), 13 * gU, ImVec2(o.x + pad, y + 10 * gU), Mix(T.accent, T.text, 0.35f), title);
    float h = 30 * gU;
    if (!desc.empty()) {
        txt_wrapped(dl, FnSmall(), 12.5f * gU, ImVec2(o.x + pad, y + 27 * gU), T.faint, desc, width - pad * 2);
        h += 18 * gU;
    }
    outH = h;
}

float panel_card(ImDrawList* dl, ImVec2 o, float width, float y, float height, float clipTop, float clipBottom) {
    if (y + height >= clipTop - 4 * gU && y <= clipBottom + 4 * gU) {
        blob_panel(dl, o.x, y, o.x + width, y + height, 12 * gU, IM_COL32(24, 25, 30, 255), 0.88f, 0.08f, 1);
        rrect(dl, ImVec2(o.x, y), ImVec2(o.x + width, y + height), 12 * gU, 0, IM_COL32(40, 43, 51, 255), 1.0f);
    }
    return y + height + 12 * gU;
}

float ctrl_width(SKind kind, float& ctrlH) {
    ctrlH = 30 * gU;
    switch (kind) {
    case SKind::Slider: return 250 * gU;
    case SKind::Drop: return 200 * gU;
    case SKind::Key: return 136 * gU;
    case SKind::Toggle: ctrlH = 24 * gU; return 44 * gU;
    case SKind::Button: return 152 * gU;
    case SKind::Colour: return 250 * gU;
    }
    return 44 * gU;
}

bool is_macro_key(int b) {
    if (b == B_Toggle) return true;
    if (b >= B_PrefireKey && b <= B_ComboKey) return true;
    if (b >= B_AimKey && b <= B_LookKey) return true;
    if (b >= B_SingleKey && b <= B_QuickResetKey) return true;
    return false;
}

void ui_finish_capture(App& app, int code) {
    int bi = app.capturing;
    app.capturing = -1;
    app.captureCode = -2;
    if (code == KEY_F12) return;
    if (code == KEY_PAUSE) { app.setToast("Pause cannot be used here. Press a different key."); return; }
    if (bi == B_COUNT) {
        if (!key_valid(code, true) || code == 0) { app.setToast("This key cannot open the menu."); return; }
        app.menuKey = code;
        app.setToast(Sf("Open menu is now %s.", key_name(code).c_str()));
        app_save_profile(app);
        return;
    }
    if (bi < 0 || bi >= B_COUNT) return;
    if (bi == B_Toggle && code == 0) { app.setToast("Start / stop needs a key."); return; }
    if (!key_valid(code, false)) { app.setToast("This key cannot be used here. Press a different key."); return; }
    if (code != 0) {
        for (int i = 0; i < B_COUNT; ++i) {
            if (i == bi || app.binds[i] != code) continue;
            if (is_macro_key(bi) || is_macro_key(i)) {
                app.setToast(Sf("%s is already used by %s.", key_name(code).c_str(), bind_row_label(i)));
                return;
            }
        }
    }
    app.binds[bi] = code;
    app_save_profile(app);
}

void draw_capture_overlay(App& app, ImDrawList* dl, float W, float H) {
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(8, 9, 11, 175));
    float bw = 430 * gU, bh = 172 * gU;
    ImVec2 a((W - bw) * 0.5f, (H - bh) * 0.5f);
    rrect(dl, a, a + ImVec2(bw, bh), 18 * gU, IM_COL32(27, 28, 34, 253), T.cardLine);
    std::string label = app.capturing == B_COUNT ? std::string("Open menu") : (app.capturing >= 0 && app.capturing < B_COUNT ? std::string(bind_row_label(app.capturing)) : std::string());
    const char* big = "Press a key";
    ImVec2 ts = txt_size(FnBig(), 26 * gU, big, 0);
    txt(dl, FnBig(), 26 * gU, ImVec2(a.x + (bw - ts.x) * 0.5f, a.y + 36 * gU), T.text, big);
    if (!label.empty()) {
        ImVec2 ts2 = txt_size(FnRegular(), 13.5f * gU, label, 0);
        txt(dl, FnRegular(), 13.5f * gU, ImVec2(a.x + (bw - ts2.x) * 0.5f, a.y + 86 * gU), T.dim, label);
    }
    const char* hint = "F12 cancels";
    ImVec2 ts3 = txt_size(FnSmall(), 12.5f * gU, hint, 0);
    txt(dl, FnSmall(), 12.5f * gU, ImVec2(a.x + (bw - ts3.x) * 0.5f, a.y + 122 * gU), T.faint, hint);
}
