// UI core rebuilt to the original Infinity.exe frame: full-screen transparent overlay with the
// 816x557 glass card at (104,105) on 1024x768, top bar with Infinity menu + 6 tabs + search/grid,
// original feature cards, Aim and Keys pages, detail view, search, grid overview and popup hookup.
#include "ui_internal.h"
#include "ui_render.h"
#include "imgui_stdlib.h"
#include <cstdio>
#include <cstdarg>
#include <cmath>
#include <cctype>
#include <algorithm>

float ctrl_width(SKind kind, float& ctrlH);

static const char* kPageTitle[PG_COUNT] = {
    "Editing", "Building", "Movement", "Utility", "Aim", "Keys",
    "Settings", "Colours", "Profiles", "Visuals over the game", "Tutorial"
};
static const char* kPageSub[PG_COUNT] = {
    "Edits that finish in one sweep.",
    "Pieces that place themselves.",
    "Sprint, jump and crouch.",
    "Weapons, heals, pickups and your own combos.",
    "Dynamic sensitivity and calibration.",
    "Your game keys, macro keys and the menu key.",
    "How Infinity behaves.",
    "Accent, background and interface.",
    "Save, share and switch setups.",
    "What shows while the menu is closed.",
    ""
};

// ---------------------------------------------------------------- fonts (original pixel sizes)
static ImFont* fTiny() { return FnTiny(); }
static ImFont* fSmall() { return FnSmall(); }
static ImFont* fSmallM() { return FnSmallMed(); }
static ImFont* fBody() { return FnBody(); }
static ImFont* fReg() { return FnRegular(); }
static ImFont* fMed() { return FnMedium(); }
static ImFont* fCard() { return FnSerif(); }
static ImFont* fPage() { return FnTitle(); }
static ImFont* fHero() { return FnHero(); }
static ImFont* fHuge() { return FnBig(); }

static ImU32 CText() { return IM_COL32(236, 237, 239, 255); }
static ImU32 CDim() { return IM_COL32(154, 157, 165, 255); }
static ImU32 CFaint() { return IM_COL32(92, 95, 103, 255); }
static ImU32 CLine() { return IM_COL32(34, 35, 39, 255); }

// Original switch: 32x18 pill; on = accent with a dark hole at the right, off = dark pill with a grey knob at the left.
static void draw_toggle_orig(ImDrawList* dl, float x, float y, float t, float s = 1.0f) {
    const float w = 32 * s, h = 18 * s;
    if (t <= 0.001f) {
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), IM_COL32(29, 31, 36, 255), 9 * s);
        dl->AddCircleFilled(ImVec2(x + 9.5f * s, y + h * 0.5f), 6.0f * s, IM_COL32(34, 36, 41, 255), 24);
    } else if (t >= 0.999f) {
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), T.accent, 9 * s);
        dl->AddCircleFilled(ImVec2(x + w - 9.5f * s, y + h * 0.5f), 6.0f * s, IM_COL32(14, 15, 17, 255), 24);
    } else {
        ImU32 pill = Mix(IM_COL32(29, 31, 36, 255), T.accent, t);
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), pill, 9 * s);
        float kx = x + (9.5f + 13.0f * t) * s;
        ImU32 kc = Mix(IM_COL32(34, 36, 41, 255), IM_COL32(14, 15, 17, 255), t);
        dl->AddCircleFilled(ImVec2(kx, y + h * 0.5f), 6.0f * s, kc, 24);
    }
}

// ---------------------------------------------------------------- feature metadata
static bool contains_ci(const std::string& hay, const std::string& needle) {
    if (needle.empty()) return true;
    std::string h = hay, n = needle;
    for (auto& c : h) c = (char)tolower((unsigned char)c);
    for (auto& c : n) c = (char)tolower((unsigned char)c);
    return h.find(n) != std::string::npos;
}

static std::string feature_right_label(App& app, const FeatureDef& f) {
    if (f.trigger >= 0 && !f.noTrigger) {
        int code = app.binds[f.trigger];
        return code ? key_name(code) : std::string("None");
    }
    if (f.id == "drag") { int code = app.binds[B_Edit]; return code ? key_name(code) : std::string("None"); }
    if (f.id == "instabuild") return "Piece keys";
    if (f.id == "assist") return "During drag edit";
    if (f.id == "clicksprint" || f.id == "crouchpeek") return "Left click";
    if (f.id == "antiaim") return "L Ctrl";
    if (f.id == "pullout") return "After edit";
    if (f.id == "learning") return "After a click";
    return "None";
}

static int feature_icon(const std::string& id) {
    if (id == "drag") return 0;
    if (id == "single") return 1;
    if (id == "double") return 2;
    if (id == "simple") return 3;
    if (id == "quickreset") return 4;
    if (id == "assist") return 5;
    if (id == "instabuild") return 6;
    if (id == "prefire") return 7;
    if (id == "retake") return 8;
    if (id == "clicksprint") return 9;
    if (id == "mantle") return 10;
    if (id == "crouchpeek") return 11;
    if (id == "antiaim") return 12;
    if (id == "pullout") return 13;
    if (id == "quickfire") return 14;
    if (id == "fastheal") return 15;
    if (id == "pickup") return 16;
    if (id == "combo") return 17;
    if (id == "dynamic" || id == "learning") return 18;
    return 17;
}

static int feature_trig_bind(int fi, const FeatureDef& f) {
    (void)fi;
    if (f.trigger >= 0 && !f.noTrigger) return f.trigger;
    if (f.id == "drag") return B_Edit;
    return -1;
}

static bool feature_is_aim_secondary(const std::string& id) { return id == "learning"; }

static int g_hover_feat = -1;
static ImVec2 g_hover_pos{ 0, 0 };

// ---------------------------------------------------------------- tooltip
static void draw_feature_tooltip(App& app, ImDrawList* dl, float W, float H) {
    if (app.openDropdown >= 0 || app.menuPopupOpen) { g_hover_feat = -1; return; }
    if (U->mouse.x < -1e5f) { g_hover_feat = -1; return; }
    int fi = g_hover_feat;
    g_hover_feat = -1;
    if (fi < 0 || fi >= (int)app.feats.size() || app.feats[fi].longDesc.empty()) return;
    float wrap = 230 * gU;
    ImVec2 ts = txt_size(fReg(), 14.5f * gU, app.feats[fi].longDesc, wrap);
    float w = ts.x + 22 * gU, h = ts.y + 18 * gU;
    float x = U->mouse.x + 6 * gU, y = U->mouse.y + 22 * gU;
    if (x + w > W - 6 * gU) x = W - 6 * gU - w;
    if (y + h > H - 6 * gU) y = U->mouse.y - h - 12 * gU;
    if (x < 6 * gU) x = 6 * gU;
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), IM_COL32(28, 30, 35, 255), 10 * gU);
    dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), IM_COL32(41, 43, 48, 255), 10 * gU, 0, 1.0f);
    txt_wrapped(dl, fReg(), 14.5f * gU, ImVec2(x + 11 * gU, y + 9 * gU), IM_COL32(216, 218, 222, 255), app.feats[fi].longDesc, wrap);
}

// ---------------------------------------------------------------- feature row (original card)
static float feature_row(App& app, ImDrawList* dl, float x0, float y, float w, int fi, float clipTop, float clipBottom, bool drawOnly = false) {
    FeatureDef& f = app.feats[fi];
    float h = 60 * gU;
    if (y + h < clipTop - 4 * gU || y > clipBottom + 4 * gU) return y + h + 8 * gU;
    float x1 = x0 + w;
    // Original card row: enabled rows are slightly lighter with a brighter border; disabled rows are darker.
    ImU32 fill = f.on ? IM_COL32(26, 27, 31, 255) : IM_COL32(21, 22, 26, 255);
    ImU32 border = f.on ? IM_COL32(47, 48, 51, 255) : IM_COL32(34, 35, 39, 255);
    dl->AddRectFilled(ImVec2(x0, y), ImVec2(x1, y + h), fill, 10 * gU);
    dl->AddRect(ImVec2(x0, y), ImVec2(x1, y + h), border, 10 * gU, 0, 1.0f);
    // icon
    ui_icon(dl, feature_icon(f.id), ImVec2(x0 + 22.5f * gU, y + h * 0.5f + 1.5f * gU), f.on ? T.accent : IM_COL32(92, 95, 103, 255));
    // title + short description
    txt(dl, fCard(), 17.0f * gU, ImVec2(x0 + 54 * gU, y + 13.0f * gU), f.on ? CText() : CDim(), f.title);
    txt(dl, fSmall(), 14.0f * gU, ImVec2(x0 + 54 * gU, y + 32.5f * gU), f.on ? IM_COL32(137, 140, 148, 255) : IM_COL32(124, 127, 135, 255), f.shortDesc);
    // right keybind label
    std::string rl = feature_right_label(app, f);
    float tw = txt_w(fReg(), 15.5f * gU, rl);
    txt(dl, fReg(), 15.5f * gU, ImVec2(x1 - 69 * gU - tw, y + h * 0.5f - 8.8f * gU), CDim(), rl);
    // switch: 32x18 at x1-50
    ImVec2 tp(x1 - 50 * gU, y + (h - 18 * gU) * 0.5f);
    static std::unordered_map<int, float> anim;
    bool clicked = false, thov = false;
    if (!drawOnly) {
        clicked = hit(300000 + fi, tp, ImVec2(32 * gU, 18 * gU));
        thov = ImGui::IsItemHovered();
    }
    (void)thov;
    float& a = anim[300000 + fi];
    float target = f.on ? 1.0f : 0.0f;
    if (drawOnly) a = target;
    a += (target - a) * std::min(1.0f, (U ? U->dt : 0.016f) * 18.0f);
    draw_toggle_orig(dl, tp.x, tp.y, a);
    if (clicked) {
        f.on = !f.on;
        if (f.id == "dynamic") engine_refresh_aim(app.eng);
        app_save_profile(app);
        g_hover_feat = -1;
        return y + h + 8 * gU;
    }
    if (!drawOnly) {
        bool rowClick = hit(310000 + fi, ImVec2(x0, y), ImVec2(w - 54 * gU, h));
        if (ImGui::IsItemHovered()) {
            g_hover_feat = fi;
            if (ImGui::IsMouseClicked(0)) {
                app.detailFeat = fi;
                app.scroll[app.page] = 0;
                app.openDropdown = -1;
            }
        }
        if (rowClick) { app.detailFeat = fi; app.scroll[app.page] = 0; }
    }
    return y + h + 8 * gU;
}

// ---------------------------------------------------------------- list pages
static float page_features(App& app, ImDrawList* dl, float x0, float top, float w, float startY, int tab, float clipTop, float clipBottom) {
    float y = startY;
    for (int i = 0; i < (int)app.feats.size(); ++i) {
        if (app.feats[i].tab != tab) continue;
        if (tab == 4 && app.feats[i].id != "dynamic") continue;
        y = feature_row(app, dl, x0, y, w, i, clipTop, clipBottom);
    }
    return y;
}

