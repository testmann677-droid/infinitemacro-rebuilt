// Real-desktop test (--desktop-test <docsDir>): full-screen shots, macro tests, functional checks, report.
#include "app.h"
#include "desktop_test.h"
#include <wincodec.h>
#include <objbase.h>
#include <cstdarg>
#include <cstring>
#include <cmath>
#include <ctime>
#include <vector>
#include <string>
#include <algorithm>

static int g_exitCode = 0;
int desktop_test_exit_code() { return g_exitCode; }

std::string dt_fmt(const char* fmt, ...) {
    char buf[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return std::string(buf);
}

void DeskTest::out(const std::string& s) {
    logText += s + "\n";
    printf("%s\n", s.c_str());
    fflush(stdout);
    if (log) { fprintf(log, "%s\n", s.c_str()); fflush(log); }
}

void DeskTest::macro(const std::string& name, bool pass, const std::string& detail) {
    macros.push_back({ name, pass, detail });
    out(std::string(pass ? "MACRO PASS  " : "MACRO FAIL  ") + name + " :: " + detail);
}

void DeskTest::check(const std::string& name, bool pass, const std::string& detail) {
    checks.push_back({ name, pass, detail });
    out(std::string(pass ? "CHECK PASS  " : "CHECK FAIL  ") + name + " :: " + detail);
}

namespace {

std::wstring Widen(const std::string& s) { return std::wstring(s.begin(), s.end()); }

bool ReadText(const std::wstring& path, std::string& out) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    out.clear();
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    fclose(f);
    return true;
}

bool save_png_wic(const std::wstring& path, const void* bits, int w, int h, int stride) {
    IWICImagingFactory* fac = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&fac)))) return false;
    bool ok = false;
    IWICStream* st = nullptr;
    IWICBitmapEncoder* enc = nullptr;
    IWICBitmapFrameEncode* fr = nullptr;
    IPropertyBag2* pb = nullptr;
    if (SUCCEEDED(fac->CreateStream(&st)) && SUCCEEDED(st->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
        SUCCEEDED(fac->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) && SUCCEEDED(enc->Initialize(st, WICBitmapEncoderNoCache)) &&
        SUCCEEDED(enc->CreateNewFrame(&fr, &pb)) && SUCCEEDED(fr->Initialize(pb)) &&
        SUCCEEDED(fr->SetSize((UINT)w, (UINT)h))) {
        WICPixelFormatGUID pf = GUID_WICPixelFormat24bppBGR;
        if (SUCCEEDED(fr->SetPixelFormat(&pf)) && SUCCEEDED(fr->WritePixels((UINT)h, (UINT)stride, (UINT)(stride * h), (BYTE*)bits)) && SUCCEEDED(fr->Commit()))
            ok = SUCCEEDED(enc->Commit());
    }
    if (pb) pb->Release();
    if (fr) fr->Release();
    if (enc) enc->Release();
    if (st) st->Release();
    fac->Release();
    return ok;
}

