// Real-desktop macro tests: inject TEST-tagged OS input through the real hooks, watch the real outputs.
#include "desktop_test.h"
#include <cstdarg>
#include <mutex>
#include <cmath>
#include <algorithm>

static std::mutex g_tmu;
static std::vector<std::pair<int, bool>> g_tr;

static void tr_cb(int code, bool down) {
    std::lock_guard<std::mutex> lk(g_tmu);
    g_tr.push_back({ code, down });
}

void desk_trace_start() { engine_set_trace(&tr_cb); engine_set_test_inject(true); }
void desk_trace_clear() { std::lock_guard<std::mutex> lk(g_tmu); g_tr.clear(); }

int desk_trace_count(int code, bool down) {
    std::lock_guard<std::mutex> lk(g_tmu);
    int n = 0;
    for (auto& e : g_tr) if (e.first == code && e.second == down) ++n;
    return n;
}

int desk_trace_count_any(int code) { return desk_trace_count(code, true) + desk_trace_count(code, false); }

std::string desk_trace_summary() {
    std::lock_guard<std::mutex> lk(g_tmu);
    std::string out;
    for (auto& e : g_tr) {
        char b[16];
        snprintf(b, sizeof(b), "%X%s ", e.first, e.second ? "+" : "-");
        out += b;
    }
    return out.empty() ? std::string("(no output)") : out;
}

void desk_key(int code, bool down) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = (WORD)(code & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((code & 0x100) ? KEYEVENTF_EXTENDEDKEY : 0) | (down ? 0 : KEYEVENTF_KEYUP);
    in.ki.dwExtraInfo = kTestTag;
    SendInput(1, &in, sizeof(in));
}

void desk_tap(int code, int holdMs) {
    desk_key(code, true);
    Sleep(holdMs);
    desk_key(code, false);
}

void desk_mouse_btn(bool down) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;
    in.mi.dwExtraInfo = kTestTag;
    SendInput(1, &in, sizeof(in));
}

void desk_move_abs(int x, int y) { SetCursorPos(x, y); }

void desk_move_rel(int dx, int dy) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    in.mi.dx = dx;
    in.mi.dy = dy;
    in.mi.dwExtraInfo = kTestTag;
    SendInput(1, &in, sizeof(in));
}

namespace {

std::vector<int> g_defBinds;

std::string keyName(int code) { return key_name(code); }

void pauseEngine(DeskTest& t) {
    Engine& e = t.app->eng;
    { std::lock_guard<std::mutex> lk(e.mu); engine_release_all(e); }
    Sleep(45);
    desk_trace_clear();
}

void prep(DeskTest& t, const char* id, std::initializer_list<std::pair<const char*, float>> sv = {}) {
    App& app = *t.app;
    pauseEngine(t);
    for (auto& f : app.feats) f.on = false;
    app.binds = g_defBinds;
    app.combo.clear();
    if (id) {
        int i = feature_index(app, id);
        if (i >= 0) {
            app.feats[i].on = true;
            for (auto& kv : sv) {
                auto it = app.feats[i].sv.find(kv.first);
                if (it != app.feats[i].sv.end()) it->second = kv.second;
            }
        }
    }
    engine_refresh_aim(app.eng);
}

std::string titleOf(const App& app, const char* id) {
    int i = feature_index(app, id);
    return i >= 0 ? app.feats[i].title : std::string(id);
}

LRESULT CALLBACK tile_wnd_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        HBRUSH br = CreateSolidBrush(RGB(20, 153, 242));
        FillRect(dc, &ps.rcPaint, br);
        DeleteObject(br);
        EndPaint(h, &ps);
        return 0;
    }
    if (m == WM_ERASEBKGND) return 1;
    return DefWindowProcW(h, m, w, l);
}