// ---------------------------------------------------------------- detail view (feature settings)
// Original Drag edit detail layout (measured from the reference frame, absolute 1024x768 coordinates).
static float drag_detail_card(App& app, ImDrawList* dl, float x0, float y, float w, float visTop, float visBottom) {
    (void)visTop; (void)visBottom; (void)w;
    FeatureDef& f = app.feats[app.detailFeat];
    float cx = x0 - 30 * gU, cy = y - 110 * gU;
    auto AX = [&](float v) { return cx + (v - 104.0f) * gU; };
    auto AY = [&](float v) { return cy + (v - 105.0f) * gU; };
    const ImU32 colWhite = IM_COL32(236, 237, 239, 255);
    const ImU32 colDim = IM_COL32(154, 157, 165, 255);
    const ImU32 accent = IM_COL32(242, 169, 126, 255);
    auto R = [&](float ax, float ay, float bx, float by, float rad, ImU32 fill, ImU32 border = 0, float bw = 1.0f) {
        rrect(dl, ImVec2(AX(ax), AY(ay)), ImVec2(AX(bx), AY(by)), rad * gU, fill, border, bw);
    };

    // Hero card
    R(134, 220, 889, 519, 14, IM_COL32(21, 22, 26, 255), IM_COL32(29, 30, 35, 255), 1.0f);
    // 2x2 orange icon
    for (int i = 0; i < 4; ++i) {
        float ix = 154.0f + (i % 2) * 10.5f, iy = 238.0f + (i / 2) * 10.5f;
        R(ix, iy, ix + 8.5f, iy + 8.5f, 2.2f, accent);
    }
    txt(dl, FnMedium(), 16.0f * gU, ImVec2(AX(188), AY(229.5f)), colWhite, f.title);
    txt(dl, FnRegular(), 13.5f * gU, ImVec2(AX(188), AY(249)), IM_COL32(137, 140, 148, 255), f.shortDesc);
    {
        int total = (int)std::lround(f.val("delay")) + 160;
        std::string tv = Sf("%d ms", total);
        float tw = txt_w(fReg(), 14.5f * gU, tv);
        txt(dl, fReg(), 14.5f * gU, ImVec2(AX(786) - tw, AY(238.5f)), colDim, tv);
        float cw2 = txt_w(fReg(), 14.5f * gU, "C");
        txt(dl, fReg(), 14.5f * gU, ImVec2(AX(816) - cw2 * 0.5f, AY(238.5f)), colDim, "C");
        ui_switch_style(dl, AX(839), AY(239), f.on ? 1.0f : 0.0f, 1);
        if (hit(330100, ImVec2(AX(835), AY(235)), ImVec2(40 * gU, 26 * gU))) { f.on = !f.on; app_save_profile(app); }
    }

    // Timeline: grid, C row, O bar, playhead
    R(145, 279, 878, 328, 8, IM_COL32(17, 18, 21, 255));
    for (int i = 0; i < 8; ++i) {
        float gx = 239.5f + 89.75f * (float)i;
        dl->AddRectFilled(ImVec2(AX(gx), AY(284)), ImVec2(AX(gx + 1.0f), AY(323)), IM_COL32(26, 27, 30, 255));
    }
    R(240, 294, 868, 297.5f, 1.5f, IM_COL32(69, 72, 78, 255));
    R(289, 305.5f, 869, 316.5f, 3.5f, IM_COL32(247, 203, 178, 255));
    dl->AddRectFilled(ImVec2(AX(641.2f), AY(284)), ImVec2(AX(643.0f), AY(324)), IM_COL32(78, 79, 83, 255));
    txt(dl, fSmall(), 13.0f * gU, ImVec2(AX(157), AY(286)), colDim, "C");
    txt(dl, fSmall(), 13.0f * gU, ImVec2(AX(157), AY(301)), colDim, "O");

    // Tiles
    auto tile = [&](float tx, float ty, float tw, float th, const char* label) {
        R(tx, ty, tx + tw, ty + th, 8, IM_COL32(28, 29, 33, 255), IM_COL32(38, 39, 43, 255), 1.0f);
        txt(dl, fReg(), 13.0f * gU, ImVec2(AX(tx + 16), AY(ty + 7.5f)), IM_COL32(140, 143, 151, 255), label);
    };
    auto keybox = [&](float kx, float ky, float kw, int bindId, int hitId) {
        R(kx, ky, kx + kw, ky + 28, 6, IM_COL32(44, 45, 49, 255));
        std::string kn = key_name(app.binds[bindId]);
        float kwd = txt_w(fReg(), 14.0f * gU, kn);
        txt(dl, fReg(), 14.0f * gU, ImVec2(AX(kx + kw * 0.5f) - kwd * 0.5f, AY(ky + 5.2f)), colWhite, kn);
        if (hit(hitId, ImVec2(AX(kx), AY(ky)), ImVec2(kw * gU, 28 * gU))) app_begin_capture(app, bindId);
    };
    auto ticks = [&](float baseX, float cyT, int id, const char* key, float val, float maxv) {
        float pitch = 5.11f * gU;
        int thumb = (int)std::lround(std::min(1.0f, std::max(0.0f, val / maxv)) * 30.0f);
        for (int i = 0; i < 31; ++i) {
            if (i == thumb) continue;
            float x = AX(baseX) + (float)i * pitch;
            ImU32 c = IM_COL32(55, 56, 60, 255);
            if (i < thumb) {
                float t = thumb <= 1 ? 1.0f : (float)i / (float)thumb;
                c = Mix(IM_COL32(88, 68, 58, 255), IM_COL32(222, 156, 120, 255), t);
            }
            dl->AddRectFilled(ImVec2(x, AY(cyT - 5)), ImVec2(x + 2 * gU, AY(cyT + 5)), c, 1.0f * gU);
        }
        float hx = AX(baseX) + (float)thumb * pitch;
        dl->AddRectFilled(ImVec2(hx - 0.5f * gU, AY(cyT - 8.5f)), ImVec2(hx + 2.5f * gU, AY(cyT + 8.5f)), colWhite, 1.5f * gU);
        if (hit(id, ImVec2(AX(baseX - 6), AY(cyT - 11)), ImVec2(166 * gU, 22 * gU))) {
            int ni = (int)std::lround((U->mouse.x - AX(baseX)) / pitch);
            ni = std::max(0, std::min(30, ni));
            f.sv[key] = (float)ni;
            app_save_profile(app);
        }
    };
    auto numUnit = [&](float vx, float vy, int v, const char* unit) {
        std::string vs = Sf("%d", v);
        txt(dl, FnMedium(), 15.5f * gU, ImVec2(AX(vx), AY(vy)), colWhite, vs);
        float vw = txt_w(FnMedium(), 15.5f * gU, vs);
        txt(dl, fReg(), 13.0f * gU, ImVec2(AX(vx) + vw + 4 * gU, AY(vy + 2.5f)), colDim, unit);
    };

    // Row 1
    tile(146, 340, 176, 79, "Select tiles");
    keybox(157, 378, 33, B_Select, 331001);
    tile(331, 340, 176, 79, "Look key");
    keybox(342, 378, 47, B_LookKey, 331002);
    tile(516, 340, 176, 79, "Look key use");
    {
        static const char* lm[3] = { "Hold to look", "Press on/off", "Hold to select" };
        int mode = std::max(0, std::min(2, (int)std::lround(f.val("lookMode"))));
        txt(dl, FnMedium(), 15.5f * gU, ImVec2(AX(528), AY(371)), colWhite, lm[mode]);
        {
            ImVec2 c(AX(681.5f), AY(383.5f));
            dl->AddLine(ImVec2(c.x - 4.2f * gU, c.y - 2.0f * gU), ImVec2(c.x, c.y + 2.2f * gU), IM_COL32(150, 153, 160, 255), 1.7f * gU);
            dl->AddLine(ImVec2(c.x, c.y + 2.2f * gU), ImVec2(c.x + 4.2f * gU, c.y - 2.0f * gU), IM_COL32(150, 153, 160, 255), 1.7f * gU);
        }
        for (int i = 0; i < 3; ++i) {
            R(528.0f + 52.0f * i, 402, 577.0f + 52.0f * i, 406, 2, i == mode ? accent : IM_COL32(55, 56, 60, 255));
            if (hit(331010 + i, ImVec2(AX(526.0f + 52.0f * i), AY(396)), ImVec2(54 * gU, 16 * gU))) { f.sv["lookMode"] = (float)i; app_save_profile(app); }
        }
    }
    tile(701, 340, 176, 79, "Wait before click");
    numUnit(712, 369, (int)std::lround(f.val("delay")), "ms");
    ticks(712, 401, 331020, "delay", f.val("delay"), 50.0f);

    // Row 2
    tile(146, 429, 176, 78, "Shortest click");
    numUnit(157, 458, (int)std::lround(f.val("minHold")), "ms");
    ticks(157, 490, 331021, "minHold", f.val("minHold"), 50.0f);
    tile(331, 429, 176, 78, "Extra hold at end");
    numUnit(342, 458, (int)std::lround(f.val("release")), "ms");
    ticks(342, 490, 331022, "release", f.val("release"), 50.0f);
    tile(516, 429, 361, 78, "Extras");
    {
        struct Btn { const char* label; const char* key; };
        const Btn btns[4] = { { "Reset tiles first", "resetFirst" }, { "Equip pickaxe", "equipPickaxe" }, { "Shoot after", "shootAfter" }, { "Sprint after", "sprintAfter" } };
        for (int i = 0; i < 4; ++i) {
            float bx0 = (i % 2 == 0) ? 528.0f : 699.0f, by0 = (i < 2) ? 456.0f : 480.0f;
            bool on = f.val(btns[i].key) > 0.5f;
            R(bx0, by0, bx0 + 166, by0 + 20, 5, on ? IM_COL32(58, 44, 38, 255) : IM_COL32(40, 41, 45, 255), on ? accent : 0, 1.0f);
            float lw = txt_w(fReg(), 12.0f * gU, btns[i].label);
            txt(dl, fReg(), 12.0f * gU, ImVec2(AX(bx0 + 83) - lw * 0.5f, AY(by0 + 3.6f)), on ? accent : IM_COL32(140, 143, 150, 255), btns[i].label);
            if (hit(331030 + i, ImVec2(AX(bx0), AY(by0)), ImVec2(166 * gU, 20 * gU))) { f.sv[btns[i].key] = on ? 0.0f : 1.0f; app_save_profile(app); }
        }
    }
    return AY(520);
}