bool capture_screen_png(const std::wstring& path, int* outW, int* outH, std::vector<unsigned char>* outRgb) {
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    if (sw <= 0 || sh <= 0) return false;
    HDC sdc = GetDC(nullptr);
    HDC mdc = CreateCompatibleDC(sdc);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = sw;
    bi.bmiHeader.biHeight = -sh;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 24;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(mdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    bool ok = false;
    if (bmp && bits) {
        HGDIOBJ old = SelectObject(mdc, bmp);
        BitBlt(mdc, 0, 0, sw, sh, sdc, 0, 0, SRCCOPY | CAPTUREBLT);
        GdiFlush();
        int stride = ((sw * 3 + 3) & ~3);
        if (outRgb) outRgb->assign((size_t)stride * sh, 0);
        if (outRgb) memcpy(outRgb->data(), bits, (size_t)stride * sh);
        ok = save_png_wic(path, bits, sw, sh, stride);
        SelectObject(mdc, old);
    }
    if (bmp) DeleteObject(bmp);
    DeleteDC(mdc);
    ReleaseDC(nullptr, sdc);
    if (outW) *outW = sw;
    if (outH) *outH = sh;
    return ok;
}

bool is_desktop_class(const wchar_t* cls) {
    return wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0 || wcscmp(cls, L"Shell_TrayWnd") == 0 ||
           wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0 || wcscmp(cls, L"SysListView32") == 0;
}

std::string describe_window(HWND h) {
    if (!h) return "null";
    wchar_t cls[128] = L"", title[128] = L"";
    GetClassNameW(h, cls, 128);
    GetWindowTextW(h, title, 128);
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    RECT r{};
    GetWindowRect(h, &r);
    wchar_t exe[MAX_PATH] = L"";
    DWORD n = MAX_PATH;
    SetLastError(0);
    HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    DWORD err = GetLastError();
    if (hp) { QueryFullProcessImageNameW(hp, 0, exe, &n); CloseHandle(hp); }
    return dt_fmt("[class=%ls title=%ls pid=%lu exe=%ls err=%lu rect=%ld,%ld,%ld,%ld vis=%d]", cls, title, (unsigned long)pid, exe, (unsigned long)err,
                  r.left, r.top, r.right, r.bottom, IsWindowVisible(h) ? 1 : 0);
}

std::string g_winDiag;

HWND find_overlay(HWND own) {
    if (!own) return nullptr;
    RECT r{};
    if (!GetWindowRect(own, &r)) return nullptr;
    const POINT pts[5] = {
        { (r.left + r.right) / 2, (r.top + r.bottom) / 2 },
        { (r.left + r.right) / 2, r.top + 80 },
        { (r.left + r.right) / 2, r.top + 160 },
        { r.left + 60, (r.top + r.bottom) / 2 },
        { r.right - 60, (r.top + r.bottom) / 2 },
    };
    DWORD myPid = GetCurrentProcessId();
    for (int i = 0; i < 5; ++i) {
        HWND h = WindowFromPoint(pts[i]);
        if (!h) continue;
        HWND root = GetAncestor(h, GA_ROOT);
        if (!root) root = h;
        if (root == own) continue;
        DWORD pid = 0;
        GetWindowThreadProcessId(root, &pid);
        if (pid == myPid || pid == 0) continue;
        wchar_t cls[128] = L"";
        GetClassNameW(root, cls, 128);
        if (is_desktop_class(cls)) continue;
        if (!IsWindowVisible(root)) continue;
        return root;
    }
    return nullptr;
}

BOOL CALLBACK closeSysDialogProc(HWND h, LPARAM lp) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() || !IsWindowVisible(h)) return TRUE;
    wchar_t cls[64] = L"";
    GetClassNameW(h, cls, 64);
    if (wcscmp(cls, L"#32770") == 0) {
        PostMessageW(h, WM_COMMAND, MAKEWPARAM(IDCANCEL, BN_CLICKED), 0);
        PostMessageW(h, WM_CLOSE, 0, 0);
        if (lp) ++*(int*)lp;
    }
    return TRUE;
}

void close_system_dialogs() {
    for (int i = 0; i < 3; ++i) {
        int n = 0;
        EnumWindows(closeSysDialogProc, (LPARAM)&n);
        if (!n) break;
        Sleep(220);
    }
}