LRESULT CALLBACK pad_wnd_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        HBRUSH br = CreateSolidBrush(RGB(40, 40, 40));
        FillRect(dc, &ps.rcPaint, br);
        DeleteObject(br);
        EndPaint(h, &ps);
        return 0;
    }
    if (m == WM_ERASEBKGND) return 1;
    return DefWindowProcW(h, m, w, l);
}

HWND make_click_pad(int x, int y, int w, int h) {
    static bool reg = false;
    HINSTANCE hi = GetModuleHandleW(nullptr);
    if (!reg) {
        WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = pad_wnd_proc; wc.hInstance = hi; wc.lpszClassName = L"InfinityDeskPad";
        RegisterClassExW(&wc); reg = true;
    }
    HWND hw = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"InfinityDeskPad", L"", WS_POPUP | WS_VISIBLE,
                              x, y, w, h, nullptr, nullptr, hi, nullptr);
    if (hw) { ShowWindow(hw, SW_SHOWNOACTIVATE); UpdateWindow(hw); }
    return hw;
}

HWND make_test_tile(int x, int y, int w, int h) {
    static bool reg = false;
    HINSTANCE hi = GetModuleHandleW(nullptr);
    if (!reg) {
        WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = tile_wnd_proc; wc.hInstance = hi; wc.lpszClassName = L"InfinityDeskTile";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        RegisterClassExW(&wc); reg = true;
    }
    HWND hw = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"InfinityDeskTile", L"", WS_POPUP | WS_VISIBLE,
                              x, y, w, h, nullptr, nullptr, hi, nullptr);
    if (hw) { ShowWindow(hw, SW_SHOWNOACTIVATE); UpdateWindow(hw); }
    return hw;
}

} // namespace