static float detail_card(App& app, ImDrawList* dl, float x0, float y, float w, float visTop, float visBottom) {
    FeatureDef& f = app.feats[app.detailFeat];
    if (f.id == "drag") return drag_detail_card(app, dl, x0, y, w, visTop, visBottom);
    float x1 = x0 + w;
    float y0 = y + 4 * gU;
    // title + long description
    txt(dl, fPage(), 22.0f * gU, ImVec2(x0, y0), CText(), f.title);
    ImVec2 ls = txt_size(fReg(), 13.0f * gU, f.longDesc, w - 130 * gU);
    txt_wrapped(dl, fReg(), 13.0f * gU, ImVec2(x0, y0 + 27 * gU), CDim(), f.longDesc, w - 130 * gU);
    float yy = y0 + 34 * gU + ls.y + 12 * gU;
    std::string last;
    for (int si = 0; si < (int)f.settings.size(); ++si) {
        const SettingDef& sd = f.settings[si];
        if (!sd.group.empty() && sd.group != last) {
            txt(dl, fMed(), 13.0f * gU, ImVec2(x0, yy + 6 * gU), Mix(T.accent, CText(), 0.3f), sd.group);
            yy += 26 * gU;
            if (!sd.groupDesc.empty()) {
                ImVec2 gs = txt_size(fSmall(), 12.5f * gU, sd.groupDesc, w - 20 * gU);
                txt_wrapped(dl, fSmall(), 12.5f * gU, ImVec2(x0, yy), CFaint(), sd.groupDesc, w - 20 * gU);
                yy += gs.y + 6 * gU;
            }
            last = sd.group;
        }
        float ch = 30 * gU, cw = 0;
        cw = (sd.kind == SKind::Toggle) ? 44 * gU : (sd.kind == SKind::Slider ? 250 * gU : (sd.kind == SKind::Drop ? 190 * gU :
             (sd.kind == SKind::Key ? 136 * gU : (sd.kind == SKind::Button ? 152 * gU : 250 * gU))));
        if (sd.kind == SKind::Toggle) ch = 24 * gU;
        float pad = 16 * gU;
        float leftW = w - pad * 2 - cw - 20 * gU;
        ImVec2 ds = sd.desc.empty() ? ImVec2(0, 0) : txt_size(fSmall(), 12.5f * gU, sd.desc, leftW);
        float rh = std::max(48 * gU, 11 * gU + 20 * gU + (sd.desc.empty() ? 0.0f : ds.y + 2 * gU) + 9 * gU);
        bool vis = (yy + rh >= visTop - 4 * gU && yy <= visBottom + 4 * gU);
        if (vis) {
            blob_panel(dl, x0, yy, x1, yy + rh, 10 * gU, IM_COL32(24, 25, 30, 255), 0.90f, 0.08f, 1);
            rrect(dl, ImVec2(x0, yy), ImVec2(x1, yy + rh), 10 * gU, 0, CLine(), 1.0f);
            txt(dl, fCard(), 14.0f * gU, ImVec2(x0 + pad, yy + 9 * gU), CText(), sd.label);
            if (!sd.desc.empty()) txt_wrapped(dl, fSmall(), 12.5f * gU, ImVec2(x0 + pad, yy + 29 * gU), IM_COL32(130, 133, 142, 255), sd.desc, leftW);
            ImVec2 cp(x1 - pad - cw, yy + (rh - ch) * 0.5f);
            int id = 320000 + app.detailFeat * 100 + si;
            switch (sd.kind) {
            case SKind::Toggle: {
                float& vv = f.sv[sd.key]; bool bv = vv > 0.5f;
                float tgW = 32 * gU, tgH = 18 * gU;
                ImVec2 tp(x1 - pad - tgW, yy + (rh - tgH) * 0.5f);
                bool c = hit(id, tp, ImVec2(tgW, tgH));
                bool hh = ImGui::IsItemHovered();
                blob_toggle(dl, tp.x, tp.y, tgW, tgH, bv ? 1.0f : 0.0f, hh);
                if (c) { vv = bv ? 0.0f : 1.0f; if (f.id == "dynamic") engine_refresh_aim(app.eng); app_save_profile(app); }
            } break;
            case SKind::Slider: {
                float& vv = f.sv[sd.key];
                if (w_slider(id, cp, cw, &vv, sd.mn, sd.mx, sd.step, sd.unit, sd.stepless)) app_save_profile(app);
            } break;
            case SKind::Drop: {
                float& vv = f.sv[sd.key]; int iv = (int)vv;
                w_dropdown(id, cp, cw, ch, sd.opts, &iv);
                if ((float)iv != vv) { vv = (float)iv; app_save_profile(app); }
            } break;
            case SKind::Key:
                w_keycap(id, cp, cw, ch, sd.bind);
                break;
            case SKind::Colour: {
                float& vv = f.sv[sd.key];
                if (w_colour(id, cp, cw, &vv)) app_save_profile(app);
            } break;
            case SKind::Button: {
                bool rec = app.recordingCombo && f.id == "combo" && sd.key == "record";
                bool meas = f.id == "dynamic" && sd.key == "measure";
                std::string label = rec ? std::string("Stop recording") : ((meas && app.calibrating) ? std::string("Stop") : sd.btnText);
                if (w_button(id, cp, cw, ch, label, (rec || (meas && app.calibrating)) ? 2 : 1)) {
                    if (f.id == "combo" && sd.key == "record") {
                        if (!app.recordingCombo) {
                            app.recordingCombo = true;
                            std::lock_guard<std::mutex> lk(app.eng.mu);
                            app.eng.recording = true; app.eng.rec.clear(); app.eng.recStart = engine_now_ms();
                        } else engine_record_stop(app);
                    } else if (meas) { app.calibrating = !app.calibrating; app.calibratePhase = 0; }
                }
            } break;
            }
        }
        yy += rh + 7 * gU;
    }
    return yy;
}

// ---------------------------------------------------------------- Aim page (original two-column layout)
static void radar(ImDrawList* dl, ImVec2 c, float R, ImU32 col, float t) {
    for (int i = 1; i <= 3; ++i) dl->AddCircle(c, R * i / 3.0f, A(col, 36), 48, 1.0f);
    dl->AddCircle(c, R, A(col, 46), 64, 1.0f);
    for (int i = 0; i < 8; ++i) {
        float a = (float)i * 0.785398f;
        dl->AddLine(ImVec2(c.x + std::cos(a) * R * 0.34f, c.y + std::sin(a) * R * 0.34f),
                    ImVec2(c.x + std::cos(a) * R, c.y + std::sin(a) * R), A(col, 26), 1.0f);
    }
    ImU32 dot = IM_COL32(226, 228, 232, 235), dot2 = IM_COL32(176, 179, 187, 220);
    for (int i = 0; i < 8; ++i) {
        float a = (float)i * 0.785398f + 0.392699f + std::sin(t * 0.4f + i) * 0.01f;
        ImVec2 p(c.x + std::cos(a) * R, c.y + std::sin(a) * R);
        dl->AddCircleFilled(p, 4.0f, i % 2 ? dot2 : dot, 16);
    }
    dl->AddCircleFilled(c, 3.0f, A(dot, 190), 12);
}

static float aim_page(App& app, ImDrawList* dl, float x0, float top, float w, float startY, float clipTop, float clipBottom) {
    (void)w; (void)top; (void)clipTop; (void)clipBottom;
    float y = startY;
    const ImU32 accent = IM_COL32(242, 169, 126, 255);
    const ImU32 colWhite = IM_COL32(232, 234, 238, 255);
    const ImU32 colDim = IM_COL32(140, 143, 151, 255);
    const ImU32 cardFill = IM_COL32(21, 22, 26, 255), cardLine = IM_COL32(40, 43, 50, 255);
    int di = -1;
    for (int i = 0; i < (int)app.feats.size(); ++i) if (app.feats[i].id == "dynamic") di = i;
    // left visualizer card: abs (134,220)-(422,547)
    {
        rrect(dl, ImVec2(x0, y), ImVec2(x0 + 288 * gU, y + 327 * gU), 14 * gU, cardFill, cardLine, 1.0f);
        ImVec2 c(x0 + 144 * gU, y + 144 * gU);
        const float R = 80 * gU;
        ImU32 faint = IM_COL32(48, 50, 57, 255);
        float tt = (float)(app.now / 1000.0);
        dl->AddCircle(c, 105 * gU, faint, 72, 1.2f * gU);
        dl->AddCircle(c, 53 * gU, faint, 56, 1.2f * gU);
        dl->AddCircle(c, 27 * gU, faint, 40, 1.2f * gU);
        for (int i = 0; i < 8; ++i) {
            float a = (float)i * 0.785398f;
            dl->AddLine(ImVec2(c.x + std::cos(a) * 30 * gU, c.y + std::sin(a) * 30 * gU), ImVec2(c.x + std::cos(a) * 104 * gU, c.y + std::sin(a) * 104 * gU), faint, 1.0f * gU);
        }
        dl->AddCircle(c, R, IM_COL32(122, 125, 132, 255), 72, 2.4f * gU);
        for (int i = 0; i < 8; ++i) {
            float a = (float)i * 0.785398f + 0.392699f + std::sin(tt * 0.4f + i) * 0.004f;
            dl->AddCircleFilled(ImVec2(c.x + std::cos(a) * R, c.y + std::sin(a) * R), 5.0f * gU, i % 2 ? IM_COL32(190, 193, 200, 255) : IM_COL32(226, 228, 232, 255), 16);
        }
        dl->AddCircleFilled(c, 3.0f * gU, IM_COL32(190, 193, 200, 220), 12);
        const char* l1 = "Move the mouse to see what changes";
        const char* l2 = "Grey is your hand, colour is the result";
        float w1 = txt_w(fReg(), 15.0f * gU, l1), w2 = txt_w(fReg(), 15.0f * gU, l2);
        txt(dl, fReg(), 15.0f * gU, ImVec2(x0 + 144 * gU - w1 * 0.5f, y + 288 * gU), IM_COL32(203, 206, 213, 255), l1);
        txt(dl, fReg(), 15.0f * gU, ImVec2(x0 + 144 * gU - w2 * 0.5f, y + 306 * gU), IM_COL32(128, 131, 139, 255), l2);
    }
    float rx = x0 + 312 * gU, rw = 444 * gU;
    txt(dl, fReg(), 15.0f * gU, ImVec2(rx, y + 3 * gU), IM_COL32(154, 157, 165, 255), "Not measured yet. Calibration takes about two minutes.");
    {
        ImVec2 a(rx, y + 28 * gU), b(rx + 218 * gU, y + 63 * gU);
        bool hov = inside(U->mouse, a, ImVec2(b.x - a.x, b.y - a.y));
        rrect(dl, a, b, 9 * gU, hov ? IM_COL32(250, 181, 141, 255) : accent);
        const char* lbl = app.calibrating ? "Stop" : "Calibrate";
        float tw = txt_w(fMed(), 15.0f * gU, lbl);
        txt(dl, fMed(), 15.0f * gU, ImVec2(a.x + (b.x - a.x - tw) * 0.5f, a.y + 8 * gU), IM_COL32(26, 22, 20, 255), lbl);
        if (hit(615001, a, ImVec2(b.x - a.x, b.y - a.y))) app.calibrating = !app.calibrating;
        ImVec2 a2(rx + 226 * gU, y + 28 * gU), b2(rx + 444 * gU, y + 63 * gU);
        bool hov2 = inside(U->mouse, a2, ImVec2(b2.x - a2.x, b2.y - a2.y));
        rrect(dl, a2, b2, 9 * gU, hov2 ? IM_COL32(54, 55, 58, 255) : IM_COL32(45, 46, 48, 255));
        const char* lbl2 = "Compare with and without";
        float tw2 = txt_w(fMed(), 15.0f * gU, lbl2);
        txt(dl, fMed(), 15.0f * gU, ImVec2(a2.x + (b2.x - a2.x - tw2) * 0.5f, a2.y + 8 * gU), colWhite, lbl2);
        if (hit(615002, a2, ImVec2(b2.x - a2.x, b2.y - a2.y))) app.setToast("Turn Dynamic sensitivity on to compare.");
    }
    bool learn = di >= 0 && app.feats[di].val("learn") > 0.5f;
    bool dynOn = di >= 0 && app.feats[di].on;
    struct ARow { const char* title; const char* desc; const char* val; bool on; };
    ARow rows[2] = {
        { "Dynamic sensitivity", "Evens out your aim in every direction.", "None", dynOn },
        { "Keep learning", "Learns from flicks that end in a click.", "After a click", learn },
    };
    for (int i = 0; i < 2; ++i) {
        float ry = y + (77.0f + 68.0f * (float)i) * gU;
        ImVec2 ra(rx, ry), rb(rx + rw, ry + 58 * gU);
        rrect(dl, ra, rb, 12 * gU, cardFill, cardLine, 1.0f);
        const char* icId = i == 0 ? "dynamic" : "learning";
        ui_icon(dl, feature_icon(icId), ImVec2(rx + 27 * gU, ry + 28 * gU), IM_COL32(140, 143, 151, 255));
        txt(dl, fReg(), 17.0f * gU, ImVec2(rx + 54 * gU, ry + 8 * gU), colWhite, rows[i].title);
        txt(dl, fSmall(), 14.0f * gU, ImVec2(rx + 54 * gU, ry + 30 * gU), colDim, rows[i].desc);
        std::string vs = rows[i].val;
        float vw = txt_w(fSmall(), 15.0f * gU, vs.c_str());
        txt(dl, fSmall(), 15.0f * gU, ImVec2(rx + 373 * gU - vw, ry + 20 * gU), colDim, vs.c_str());
        ImVec2 tp(rx + 406 * gU, ry + 20 * gU);
        static float anim2[2] = { 0, 0 };
        float tgt = rows[i].on ? 1.0f : 0.0f;
        anim2[i] += (tgt - anim2[i]) * std::min(1.0f, (U ? U->dt : 0.016f) * 18.0f);
        ui_switch_style(dl, tp.x, tp.y, anim2[i], 0);
        if (hit(615010 + i * 10, tp, ImVec2(32 * gU, 18 * gU))) {
            if (i == 0 && di >= 0) { app.feats[di].on = !app.feats[di].on; engine_refresh_aim(app.eng); app_save_profile(app); }
            else if (i == 1 && di >= 0) { app.feats[di].sv["learn"] = learn ? 0.0f : 1.0f; app_save_profile(app); }
        }
        if (di >= 0 && hit(615011 + i * 10, ra, ImVec2(rw - 44 * gU, 58 * gU))) { app.detailFeat = di; app.scroll[app.page] = 0; }
    }
    {
        const char* links[3] = { "Copy curve", "Paste curve", "Start over" };
        float lc[3] = { 74, 203, 330 };
        for (int i = 0; i < 3; ++i) {
            float tw = txt_w(fReg(), 16.0f * gU, links[i]);
            ImVec2 p(rx + (lc[i] - 55) * gU, y + 214 * gU);
            bool hov = inside(U->mouse, p, ImVec2(110 * gU, 22 * gU));
            txt(dl, fReg(), 16.0f * gU, ImVec2(rx + lc[i] * gU - tw * 0.5f, y + 217 * gU), hov ? colWhite : IM_COL32(203, 206, 213, 255), links[i]);
            if (hit(615030 + i, p, ImVec2(110 * gU, 22 * gU))) app.setToast(Sf("%s: nothing measured yet.", links[i]));
        }
        dl->PushClipRect(ImVec2(rx - 2 * gU, y + 246 * gU), ImVec2(rx + 453 * gU, y + 271 * gU), true);
        txt(dl, fReg(), 15.0f * gU, ImVec2(rx, y + 249 * gU), IM_COL32(226, 122, 86, 255),
            "Windows' \"Enhance pointer precision\" is on and bends the curve on the desktop.");
        dl->PopClipRect();
    }
    if (app.calibrating) txt(dl, fSmall(), 13.5f * gU, ImVec2(rx, y + 272 * gU), CFaint(), "Move the mouse in circles around the middle of the screen. Press Esc to stop.");
    return y + 330 * gU;
}

