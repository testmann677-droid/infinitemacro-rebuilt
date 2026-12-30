// Offscreen screenshot harness (--screenshots <dir>) and logic self-test (--selftest).
#include "app.h"
#include "imgui.h"
#include <objbase.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <initializer_list>

// ---------------------------------------------------------------- demo state for shots
void demo_setup(App& app) {
    app.cfg.effect = 8;
    app.cfg.effectLevel = 100;
    app.cfg.effectSpeed = 200;
    app.cfg.tutorial = -1;
    app.activeProfile = "Default";
    for (auto& f : app.feats) f.on = false;
    int drag = feature_index(app, "drag"), ib = feature_index(app, "instabuild");
    if (drag >= 0) { app.feats[drag].on = true; app.feats[drag].sv["delay"] = 15; app.feats[drag].sv["minHold"] = 1; app.feats[drag].sv["release"] = 0; }
    if (ib >= 0) app.feats[ib].on = true;
    app.eng.running = false;
    app.lockedHint = true;
    app.scroll[PG_EDIT] = 0;
}

// ---------------------------------------------------------------- selftest
namespace {

int g_fail = 0;
int g_pass = 0;
FILE* g_log = nullptr;

void out(const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    fputs(buf, stdout);
    fputc('\n', stdout);
    if (g_log) { fputs(buf, g_log); fputc('\n', g_log); }
}

void check(bool ok, const char* name) {
    out("%s: %s", ok ? "PASS" : "FAIL", name);
    if (ok) ++g_pass; else ++g_fail;
}

App* new_test_app() {
    App* a = new App();
    config_defaults(a->cfg, a->feats, a->binds, a->menuKey);
    engine_init(a->eng, a, true);
    a->eng.running = true;
    return a;
}

void enable(App& a, const char* id, std::initializer_list<std::pair<const char*, float>> sv = {}) {
    int i = feature_index(a, id);
    if (i < 0) return;
    a.feats[i].on = true;
    for (const auto& kv : sv) a.feats[i].sv[kv.first] = kv.second;
}

int count_sent(const App& a, int code, bool down) {
    int n = 0;
    for (const auto& s : a.eng.sent) if (s.first == code && s.second == down) ++n;
    return n;
}

int index_of(const App& a, int code, bool down) {
    for (size_t i = 0; i < a.eng.sent.size(); ++i) if (a.eng.sent[i].first == code && a.eng.sent[i].second == down) return (int)i;
    return -1;
}

void tick_range(Engine& e, double from, double to) {
    for (double t = from; t <= to; t += 1.0) engine_tick(e, t);
}

void test_keys() {
    check(B_COUNT == 31, "bind table has 31 entries");
    check(key_parse("F8") == 0x42 && key_parse("Insert") == 0x152 && key_parse("LButton") == 0x201, "key names parse");
    check(key_parse("F11") == 0x57 && key_parse("RButton") == 0x202 && key_parse("L Shift") == 0x2A, "more key names parse");
    check(key_name(0x42) == "F8" && key_name(0x201) == "LButton" && key_name(0x152) == "Insert", "key names print");
    check(!key_valid(KEY_F12, false) && !key_valid(KEY_PAUSE, false), "F12 and Pause cannot be bound");
    check(bind_default(B_Toggle) == 0x42 && bind_default(B_Edit) == 0x2E && bind_default(B_QuickResetKey) == 0x3D, "default keys");
    check(bind_default(B_Toggle) != 0 && bind_default(B_QuickResetKey) != key_parse("F4"), "quick reset has a key of its own");
    bool allRound = true;
    for (int i = 0; i < B_COUNT; ++i) {
        int c = bind_default(i);
        if (c == 0) continue;
        if (key_parse(key_name(c)) != c) allRound = false;
    }
    check(allRound, "every default key name roundtrips");
}

void test_config() {
    App* a = new_test_app();
    check((int)a->feats.size() >= 19, "feature registry is complete");
    int drag = feature_index(*a, "drag");
    a->feats[drag].on = true;
    a->feats[drag].sv["delay"] = 33;
    a->binds[B_SingleKey] = 0x30;
    a->combo.push_back({ 120.0f, 0x2E, true });
    std::string s = profile_serialize(*a);

    App* b = new_test_app();
    std::string err;
    bool ok = profile_deserialize(*b, s, &err);
    int drag2 = feature_index(*b, "drag");
    check(ok && b->feats[drag2].on && std::fabs(b->feats[drag2].sv["delay"] - 33.0f) < 0.01f, "profile roundtrip keeps feature settings");
    check(b->binds[B_SingleKey] == 0x30 && b->combo.size() == 1 && b->combo[0].code == 0x2E, "profile roundtrip keeps keys and combo");

    std::string code = make_share_code(*a);
    App* c = new_test_app();
    bool imp = read_share_code(*c, code, &err);
    int drag3 = feature_index(*c, "drag");
    check(imp && c->feats[drag3].on && c->binds[B_SingleKey] == 0x30, "share code roundtrip");
    bool broken = read_share_code(*c, "not a real code!!", &err);
    check(!broken, "broken share code is refused");
    delete a; delete b; delete c;
}

void test_drag() {
    App* ap = new_test_app();
    App& a = *ap;
    enable(a, "drag");
    Engine& e = a.eng;
    int edit = a.binds[B_Edit], sel = a.binds[B_Select];
    double t = 1000;
    engine_key(e, edit, true, t);
    tick_range(e, 1000, 1009);
    check(count_sent(a, sel, true) == 0, "drag waits its delay");
    tick_range(e, 1010, 1012);
    check(count_sent(a, sel, true) == 1, "drag selects");
    engine_key(e, edit, false, 1040);
    tick_range(e, 1013, 1200);
    check(count_sent(a, sel, false) == 1, "drag lets go of select");
    check(!e.drag.active, "drag finishes after release");
    check(count_sent(a, sel, true) == 1, "drag selects only once");
    delete ap;
}

void test_drag_reset_first() {
    App* ap = new_test_app();
    App& a = *ap;
    enable(a, "drag", { { "resetFirst", 1 } });
    Engine& e = a.eng;
    int edit = a.binds[B_Edit], sel = a.binds[B_Select], reset = a.binds[B_Reset];
    engine_key(e, edit, true, 2000);
    tick_range(e, 2000, 2100);
    bool ok = e.sent.size() >= 3 && e.sent[0].first == reset && e.sent[0].second && e.sent[1].first == reset && !e.sent[1].second &&
              e.sent[2].first == sel && e.sent[2].second;
    check(ok, "auto reset precedes select");
    engine_key(e, edit, false, 2100);
    tick_range(e, 2101, 2300);
    delete ap;
}

void test_drag_look() {
    App* ap = new_test_app();
    App& a = *ap;
    enable(a, "drag");
    Engine& e = a.eng;
    int edit = a.binds[B_Edit], sel = a.binds[B_Select], look = a.binds[B_LookKey];
    engine_key(e, edit, true, 2500);
    tick_range(e, 2500, 2520);
    int downs = count_sent(a, sel, true), ups = count_sent(a, sel, false);
    engine_key(e, look, true, 2530);
    tick_range(e, 2530, 2532);
    check(count_sent(a, sel, false) == ups + 1, "look key lets go of the tiles");
    engine_key(e, look, false, 2560);
    tick_range(e, 2560, 2562);
    check(count_sent(a, sel, true) == downs + 1, "releasing the look key selects again");
    engine_key(e, edit, false, 2580);
    tick_range(e, 2580, 2700);
    check(count_sent(a, sel, false) == 2, "select released once at the end");
    delete ap;
}

void test_single_and_clash() {
    App* ap = new_test_app();
    App& a = *ap;
    enable(a, "single");
    a.binds[B_SingleKey] = 0x2D; // X
    Engine& e = a.eng;
    int edit = a.binds[B_Edit], sel = a.binds[B_Select];
    engine_key(e, 0x2D, true, 3000);
    tick_range(e, 3000, 3200);
    bool ok = e.sent.size() == 6 && e.sent[0].first == edit && e.sent[0].second && e.sent[2].first == sel && e.sent[2].second &&
              e.sent[3].first == sel && !e.sent[3].second && e.sent[4].first == edit && e.sent[4].second;
    check(ok, "single edit opens, selects, confirms");
    delete ap;

    // drag keeps the Edit key; single without its own key does not run next to drag
    App* bp = new_test_app();
    App& b = *bp;
    enable(b, "drag");
    enable(b, "single");
    b.eng.sent.clear();
    engine_key(b.eng, b.binds[B_Edit], true, 8000);
    tick_range(b.eng, 8000, 8300);
    check(count_sent(b, b.binds[B_Edit], true) == 0 && count_sent(b, b.binds[B_Select], true) == 1,
          "drag keeps the Edit key, the others need their own");
    engine_key(b.eng, b.binds[B_Edit], false, 8300);
    tick_range(b.eng, 8301, 8600);
    delete bp;
}

void test_quickreset() {
    App* ap = new_test_app();
    App& a = *ap;
    enable(a, "quickreset");
    Engine& e = a.eng;
    int edit = a.binds[B_Edit], reset = a.binds[B_Reset], trig = a.binds[B_QuickResetKey];
    engine_key(e, trig, true, 5000);
    tick_range(e, 5000, 5300);
    int iReset = index_of(a, reset, true);
    int iEditFirst = index_of(a, edit, true);
    int iEditLast = -1;
    for (size_t i = 0; i < e.sent.size(); ++i) if (e.sent[i].first == edit && e.sent[i].second) iEditLast = (int)i;
    check(iEditFirst >= 0 && iReset > iEditFirst && iEditLast > iReset, "quick reset: edit, reset, confirm");
    delete ap;
}

void test_prefire() {
    App* ap = new_test_app();
    App& a = *ap;
    enable(a, "prefire", { { "shots", 2 }, { "delay", 80 } });
    Engine& e = a.eng;
    int fire = a.binds[B_Fire], wall = a.binds[B_Wall], place = a.binds[B_Place], trig = a.binds[B_PrefireKey];
    engine_key(e, trig, true, 4000);
    tick_range(e, 4000, 4500);
    bool ok = e.sent.size() == 8 &&
              e.sent[0].first == fire && e.sent[0].second && e.sent[1].first == fire && !e.sent[1].second &&
              e.sent[2].first == fire && e.sent[2].second && e.sent[3].first == fire && !e.sent[3].second &&
              e.sent[4].first == wall && e.sent[4].second && e.sent[5].first == wall && !e.sent[5].second &&
              e.sent[6].first == place && e.sent[6].second && e.sent[7].first == place && !e.sent[7].second;
    check(ok, "prefire: fires, then wall, then place");
    check(e.sent.size() == 8, "prefire sends exactly the planned keys");
    delete ap;
}

void test_pickup_repeat() {
    App* ap = new_test_app();
    App& a = *ap;
    enable(a, "pickup", { { "delay", 50 } });
    Engine& e = a.eng;
    int act = a.binds[B_Interact], trig = a.binds[B_PickupKey];
    engine_key(e, trig, true, 6000);
    tick_range(e, 6000, 6200);
    check(count_sent(a, act, true) >= 3, "pickup repeats while held");
    engine_key(e, trig, false, 6200);
    int after = count_sent(a, act, true);
    tick_range(e, 6201, 6500);
    check(count_sent(a, act, true) == after, "release stops the repeat");
    delete ap;
}

void test_release_all() {
    App* ap = new_test_app();
    App& a = *ap;
    enable(a, "drag");
    Engine& e = a.eng;
    engine_key(e, a.binds[B_Edit], true, 7000);
    tick_range(e, 7000, 7050);
    check(count_sent(a, a.binds[B_Select], true) == 1, "drag holds select before the interruption");
    {
        std::lock_guard<std::mutex> lk(e.mu);
        e.running = false;
        engine_release_all(e);
    }
    bool anyHeld = false;
    for (int c = 0; c < 0x206; ++c) if (e.held[c] != 0) anyHeld = true;
    check(count_sent(a, a.binds[B_Select], false) == 1 && !anyHeld && !e.drag.active, "an interruption lets go of every key");
    tick_range(e, 7051, 7300);
    check(count_sent(a, a.binds[B_Select], true) == 1, "nothing is sent after the interruption");
    delete ap;
}

void test_combo_and_modes() {
    App* ap = new_test_app();
    App& a = *ap;
    a.binds[B_ComboKey] = 0x2E; // put combo on C for the test
    enable(a, "combo", { { "speed", 100 }, { "repeat", 1 } });
    a.combo = { { 0.0f, 0x12, true }, { 40.0f, 0x12, false }, { 80.0f, 0x10, true }, { 120.0f, 0x10, false } };
    Engine& e = a.eng;
    engine_key(e, 0x2E, true, 9000);
    tick_range(e, 9000, 9250);
    check(count_sent(a, 0x12, true) == 1 && count_sent(a, 0x10, true) == 1 && count_sent(a, 0x10, false) == 1, "own combo plays back the recorded keys");
    engine_key(e, 0x2E, true, 9300);
    tick_range(e, 9301, 9500);
    check(count_sent(a, 0x12, true) == 1, "press once mode stops the playback");
    delete ap;
}

} // namespace