void dismiss_dialogs(HWND own) {
    if (!own) return;
    close_system_dialogs();
    HWND ov = find_overlay(own);
    if (ov) {
        std::string before = describe_window(ov);
        POINT old{};
        GetCursorPos(&old);
        int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
        SetCursorPos(sw - 8, sh / 2); // free desktop wallpaper, right of the app window
        Sleep(40);
        INPUT mi[2]{};
        mi[0].type = INPUT_MOUSE; mi[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN; mi[0].mi.dwExtraInfo = kTestTag;
        mi[1] = mi[0]; mi[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SendInput(2, mi, sizeof(INPUT));
        Sleep(350);
        SetCursorPos(old.x, old.y);
        Sleep(60);
        HWND after = find_overlay(own);
        if (after == ov) {
            // Non-blocking fallbacks: hide the stray window, move it off-screen, or raise our own window.
            ShowWindowAsync(ov, SW_HIDE);
            SetWindowPos(ov, nullptr, sw + 64, 0, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
            Sleep(200);
            SetWindowPos(own, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        g_winDiag = "OUTSIDE CLICK for stray overlay " + before + (after == ov ? " (still there, hide fallback)" : " (dismissed)");
    }
    SetForegroundWindow(own);
}

static bool g_keepPopup = false;
bool takeShot(DeskTest& t, const std::string& label, const std::string& desc, std::vector<unsigned char>* rgb = nullptr) {
    if (t.app && t.app->hwnd && !g_keepPopup) dismiss_dialogs(t.app->hwnd);
    if (!g_winDiag.empty()) { t.out(g_winDiag); g_winDiag.clear(); }
    if (g_keepPopup) {
        // The popup closes when the desktop gets a click; hold it open until a few frames are on screen.
        int s0 = g_uiFrameSeq;
        for (int i = 0; i < 80 && g_uiFrameSeq < s0 + 5; ++i) { t.app->menuPopupOpen = true; Sleep(20); }
        Sleep(60);
    } else {
        Sleep(380);
    }
    char name[220];
    snprintf(name, sizeof(name), "%02d_%s_fullscreen.png", ++t.shotNo, label.c_str());
    std::wstring path = t.dir + L"\\screenshots\\" + Widen(name);
    int w = 0, h = 0;
    bool ok = capture_screen_png(path, &w, &h, rgb);
    if (ok) t.shots.push_back(std::string(name) + " — " + desc);
    t.out(dt_fmt("SHOT %s %s (%dx%d)%s", ok ? "PASS" : "FAIL", name, w, h, ok ? "" : " :: full-screen capture failed"));
    if (!ok) g_exitCode = 2;
    return ok;
}

void setPage(App& app, int pg) {
    app.page = pg;
    app.pageOverride = -1;
    app.tutorialStep = -1;
    app.capturing = -1;
    app.captureCode = -2;
    app.search.clear();
    app.focusSearch = false;
    app.openDropdown = -1;
    app.menuPopupOpen = false;
    app.recordingCombo = false;
    app.calibrating = false;
    app.newProfileOpen = false;
    app.renameProfileOpen = false;
    app.importOpen = false;
    app.toast.clear();
    app.scroll[pg] = 0;
}

void shotPage(DeskTest& t, int pg, const char* baseName, const std::string& title, const char* bottomName, int parkX = -1, int parkY = -1) {
    App& app = *t.app;
    setPage(app, pg);
    if (parkX >= 0) { SetCursorPos(parkX, parkY); Sleep(90); }
    // Wait until the UI thread has drawn and presented at least a few frames of this page.
    int startSeq = g_uiFrameSeq;
    for (int i = 0; i < 120; ++i) {
        Sleep(35);
        if (app.page != pg || app.tutorialStep >= 0 || app.menuPopupOpen) setPage(app, pg);
        if (g_uiFrameSeq >= startSeq + 6 && g_uiDrawnPage == pg) break;
    }
    Sleep(120);
    takeShot(t, baseName, title);
    if (app.contentH[pg] > (float)app.height - 150.0f) {
        app.scroll[pg] = 100000.0f;
        int s2 = g_uiFrameSeq;
        for (int i = 0; i < 60 && g_uiFrameSeq < s2 + 4; ++i) Sleep(35);
        takeShot(t, bottomName, title + " (rest of the page, scrolled down)");
    }
}

void enableDemo(App& app) {
    // Original default state (matches the original reference frames): drag edit + instant build on, everything else off.
    for (auto& f : app.feats) f.on = false;
    int drag = feature_index(app, "drag"), ib = feature_index(app, "instabuild");
    if (drag >= 0) { app.feats[drag].on = true; app.feats[drag].sv["delay"] = 15; app.feats[drag].sv["minHold"] = 1; app.feats[drag].sv["release"] = 0; }
    if (ib >= 0) app.feats[ib].on = true;
    app.cfg.effect = 8;
    app.cfg.effectLevel = 100.0f;
    app.cfg.effectSpeed = 200.0f;
    app.cfg.hud.watermark = app.cfg.hud.list = app.cfg.hud.keys = app.cfg.hud.mouse = app.cfg.hud.ribbon = true;
    app.lockedHint = true;
    engine_refresh_aim(app.eng);
}

void functionalChecks(DeskTest& t, const std::vector<int>& initBinds) {
    App& app = *t.app;
    int drag = feature_index(app, "drag");

    // 1. Keybind change through the real capture flow
    {
        app_set_menu_open(app, true);
        Sleep(450);
        setPage(app, PG_KEYS);
        app.toast.clear();
        bool changed = false;
        for (int attempt = 0; attempt < 3 && !changed; ++attempt) {
            app.capturing = -1; app.captureCode = -2;
            app_begin_capture(app, B_QuickResetKey);
            Sleep(320);
            desk_key(0x25, true); Sleep(60); desk_key(0x25, false); Sleep(480);
            changed = app.binds[B_QuickResetKey] == 0x25;
            if (!changed) Sleep(250);
        }
        std::string ptxt;
        bool saved = ReadText(profiles_dir() + L"\\Default.json", ptxt) && ptxt.find("\"QuickResetKey\": \"K\"") != std::string::npos;
        std::string mtxt;
        bool savedM = ReadText(exe_dir() + L"\\Macros.json", mtxt) && mtxt.find("\"tutorial\"") != std::string::npos;
        app_begin_capture(app, B_QuickResetKey);
        Sleep(280);
        desk_tap(0x3D, 40);
        Sleep(420);
        bool restored = app.binds[B_QuickResetKey] == 0x3D;
        std::string ptxt2;
        bool saved2 = ReadText(profiles_dir() + L"\\Default.json", ptxt2) && ptxt2.find("\"QuickResetKey\": \"F3\"") != std::string::npos;
        t.check("Keybind change",
            changed && saved && restored && saved2,
            dt_fmt("Quick reset key captured from real key input: F3 -> %s (binds=%s, profile JSON has new key=%s); captured F3 again -> %s (saved=%s, Macros.json written=%s).",
                   key_name(0x25).c_str(), changed ? "K" : key_name(app.binds[B_QuickResetKey]).c_str(), saved ? "yes" : "no",
                   restored ? "F3" : key_name(app.binds[B_QuickResetKey]).c_str(), saved2 ? "yes" : "no", savedM ? "yes" : "no"));
        app.binds[B_QuickResetKey] = 0x3D;
        app_save_profile(app);
    }

    // 2. Profile save and load
    app_set_menu_open(app, false);
    Sleep(350);
    {
        for (auto& f : app.feats) f.on = false;
        app.binds = initBinds;
        app.combo.clear();
        if (drag >= 0) { app.feats[drag].on = true; app.feats[drag].sv["delay"] = 33.0f; }
        app.binds[B_SingleKey] = 0x30;
        app.combo.push_back({ 0.0f, 0x21, true });
        app.combo.push_back({ 50.0f, 0x21, false });
        profiles_save(app, "DeskTest");
        std::string ptxt;
        bool fileOk = ReadText(profiles_dir() + L"\\DeskTest.json", ptxt) && ptxt.find("\"delay\": 33") != std::string::npos;
        auto list = profiles_list();
        bool listed = std::find(list.begin(), list.end(), "DeskTest") != list.end();
        if (drag >= 0) { app.feats[drag].on = false; app.feats[drag].sv["delay"] = 10.0f; }
        app.binds[B_SingleKey] = 0;
        app.combo.clear();
        bool loaded = profiles_load(app, "DeskTest");
        bool ok = loaded && fileOk && listed && drag >= 0 && app.feats[drag].on &&
                  std::fabs(app.feats[drag].val("delay") - 33.0f) < 0.01f && app.binds[B_SingleKey] == 0x30 && app.combo.size() == 2;
        profiles_delete("DeskTest");
        bool gone = !ReadText(profiles_dir() + L"\\DeskTest.json", ptxt);
        app.activeProfile = "Default";
        profile_reset_live(app);
        for (auto& f : app.feats) f.on = false;
        app.binds = initBinds;
        app.combo.clear();
        engine_refresh_aim(app.eng);
        t.check("Profile save and load", ok && gone,
            dt_fmt("Saved profile \"DeskTest\" (Drag edit on, delay 33 ms, Single key K, 2 combo events): file=%s listed=%s; cleared state, loaded it back=%s (restored=%s); deleted=%s.",
                   fileOk ? "yes" : "no", listed ? "yes" : "no", loaded ? "yes" : "no", ok ? "yes" : "no", gone ? "yes" : "no"));
    }

    // 3. Share code
    {
        for (auto& f : app.feats) f.on = false;
        app.binds = initBinds;
        app.combo.clear();
        if (drag >= 0) { app.feats[drag].on = true; app.feats[drag].sv["delay"] = 44.0f; }
        app.binds[B_SingleKey] = 0x30;
        app.combo.push_back({ 0.0f, 0x21, true });
        app.combo.push_back({ 50.0f, 0x21, false });
        std::string code = make_share_code(app);
        auto emit = std::find_if(app.feats.begin(), app.feats.end(), [](const FeatureDef& f) { return f.id == "single"; });
        if (emit != app.feats.end()) emit->on = true;
        if (drag >= 0) { app.feats[drag].on = false; app.feats[drag].sv["delay"] = 10.0f; }
        app.binds[B_SingleKey] = 0;
        app.combo.clear();
        std::string err;
        bool ok = read_share_code(app, code, &err);
        bool same = ok && drag >= 0 && app.feats[drag].on && std::fabs(app.feats[drag].val("delay") - 44.0f) < 0.01f &&
                    app.binds[B_SingleKey] == 0x30 && app.combo.size() == 2 &&
                    emit != app.feats.end() && !emit->on;
        std::string err2;
        bool bad = read_share_code(app, "infinity-profile:not-a-real-code", &err2);
        t.check("Share code", same && !bad,
            dt_fmt("Share code made (%zu chars, starts with infinity-profile:); after clearing state it restored Drag edit on / delay 44 ms / Single key K / 2 combo events=%s; a bad code was rejected=%s.",
                   code.size(), same ? "yes" : "no", bad ? "no (BUG)" : "yes"));
        for (auto& f : app.feats) f.on = false;
        app.binds = initBinds;
        app.combo.clear();
        engine_refresh_aim(app.eng);
    }
    app_set_menu_open(app, true);
    Sleep(450);
}

void writeReport(DeskTest& t, const std::wstring& outDir) {
    App& app = *t.app;
    SYSTEMTIME lt;
    GetLocalTime(&lt);
    wchar_t comp[128] = L"";
    DWORD csz = 128;
    GetComputerNameW(comp, &csz);
    DWORD sid = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &sid);
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    int mpass = 0, cpass = 0;
    for (auto& m : t.macros) if (m.pass) ++mpass;
    for (auto& c : t.checks) if (c.pass) ++cpass;

    std::string md;
    md += "# Infinity desktop test report\n\n";
    md += dt_fmt("Run: %04d-%02d-%02d %02d:%02d:%02d (runner local time) on `%ls` — Windows session %lu, screen %dx%d, window %dx%d at (%lld, %lld).\n\n",
                 lt.wYear, lt.wMonth, lt.wDay, lt.wHour, lt.wMinute, lt.wSecond, comp, (unsigned long)sid, sw, sh,
                 app.width, app.height, (long long)app.cfg.winX, (long long)app.cfg.winY);
    md += "How this ran: `Infinity.exe --desktop-test <docs>` was started as a normal window on the Windows desktop. "
          "Screenshots are full-screen captures of the whole monitor (GDI BitBlt of the screen, no crop, wallpaper visible around the window), saved to `docs/screenshots/`. "
          "Macro triggers were sent as real OS input (`SendInput`, TEST tag) and accepted by the real low-level hooks; "
          "each macro output was sent with real `SendInput` (MACR tag) and recorded from the send path.\n\n";
    md += dt_fmt("## Macros: %d of %d passed\n\n", mpass, (int)t.macros.size());
    md += "| Macro | Result | Observed |\n|---|---|---|\n";
    for (auto& m : t.macros) md += "| " + m.name + " | " + (m.pass ? "PASS" : "**FAIL**") + " | " + m.detail + " |\n";
    md += dt_fmt("\n## Other checks: %d of %d passed\n\n", cpass, (int)t.checks.size());
    md += "| Check | Result | Detail |\n|---|---|---|\n";
    for (auto& c : t.checks) md += "| " + c.name + " | " + (c.pass ? "PASS" : "**FAIL**") + " | " + c.detail + " |\n";
    md += dt_fmt("\n## Screenshots: %d full-screen PNGs in `docs/screenshots/`\n\n", (int)t.shots.size());
    for (auto& s : t.shots) md += "- `" + s + "`\n";
    md += "\n## Full log\n\n```\n" + t.logText + "```\n";

    std::wstring path = outDir + L"\\test-report.md";
    FILE* f = _wfopen(path.c_str(), L"wb");
    if (f) { fwrite(md.data(), 1, md.size(), f); fclose(f); }
    t.out(dt_fmt("REPORT written: docs/test-report.md (%d bytes)", (int)md.size()));
}

void runAll(DeskTest& t) {
    App& app = *t.app;
    std::vector<int> initBinds = app.binds;
    t.out("Infinity desktop test start");
    t.out(dt_fmt("Screen %dx%d, window client %dx%d, session %lu",
                 GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), app.width, app.height,
                 (unsigned long)([] { DWORD s = 0; ProcessIdToSessionId(GetCurrentProcessId(), &s); return s; })()));
    RECT wr{};
    if (app.hwnd) GetWindowRect(app.hwnd, &wr);
    t.out(dt_fmt("Window visible=%d rect=(%ld,%ld)-(%ld,%ld)", app.hwnd && IsWindowVisible(app.hwnd) ? 1 : 0, wr.left, wr.top, wr.right, wr.bottom));

    // Clear any shell flyout that may have opened before the test.
    if (app.hwnd) dismiss_dialogs(app.hwnd);
    Sleep(200);

    // Macro tests with the real hooks and real outputs (menu closed so the UI does not fight the test state).
    app_set_menu_open(app, false);
    Sleep(400);
    desk_macro_tests(t);

    // Functional checks.
    functionalChecks(t, initBinds);

    // Prepare the look used for the page screenshots.
    app.activeProfile = "Default";
    app.binds = initBinds;
    app.combo.clear();
    enableDemo(app);
    app.menuOpen = true;
    app.toast.clear();
    app.lockedHint = true;
    engine_set_running(app, false);
    Sleep(350);

    // Full-screen shots: every page, top and (if it scrolls) bottom.
    shotPage(t, PG_EDIT, "editing", "Editing — Drag edit, Single edit, Double edit, Simple edit, Quick reset, Edit assist", "editing_bottom", 661, 264);
    shotPage(t, PG_BUILD, "building", "Building — Instant build, Prefire, Retake", "building_bottom", 661, 264);
    shotPage(t, PG_MOVE, "movement", "Movement — Click sprint, Mantle, Crouch peek, Anti-aim", "movement_bottom", 661, 264);
    shotPage(t, PG_UTIL, "utility", "Utility — Weapon Pullout, Quick Fire, Fast Heal, Pickup, Own Combo", "utility_bottom", 661, 264);
    shotPage(t, PG_AIM, "aim", "Aim — Dynamic sensitivity", "aim_bottom");
    shotPage(t, PG_KEYS, "keys", "Keys — your keybindings", "keys_bottom", 1010, 430);
    shotPage(t, PG_PROFILES, "profiles", "Profiles — save, load and share profiles", "profiles_bottom");

    // Colours: top, the background effect picker open, and the rest of the page.
    {
        setPage(app, PG_COLOURS);
        Sleep(520);
        takeShot(t, "colours", "Colours — accent colour and background effect");
        app.scroll[PG_COLOURS] = 215.0f;
        Sleep(420);
        app.openDropdown = 600501;
        Sleep(480);
        takeShot(t, "colours_effect_picker", "Colours — Background effect picker open (all 14 effects)");
        app.openDropdown = -1;
        Sleep(250);
        app.scroll[PG_COLOURS] = 100000.0f;
        Sleep(420);
        takeShot(t, "colours_bottom", "Colours — Glass and Interface sections (scrolled down)");
        app.scroll[PG_COLOURS] = 0;
    }

    shotPage(t, PG_VISUALS, "visuals", "Visuals — HUD parts, look and live preview", "visuals_bottom");
    shotPage(t, PG_SETTINGS, "settings", "Settings — window, game and app behaviour", "settings_bottom");

    // Search with results.
    {
        setPage(app, PG_EDIT);
        app.search = "edit";
        Sleep(520);
        takeShot(t, "search", "Search — results for \"edit\"");
        app.search.clear();
    }

    // Tutorial pages 0..5.
    {
        struct Step { const char* label; const char* title; };
        const Step steps[4] = {
            { "tutorial_welcome", "Tutorial part 1 of 4 — Your keys" },
            { "tutorial_start_stop", "Tutorial part 2 of 4 — Start and stop" },
            { "tutorial_game_keys", "Tutorial part 3 of 4 — Finding your way" },
            { "tutorial_macros", "Tutorial part 4 of 4 — The macros" },
        };
        for (int i = 0; i < 4; ++i) {
            setPage(app, PG_EDIT);
            app.tutorialStep = i;
            Sleep(500);
            takeShot(t, steps[i].label, steps[i].title);
        }
        app.tutorialStep = -1;
    }

    // Infinity logo popup (original frame: opened over the Keys page).
    {
        setPage(app, PG_KEYS);
        SetCursorPos(1010, 430);
        Sleep(350);
        g_keepPopup = true;
        app.menuPopupOpen = true;
        Sleep(350);
        takeShot(t, "infinity_popup", "Infinity logo menu popup");
        g_keepPopup = false;
        app.menuPopupOpen = false;
    }

    // HUD on and off (menu closed, overlay over the desktop).
    {
        setPage(app, PG_EDIT);
        app.cfg.hud.watermark = app.cfg.hud.list = app.cfg.hud.keys = app.cfg.hud.mouse = app.cfg.hud.ribbon = true;
        app_set_menu_open(app, false);
        Sleep(800);
        std::vector<unsigned char> onPx, offPx;
        takeShot(t, "hud_on", "HUD on — watermark, macro list, key view, mouse and ribbon over the desktop (menu closed)", &onPx);
        app.cfg.hud.watermark = app.cfg.hud.list = app.cfg.hud.keys = app.cfg.hud.mouse = app.cfg.hud.ribbon = false;
        Sleep(600);
        takeShot(t, "hud_off", "HUD off — every HUD part disabled over the desktop (menu closed)", &offPx);
        config_save(app);
        std::string mtxt;
        ReadText(exe_dir() + L"\\Macros.json", mtxt);
        bool fileOff = mtxt.find("\"watermark\": false") != std::string::npos;
        long long diff = 0;
        if (!onPx.empty() && onPx.size() == offPx.size()) {
            int stride = ((GetSystemMetrics(SM_CXSCREEN) * 3 + 3) & ~3);
            for (int y = 0; y < GetSystemMetrics(SM_CYSCREEN); ++y) {
                const unsigned char* a = onPx.data() + (size_t)y * stride;
                const unsigned char* b = offPx.data() + (size_t)y * stride;
                for (int x = 0; x < GetSystemMetrics(SM_CXSCREEN); ++x) {
                    if (a[x * 3] != b[x * 3] || a[x * 3 + 1] != b[x * 3 + 1] || a[x * 3 + 2] != b[x * 3 + 2]) ++diff;
                }
            }
        }
        app.cfg.hud.watermark = app.cfg.hud.list = app.cfg.hud.keys = app.cfg.hud.mouse = app.cfg.hud.ribbon = true;
        app_set_menu_open(app, true);
        Sleep(700);
        t.check("HUD on and off", diff > 500 && fileOff,
            dt_fmt("HUD shown with menu closed, then all 5 HUD parts turned off: full-screen captures differ by %lld pixels; Macros.json saved the off state=%s; HUD turned back on and menu reopened.",
                   diff, fileOff ? "yes" : "no"));
    }

    // Edit assist settings (expanded), top and bottom of the card.
    {
        int ai = feature_index(app, "assist");
        if (ai >= 0) app.feats[ai].on = true;
        setPage(app, PG_EDIT);
        app.search = "assist";
        Sleep(650);
        takeShot(t, "edit_assist_settings", "Edit assist — settings card (During drag edit: Less hand movement 35 %, Slow down on tiles 40 %, Reach 600 px, Trust last build 1500 ms, Screen delay 12 ms)");
        app.scroll[PG_EDIT] = 100000.0f;
        Sleep(450);
        takeShot(t, "edit_assist_settings_bottom", "Edit assist — settings card, scrolled down (Tile colour RGB 20/153/242, Options: Show what it sees and Skip my character)");
        app.search.clear();
        app.scroll[PG_EDIT] = 0;
        if (ai >= 0) app.feats[ai].on = false;
        Sleep(300);
    }

    // Finish: restore clean defaults, stop the engine, write the report, close the window.
    for (auto& f : app.feats) f.on = false;
    app.binds = initBinds;
    app.combo.clear();
    app.scroll[PG_EDIT] = 0;
    engine_refresh_aim(app.eng);
    engine_set_running(app, false);
    app.lockedHint = false;
    app.toast.clear();
    setPage(app, PG_EDIT);
    Sleep(300);
    writeReport(t, t.dir);
    engine_set_test_inject(false);
    if (t.log) { fclose(t.log); t.log = nullptr; }
    if (app.hwnd) PostMessageW(app.hwnd, WM_CLOSE, 0, 0);
}

} // namespace

int desktop_test_run(App& app, const std::wstring& outDir) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    CreateDirectoryW(outDir.c_str(), nullptr);
    CreateDirectoryW((outDir + L"\\screenshots").c_str(), nullptr);
    DeskTest t;
    t.app = &app;
    t.dir = outDir;
    t.log = _wfopen((outDir + L"\\desktop_test.log").c_str(), L"wb");
    Sleep(1400); // let the window appear and draw a few frames
    runAll(t);
    if (t.log) fclose(t.log);
    return g_exitCode;
}