// ---------------------------------------------------------------- Keys page (keyboard + mouse + legend)
namespace keys_page {
struct KeyDef { const char* label; int x, y, w; int code; };
// Original key grid (measured from the original frame, card-local coordinates: rows at y=115,148,181,214,247,280).
static const KeyDef kKeys[] = {
    { "esc", 40, 115, 35, 0x1 }, { "F1", 88, 115, 35, 0x3b }, { "F2", 127, 115, 35, 0x3c }, { "F3", 166, 115, 35, 0x3d }, { "F4", 205, 115, 35, 0x3e },
    { "F5", 244, 115, 35, 0x3f }, { "F6", 283, 115, 35, 0x40 }, { "F7", 322, 115, 35, 0x41 }, { "F8", 361, 115, 35, 0x42 }, { "F9", 400, 115, 35, 0x43 },
    { "F10", 439, 115, 35, 0x44 }, { "F11", 478, 115, 35, 0x57 }, { "F12", 517, 115, 35, KEY_F12 }, { "ins", 556, 115, 45, 0x152 }, { "del", 614, 115, 35, 0x153 },
    { "`", 20, 148, 35, 0x29 }, { "1", 69, 148, 35, 0x2 }, { "2", 108, 148, 35, 0x3 }, { "3", 147, 148, 35, 0x4 }, { "4", 186, 148, 35, 0x5 },
    { "5", 225, 148, 35, 0x6 }, { "6", 264, 148, 35, 0x7 }, { "7", 303, 148, 35, 0x8 }, { "8", 342, 148, 35, 0x9 }, { "9", 381, 148, 35, 0xa },
    { "0", 420, 148, 35, 0xb }, { "-", 459, 148, 35, 0xc }, { "=", 498, 148, 35, 0xd }, { "back", 536, 148, 75, 0xe }, { "home", 614, 148, 35, 0x147 },
    { "tab", 27, 181, 35, 0xf }, { "Q", 88, 181, 35, 0x10 }, { "W", 127, 181, 35, 0x11 }, { "E", 166, 181, 35, 0x12 }, { "R", 205, 181, 35, 0x13 },
    { "T", 244, 181, 35, 0x14 }, { "Y", 283, 181, 35, 0x15 }, { "U", 322, 181, 35, 0x16 }, { "I", 361, 181, 35, 0x17 }, { "O", 400, 181, 35, 0x18 },
    { "P", 439, 181, 35, 0x19 }, { "[", 478, 181, 35, 0x1a }, { "]", 517, 181, 35, 0x1b }, { "\\", 554, 181, 35, 0x2b }, { "pgup", 614, 181, 35, 0x149 },
    { "caps", 40, 214, 54, 0x3a }, { "A", 102, 214, 35, 0x1e }, { "S", 141, 214, 35, 0x1f }, { "D", 180, 214, 35, 0x20 }, { "F", 219, 214, 35, 0x21 },
    { "G", 258, 214, 35, 0x22 }, { "H", 297, 214, 35, 0x23 }, { "J", 336, 214, 35, 0x24 }, { "K", 375, 214, 35, 0x25 }, { "L", 414, 214, 35, 0x26 },
    { ";", 453, 214, 35, 0x27 }, { "'", 492, 214, 35, 0x28 }, { "enter", 550, 214, 35, 0x1c }, { "pgdn", 614, 214, 35, 0x151 },
    { "shift", 30, 247, 83, 0x2a }, { "Z", 117, 247, 35, 0x2c }, { "X", 156, 247, 35, 0x2d }, { "C", 195, 247, 35, 0x2e }, { "V", 234, 247, 35, 0x2f },
    { "B", 273, 247, 35, 0x30 }, { "N", 312, 247, 35, 0x31 }, { "M", 351, 247, 35, 0x32 }, { ",", 390, 247, 35, 0x33 }, { ".", 429, 247, 35, 0x34 },
    { "/", 468, 247, 35, 0x35 }, { "shift", 519, 247, 35, 0x36 }, { "\xe2\x86\x91", 575, 247, 35, 0x148 }, { "end", 614, 247, 35, 0x14f },
    { "ctrl", 30, 280, 44, 0x1d }, { "win", 79, 280, 35, 0x15b }, { "alt", 127, 280, 45, 0x38 }, { "space", 176, 280, 240, 0x39 },
    { "alt", 418, 280, 35, 0x138 }, { "ctrl", 497, 280, 36, 0x11d },
    { "\xe2\x86\x90", 537, 280, 35, 0x14b }, { "\xe2\x86\x93", 577, 280, 35, 0x150 }, { "\xe2\x86\x92", 615, 280, 35, 0x14d },
};

static bool key_bound(const App& app, int code) {
    if (code == 0) return false;
    for (int i = 0; i < B_COUNT; ++i) if (app.binds[i] == code) return true;
    return app.menuKey == code;
}
// "Lit" keys: the edit keys, the look key, start/stop, full turn finder and the open-menu key (peach caps).
static bool key_peach(const App& app, int code) {
    static const int specials[] = { B_Edit, B_Wall, B_Stairs, B_Floor, B_Cone, B_LookKey, B_Toggle, B_TurnKey };
    for (int b : specials) if (app.binds[b] == code) return true;
    return app.menuKey == code;
}
static std::string legend_key(int code) {
    if (code == 0x201) return "Left click";
    if (code == 0x202) return "Right click";
    if (code == 0x203) return "Middle click";
    return key_name(code);
}

void keys_draw_hint(App& app, ImDrawList* dl, float x0, float top, float w) {
    std::string hint = app.capturing >= 0 ? std::string("Click to press a new key, drag it onto one, right-click to clear") : std::string("Lit keys start something. Drag an action to move it.");
    float hw = txt_w(fReg(), 15.5f * gU, hint);
    txt(dl, fReg(), 15.5f * gU, ImVec2(x0 + w - hw - 2 * gU, top + 5.0f * gU), CFaint(), hint);
}

static float keys_page_draw(App& app, ImDrawList* dl, float x0, float top, float w, float startY, float ct, float cb) {
    (void)startY; (void)ct; (void)cb; (void)w;
    float kx = x0 - 30 * gU, ky = top + 39 * gU;   // card-local origin: (cx, cy + 115)
    for (const auto& k : kKeys) {
        bool bound = key_bound(app, k.code);
        bool peach = key_peach(app, k.code);
        bool backKey = (k.code == 0x0e);
        float px = kx + k.x * gU, py = ky + (k.y - 115) * gU;
        float kw = k.w * gU, kh = 29 * gU;
        ImU32 tc;
        if (peach) { rrect(dl, ImVec2(px, py), ImVec2(px + kw, py + kh), 6 * gU, T.accent); tc = IM_COL32(20, 16, 13, 255); }
        else if (bound || backKey) { rrect(dl, ImVec2(px, py), ImVec2(px + kw, py + kh), 6 * gU, IM_COL32(43, 46, 53, 255)); tc = IM_COL32(230, 232, 235, 255); }
        else { tc = IM_COL32(72, 75, 81, 255); }
        float tw = txt_w(fSmallM(), 13.5f * gU, k.label);
        txt(dl, fSmallM(), 13.5f * gU, ImVec2(px + (kw - tw) * 0.5f, py + kh * 0.5f - 6.5f * gU), tc, k.label);
    }
    // mouse drawing (original: 103x190 at card-local (683,119))
    {
        ImU32 kf = IM_COL32(43, 46, 53, 255), lo = IM_COL32(58, 61, 69, 255);
        dl->AddRectFilled(ImVec2(kx + 688 * gU, ky + 4 * gU), ImVec2(kx + 727 * gU, ky + 80 * gU), kf, 19 * gU, ImDrawFlags_RoundCornersTop);
        dl->AddRectFilled(ImVec2(kx + 746 * gU, ky + 4 * gU), ImVec2(kx + 785 * gU, ky + 80 * gU), kf, 19 * gU, ImDrawFlags_RoundCornersTop);
        dl->AddRect(ImVec2(kx + 732 * gU, ky + 27 * gU), ImVec2(kx + 742 * gU, ky + 65 * gU), lo, 5 * gU, 0, 1.3f * gU);
        dl->AddRect(ImVec2(kx + 683 * gU, ky + 84 * gU), ImVec2(kx + 785 * gU, ky + 193 * gU), lo, 47 * gU, ImDrawFlags_RoundCornersBottom, 1.4f * gU);
        dl->AddRect(ImVec2(kx + 674 * gU, ky + 98 * gU), ImVec2(kx + 689 * gU, ky + 118 * gU), lo, 5 * gU, 0, 1.3f * gU);
        dl->AddRect(ImVec2(kx + 674 * gU, ky + 130 * gU), ImVec2(kx + 689 * gU, ky + 151 * gU), lo, 5 * gU, 0, 1.3f * gU);
    }
    // legend pills (original rows at card-local y=327, pitch 31.5; pills 25 tall, fill (24,25,27))
    struct Pill { const char* label; int bind; };
    struct Line { const char* head; bool indented; std::vector<Pill> pills; };
    std::vector<Line> lines;
    lines.push_back({ "Building", false, { { "Edit", B_Edit }, { "Wall", B_Wall }, { "Stairs", B_Stairs }, { "Floor", B_Floor }, { "Cone", B_Cone }, { "Place", B_Place }, { "Select", B_Select }, { "Look around", B_LookKey } } });
    lines.push_back({ "", true, { { "Single edit", B_SingleKey }, { "Double edit", B_DoubleKey }, { "Simple edit", B_SimpleKey }, { "Quick reset", B_QuickResetKey } } });
    lines.push_back({ "In game", false, { { "Fire", B_Fire }, { "Jump", B_Jump }, { "Crouch", B_Crouch }, { "Sprint", B_Sprint }, { "Interact", B_Interact }, { "Pickaxe", B_Pickaxe }, { "Shotgun", B_Shotgun } } });
    lines.push_back({ "", true, { { "Heal slot", B_HealSlot }, { "Reset", B_Reset } } });
    lines.push_back({ "Macros", false, { { "Start / stop", B_Toggle }, { "Prefire", B_PrefireKey }, { "Wall retake", B_RetakeKey }, { "Zenn mantle", B_MantleKey }, { "Quick fire", B_QuickFireKey }, { "Fast heal", B_HealKey } } });
    lines.push_back({ "", true, { { "Pickup", B_PickupKey }, { "Own combo", B_ComboKey }, { "Dynamic sensitivity", B_AimKey }, { "Full turn finder", B_TurnKey }, { "Open menu", B_COUNT } } });
    static const int kPeachBinds[] = { B_Edit, B_Wall, B_Stairs, B_Floor, B_Cone, B_LookKey, B_Toggle, B_TurnKey };
    float ly = ky + 212 * gU;
    for (size_t li = 0; li < lines.size(); ++li) {
        float lx = lines[li].indented ? x0 + 64 * gU : x0 + 1 * gU;
        if (lines[li].head[0]) {
            txt(dl, fReg(), 14.0f * gU, ImVec2(lx, ly + 3.5f * gU), CDim(), lines[li].head);
            lx = x0 + 64 * gU;
        }
        for (size_t pi = 0; pi < lines[li].pills.size(); ++pi) {
            const Pill& p = lines[li].pills[pi];
            int code = p.bind == B_COUNT ? app.menuKey : (p.bind >= 0 && p.bind < B_COUNT ? app.binds[p.bind] : 0);
            std::string kn = code ? legend_key(code) : std::string("None");
            bool lit = false;
            if (p.bind == B_COUNT) lit = code != 0;
            else for (int b : kPeachBinds) if (p.bind == b) { lit = code != 0; break; }
            float lw = txt_w(fReg(), 13.7f * gU, p.label), kw = txt_w(fSmallM(), 13.7f * gU, kn);
            float pw = 22 * gU + lw + 6 * gU + kw, ph = 25 * gU;
            rrect(dl, ImVec2(lx, ly), ImVec2(lx + pw, ly + ph), 12.5f * gU, IM_COL32(24, 25, 27, 255));
            txt(dl, fReg(), 13.7f * gU, ImVec2(lx + 11 * gU, ly + 3.5f * gU), CDim(), p.label);
            ImU32 kc = !code ? CDim() : (lit ? T.accent : CText());
            txt(dl, fSmallM(), 13.7f * gU, ImVec2(lx + 11 * gU + lw + 6 * gU, ly + 3.5f * gU), kc, kn);
            if (hit(330000 + (int)(li * 20 + pi), ImVec2(lx, ly), ImVec2(pw, ph))) app_begin_capture(app, p.bind);
            lx += pw + 6 * gU;
        }
        ly += 31.5f * gU;
    }
    return ly + 4 * gU;
}
} // namespace keys_page

