// Edit assist: tile vision and movement scaling, rebuilt from Infinity 1.1 (0x14008a9e0 tile finder,
// 0x14008c890 tile choice / scaling, 0x140092100 worker, 0x14001fd70 settings).
// It finds tiles of the chosen tint on the screen, picks the nearest one in the direction of the
// user's own mouse movement (within reach, cos >= 0.6, lowest dist * (2 - cos)), and scales that
// movement: faster toward a tile (+boost), slower at the middle of a tile when the hand slows down
// (-brake). It never sends keys or buttons and never moves the mouse on its own; every scaled move
// is a relative mouse move tagged MACR, sent in answer to the user's own move.
#include "app.h"
#include <windows.h>
#include <atomic>
#include <thread>
#include <mutex>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

struct ATile { float x0, y0, x1, y1, cx, cy; };
struct ASnap { double t; ATile tiles[9]; int n; };
struct AComp { int area, minx, maxx, miny, maxy; long long sx, sy; };
struct RingSlot {};

constexpr int kRing = 16;

std::mutex g_mu;
ATile g_active[9]; int g_activeN = 0;
ASnap g_ring[kRing]; int g_ringCount = 0; int g_ringHead = 0;
ATile g_lastGood[9]; int g_lastGoodN = 0; double g_lastGoodAt = -1e9;
AssistStatsView g_stats;
std::atomic<bool> g_run{ false };
std::atomic<bool> g_stop{ false };
std::thread g_thread;
App* g_app = nullptr;
float g_speedEma = 0.0f;

unsigned colour_packed(float v) {
    if (v < 0.0f) v = 0.0f;
    if (v > 16777215.0f) v = 16777215.0f;
    return (unsigned)(v + 0.5f);
}

void rgb_hsv(int r, int g, int b, float& h, float& s, float& v) {
    float rf = r / 255.0f, gf = g / 255.0f, bf = b / 255.0f;
    float mx = std::max(rf, std::max(gf, bf)), mn = std::min(rf, std::min(gf, bf));
    float d = mx - mn;
    v = mx; s = mx > 1e-5f ? d / mx : 0.0f;
    if (d < 1e-6f) { h = 0.0f; return; }
    if (mx == rf) h = 60.0f * std::fmod((gf - bf) / d, 6.0f);
    else if (mx == gf) h = 60.0f * ((bf - rf) / d + 2.0f);
    else h = 60.0f * ((rf - gf) / d + 4.0f);
    if (h < 0.0f) h += 360.0f;
}

bool capture_screen(std::vector<unsigned char>& out, int& w, int& h, int& stride) {
    w = GetSystemMetrics(SM_CXSCREEN); h = GetSystemMetrics(SM_CYSCREEN);
    if (w <= 0 || h <= 0) return false;
    HDC sdc = GetDC(nullptr);
    if (!sdc) return false;
    HDC mdc = CreateCompatibleDC(sdc);
    if (!mdc) { ReleaseDC(nullptr, sdc); return false; }
    stride = ((w * 3 + 3) & ~3);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 24; bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) { if (bmp) DeleteObject(bmp); DeleteDC(mdc); ReleaseDC(nullptr, sdc); return false; }
    HGDIOBJ old = SelectObject(mdc, bmp);
    BOOL ok = BitBlt(mdc, 0, 0, w, h, sdc, 0, 0, SRCCOPY | CAPTUREBLT);
    GdiFlush();
    if (ok) { out.resize((size_t)stride * h); memcpy(out.data(), bits, (size_t)stride * h); }
    SelectObject(mdc, old); DeleteObject(bmp); DeleteDC(mdc); ReleaseDC(nullptr, sdc);
    return ok != 0;
}

