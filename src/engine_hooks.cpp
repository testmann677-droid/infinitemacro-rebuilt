// Input engine (hooks, sound, engine thread): low-level hooks, sound, trace and test-inject switches.
#include "app.h"
#include <mmsystem.h>
#include <thread>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <atomic>

static std::atomic<double> g_respUs{ 0.0 };
static bool g_testInject = false;
static void (*g_traceFn)(int, bool) = nullptr;

void engine_set_test_inject(bool on) { g_testInject = on; }
void engine_set_trace(void (*fn)(int, bool)) { g_traceFn = fn; }
void engine_trace_emit(int code, bool down) { if (g_traceFn) g_traceFn(code, down); }

// ---------------------------------------------------------------- sound
static std::wstring g_soundPath;

void sound_build() {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    std::wstring dir = std::wstring(tmp) + L"Infinity";
    CreateDirectoryW(dir.c_str(), nullptr);
    g_soundPath = dir + L"\\sound.wav";
    const int rate = 22050;
    const double dur = 0.165;
    int n = (int)(rate * dur);
    std::vector<short> pcm(n);
    for (int i = 0; i < n; ++i) {
        double t = (double)i / rate;
        double f = t < 0.075 ? 587.33 : 880.0;
        double env = std::min(1.0, t / 0.004) * std::min(1.0, (dur - t) / 0.02);
        if (t > 0.070 && t < 0.080) env *= 0.55;
        double v = std::sin(2.0 * 3.14159265358979 * f * t) + 0.25 * std::sin(4.0 * 3.14159265358979 * f * t);
        pcm[i] = (short)(std::max(-1.0, std::min(1.0, v * 0.32 * env)) * 32767.0);
    }
    // WAV header + PCM
    auto put32 = [](std::vector<unsigned char>& b, unsigned v) { for (int i = 0; i < 4; ++i) b.push_back((v >> (8 * i)) & 0xFF); };
    auto put16 = [](std::vector<unsigned char>& b, unsigned v) { b.push_back(v & 0xFF); b.push_back((v >> 8) & 0xFF); };
    std::vector<unsigned char> w;
    const char* riff = "RIFF"; w.insert(w.end(), riff, riff + 4);
    put32(w, 36 + n * 2);
    const char* wave = "WAVEfmt "; w.insert(w.end(), wave, wave + 8);
    put32(w, 16); put16(w, 1); put16(w, 1); put32(w, rate); put32(w, rate * 2); put16(w, 2); put16(w, 16);
    const char* data = "data"; w.insert(w.end(), data, data + 4);
    put32(w, n * 2);
    for (short s : pcm) put16(w, (unsigned short)s);
    HANDLE h = CreateFileW(g_soundPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) { DWORD put = 0; WriteFile(h, w.data(), (DWORD)w.size(), &put, nullptr); CloseHandle(h); }
}