// ---------------------------------------------------------------- search page
static float search_page(App& app, ImDrawList* dl, float x0, float top, float w, float& outH) {
    float y = top - 28 * gU + 4 * gU;
    txt(dl, fPage(), 22.0f * gU, ImVec2(x0, y), CText(), "Search");
    w_input(app, "##search", ImVec2(x0, y + 30 * gU), w, "Search macros, keys and settings", &app.search);
    y += 72 * gU;
    int matches = 0;
    for (const auto& f : app.feats) if (contains_ci(f.title, app.search) || contains_ci(f.shortDesc, app.search) || contains_ci(f.longDesc, app.search)) ++matches;
    txt(dl, fSmallM(), 12.5f * gU, ImVec2(x0 + 2 * gU, y), CFaint(), Sf("%d %s for \"%s\"", matches, matches == 1 ? "macro" : "macros", app.search.c_str()));
    y += 26 * gU;
    for (int i = 0; i < (int)app.feats.size() && y < top + 460 * gU; ++i) {
        const auto& f = app.feats[i];
        if (!(contains_ci(f.title, app.search) || contains_ci(f.shortDesc, app.search) || contains_ci(f.longDesc, app.search))) continue;
        y = feature_row(app, dl, x0, y, w, i, top, top + 100000.0f);
    }
    if (matches == 0) {
        txt(dl, fCard(), 14.0f * gU, ImVec2(x0, y + 8 * gU), CText(), Sf("Nothing matches \"%s\"", app.search.c_str()));
        txt(dl, fReg(), 13.0f * gU, ImVec2(x0, y + 32 * gU), CDim(), "Try a macro name, or clear the search to see the page again.");
        y += 60 * gU;
    }
    outH = y;
    return y;
}

// ---------------------------------------------------------------- top bar + shell
static void draw_topbar(App& app, ImDrawList* dl, float cx, float cy, float cw, bool withLogo = true) {
    (void)cw;
    if (withLogo) {
        // original logo: peach 2 px rounded-square outline with a dark inside and the white infinity glyph
        ImVec2 a(cx + 20 * gU, cy + 22 * gU), b(cx + 44 * gU, cy + 46 * gU);
        dl->AddRectFilled(a, b, IM_COL32(16, 16, 18, 255), 7 * gU);
        dl->AddRect(a, b, IM_COL32(214, 172, 147, 255), 7 * gU, 0, 2.1f * gU);
        ui_logo(dl, ImVec2(cx + 32 * gU, cy + 34 * gU), 8.3f * gU, IM_COL32(240, 241, 243, 255), 2.0f * gU);
        txt(dl, fReg(), 14.3f * gU, ImVec2(cx + 50 * gU, cy + 26.5f * gU), IM_COL32(236, 237, 239, 255), "Infinity");
        {
            float chx = cx + 105 * gU, chy = cy + 36 * gU;
            ImU32 cc = app.menuPopupOpen ? CText() : CDim();
            dl->AddLine(ImVec2(chx - 3.5f * gU, chy - 2 * gU), ImVec2(chx, chy + 1.5f * gU), cc, 1.5f);
            dl->AddLine(ImVec2(chx, chy + 1.5f * gU), ImVec2(chx + 3.5f * gU, chy - 2 * gU), cc, 1.5f);
        }
        if (hit(900001, ImVec2(cx + 14 * gU, cy + 16 * gU), ImVec2(104 * gU, 40 * gU))) {
            app.menuPopupOpen = !app.menuPopupOpen;
            app.openDropdown = -1;
        }
    }
    // tab capsule (original: 451x40 at card-local (182,15), radius 20; active pill 77x32 at (184,19), radius 16)
    struct Tab { const char* label; int page; float c; float w; };
    const Tab tabs[] = {
        { "Editing", PG_EDIT, 223.5f, 41 }, { "Building", PG_BUILD, 302, 48 }, { "Movement", PG_MOVE, 392.5f, 65 },
        { "Utility", PG_UTIL, 476, 34 }, { "Aim", PG_AIM, 537.5f, 21 }, { "Keys", PG_KEYS, 597.5f, 29 },
    };
    int cur = app.pageOverride >= 0 ? app.pageOverride : app.page;
    if (cur == PG_TUTORIAL || cur == PG_COLOURS || cur == PG_PROFILES || cur == PG_SETTINGS) cur = PG_EDIT;
    // Original: the active pill shows on the four main tabs and while an Editing overlay is open; not on Aim, Keys or Visuals.
    int activeIdx = -1;
    if (cur >= PG_EDIT && cur <= PG_UTIL) for (int i = 0; i < 6; ++i) if (tabs[i].page == cur) activeIdx = i;
    rrect(dl, ImVec2(cx + 182 * gU, cy + 15 * gU), ImVec2(cx + 633 * gU, cy + 55 * gU), 20 * gU, IM_COL32(21, 22, 26, 255));
    if (activeIdx >= 0) {
        float ac = tabs[activeIdx].c;
        rrect(dl, ImVec2(cx + (ac - 38.5f) * gU, cy + 19 * gU), ImVec2(cx + (ac + 38.5f) * gU, cy + 51 * gU), 16 * gU, IM_COL32(43, 46, 53, 255));
    }
    for (int ti = 0; ti < 6; ++ti) {
        const Tab& t = tabs[ti];
        bool active = ti == activeIdx;
        float half = (t.w * 0.5f + 10) * gU;
        ImVec2 a(cx + t.c * gU - half, cy + 19 * gU), sz(half * 2, 32 * gU);
        bool hov = inside(U->mouse, a, sz);
        ImFont* tf = active ? fCard() : fReg();
        float lw = txt_w(tf, 16.0f * gU, t.label);
        ImU32 tc = active ? CText() : (hov ? CText() : CDim());
        txt(dl, tf, 16.0f * gU, ImVec2(cx + t.c * gU - lw * 0.5f, cy + 27.5f * gU), tc, t.label);
        if (hit(901000 + t.page, a, sz)) {
            app.page = t.page; app.detailFeat = -1; app.search.clear(); app.focusSearch = false;
            app.menuPopupOpen = false; app.openDropdown = -1; app.gridOpen = false; app.scroll[t.page] = 0;
        }
    }
    // search icon (center card-local 750.5, 35.5)
    {
        ImVec2 c(cx + 750.5f * gU, cy + 35.5f * gU);
        ImU32 col = app.focusSearch ? IM_COL32(236, 237, 239, 255) : IM_COL32(176, 179, 187, 255);
        dl->AddCircle(ImVec2(c.x - 0.5f * gU, c.y - 0.5f * gU), 4.6f * gU, col, 20, 1.5f * gU);
        dl->AddLine(ImVec2(c.x + 2.9f * gU, c.y + 2.9f * gU), ImVec2(c.x + 6.8f * gU, c.y + 6.8f * gU), col, 1.5f * gU);
        if (hit(900002, ImVec2(c.x - 14 * gU, c.y - 14 * gU), ImVec2(28 * gU, 28 * gU))) {
            app.focusSearch = !app.focusSearch;
            if (app.focusSearch) { app.search.clear(); app.detailFeat = -1; app.menuPopupOpen = false; }
        }
    }
    // table icon (card-local rect (781,30)-(791,39), rounded, two inner column bars)
    {
        ImVec2 a(cx + 781 * gU, cy + 30 * gU), b(cx + 792 * gU, cy + 40 * gU);
        ImU32 col = IM_COL32(176, 179, 187, 255);
        dl->AddRect(a, b, col, 2.0f * gU, 0, 1.4f * gU);
        dl->AddLine(ImVec2(a.x + 4.0f * gU, a.y + 2.0f * gU), ImVec2(a.x + 4.0f * gU, b.y - 2.0f * gU), col, 1.3f * gU);
        dl->AddLine(ImVec2(a.x + 7.0f * gU, a.y + 2.0f * gU), ImVec2(a.x + 7.0f * gU, b.y - 2.0f * gU), col, 1.3f * gU);
        if (hit(900003, ImVec2(cx + 767 * gU, cy + 21.5f * gU), ImVec2(28 * gU, 28 * gU))) {
            app.gridOpen = !app.gridOpen; app.detailFeat = -1; app.menuPopupOpen = false;
        }
    }
}