int selftest_run() {
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* f = nullptr;
        freopen_s(&f, "CONOUT$", "w", stdout);
        freopen_s(&f, "CONOUT$", "w", stderr);
    }
    g_log = nullptr;
    fopen_s(&g_log, "selftest.log", "w");

    out("Infinity 1.1 selftest");
    test_keys();
    test_config();
    test_drag();
    test_drag_reset_first();
    test_drag_look();
    test_single_and_clash();
    test_quickreset();
    test_prefire();
    test_pickup_repeat();
    test_release_all();
    test_combo_and_modes();
    out("---- %d passed, %d failed", g_pass, g_fail);
    if (g_log) fclose(g_log);
    return g_fail == 0 ? 0 : 1;
}

// ---------------------------------------------------------------- screenshots
namespace {

App* g_shotApp = nullptr;
Gfx* g_shotGfx = nullptr;
int g_shotW = 1024, g_shotH = 768;
std::wstring g_shotDir;
int g_shotFails = 0;

bool shot(const wchar_t* name) {
    App& app = *g_shotApp;
    Gfx* g = g_shotGfx;
    app.width = g_shotW; app.height = g_shotH;
    app.now = 5000;
    bool hudShot = wcscmp(name, L"hud") == 0;
    gfx_ui_frame_begin(g, g_shotW, g_shotH);
    if (hudShot) hud_draw(app, (float)g_shotW, (float)g_shotH);
    else ui_draw(app);
    if (hudShot) {
        // a dimmed background stands in for the game
        app.cfg.effect = 8;
        gfx_frame(g, app, true, 0.42f);
    } else {
        gfx_frame(g, app, true, 1.0f);
    }
    std::wstring path = g_shotDir + L"\\" + name + L".png";
    bool ok = gfx_capture(g, path);
    out("%s: %s", ok ? "PASS" : "FAIL", ok ? "screenshot written" : "screenshot FAILED");
    if (ok) {
        char nb[128]; size_t k = 0; for (const wchar_t* p = name; *p && k < 120; ++p) nb[k++] = (char)*p; nb[k] = 0;
        out("  %s", nb);
    } else ++g_shotFails;
    return ok;
}

void set_page(int pg) {
    App& app = *g_shotApp;
    app.page = pg;
    app.pageOverride = pg;
    app.tutorialStep = -1;
    app.search.clear();
    app.capturing = -1;
    app.openDropdown = -1;
    app.scroll[pg] = 0;
    app.menuPopupOpen = false;
    app.detailFeat = -1;
    app.gridOpen = false;
    app.focusSearch = false;
}

} // namespace