// Half-resolution tint mask, connected components, bbox quads, skipMe circle, nearest-first to the crosshair.
int detect_tiles(const std::vector<unsigned char>& pix, int stride, int sw, int sh, unsigned packed,
                 bool skipMe, ATile* out, int maxOut) {
    int hw = sw / 2, hh = sh / 2;
    if (hw < 32 || hh < 32 || maxOut <= 0) return 0;
    int rr = (packed >> 16) & 255, rg = (packed >> 8) & 255, rb = packed & 255;
    float rh, rs, rv; rgb_hsv(rr, rg, rb, rh, rs, rv);
    std::vector<unsigned char> mask((size_t)hw * hh, 0);
    for (int y = 0; y < hh; ++y) {
        const unsigned char* row = pix.data() + (size_t)(y * 2) * stride;
        unsigned char* mrow = mask.data() + (size_t)y * hw;
        for (int x = 0; x < hw; ++x) {
            int b = row[x * 6 + 0], g = row[x * 6 + 1], r = row[x * 6 + 2];
            float ph, ps, pv; rgb_hsv(r, g, b, ph, ps, pv);
            float dh = std::fabs(ph - rh); if (dh > 180.0f) dh = 360.0f - dh;
            bool ok = dh <= 28.0f && pv > 0.33f && ps > 0.15f && (rs < 0.05f || ps >= rs * 0.45f);
            if (ok) mrow[x] = 1;
        }
    }
    float chx = sw * 0.5f, chy = sh * 0.5f;
    float skipR = std::max(36.0f, sh * 0.06f);
    std::vector<int> st;
    std::vector<ATile> found;
    for (int y = 0; y < hh; ++y) for (int x = 0; x < hw; ++x) {
        if (!mask[(size_t)y * hw + x]) continue;
        AComp c{}; c.minx = c.maxx = x; c.miny = c.maxy = y;
        st.clear(); st.push_back(y * hw + x); mask[(size_t)y * hw + x] = 0;
        while (!st.empty()) {
            int q = st.back(); st.pop_back();
            int qx = q % hw, qy = q / hw;
            c.area++; c.sx += qx; c.sy += qy;
            if (qx < c.minx) c.minx = qx; if (qx > c.maxx) c.maxx = qx;
            if (qy < c.miny) c.miny = qy; if (qy > c.maxy) c.maxy = qy;
            const int nx[4] = { qx - 1, qx + 1, qx, qx }, ny[4] = { qy, qy, qy - 1, qy + 1 };
            for (int k = 0; k < 4; ++k) {
                if (nx[k] < 0 || ny[k] < 0 || nx[k] >= hw || ny[k] >= hh) continue;
                size_t idx = (size_t)ny[k] * hw + nx[k];
                if (!mask[idx]) continue;
                mask[idx] = 0; st.push_back(ny[k] * hw + nx[k]);
            }
        }
        if (c.area < 120) continue;
        ATile t{};
        t.x0 = (float)(c.minx * 2); t.y0 = (float)(c.miny * 2);
        t.x1 = (float)((c.maxx + 1) * 2); t.y1 = (float)((c.maxy + 1) * 2);
        t.cx = (float)((double)c.sx / c.area * 2.0 + 1.0);
        t.cy = (float)((double)c.sy / c.area * 2.0 + 1.0);
        float bw = t.x1 - t.x0, bh = t.y1 - t.y0;
        if (bw > sw * 0.65f || bh > sh * 0.65f) continue;
        if (bw < 6 || bh < 6) continue;
        if (skipMe) {
            float dx = t.cx - chx, dy = t.cy - chy;
            if (dx * dx + dy * dy <= skipR * skipR) continue;
        }
        found.push_back(t);
    }
    std::sort(found.begin(), found.end(), [&](const ATile& a, const ATile& b) {
        float adx = a.cx - chx, ady = a.cy - chy, bdx = b.cx - chx, bdy = b.cy - chy;
        return adx * adx + ady * ady < bdx * bdx + bdy * bdy;
    });
    int n = std::min((int)found.size(), std::min(maxOut, 9));
    for (int i = 0; i < n; ++i) out[i] = found[i];
    return n;
}