static void draw_secondary_header(App& app, ImDrawList* dl, float cx, float cy, int page) {
    // back row: chevron + Infinity
    ImVec2 ba(cx + 24 * gU, cy + 22 * gU);
    ImU32 bc = inside(U->mouse, ba, ImVec2(90 * gU, 28 * gU)) ? CText() : CDim();
    dl->AddLine(ImVec2(ba.x + 5 * gU, ba.y + 10 * gU), ImVec2(ba.x, ba.y + 15 * gU), bc, 1.6f);
    dl->AddLine(ImVec2(ba.x, ba.y + 15 * gU), ImVec2(ba.x + 5 * gU, ba.y + 20 * gU), bc, 1.6f);
    txt(dl, fReg(), 13.5f * gU, ImVec2(ba.x + 16 * gU, ba.y + 5 * gU), bc, kPageTitle[page]);
    if (hit(902000, ImVec2(ba.x - 6 * gU, ba.y - 4 * gU), ImVec2(160 * gU, 34 * gU))) {
        app.page = PG_EDIT; app.detailFeat = -1; app.scroll[page] = 0;
    }
}

// ---------------------------------------------------------------- grid overview (original grid button)
static void draw_grid(App& app, ImDrawList* dl, float W, float H) {
    // Original grid overview: full-screen backdrop effect, faint rings and five overlapping page cards.
    static const int xs[9] = { 0, 128, 256, 384, 512, 640, 768, 896, 1023 };
    static const int ys[10] = { 0, 56, 108, 490, 540, 600, 660, 700, 760, 767 };
    static const int kMeshBg[10][9][3] = {
        { {22,32,42}, {21,28,38}, {22,26,38}, {25,29,45}, {28,29,47}, {31,29,48}, {33,29,49}, {31,27,40}, {35,28,45} },
        { {25,32,43}, {21,27,37}, {22,26,37}, {24,27,43}, {27,28,45}, {30,28,46}, {32,28,47}, {30,26,39}, {35,28,45} },
        { {24,25,33}, {15,19,28}, {16,19,29}, {16,18,28}, {19,20,32}, {20,17,30}, {24,20,33}, {24,19,32}, {28,21,36} },
        { {26,31,46}, {25,27,44}, {29,29,48}, {32,29,49}, {36,29,51}, {38,29,52}, {40,29,52}, {30,21,37}, {34,22,41} },
        { {24,28,41}, {27,29,44}, {32,31,49}, {35,32,51}, {38,32,53}, {41,32,54}, {42,29,54}, {42,29,52}, {47,30,56} },
        { {24,27,40}, {37,38,51}, {44,42,58}, {47,43,60}, {49,43,61}, {51,42,62}, {43,30,54}, {42,28,52}, {48,31,57} },
        { {30,32,48}, {36,36,49}, {41,39,54}, {44,39,55}, {46,41,56}, {46,38,56}, {43,31,52}, {45,33,53}, {55,38,62} },
        { {53,54,67}, {52,52,63}, {52,52,64}, {39,37,45}, {40,37,45}, {38,35,44}, {59,51,66}, {63,54,68}, {72,60,78} },
        { {102,103,106}, {101,102,105}, {94,98,104}, {74,74,77}, {72,71,73}, {66,68,71}, {101,100,104}, {101,99,103}, {104,102,106} },
        { {105,105,109}, {104,104,107}, {97,101,106}, {88,87,91}, {85,85,86}, {79,81,83}, {103,103,106}, {102,102,105}, {106,104,108} },
    };
    for (int r = 0; r < 9; ++r) for (int c = 0; c < 8; ++c) {
        auto CC = [&](int rr, int cc) { return IM_COL32(kMeshBg[rr][cc][0], kMeshBg[rr][cc][1], kMeshBg[rr][cc][2], 255); };
        dl->AddRectFilledMultiColor(ImVec2((float)xs[c], (float)ys[r]), ImVec2((float)xs[c + 1], (float)ys[r + 1]), CC(r, c), CC(r, c + 1), CC(r + 1, c + 1), CC(r + 1, c));
    }
    const ImU32 accent = IM_COL32(242, 169, 126, 255);
    const ImU32 colWhite = IM_COL32(232, 234, 238, 255);
    const ImU32 colText = IM_COL32(206, 209, 215, 255);
    const ImU32 colVal = IM_COL32(150, 153, 161, 255);
    const ImU32 cardFill = IM_COL32(21, 22, 26, 255), cardLine = IM_COL32(37, 40, 46, 255);
    auto card = [&](float x0, float y0, float x1, float y1) {
        for (int i = 4; i >= 1; --i) {
            float e = (float)i * 2.2f * gU;
            dl->AddRectFilled(ImVec2(x0 - e, y0 - e + 2 * gU), ImVec2(x1 + e, y1 + e + 3 * gU), IM_COL32(0, 0, 0, 12), 12 * gU);
        }
        rrect(dl, ImVec2(x0, y0), ImVec2(x1, y1), 10 * gU, cardFill, cardLine, 1.2f);
    };
    struct Col { int tab; float x, y, x1, y1; const char* title; bool sel; };
    const Col cols[5] = {
        { PG_EDIT, 2, 112, 219, 350, "Editing", true },
        { PG_BUILD, 167, 112, 384, 254, "Building", true },
        { PG_MOVE, 401, 112, 619, 285, "Movement", false },
        { PG_UTIL, 639, 112, 858, 315, "Utility", false },
        { PG_AIM, 805, 112, 1030, 474, "Aim", false },
    };
    for (const auto& c : cols) {
        float x0 = c.x * gU, y0 = c.y * gU, x1 = c.x1 * gU, y1 = c.y1 * gU;
        card(x0, y0, x1, y1);
        txt(dl, fMed(), 15.0f * gU, ImVec2(x0 + 14 * gU, y0 + 10 * gU), colWhite, c.title);
        if (c.tab == PG_AIM) {
            int di = -1;
            for (int i = 0; i < (int)app.feats.size(); ++i) if (app.feats[i].id == "dynamic") di = i;
            bool dynOn = di >= 0 && app.feats[di].on;
            const char* titles[2] = { "Dynamic sensitivity", "Keep learning" };
            const char* vals[2] = { "None", "After a click" };
            for (int i = 0; i < 2; ++i) {
                float ry = y0 + (46.0f + 33.2f * (float)i) * gU;
                txt(dl, fReg(), 14.5f * gU, ImVec2(x0 + 15 * gU, ry), i == 0 && dynOn ? accent : colText, titles[i]);
                float vw = txt_w(fReg(), 13.5f * gU, vals[i]);
                txt(dl, fReg(), 13.5f * gU, ImVec2(x1 - 12 * gU - vw, ry + 1 * gU), colVal, vals[i]);
            }
            {
                ImVec2 rc(x0 + 108.5f * gU, y0 + 208.5f * gU);
                const float R = 45 * gU;
                ImU32 faint = IM_COL32(48, 50, 57, 255);
                dl->AddCircle(rc, 64 * gU, faint, 64, 1.2f * gU);
                dl->AddCircle(rc, 30 * gU, faint, 48, 1.2f * gU);
                dl->AddCircle(rc, 15 * gU, faint, 32, 1.2f * gU);
                for (int i = 0; i < 8; ++i) {
                    float a = (float)i * 0.785398f;
                    dl->AddLine(ImVec2(rc.x + std::cos(a) * 17 * gU, rc.y + std::sin(a) * 17 * gU), ImVec2(rc.x + std::cos(a) * 63 * gU, rc.y + std::sin(a) * 63 * gU), faint, 1.0f * gU);
                }
                dl->AddCircle(rc, R, IM_COL32(110, 113, 120, 255), 64, 2.0f * gU);
                for (int i = 0; i < 8; ++i) {
                    float a = (float)i * 0.785398f + 0.392699f;
                    dl->AddCircleFilled(ImVec2(rc.x + std::cos(a) * R, rc.y + std::sin(a) * R), 4.4f * gU, IM_COL32(186, 189, 196, 255), 16);
                }
                dl->AddCircleFilled(rc, 2.6f * gU, IM_COL32(186, 189, 196, 220), 12);
            }
            {
                rrect(dl, ImVec2(x0 + 15 * gU, y0 + 312 * gU), ImVec2(x0 + 106 * gU, y0 + 342 * gU), 9 * gU, accent);
                float tw = txt_w(fMed(), 14.5f * gU, "Calibrate");
                txt(dl, fMed(), 14.5f * gU, ImVec2(x0 + 60.5f * gU - tw * 0.5f, y0 + 318 * gU), IM_COL32(26, 22, 20, 255), "Calibrate");
                rrect(dl, ImVec2(x0 + 113 * gU, y0 + 312 * gU), ImVec2(x0 + 203 * gU, y0 + 342 * gU), 9 * gU, IM_COL32(32, 34, 38, 255));
                float tw2 = txt_w(fMed(), 14.5f * gU, "Compare");
                txt(dl, fMed(), 14.5f * gU, ImVec2(x0 + 158 * gU - tw2 * 0.5f, y0 + 318 * gU), colWhite, "Compare");
                if (hit(920001, ImVec2(x0 + 15 * gU, y0 + 312 * gU), ImVec2(91 * gU, 30 * gU))) { app.gridOpen = false; app.page = PG_AIM; app.detailFeat = -1; }
                if (hit(920002, ImVec2(x0 + 113 * gU, y0 + 312 * gU), ImVec2(90 * gU, 30 * gU))) { app.gridOpen = false; app.page = PG_AIM; app.detailFeat = -1; }
            }
            continue;
        }
        if (c.tab == PG_BUILD) {
            float cw2 = txt_w(fReg(), 14.0f * gU, "1");
            txt(dl, fReg(), 14.0f * gU, ImVec2(x1 - 12 * gU - cw2, y0 + 11 * gU), colVal, "1");
        }
        int row = 0;
        for (int i = 0; i < (int)app.feats.size(); ++i) {
            const FeatureDef& f = app.feats[i];
            if (f.tab != c.tab) continue;
            float ry = y0 + (46.0f + 33.2f * (float)row) * gU;
            bool sel = c.sel && row == 0;
            bool hovRow = (app.headless && f.id == "pickup") || inside(U->mouse, ImVec2(x0, ry - 6 * gU), ImVec2(x1 - x0, 29 * gU));
            if (hovRow) rrect(dl, ImVec2(x0 + 4 * gU, ry - 6 * gU), ImVec2(x1 - 4 * gU, ry + 23 * gU), 8 * gU, IM_COL32(32, 33, 37, 255));
            if (sel) rrect(dl, ImVec2(x0, ry - 2 * gU), ImVec2(x0 + 3.2f * gU, ry + 17 * gU), 1.6f * gU, accent);
            txt(dl, fReg(), 14.5f * gU, ImVec2(x0 + 15 * gU, ry), sel ? accent : (hovRow ? colWhite : colText), f.title);
            std::string rl = feature_right_label(app, f);
            if (rl != "None" && !rl.empty()) {
                float tw = txt_w(fReg(), 13.5f * gU, rl);
                txt(dl, fReg(), 13.5f * gU, ImVec2(x1 - 12 * gU - tw, ry + 1 * gU), colVal, rl);
            }
            if (hit(921000 + i, ImVec2(x0 + 4 * gU, ry - 6 * gU), ImVec2(x1 - x0 - 8 * gU, 29 * gU))) {
                app.gridOpen = false; app.page = c.tab; app.detailFeat = -1; app.scroll[c.tab] = 0;
            }
            ++row;
        }
    }
    // Pickup hover tooltip (the original frame is captured with the mouse over Pickup)
    {
        bool showTip = false;
        for (int i = 0; i < (int)app.feats.size(); ++i) if (app.feats[i].id == "pickup") showTip = app.headless || inside(U->mouse, ImVec2(639 * gU, 240 * gU), ImVec2(165 * gU, 34 * gU));
        if (showTip) {
            float tx = 405 * gU, ty = 247 * gU, tw = 196 * gU, th = 32 * gU;
            rrect(dl, ImVec2(tx, ty), ImVec2(tx + tw, ty + th), 8 * gU, IM_COL32(26, 27, 32, 255), IM_COL32(44, 46, 52, 255), 1.0f);
            dl->PushClipRect(ImVec2(tx + 6 * gU, ty), ImVec2(tx + tw - 4 * gU, ty + th), true);
            txt(dl, fReg(), 14.5f * gU, ImVec2(tx + 9 * gU, ty + 6 * gU), IM_COL32(203, 206, 213, 255), "Grabs loot as you walk over it.");
            dl->PopClipRect();
        }
    }
    // bottom pill: abs (329,704)-(694,743)
    {
        float px = 329 * gU, py = 704 * gU, pw = 365 * gU, ph = 39 * gU;
        for (int i = 8; i >= 1; --i) {
            float e = (float)i * 2.4f * gU;
            dl->AddRectFilled(ImVec2(px - e, py - e), ImVec2(px + pw + e, py + ph + e), IM_COL32(18, 17, 22, 26), 19.5f * gU + e);
        }
        for (int i = 5; i >= 1; --i) {
            float e = (float)i * 1.6f * gU;
            dl->AddRectFilled(ImVec2(px - e, py + ph * 0.35f - e), ImVec2(px + pw + e, py + ph + e + 3 * gU), IM_COL32(120, 118, 128, 10), 22 * gU + e);
        }
        rrect(dl, ImVec2(px, py), ImVec2(px + pw, py + ph), 19.5f * gU, IM_COL32(28, 30, 35, 255), IM_COL32(44, 47, 54, 255), 1.0f);
        rrect(dl, ImVec2(px + 12 * gU, py + 7 * gU), ImVec2(px + 36 * gU, py + 31 * gU), 7 * gU, IM_COL32(14, 15, 17, 255), IM_COL32(214, 168, 142, 255), 1.6f);
        ui_logo(dl, ImVec2(px + 24 * gU, py + 19 * gU), 7.6f * gU, colWhite, 1.7f * gU);
        txt(dl, fMed(), 14.5f * gU, ImVec2(px + 43 * gU, py + 10.5f * gU), colWhite, "Infinity");
        {
            ImVec2 c(px + 117 * gU, py + 19.5f * gU);
            dl->AddLine(ImVec2(c.x - 3.6f * gU, c.y - 1.8f * gU), ImVec2(c.x, c.y + 1.8f * gU), colVal, 1.5f * gU);
            dl->AddLine(ImVec2(c.x, c.y + 1.8f * gU), ImVec2(c.x + 3.6f * gU, c.y - 1.8f * gU), colVal, 1.5f * gU);
        }
        txt(dl, fReg(), 14.0f * gU, ImVec2(px + 128 * gU, py + 11 * gU), IM_COL32(148, 151, 159, 255), "Locked, click to get hours");
        {
            ImVec2 c(px + 316 * gU, py + 19.5f * gU);
            dl->AddCircle(ImVec2(c.x - 1.2f * gU, c.y - 1.2f * gU), 4.6f * gU, colVal, 20, 1.6f * gU);
            dl->AddLine(ImVec2(c.x + 2.4f * gU, c.y + 2.4f * gU), ImVec2(c.x + 6.0f * gU, c.y + 6.0f * gU), colVal, 1.6f * gU);
            if (hit(930001, ImVec2(c.x - 13 * gU, c.y - 13 * gU), ImVec2(26 * gU, 26 * gU))) { app.gridOpen = false; app.focusSearch = true; app.search.clear(); }
        }
        {
            ImVec2 c(px + 338 * gU, py + 19.5f * gU);
            dl->AddRect(ImVec2(c.x - 6.5f * gU, c.y - 5.5f * gU), ImVec2(c.x + 6.5f * gU, c.y + 5.5f * gU), colVal, 2.5f * gU, 0, 1.4f * gU);
            dl->AddLine(ImVec2(c.x - 1.8f * gU, c.y - 4.5f * gU), ImVec2(c.x - 1.8f * gU, c.y + 4.5f * gU), colVal, 1.2f * gU);
            dl->AddLine(ImVec2(c.x + 2.2f * gU, c.y - 4.5f * gU), ImVec2(c.x + 2.2f * gU, c.y + 4.5f * gU), colVal, 1.2f * gU);
            if (hit(930002, ImVec2(c.x - 13 * gU, c.y - 13 * gU), ImVec2(26 * gU, 26 * gU))) app.gridOpen = false;
        }
    }
    if (!app.headless) draw_feature_tooltip(app, dl, W, H);
}