void desk_macro_tests(DeskTest& t) {
    App& app = *t.app;
    g_defBinds = app.binds;
    desk_set_light_pump(true);
    const int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    const int parkX = sw - 160, parkY = 300;   // empty wallpaper for the quick reset click
    const int clickX = sw - 24, clickY = 420;  // right wallpaper strip, clear of shell flyouts and icons
    SetCursorPos(clickX, clickY);
    Sleep(150);
    desk_trace_start();
    engine_set_running(app, true);
    Sleep(350);
    pauseEngine(t);

    // ---- Editing ----------------------------------------------------------
    {
        prep(t, "drag");
        desk_key(0x2E, true); Sleep(70); desk_key(0x2E, false); Sleep(140);
        int sd = desk_trace_count(0x18, true), su = desk_trace_count(0x18, false);
        t.macro(titleOf(app, "drag"), sd == 1 && su == 1,
            dt_fmt("Edit key C sent: Select (O) output saw %d down, %d up.", sd, su));
    }
    {
        int ed = 0, eu = 0, sd = 0, su = 0;
        for (int attempt = 0; attempt < 3; ++attempt) {
            prep(t, "single");
            desk_tap(0x2E, 30); Sleep(180);
            ed = desk_trace_count(0x2E, true); eu = desk_trace_count(0x2E, false);
            sd = desk_trace_count(0x18, true); su = desk_trace_count(0x18, false);
            if (ed == 2 && eu == 2 && sd == 1 && su == 1) break;
            Sleep(260);
        }
        t.macro(titleOf(app, "single"), ed == 2 && eu == 2 && sd == 1 && su == 1,
            dt_fmt("Edit key C tapped: Edit (C) %d down/%d up, Select (O) %d down/%d up.", ed, eu, sd, su));
    }
    {
        prep(t, "double");
        desk_key(0x2E, true); Sleep(350); desk_key(0x2E, false); Sleep(220);
        int ed = desk_trace_count(0x2E, true), sd = desk_trace_count(0x18, true);
        std::string tr = desk_trace_summary();
        t.macro(titleOf(app, "double"), ed >= 4 && sd >= 2,
            dt_fmt("Edit key C held 350 ms: Edit (C) %d down, Select (O) %d down. Output trace: %s", ed, sd, tr.c_str()));
    }
    {
        prep(t, "simple");
        desk_key(0x2E, true); Sleep(130); desk_key(0x2E, false); Sleep(140);
        int ed = desk_trace_count(0x2E, true);
        t.macro(titleOf(app, "simple"), ed >= 2, dt_fmt("Edit key C held 130 ms: Edit (C) %d down.", ed));
    }
    {
        prep(t, "quickreset");
        desk_tap(0x3D, 25); Sleep(260);
        int ed = desk_trace_count(0x2E, true), rd = desk_trace_count(0x202, true), ru = desk_trace_count(0x202, false);
        t.macro(titleOf(app, "quickreset"), ed == 2 && rd == 1 && ru == 1,
            dt_fmt("Quick reset key F3 tapped: Edit (C) %d down, Reset (RMB) %d down/%d up.", ed, rd, ru));
        // The reset click lands on the desktop and opens the desktop menu; close it with a real Escape tap.
        desk_tap(0x01, 30); Sleep(140);
    }
    {
        prep(t, "assist");
        int di = feature_index(app, "drag");
        if (di >= 0) app.feats[di].on = true; // drag edit holds while C is held; assist scales the mouse during it
        int ai = feature_index(app, "assist");
        if (ai >= 0) {
            FeatureDef& af = app.feats[ai];
            af.sv["boost"] = 35.0f; af.sv["brake"] = 40.0f; af.sv["reach"] = 600.0f;
            af.sv["trust"] = 1500.0f; af.sv["lag"] = 12.0f; af.sv["colour"] = 1350130.0f; // RGB(20,153,242)
            af.sv["show"] = 1.0f; af.sv["skipMe"] = 1.0f;
        }
        int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
        int tileX = 300, tileY = sh / 2 - 84, tileS = 96; // 1024x768 -> (300, 300), left of the crosshair so "away" is to the right where no blue tiles sit
        HWND tile = make_test_tile(tileX, tileY, tileS, tileS);
        Sleep(180);
        int startX = tileX + 180, startY = tileY + tileS / 2; // (480, 348)
        SetCursorPos(startX, startY);
        Sleep(120);
        desk_move_rel(1, 0); Sleep(70); desk_move_rel(-1, 0); Sleep(100);
        desk_trace_clear();
        assist_stats_reset();
        desk_key(0x2E, true); // real Edit key C down through the hook: drag edit starts
        Sleep(260);
        AssistStatsView st0; assist_stats(&st0);
        int before = desk_trace_count(0x2FE, true);
        for (int i = 0; i < 3; ++i) { desk_move_rel(-8, 0); Sleep(45); }
        Sleep(120);
        int toward = desk_trace_count(0x2FE, true) - before;
        AssistStatsView st1; assist_stats(&st1);
        int beforeAway = desk_trace_count(0x2FE, true);
        desk_move_rel(8, 0); Sleep(60); desk_move_rel(8, 0); Sleep(90);
        int away = desk_trace_count(0x2FE, true) - beforeAway;
        desk_key(0x2E, false);
        Sleep(240);
        int beforeAfter = desk_trace_count(0x2FE, true);
        desk_move_rel(8, 0); Sleep(90);
        int after = desk_trace_count(0x2FE, true) - beforeAfter;
        if (tile) DestroyWindow(tile);
        SetCursorPos(clickX, clickY); // right wallpaper strip for the click tests that follow
        Sleep(120);
        bool pass = st0.tilesSeen >= 1 && toward >= 2 && std::abs(st1.lastOutDx) > std::abs(st1.lastInDx) &&
                    std::abs(st1.lastOutDy) == std::abs(st1.lastInDy) &&
                    ((st1.lastOutDx > 0) == (st1.lastInDx > 0)) && st1.lastScalePct == 135 && away == 0 && after == 0;
        std::string tr = desk_trace_summary();
        t.macro(titleOf(app, "assist"), pass,
            dt_fmt("Drag edit key C held over a blue 96x96 test tile at (%d,%d): tile finder saw %d tile(s); 3 real moves of -8,0 px toward the tile gave %d scaled mouse moves, last %d,%d -> %d,%d px (scale %d %%, boost 35 %%); 2 moves away and 1 after release gave %d and %d scaled moves. Output trace: %s",
                   tileX, tileY, st0.tilesSeen, toward, st1.lastInDx, st1.lastInDy, st1.lastOutDx, st1.lastOutDy, st1.lastScalePct, away, after, tr.c_str()));
    }

    // ---- Building ---------------------------------------------------------
    {
        prep(t, "instabuild");
        desk_key(0x10, true);
        for (int i = 0; i < 40 && desk_trace_count(0x201, true) == 0; ++i) Sleep(25);
        Sleep(80);
        desk_key(0x10, false); Sleep(180);
        int pd = desk_trace_count(0x201, true), pu = desk_trace_count(0x201, false);
        t.macro(titleOf(app, "instabuild"), pd >= 1 && pu >= 1,
            dt_fmt("Wall key Q held until Place went down: Place (LMB) %d down/%d up.", pd, pu));
    }
    {
        prep(t, "prefire");
        desk_tap(0x3E, 25); Sleep(420);
        int fd = desk_trace_count(0x201, true), wd = desk_trace_count(0x10, true);
        t.macro(titleOf(app, "prefire"), fd == 2 && wd == 1,
            dt_fmt("Prefire key F4 tapped: Fire/Place (LMB) %d down, Wall (Q) %d down.", fd, wd));
    }
    {
        prep(t, "retake");
        desk_tap(0x3F, 25); Sleep(480);
        int fd = desk_trace_count(0x201, true), wd = desk_trace_count(0x10, true);
        t.macro(titleOf(app, "retake"), fd == 2 && wd == 1,
            dt_fmt("Retake key F5 tapped: Fire/Place (LMB) %d down, Wall (Q) %d down.", fd, wd));
    }

    // ---- Movement ---------------------------------------------------------
    {
        prep(t, "clicksprint");
        desk_mouse_btn(true); Sleep(45); desk_mouse_btn(false); Sleep(200);
        int sp = desk_trace_count(0x2A, true);
        t.macro(titleOf(app, "clicksprint"), sp >= 1, dt_fmt("Left click sent: Sprint (LShift) %d down.", sp));
    }
    {
        prep(t, "mantle");
        desk_key(0x40, true); Sleep(280); desk_key(0x40, false); Sleep(120);
        int jd = desk_trace_count(0x39, true);
        t.macro(titleOf(app, "mantle"), jd >= 2, dt_fmt("Mantle key F6 held 280 ms: Jump (Space) %d down.", jd));
    }
    {
        prep(t, "crouchpeek");
        desk_mouse_btn(true); Sleep(45); desk_mouse_btn(false); Sleep(260);
        int cd = desk_trace_count(0x1D, true);
        t.macro(titleOf(app, "crouchpeek"), cd >= 2, dt_fmt("Left click sent: Crouch (LCtrl) %d down.", cd));
    }
    {
        prep(t, "antiaim");
        desk_key(0x1D, true); Sleep(200); desk_key(0x1D, false); Sleep(140);
        int cd = desk_trace_count(0x1D, true);
        t.macro(titleOf(app, "antiaim"), cd >= 2, dt_fmt("Crouch key LCtrl held 200 ms: Crouch (LCtrl) %d down.", cd));
    }

    // ---- Utility ----------------------------------------------------------
    {
        prep(t, "pullout");
        int qi = feature_index(app, "quickreset");
        if (qi >= 0) app.feats[qi].on = true;
        desk_tap(0x3D, 25); Sleep(520);
        int pk = desk_trace_count(0x02, true);
        t.macro(titleOf(app, "pullout"), pk == 1,
            dt_fmt("Quick reset finished with Weapon Pullout on: Pickaxe slot (1) %d down.", pk));
    }
    {
        prep(t, "quickfire");
        desk_key(0x41, true); Sleep(200); desk_key(0x41, false); Sleep(350);
        int pk = desk_trace_count(0x02, true), sg = desk_trace_count(0x03, true);
        int fd = desk_trace_count(0x201, true), fu = desk_trace_count(0x201, false);
        t.macro(titleOf(app, "quickfire"), pk == 1 && sg == 1 && fd == 1 && fu == 1,
            dt_fmt("Quick Fire key F7 held 200 ms: Pickaxe (1) %d down, Shotgun (2) %d down, Fire (LMB) %d down/%d up.", pk, sg, fd, fu));
    }
    {
        prep(t, "fastheal");
        desk_tap(0x43, 25); Sleep(320);
        int hs = desk_trace_count(0x05, true), fd = desk_trace_count(0x201, true);
        t.macro(titleOf(app, "fastheal"), hs == 1 && fd == 1,
            dt_fmt("Heal key F9 tapped: Heal slot (4) %d down, Fire (LMB) %d down.", hs, fd));
    }
    {
        prep(t, "pickup");
        desk_key(0x44, true); Sleep(190); desk_key(0x44, false); Sleep(140);
        int id = desk_trace_count(0x22, true);
        Sleep(220);
        int idAfter = desk_trace_count(0x22, true);
        t.macro(titleOf(app, "pickup"), id >= 3 && idAfter == id,
            dt_fmt("Pickup key F10 held 190 ms: Interact (G) %d down, %d after release (stops).", id, idAfter));
    }
    {
        prep(t, "combo", { { "repeat", 1.0f }, { "pause", 700.0f } });
        app.binds[B_ComboKey] = 0x14; // T
        app.combo.push_back({ 0.0f, 0x12, true });
        app.combo.push_back({ 40.0f, 0x12, false });
        app.combo.push_back({ 90.0f, 0x10, true });
        app.combo.push_back({ 130.0f, 0x10, false });
        desk_tap(0x14, 30); Sleep(280);
        int wd = desk_trace_count(0x12, true), fd = desk_trace_count(0x10, true);
        desk_tap(0x14, 30); Sleep(780);
        int wd2 = desk_trace_count(0x12, true);
        std::string tr = desk_trace_summary();
        t.macro(titleOf(app, "combo"), wd == 1 && fd == 1 && wd2 == 1,
            dt_fmt("Combo key T tapped (4 recorded keys: E down/up, Q down/up): E key %d down, Q key %d down; after second tap %d (stopped). Output trace: %s", wd, fd, wd2, tr.c_str()));
    }
    {
        prep(t, "dynamic");
        app.binds[B_AimKey] = 0x38; // Left Alt
        engine_refresh_aim(app.eng);
        desk_trace_clear();
        desk_move_abs(sw / 2, (int)(sh * 0.9));
        Sleep(120);
        desk_key(0x38, true); Sleep(80);
        desk_move_rel(12, 5); Sleep(70);
        desk_move_rel(6, 3); Sleep(70);
        desk_move_rel(4, 2); Sleep(90);
        desk_key(0x38, false); Sleep(80);
        int mv = desk_trace_count(0x2FF, true);
        UINT vk = MapVirtualKeyW(0x38, MAPVK_VSC_TO_VK_EX);
        bool aim = app.eng.aimActive;
        std::string tr = desk_trace_summary();
        t.macro(titleOf(app, "dynamic"), mv >= 1,
            dt_fmt("Aim key LAlt held with relative mouse moves (+12,+5 then +6,+3 then +4,+2): aimActive=%d, LAlt vk=0x%X, scaled mouse move outputs=%d. Output trace: %s", aim ? 1 : 0, vk, mv, tr.c_str()));
    }

    // cleanup
    pauseEngine(t);
    for (auto& f : app.feats) f.on = false;
    app.binds = g_defBinds;
    app.combo.clear();
    engine_refresh_aim(app.eng);
    desk_trace_clear();
    SetCursorPos(sw - 16, 200);
    Sleep(120);
}