int capture_run(const std::wstring& outDir) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* f = nullptr;
        freopen_s(&f, "CONOUT$", "w", stdout);
        freopen_s(&f, "CONOUT$", "w", stderr);
    }
    g_shotDir = outDir;
    CreateDirectoryW(outDir.c_str(), nullptr);

    App* app = new App();
    g_shotApp = app;
    config_defaults(app->cfg, app->feats, app->binds, app->menuKey);
    engine_init(app->eng, app, false);
    app->headless = true;
    app->width = g_shotW; app->height = g_shotH;
    app->hwnd = nullptr;
    for (int i = 0; i < PG_COUNT; ++i) { app->scroll[i] = 0; app->contentH[i] = 0; }
    app->menuOpen = true;
    demo_setup(*app);

    Gfx* g = gfx_create_offscreen(g_shotW, g_shotH);
    if (!g) { out("FAIL: could not create the offscreen device"); delete app; return 2; }
    g_shotGfx = g;
    app->gfx = g;
    ui_init(*app);
    gfx_set_ui_scale(g, 1.0f);

    set_page(PG_EDIT);       shot(L"01_editing");
    set_page(PG_BUILD);      shot(L"02_building");
    set_page(PG_MOVE);       shot(L"03_movement");
    set_page(PG_UTIL);       shot(L"04_utility");
    set_page(PG_AIM);        shot(L"05_aim");
    set_page(PG_KEYS);       shot(L"06_keys");
    set_page(PG_COLOURS);    shot(L"07_colours");
    set_page(PG_PROFILES);   shot(L"08_profiles");
    set_page(PG_VISUALS);    shot(L"09_visuals");
    set_page(PG_SETTINGS);   shot(L"10_settings");

    set_page(PG_EDIT);
    app->search = "edit";
    shot(L"11_search");
    app->search.clear();

    app->tutorialStep = 0; app->pageOverride = PG_TUTORIAL; shot(L"12_tutorial_welcome");
    app->tutorialStep = 2; shot(L"13_tutorial_keys");
    app->tutorialStep = 3; shot(L"14_tutorial_macros");
    app->tutorialStep = -1; app->pageOverride = -1;

    // Detail view (Drag edit settings) and the full-screen grid overview, original layout.
    set_page(PG_EDIT);
    app->detailFeat = feature_index(*app, "drag");
    shot(L"15_detail_drag");
    app->detailFeat = -1;

    set_page(PG_EDIT);
    app->gridOpen = true;
    shot(L"16_grid");
    app->gridOpen = false;

    set_page(PG_KEYS);
    app->menuPopupOpen = true;
    shot(L"17_popup");
    app->menuPopupOpen = false;

    set_page(PG_EDIT);
    app->cfg.hud.watermark = true; app->cfg.hud.list = true; app->cfg.hud.keys = true;
    app->cfg.hud.mouse = true; app->cfg.hud.ribbon = true;
    shot(L"hud");

    gfx_shutdown(g);
    delete app;
    CoUninitialize();
    out("---- screenshots done, %d failed", g_shotFails);
    return g_shotFails == 0 ? 0 : 1;
}