// ---------------------------------------------------------------- secondary pages content
static float secondary_page(App& app, ImDrawList* dl, float cx, float cy, float cardW, float cardH, int page) {
    draw_secondary_header(app, dl, cx, cy, page);
    float x0 = cx + 30 * gU, w = cardW - 60 * gU;
    float top = cy + 110 * gU, bottom = cy + cardH - 36 * gU;
    float viewH = bottom - top;
    float& scroll = app.scroll[page];
    ImGuiIO& io = ImGui::GetIO();
    if (app.openDropdown < 0 && inside(U->mouse, ImVec2(x0, top), ImVec2(w, viewH)) && io.MouseWheel != 0.0f) scroll -= io.MouseWheel * 90 * gU;
    if (scroll < 0) scroll = 0;
    txt(dl, fPage(), 22.0f * gU, ImVec2(x0, cy + 76 * gU), CText(), kPageTitle[page]);
    dl->PushClipRect(ImVec2(x0 - 6 * gU, top), ImVec2(x0 + w + 10 * gU, bottom), true);
    float startY = top - scroll;
    float endY = startY;
    ImVec2 o(x0, startY);
    switch (page) {
    case PG_SETTINGS: endY = page_settings(app, dl, o, w, startY, top, bottom); break;
    case PG_COLOURS: endY = page_colours(app, dl, o, w, startY, top, bottom); break;
    case PG_PROFILES: endY = page_profiles(app, dl, o, w, startY, top, bottom); break;
    case PG_VISUALS: endY = page_visuals(app, dl, o, w, startY, top, bottom); break;
    default: break;
    }
    dl->PopClipRect();
    float contentH = endY - startY;
    app.contentH[page] = contentH;
    float maxScroll = std::max(0.0f, contentH - viewH + 8 * gU);
    if (scroll > maxScroll) scroll = maxScroll;
    if (contentH > viewH + 6 * gU) {
        float bh = std::max(30 * gU, viewH * (viewH / contentH));
        float t = scroll / std::max(1.0f, contentH - viewH);
        float by = top + (viewH - bh) * std::min(1.0f, std::max(0.0f, t));
        float bx = x0 + w + 3 * gU;
        rrect(dl, ImVec2(bx, top), ImVec2(bx + 3 * gU, bottom), 1.5f * gU, A(T.white, 18));
        rrect(dl, ImVec2(bx, by), ImVec2(bx + 3 * gU, by + bh), 1.5f * gU, A(T.accent, 170));
    }
    return contentH;
}