void push_snap(double t, const ATile* tiles, int n) {
    ASnap& s = g_ring[g_ringHead];
    s.t = t; s.n = n;
    for (int i = 0; i < n; ++i) s.tiles[i] = tiles[i];
    g_ringHead = (g_ringHead + 1) % kRing;
    if (g_ringCount < kRing) ++g_ringCount;
}

void worker_main() {
    std::vector<unsigned char> pix;
    while (!g_stop) {
        App* app = g_app;
        int ai = app ? feature_index(*app, "assist") : -1;
        bool active = false;
        if (ai >= 0) {
            FeatureDef& f = app->feats[ai];
            active = f.on && app->eng.running && app->eng.drag.active && !app->eng.drag.released;
        }
        if (!active) {
            std::lock_guard<std::mutex> lk(g_mu);
            g_activeN = 0; g_ringCount = 0; g_ringHead = 0; g_speedEma = 0.0f;
            g_stats.tilesSeen = 0; g_stats.lastFoundRaw = 0;
            Sleep(10);
            continue;
        }
        FeatureDef& f = app->feats[ai];
        unsigned packed = colour_packed(f.val("colour"));
        bool skipMe = f.val("skipMe") > 0.5f;
        double trust = f.val("trust");
        int sw = 0, sh = 0, stride = 0;
        ATile tiles[9]; int n = 0, rawN = 0;
        double t0 = engine_now_ms();
        if (capture_screen(pix, sw, sh, stride)) rawN = detect_tiles(pix, stride, sw, sh, packed, skipMe, tiles, 9);
        double now = engine_now_ms();
        int useN = rawN;
        if (rawN > 0) {
            for (int i = 0; i < rawN; ++i) g_lastGood[i] = tiles[i];
            g_lastGoodN = rawN; g_lastGoodAt = now;
        } else if (trust > 0.0 && g_lastGoodN > 0 && now - g_lastGoodAt <= trust) {
            useN = g_lastGoodN;
            for (int i = 0; i < useN; ++i) tiles[i] = g_lastGood[i];
        }
        {
            std::lock_guard<std::mutex> lk(g_mu);
            push_snap(now, tiles, useN);
            for (int i = 0; i < useN; ++i) g_active[i] = tiles[i];
            g_activeN = useN;
            g_stats.tilesSeen = useN; g_stats.lastFoundRaw = rawN;
            g_stats.captures++; g_stats.lastCaptureMs = now - t0;
        }
        Sleep(12);
    }
}

} // namespace

void assist_start(App& app) {
    if (g_run.exchange(true)) { g_app = &app; return; }
    g_app = &app; g_stop = false;
    g_thread = std::thread(worker_main);
}

void assist_stop() {
    if (!g_run.exchange(false)) return;
    g_stop = true;
    if (g_thread.joinable()) g_thread.join();
    g_app = nullptr;
}

void assist_reset_drag() {
    std::lock_guard<std::mutex> lk(g_mu);
    g_speedEma = 0.0f;
    g_activeN = 0; g_ringCount = 0; g_ringHead = 0;
    g_stats.tilesSeen = 0; g_stats.lastFoundRaw = 0;
}

bool assist_active(const App& app) {
    int ai = feature_index(app, "assist");
    if (ai < 0) return false;
    const FeatureDef& f = app.feats[ai];
    return f.on && app.eng.running && app.eng.drag.active && !app.eng.drag.released;
}

