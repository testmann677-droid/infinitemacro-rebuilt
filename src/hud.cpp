// "Visuals over the game": original HUD — watermark pill (top-left), macro list (top-right),
// key + mouse cluster (bottom-left) and ribbon. Drawn over the desktop while the menu is closed.
#include "ui_internal.h"
#include "ui_render.h"
#include <cmath>
#include <algorithm>
#include <cstring>

namespace {

bool key_down(int code) {
    if (code <= 0) return false;
    UINT vk = MapVirtualKeyW((UINT)(code & 0xFF), MAPVK_VSC_TO_VK_EX);
    if (code & 0x100) vk = (code & 0xFF) == 0x52 ? VK_INSERT : vk;
    if ((code & 0xFF) == 0x52 && (code & 0x100)) vk = VK_INSERT;
    if (!vk) return false;
    return (GetAsyncKeyState((int)vk) & 0x8000) != 0;
}

} // namespace

void hud_draw(App& app, float W, float H) {
    ui_theme_update(app);
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(W, H));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##hud", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleVar();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    UiFrame f;
    f.app = &app; f.dl = dl; f.size = ImVec2(W, H);
    f.dt = io.DeltaTime > 0 ? io.DeltaTime : 0.016f;
    f.mouse = io.MousePos;
    U = &f;

    const HudSettings& hs = app.cfg.hud;
    const HudLook& lk = hs.look;
    float S = std::max(0.6f, std::min(1.6f, lk.size / 100.f));
    ImU32 textCol = IM_COL32(234, 235, 238, 255);
    ImU32 acc = T.accent;
    int onCount = 0;
    for (const auto& ft : app.feats) if (ft.on) ++onCount;

    // ---------------- watermark pill (top-left, abs (19,20)-(331,53))
    if (hs.watermark) {
        float x = 19 * S, y = 20 * S, h = 33 * S;
        rrect(dl, ImVec2(x, y), ImVec2(x + 312 * S, y + h), 16.5f * S, IM_COL32(22, 21, 30, 200), IM_COL32(92, 96, 112, 120), 1.0f * S);
        rrect(dl, ImVec2(x + 5 * S, y + 4 * S), ImVec2(x + 29 * S, y + 28 * S), 7.5f * S, IM_COL32(66, 68, 72, 200), IM_COL32(160, 164, 170, 255), 1.8f * S);
        ui_logo(dl, ImVec2(x + 17 * S, y + 16 * S), 7.6f * S, IM_COL32(240, 241, 243, 255), 1.9f * S);
        std::string resp = Sf("%.0f \xc2\xb5s", engine_resp_us());
        SYSTEMTIME st; GetLocalTime(&st);
        std::string clock = Sf("%02d:%02d", (int)st.wHour, (int)st.wMinute);
        std::string tokens[5] = { "Infinity", onCount == 0 ? "Paused" : "Active", "0 cps", resp, clock };
        float tx = x + 37 * S;
        float cyy = y + h * 0.5f;
        for (int i = 0; i < 5; ++i) {
            if (i > 0) {
                dl->AddCircleFilled(ImVec2(tx + 6 * S, cyy), 1.6f * S, IM_COL32(140, 143, 151, 200), 10);
                tx += 12 * S;
            }
            float fs = (i == 0 ? 15.0f : 14.5f) * S;
            txt(dl, FnRegular(), fs, ImVec2(tx, cyy - fs * 0.62f), textCol, tokens[i].c_str());
            tx += txt_w(FnRegular(), fs, tokens[i].c_str());
        }
    }

    // ---------------- macro list (top-right, right edge 1005, rows y=15,42,69 pitch 27)
    if (hs.list) {
        struct MR { std::string title; std::vector<std::string> keys; };
        auto keyLabel = [&](int code) -> std::string {
            std::string n = key_name(code);
            if (n == "LButton") return "LMB";
            if (n == "RButton") return "RMB";
            if (n == "MButton") return "MMB";
            if (n == "L Alt") return "Alt";
            if (n == "L Shift") return "Shift";
            if (n == "L Ctrl") return "Ctrl";
            return n;
        };
        std::vector<MR> mrs;
        const char* order[] = { "instabuild", "crouchpeek", "drag", "single", "double", "simple", "quickreset", "assist", "prefire", "retake", "clicksprint", "mantle", "antiaim", "pullout", "quickfire", "fastheal", "pickup", "combo", "dynamic" };
        for (const char* id : order) {
            for (const auto& ft : app.feats) {
                if (!ft.on || ft.id != id) continue;
                MR r; r.title = ft.title;
                if (ft.id == "instabuild") {
                    const int bs[4] = { B_Wall, B_Stairs, B_Floor, B_Cone };
                    for (int b : bs) { std::string k = keyLabel(app.binds[b]); if (!k.empty()) r.keys.push_back(k); }
                } else if (ft.id == "crouchpeek") {
                    r.keys.push_back("LMB");
                } else if (ft.id == "drag") {
                    int t = ft.trigger >= 0 ? app.binds[ft.trigger] : app.binds[B_Edit];
                    std::string k = keyLabel(t);
                    if (!k.empty()) r.keys.push_back(k);
                    if (app.binds[B_LookKey]) r.keys.push_back(keyLabel(app.binds[B_LookKey]));
                } else if (ft.trigger >= 0 && ft.trigger < B_COUNT) {
                    std::string k = keyLabel(app.binds[ft.trigger]);
                    if (!k.empty()) r.keys.push_back(k);
                }
                if (!r.keys.empty()) mrs.push_back(r);
            }
        }
        float right = 1005 * S;
        float fs = 14.0f * S;
        float capH = 18 * S, capGap = 3 * S;
        for (int i = 0; i < (int)mrs.size() && i < 8; ++i) {
            float ty = (15.0f + 27.0f * (float)i) * S, bh = 30 * S;
            float tw = txt_w(FnRegular(), fs, mrs[i].title.c_str());
            float capsW = 0;
            for (const auto& k : mrs[i].keys) capsW += std::max(capH, txt_w(FnSmall(), 12.5f * S, k.c_str()) + 10 * S) + capGap;
            capsW -= capGap;
            float total = 10 * S + tw + 7 * S + capsW + 9 * S;
            float bx = right - total;
            rrect(dl, ImVec2(bx, ty), ImVec2(right, ty + bh), 10 * S, IM_COL32(21, 20, 29, 205), IM_COL32(96, 92, 120, 90), 1.0f * S);
            txt(dl, FnRegular(), fs, ImVec2(bx + 10 * S, ty + bh * 0.5f - fs * 0.62f), textCol, mrs[i].title.c_str());
            float kx = bx + 10 * S + tw + 7 * S;
            for (const auto& k : mrs[i].keys) {
                float kw = std::max(capH, txt_w(FnSmall(), 12.5f * S, k.c_str()) + 10 * S);
                float ky = ty + (bh - capH) * 0.5f;
                rrect(dl, ImVec2(kx, ky), ImVec2(kx + kw, ky + capH), 4 * S, IM_COL32(51, 49, 61, 235), IM_COL32(86, 83, 100, 130), 1.0f * S);
                float lw = txt_w(FnSmall(), 12.5f * S, k.c_str());
                txt(dl, FnSmall(), 12.5f * S, ImVec2(kx + (kw - lw) * 0.5f, ty + bh * 0.5f - 7.3f * S), IM_COL32(236, 237, 239, 255), k.c_str());
                kx += kw + capGap;
            }
        }
    }

    // ---------------- key + mouse cluster (bottom-left, anchored at H - 257)
    if (hs.keys || hs.mouse) {
        float x = 17 * S, y = H - 266 * S;
        float ks = 37 * S, vgap = 8 * S, hgap = 3 * S;
        auto key = [&](float kx, float ky, float kw, float kh, const char* label, bool down, float fs) {
            rrect(dl, ImVec2(kx, ky), ImVec2(kx + kw, ky + kh), 9 * S, down ? IM_COL32(62, 58, 82, 240) : IM_COL32(25, 27, 38, 235), IM_COL32(74, 77, 92, 160), 1.2f * S);
            dl->AddLine(ImVec2(kx + 5 * S, ky + 1.8f * S), ImVec2(kx + kw - 5 * S, ky + 1.8f * S), IM_COL32(132, 136, 156, 80), 1.0f * S);
            if (label[0]) {
                float tw = txt_w(FnMedium(), fs, label);
                txt(dl, FnMedium(), fs, ImVec2(kx + (kw - tw) * 0.5f, ky + kh * 0.5f - fs * 0.62f), IM_COL32(236, 237, 239, 255), label);
            }
        };
        const float kfs = 15.0f * S;
        key(x + ks + hgap, y, ks, ks, "W", key_down(0x11), kfs);
        key(x, y + ks + vgap, ks, ks, "A", key_down(0x1E), kfs);
        key(x + ks + hgap, y + ks + vgap, ks, ks, "S", key_down(0x1F), kfs);
        key(x + 2 * (ks + hgap), y + ks + vgap, ks, ks, "D", key_down(0x20), kfs);
        key(x, y + 2 * (ks + vgap), 108 * S, ks, "", key_down(0x39), kfs);
        if (hs.mouse) {
            float mx = x + 92 * S, my = y + 22 * S, mw = 63 * S, mh = 83 * S;
            // body: slightly translucent so the D key reads through
            rrect(dl, ImVec2(mx, my), ImVec2(mx + mw, my + mh), 28 * S, IM_COL32(22, 23, 29, 200), IM_COL32(88, 91, 104, 190), 1.4f * S);
            dl->AddLine(ImVec2(mx + mw * 0.5f, my + 5 * S), ImVec2(mx + mw * 0.5f, my + 32 * S), IM_COL32(92, 95, 108, 170), 1.3f * S);
            dl->AddLine(ImVec2(mx + 4 * S, my + 32 * S), ImVec2(mx + mw - 4 * S, my + 32 * S), IM_COL32(92, 95, 108, 170), 1.3f * S);
            rrect(dl, ImVec2(mx + mw * 0.5f - 4 * S, my + 11 * S), ImVec2(mx + mw * 0.5f + 4 * S, my + 29 * S), 4 * S, IM_COL32(30, 31, 39, 230), IM_COL32(104, 107, 120, 200), 1.2f * S);
            rrect(dl, ImVec2(mx - 5 * S, my + 20 * S), ImVec2(mx + 2 * S, my + 38 * S), 3.5f * S, IM_COL32(22, 23, 29, 220), IM_COL32(88, 91, 104, 190), 1.2f * S);
            rrect(dl, ImVec2(mx - 5 * S, my + 43 * S), ImVec2(mx + 2 * S, my + 61 * S), 3.5f * S, IM_COL32(22, 23, 29, 220), IM_COL32(88, 91, 104, 190), 1.2f * S);
            dl->AddCircleFilled(ImVec2(x + 131 * S, y + 71 * S), 10.5f * S, acc, 32);
            txt(dl, FnRegular(), 13.5f * S, ImVec2(x + 110 * S, y + 110 * S), IM_COL32(236, 237, 239, 255), "0 cps");
        }
    }

    // ---------------- ribbon (thin accent line along the top)
    if (hs.ribbon) {
        float rw = 300 * S, rh = 3 * S, rad = 1.5f * S;
        float x = (W - rw) * 0.5f, y = 8 * S;
        double tsec = app.now / 1000.0;
        float ph = (float)(std::sin(tsec * 1.4) * 0.5 + 0.5);
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + rw, y + rh), IM_COL32(236, 237, 239, 24), rad);
        float fill = 0.25f + 0.5f * ph + 0.25f * lk.flow / 100.f;
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + rw * std::min(1.f, fill), y + rh), T.accent, rad);
    }

    // Edit assist: outline the tiles it found ("Show what it sees").
    {
        int ai = feature_index(app, "assist");
        if (ai >= 0 && app.feats[ai].on && app.feats[ai].val("show") > 0.5f) {
            AssistTileView tv[9];
            int n = assist_copy_active(tv, 9);
            if (n > 0 && std::fabs(W - GetSystemMetrics(SM_CXSCREEN)) < 2.0f && std::fabs(H - GetSystemMetrics(SM_CYSCREEN)) < 2.0f) {
                unsigned pc = (unsigned)(std::max(0.0f, std::min(16777215.0f, app.feats[ai].val("colour"))) + 0.5f);
                ImU32 col = IM_COL32((pc >> 16) & 255, (pc >> 8) & 255, pc & 255, 235);
                for (int i = 0; i < n; ++i) {
                    ImVec2 a(tv[i].x0, tv[i].y0), b(tv[i].x1, tv[i].y1);
                    dl->AddRect(a, b, col, 3.0f, 0, 2.4f);
                }
            }
        }
    }

    U = nullptr;
    ImGui::End();
}