void sound_play(App& app, bool start) {
    (void)start;
    if (!app.cfg.sound || g_soundPath.empty()) return;
    PlaySoundW(g_soundPath.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
}

bool foreground_is_game() {
    HWND h = GetForegroundWindow();
    if (!h) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (!pid) return false;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return false;
    wchar_t buf[MAX_PATH]; DWORD n = MAX_PATH;
    bool ok = QueryFullProcessImageNameW(p, 0, buf, &n) != 0;
    CloseHandle(p);
    if (!ok) return false;
    std::wstring path(buf, n);
    size_t pos = path.find_last_of(L"\\/");
    std::wstring name = pos == std::wstring::npos ? path : path.substr(pos + 1);
    return _wcsicmp(name.c_str(), L"FortniteClient-Win64-Shipping.exe") == 0;
}

// ---------------------------------------------------------------- hooks + thread
namespace {
App* g_hookApp = nullptr;
HHOOK g_kb = nullptr, g_ms = nullptr;
bool g_toggleWasDown = false;
POINT g_lastMouse = {};
bool g_haveLastMouse = false;

int code_from_kb(const KBDLLHOOKSTRUCT* k) {
    if (k->vkCode == VK_PAUSE) return KEY_PAUSE;
    if (k->vkCode == VK_F12) return KEY_F12;
    int sc = (int)(k->scanCode & 0xFF);
    if (k->flags & LLKHF_EXTENDED) sc |= 0x100;
    return sc;
}

LRESULT CALLBACK ll_keyboard(int nCode, WPARAM w, LPARAM l) {
    if (nCode < 0 || !g_hookApp) return CallNextHookEx(g_kb, nCode, w, l);
    const KBDLLHOOKSTRUCT* k = (const KBDLLHOOKSTRUCT*)l;
    bool kInj = (k->flags & LLKHF_INJECTED) != 0;
    if (k->dwExtraInfo == kMacrTag || (kInj && !(g_testInject && k->dwExtraInfo == kTestTag))) return CallNextHookEx(g_kb, nCode, w, l);
    App& app = *g_hookApp;
    bool d = w == WM_KEYDOWN || w == WM_SYSKEYDOWN;
    int code = code_from_kb(k);

    if (app.capturing >= 0) {
        if (d) {
            if (code == KEY_F12) { app.capturing = -1; }
            else app.captureCode = code;
        }
        return 1;
    }
    if (code == KEY_F12) {
        if (d) PostMessageW(app.hwnd, WM_APP_PANIC, 0, 0);
        return 1;
    }
    if (code == app.binds[B_Toggle]) {
        if (d != g_toggleWasDown) { g_toggleWasDown = d; if (d) PostMessageW(app.hwnd, WM_APP_TOGGLE, 0, 0); }
        engine_post(app.eng, code, d);
        return CallNextHookEx(g_kb, nCode, w, l);
    }
    if (code == app.menuKey) {
        if (d) PostMessageW(app.hwnd, WM_APP_MENU, 0, 0);
    }
    if (app.recordingCombo) { engine_post(app.eng, code, d); return 1; }
    engine_post(app.eng, code, d);
    return CallNextHookEx(g_kb, nCode, w, l);
}

int mouse_code(WPARAM w, const MSLLHOOKSTRUCT* m) {
    switch (w) {
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: return 0x201;
    case WM_RBUTTONDOWN: case WM_RBUTTONUP: return 0x202;
    case WM_MBUTTONDOWN: case WM_MBUTTONUP: return 0x203;
    case WM_XBUTTONDOWN: case WM_XBUTTONUP: return (HIWORD(m->mouseData) == XBUTTON2) ? 0x205 : 0x204;
    default: return 0;
    }
}

LRESULT CALLBACK ll_mouse(int nCode, WPARAM w, LPARAM l) {
    if (nCode < 0 || !g_hookApp) return CallNextHookEx(g_ms, nCode, w, l);
    const MSLLHOOKSTRUCT* m = (const MSLLHOOKSTRUCT*)l;
    bool mInj = (m->flags & LLMHF_INJECTED) != 0;
    if (m->dwExtraInfo == kMacrTag || (mInj && !(g_testInject && m->dwExtraInfo == kTestTag))) return CallNextHookEx(g_ms, nCode, w, l);
    App& app = *g_hookApp;

    int mc = mouse_code(w, m);
    if (mc) {
        bool d = w == WM_LBUTTONDOWN || w == WM_RBUTTONDOWN || w == WM_MBUTTONDOWN || w == WM_XBUTTONDOWN;
        if (app.capturing >= 0) { if (d) app.captureCode = mc; return 1; }
        if (app.recordingCombo) { engine_post(app.eng, mc, d); return 1; }
        engine_post(app.eng, mc, d);
        return CallNextHookEx(g_ms, nCode, w, l);
    }
    if (w == WM_MOUSEMOVE) {
        // Dynamic sensitivity: scale relative mouse movement while the aim key is held
        if (app.eng.aimActive) {
            int fi = feature_index(app, "dynamic");
            if (fi >= 0) {
                const FeatureDef& f = app.feats[fi];
                int aimKey = app.binds[B_AimKey];
                bool keyHeld = false;
                if (aimKey > 0) {
                    UINT vk = MapVirtualKeyW((UINT)(aimKey & 0xFF), MAPVK_VSC_TO_VK_EX);
                    if (vk) keyHeld = (GetAsyncKeyState((int)vk) & 0x8000) != 0;
                }
                bool whereOk = (int)f.val("where") == 0 || foreground_is_game();
                if (keyHeld && whereOk && app.eng.running && f.on) {
                    POINT p = m->pt;
                    if (!g_haveLastMouse) { g_lastMouse = p; g_haveLastMouse = true; return CallNextHookEx(g_ms, nCode, w, l); }
                    long dx = p.x - g_lastMouse.x, dy = p.y - g_lastMouse.y;
                    g_lastMouse = p;
                    double strength = f.val("strength") / 100.0, mult = f.val("multiplier") / 100.0, vert = f.val("vertical") / 100.0;
                    double kx = 1.0 + (mult - 1.0) * (1.0 + strength * 0.25);
                    double ky = kx * vert;
                    INPUT in{}; in.type = INPUT_MOUSE; in.mi.dwFlags = MOUSEEVENTF_MOVE;
                    in.mi.dx = (LONG)std::lround(dx * kx); in.mi.dy = (LONG)std::lround(dy * ky);
                    in.mi.dwExtraInfo = kMacrTag;
                    SendInput(1, &in, sizeof(in));
                    engine_trace_emit(0x2FF, true);
                    return 1;
                }
            }
        }
        // Edit assist: scale the user's own relative move toward a tile while a drag edit is held.
        if (assist_active(app)) {
            POINT p = m->pt;
            if (!g_haveLastMouse) { g_lastMouse = p; g_haveLastMouse = true; return CallNextHookEx(g_ms, nCode, w, l); }
            long dx = p.x - g_lastMouse.x, dy = p.y - g_lastMouse.y;
            if (dx != 0 || dy != 0) {
                float scale = 1.0f; int dist = 0; bool braked = false;
                bool chosen = assist_choose_move(app, (int)g_lastMouse.x, (int)g_lastMouse.y, (float)dx, (float)dy, &scale, &dist, &braked);
                if (chosen && std::fabs(scale - 1.0f) > 0.001f) {
                    long ox = (long)std::lround(dx * scale), oy = (long)std::lround(dy * scale);
                    if (ox == 0 && dx != 0) ox = dx > 0 ? 1 : -1;
                    if (oy == 0 && dy != 0) oy = dy > 0 ? 1 : -1;
                    INPUT in{}; in.type = INPUT_MOUSE; in.mi.dwFlags = MOUSEEVENTF_MOVE;
                    in.mi.dx = ox; in.mi.dy = oy; in.mi.dwExtraInfo = kMacrTag;
                    SendInput(1, &in, sizeof(in));
                    g_lastMouse.x += ox; g_lastMouse.y += oy;
                    assist_note_move((int)dx, (int)dy, (int)ox, (int)oy, scale, dist, braked);
                    engine_trace_emit(0x2FE, true);
                    return 1;
                }
                assist_note_move((int)dx, (int)dy, (int)dx, (int)dy, 1.0f, dist, false);
            }
            g_lastMouse = p; g_haveLastMouse = true;
            return CallNextHookEx(g_ms, nCode, w, l);
        }
        g_lastMouse = m->pt; g_haveLastMouse = true;
    }
    return CallNextHookEx(g_ms, nCode, w, l);
}

void engine_thread(Engine* e) {
    LARGE_INTEGER qf; QueryPerformanceFrequency(&qf);
    while (e->threadRun) {
        double now = engine_now_ms();
        LARGE_INTEGER q0, q1;
        {
            std::lock_guard<std::mutex> lk(e->mu);
            QueryPerformanceCounter(&q0);
            while (!e->queue.empty()) {
                auto ev = e->queue.front(); e->queue.pop_front();
                engine_key(*e, ev.first, ev.second, now);
            }
            engine_tick(*e, now);
            QueryPerformanceCounter(&q1);
        }
        double us = (double)(q1.QuadPart - q0.QuadPart) * 1e6 / (double)qf.QuadPart;
        double prev = g_respUs.load();
        g_respUs.store(prev <= 0.0 ? us : prev * 0.92 + us * 0.08);
        Sleep(1);
    }
}

} // namespace

double engine_resp_us() { return g_respUs.load(); }

bool engine_install_hooks(App& app) {
    g_hookApp = &app;
    HINSTANCE hi = GetModuleHandleW(nullptr);
    g_kb = SetWindowsHookExW(WH_KEYBOARD_LL, ll_keyboard, hi, 0);
    g_ms = SetWindowsHookExW(WH_MOUSE_LL, ll_mouse, hi, 0);
    return g_kb != nullptr && g_ms != nullptr;
}

void engine_remove_hooks() {
    if (g_kb) { UnhookWindowsHookEx(g_kb); g_kb = nullptr; }
    if (g_ms) { UnhookWindowsHookEx(g_ms); g_ms = nullptr; }
    g_hookApp = nullptr;
}

void engine_start_thread(Engine& e) {
    if (e.threadRun) return;
    e.threadRun = true;
    std::thread t(engine_thread, &e);
    t.detach();
}

void engine_shutdown(Engine& e) {
    e.threadRun = false;
    Sleep(5);
    std::lock_guard<std::mutex> lk(e.mu);
    engine_release_all(e);
    e.running = false;
}