// Decide the scale for the user's own move (dx, dy) from the cursor at (curX, curY).
bool assist_choose_move(App& app, int curX, int curY, float dx, float dy, float* outScale, int* outDist, bool* outBraked) {
    int ai = feature_index(app, "assist");
    if (ai < 0) return false;
    const FeatureDef& f = app.feats[ai];
    float speed = std::sqrt(dx * dx + dy * dy);
    float prevEma = g_speedEma;
    g_speedEma = prevEma <= 0.0f ? speed : prevEma * 0.8f + speed * 0.2f;
    if (speed < 0.5f) return false;
    float chx = GetSystemMetrics(SM_CXSCREEN) * 0.5f, chy = GetSystemMetrics(SM_CYSCREEN) * 0.5f;
    double lag = f.val("lag"); if (lag < 0.0) lag = 0.0;
    double reach = f.val("reach");
    ATile tiles[9]; int n = 0;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        if (g_ringCount <= 0) return false;
        double now = engine_now_ms();
        double want = now - lag;
        int pick = -1, oldest = -1;
        for (int k = 0; k < g_ringCount; ++k) {
            int idx = (g_ringHead - g_ringCount + k + kRing * 2) % kRing;
            if (oldest < 0) oldest = idx;
            if (g_ring[idx].t <= want) pick = idx;
        }
        if (pick < 0) pick = oldest;
        n = g_ring[pick].n;
        for (int i = 0; i < n; ++i) tiles[i] = g_ring[pick].tiles[i];
    }
    if (n <= 0) return false;
    int best = -1; float bestScore = 1e30f, bestCos = 0.0f, bestDist = 0.0f;
    for (int i = 0; i < n; ++i) {
        float tx = tiles[i].cx - chx, ty = tiles[i].cy - chy;
        float d = std::sqrt(tx * tx + ty * ty);
        if (d < 2.0f || d > reach) continue;
        float cosv = (tx * dx + ty * dy) / (d * speed);
        if (cosv < 0.6f) continue;
        float score = d * (2.0f - cosv);
        if (score < bestScore) { bestScore = score; best = i; bestCos = cosv; bestDist = d; }
    }
    if (best < 0) return false;
    float boost = f.val("boost") / 100.0f, brake = f.val("brake") / 100.0f;
    boost = std::max(0.0f, std::min(0.8f, boost)); brake = std::max(0.0f, std::min(0.7f, brake));
    float scale = 1.0f + boost; bool braked = false;
    float rad = 0.5f * std::max(tiles[best].x1 - tiles[best].x0, tiles[best].y1 - tiles[best].y0);
    float cdx = tiles[best].cx - (float)curX, cdy = tiles[best].cy - (float)curY;
    float cd = std::sqrt(cdx * cdx + cdy * cdy);
    bool slowing = prevEma > 0.5f && speed < prevEma * 0.85f;
    if (cd <= rad * 0.55f && slowing && brake > 0.0f) {
        scale = 1.0f - brake; if (scale < 0.25f) scale = 0.25f; braked = true;
    }
    if (outScale) *outScale = scale;
    if (outDist) *outDist = (int)(bestDist + 0.5f);
    if (outBraked) *outBraked = braked;
    return true;
}

void assist_note_move(int inDx, int inDy, int outDx, int outDy, float scale, int dist, bool braked) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (outDx != inDx || outDy != inDy) g_stats.scaledMoves++;
    g_stats.lastInDx = inDx; g_stats.lastInDy = inDy;
    g_stats.lastOutDx = outDx; g_stats.lastOutDy = outDy;
    g_stats.lastScalePct = (int)(scale * 100.0f + 0.5f);
    g_stats.lastDist = dist; g_stats.lastBraked = braked ? 1 : 0;
}

int assist_copy_active(AssistTileView* out, int maxOut) {
    std::lock_guard<std::mutex> lk(g_mu);
    int n = std::min(g_activeN, maxOut);
    for (int i = 0; i < n; ++i) {
        out[i].x0 = g_active[i].x0; out[i].y0 = g_active[i].y0;
        out[i].x1 = g_active[i].x1; out[i].y1 = g_active[i].y1;
        out[i].cx = g_active[i].cx; out[i].cy = g_active[i].cy;
    }
    return n;
}

void assist_stats(AssistStatsView* o) {
    if (!o) return;
    std::lock_guard<std::mutex> lk(g_mu);
    *o = g_stats;
}

void assist_stats_reset() {
    std::lock_guard<std::mutex> lk(g_mu);
    int keepTiles = g_stats.tilesSeen, keepRaw = g_stats.lastFoundRaw;
    g_stats = AssistStatsView();
    g_stats.tilesSeen = keepTiles; g_stats.lastFoundRaw = keepRaw;
}