// ---------------------------------------------------------------- main frame
void ui_draw(App& app) {
    ImGuiIO& io = ImGui::GetIO();
    float W = io.DisplaySize.x, H = io.DisplaySize.y;
    ui_theme_update(app);
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(W, H));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##infinity", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    UiFrame f;
    f.app = &app; f.dl = dl; f.size = ImVec2(W, H);
    f.dt = io.DeltaTime > 0 ? io.DeltaTime : 0.016f;
    f.mouse = io.MousePos;
    U = &f;
    g_hover_feat = -1;

    if (app.capturing >= 0) {
        if (app.captureCode != -2) ui_finish_capture(app, app.captureCode);
        io.MouseDown[0] = false;
        io.MouseDown[1] = false;
    }

    const float cardW = 816 * gU, cardH = 557 * gU;
    float cx = std::floor((W - cardW) * 0.5f), cy = std::floor((H - cardH) * 0.5f);
    if (cx < 0) cx = 0;
    if (cy < 0) cy = 0;

    if (app.tutorialStep >= 0) {
        g_uiDrawnPage = -2;
        gfx_set_backdrop_rect(app.gfx, 0, 0, W, H);
        dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(12, 13, 15, 255));
        // Original: the dimmed Editing page shows under the wizard panel.
        dl->AddRectFilled(ImVec2(cx, cy), ImVec2(cx + cardW, cy + cardH), IM_COL32(15, 16, 18, 255), 16 * gU);
        rrect(dl, ImVec2(cx, cy), ImVec2(cx + cardW, cy + cardH), 16 * gU, 0, IM_COL32(40, 43, 50, 255), 1.0f);
        draw_topbar(app, dl, cx, cy, cardW, true);
        dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(0, 0, 0, 40));
        draw_tutorial(app, dl, W, H);
        draw_dropdown_popup(f);
        if (app.capturing >= 0) draw_capture_overlay(app, dl, W, H);
        U = nullptr;
        ImGui::End();
        return;
    }

    if (app.gridOpen) {
        g_uiDrawnPage = -3;
        gfx_set_backdrop_rect(app.gfx, 0, 0, W, H);
        draw_grid(app, dl, W, H);
        draw_dropdown_popup(f);
        if (app.capturing >= 0) draw_capture_overlay(app, dl, W, H);
        U = nullptr;
        ImGui::End();
        return;
    }

    gfx_set_backdrop_rect(app.gfx, cx, cy, cx + cardW, cy + cardH);
    // The menu card: original card interior is flat dark (14,15,17); the backdrop effect only shows around the card.
    dl->AddRectFilled(ImVec2(cx, cy), ImVec2(cx + cardW, cy + cardH), IM_COL32(14, 15, 17, 252), 16 * gU);
    rrect(dl, ImVec2(cx, cy), ImVec2(cx + cardW, cy + cardH), 16 * gU, 0, IM_COL32(40, 43, 50, 255), 1.0f);

    int page = app.pageOverride >= 0 ? app.pageOverride : app.page;
    if (page == PG_TUTORIAL) page = PG_EDIT;
    bool overlayPage = (page == PG_COLOURS || page == PG_PROFILES || page == PG_SETTINGS) && app.detailFeat < 0 && app.search.empty() && !app.focusSearch;
    bool visualsPage = (page == PG_VISUALS) && app.detailFeat < 0 && app.search.empty() && !app.focusSearch;
    g_uiDrawnPage = page;
    float x0 = cx + 30 * gU, cw = cardW - 60 * gU;
    draw_topbar(app, dl, cx, cy, cardW, true);

    if (visualsPage) {
        float top = cy + 76 * gU, bottom = cy + cardH - 36 * gU, viewH = bottom - top;
        float& scroll = app.scroll[page];
        ImGuiIO& iof = ImGui::GetIO();
        if (app.openDropdown < 0 && inside(U->mouse, ImVec2(x0, top), ImVec2(cw, viewH)) && iof.MouseWheel != 0.0f) scroll -= iof.MouseWheel * 90 * gU;
        if (scroll < 0) scroll = 0;
        txt(dl, fPage(), 22.0f * gU, ImVec2(x0, top), CText(), "Visuals");
        dl->PushClipRect(ImVec2(x0 - 6 * gU, top), ImVec2(x0 + cw + 10 * gU, bottom), true);
        float endY = page_visuals(app, dl, ImVec2(x0, top - scroll), cw, top - scroll, top, bottom);
        dl->PopClipRect();
        app.contentH[page] = endY - (top - scroll);
        if (app.openDropdown < 0 && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { app.page = PG_EDIT; app.scroll[page] = 0; }
    } else if (overlayPage) {
        // Original frames: Look, Profiles and Automatic tuning open over the Editing page.
        float top = cy + 76 * gU, bottom = cy + cardH - 36 * gU;
        txt(dl, fPage(), 22.0f * gU, ImVec2(x0, top), CText(), kPageTitle[PG_EDIT]);
        int onCount = 0;
        for (const auto& ft : app.feats) if (ft.tab == PG_EDIT && ft.on) ++onCount;
        std::string st = onCount > 0 ? Sf("%d on", onCount) : std::string("All off");
        float sw2 = txt_w(fReg(), 14.5f * gU, st);
        txt(dl, fReg(), 14.5f * gU, ImVec2(x0 + cw - sw2, top + 4 * gU), CDim(), st);
        float listTop = top + 39 * gU;
        dl->PushClipRect(ImVec2(x0 - 6 * gU, listTop), ImVec2(x0 + cw + 10 * gU, bottom), true);
        page_features(app, dl, x0, listTop, cw, listTop, PG_EDIT, listTop, bottom);
        dl->PopClipRect();
        if (app.openDropdown < 0 && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { app.page = PG_EDIT; app.scroll[page] = 0; }
    } else if (!app.search.empty() || app.focusSearch) {
        float top = cy + 104 * gU, bottom = cy + cardH - 40 * gU;
        dl->PushClipRect(ImVec2(x0 - 4 * gU, cy + 60 * gU), ImVec2(x0 + cw + 4 * gU, bottom), true);
        float ch = 0;
        search_page(app, dl, x0, top, cw, ch);
        dl->PopClipRect();
        app.contentH[page] = ch;
        if (app.focusSearch && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            app.focusSearch = false; app.search.clear();
        }
    } else if (app.detailFeat >= 0 && app.detailFeat < (int)app.feats.size()) {
        int parentTab = app.feats[app.detailFeat].tab;
        int parentPage = parentTab == 4 ? PG_AIM : parentTab;
        if (app.feats[app.detailFeat].id == "drag") {
            ImVec2 c(x0 + 5.5f * gU, cy + 86.0f * gU);
            dl->AddLine(ImVec2(c.x + 2.4f * gU, c.y - 4.8f * gU), ImVec2(c.x - 2.4f * gU, c.y), CText(), 2.1f * gU);
            dl->AddLine(ImVec2(c.x - 2.4f * gU, c.y), ImVec2(c.x + 2.4f * gU, c.y + 4.8f * gU), CText(), 2.1f * gU);
            txt(dl, fPage(), 22.0f * gU, ImVec2(x0 + 21 * gU, cy + 76 * gU), CText(), kPageTitle[parentPage]);
            if (hit(330200, ImVec2(x0 - 6 * gU, cy + 72 * gU), ImVec2(40 * gU, 34 * gU))) { app.detailFeat = -1; app.scroll[parentPage] = 0; }
        } else {
            txt(dl, fPage(), 22.0f * gU, ImVec2(x0, cy + 76 * gU), CText(), kPageTitle[parentPage]);
        }
        float top = cy + 110 * gU, bottom = cy + cardH - 36 * gU, viewH = bottom - top;
        float& scroll = app.scroll[parentPage];
        ImGuiIO& iof = ImGui::GetIO();
        if (app.openDropdown < 0 && inside(U->mouse, ImVec2(x0, top), ImVec2(cw, viewH)) && iof.MouseWheel != 0.0f) scroll -= iof.MouseWheel * 90 * gU;
        if (scroll < 0) scroll = 0;
        dl->PushClipRect(ImVec2(x0 - 4 * gU, top), ImVec2(x0 + cw + 8 * gU, bottom), true);
        float endY = detail_card(app, dl, x0, top - scroll, cw, top, bottom);
        dl->PopClipRect();
        float contentH = endY - (top - scroll);
        app.contentH[parentPage] = contentH;
        float maxScroll = std::max(0.0f, contentH - viewH + 10 * gU);
        if (scroll > maxScroll) scroll = maxScroll;
        if (contentH > viewH + 6 * gU) {
            float bh = std::max(30 * gU, viewH * (viewH / contentH));
            float t = scroll / std::max(1.0f, contentH - viewH);
            float by = top + (viewH - bh) * std::min(1.0f, std::max(0.0f, t));
            float bx = x0 + cw + 3 * gU;
            rrect(dl, ImVec2(bx, top), ImVec2(bx + 3 * gU, bottom), 1.5f * gU, A(T.white, 18));
            rrect(dl, ImVec2(bx, by), ImVec2(bx + 3 * gU, by + bh), 1.5f * gU, A(T.accent, 170));
        }
    } else {
        float top = cy + 76 * gU, bottom = cy + cardH - 36 * gU, viewH = bottom - top;
        float& scroll = app.scroll[page];
        ImGuiIO& iof = ImGui::GetIO();
        if (app.openDropdown < 0 && inside(U->mouse, ImVec2(x0, top), ImVec2(cw, viewH)) && iof.MouseWheel != 0.0f) scroll -= iof.MouseWheel * 90 * gU;
        if (scroll < 0) scroll = 0;
        // page title + status on the right
        txt(dl, fPage(), 22.0f * gU, ImVec2(x0, top), CText(), kPageTitle[page]);
        int onCount = 0, pageCount = 0;
        for (const auto& ft : app.feats) if (ft.tab == page && page <= PG_AIM) { ++pageCount; if (ft.on) ++onCount; }
        std::string st;
        if (page < PG_AIM) st = onCount > 0 ? Sf("%d on", onCount) : std::string("All off");
        if (!st.empty()) {
            float sw2 = txt_w(fReg(), 14.5f * gU, st);
            txt(dl, fReg(), 14.5f * gU, ImVec2(x0 + cw - sw2, top + 4 * gU), CDim(), st);
        }
        float listTop = top + 39 * gU;
        float startY = listTop - scroll, endY = startY;
        if (page == PG_KEYS) keys_page::keys_draw_hint(app, dl, x0, top, cw);
        dl->PushClipRect(ImVec2(x0 - 6 * gU, listTop), ImVec2(x0 + cw + 10 * gU, bottom), true);
        if (page == PG_AIM) endY = aim_page(app, dl, x0, top, cw, listTop, listTop, bottom);
        else if (page == PG_KEYS) endY = keys_page::keys_page_draw(app, dl, x0, top, cw, listTop, listTop, bottom);
        else endY = page_features(app, dl, x0, listTop, cw, startY, page, listTop, bottom);
        dl->PopClipRect();
        float contentH = endY - startY;
        app.contentH[page] = contentH;
        float maxScroll = std::max(0.0f, contentH - viewH + 44 * gU);
        if (scroll > maxScroll) scroll = maxScroll;
        if (contentH > viewH - 30 * gU) {
            float bh = std::max(30 * gU, viewH * (viewH / std::max(1.0f, contentH + 44 * gU)));
            float t = scroll / std::max(1.0f, maxScroll);
            float by = listTop + (bottom - listTop - bh) * std::min(1.0f, std::max(0.0f, t));
            float bx = x0 + cw + 3 * gU;
            rrect(dl, ImVec2(bx, listTop), ImVec2(bx + 3 * gU, bottom), 1.5f * gU, A(T.white, 18));
            rrect(dl, ImVec2(bx, by), ImVec2(bx + 3 * gU, by + bh), 1.5f * gU, A(T.accent, 170));
        }
    }

    // bottom hint bar (inside the card, original position y = card bottom - 31)
    {
        std::string hint;
        if (app.lockedHint) hint = "Locked, click to get hours";
        else if (app.eng.running) hint = Sf("%s is running. %s opens and closes this menu.", key_name(app.binds[B_Toggle]).c_str(), key_name(app.menuKey).c_str());
        else hint = Sf("%s opens and closes this menu.", key_name(app.menuKey).c_str());
        float hw = txt_w(fReg(), 15.0f * gU, hint);
        txt(dl, fReg(), 15.0f * gU, ImVec2(cx + cardW * 0.5f - hw * 0.5f, cy + cardH - 33 * gU), CDim(), hint);
    }

    if (overlayPage) {
        if (page == PG_COLOURS) draw_look_popover(app, dl, cx, cy);
        else if (page == PG_PROFILES) draw_profiles_popover(app, dl, cx, cy);
        else if (page == PG_SETTINGS) draw_tuning_modal(app, dl, W, H, cx, cy);
    }
    draw_feature_tooltip(app, dl, W, H);
    if (app.menuPopupOpen) draw_infinity_popup(app, dl, W, H);
    draw_dropdown_popup(f);
    if (app.capturing >= 0) draw_capture_overlay(app, dl, W, H);

    if (!app.toast.empty() && app.now < app.toastUntil) {
        float a = 1.0f;
        float left = (float)(app.toastUntil - app.now);
        if (left < 350.0f) a = std::max(0.0f, left / 350.0f);
        float tw = txt_w(fMed(), 13 * gU, app.toast) + 40 * gU;
        ImVec2 p((W - tw) * 0.5f, H - 62 * gU);
        rrect(dl, p, p + ImVec2(tw, 36 * gU), 18 * gU, IM_COL32(30, 31, 37, (int)(248 * a)), A(T.cardLine, (int)(255 * a)));
        txt(dl, fMed(), 13 * gU, ImVec2(p.x + 20 * gU, p.y + 8.5f * gU), A(T.text, (int)(255 * a)), app.toast);
    }

    U = nullptr;
    ImGui::End();
}
