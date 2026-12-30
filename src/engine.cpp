// Input engine (core): SendInput with the "MACR" tag, timed macro jobs.
#include "app.h"
#include <cmath>


namespace {

double qpc_ms() {
    static LARGE_INTEGER f = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return x; }();
    LARGE_INTEGER c; QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / (double)f.QuadPart;
}

FeatureDef* feat(Engine& e, const char* id) {
    int i = feature_index(*e.app, id);
    return i < 0 ? nullptr : &e.app->feats[i];
}
int fidx(Engine& e, const char* id) { return feature_index(*e.app, id); }

Job& add_job(Engine& e, int f, int kind, double start, double loop = 0, int holdBind = -1) {
    e.jobs.emplace_back();
    Job& j = e.jobs.back();
    j.feat = f; j.kind = kind; j.start = start; j.loop = loop; j.holdBind = holdBind; j.active = true;
    return j;
}
void step(Job& j, double t, int act, int code) { if (code) j.steps.push_back({ t, code, act }); }
void press(Job& j, double t, int code, double len = 14) { step(j, t, 0, code); step(j, t + len, 1, code); }

void send_edge(Engine& e, int code, bool down) {
    if (code <= 0) return;
    if (e.testMode) { e.sent.push_back({ code, down }); return; }
    if (code >= 0x201 && code <= 0x205) {
        INPUT in{};
        in.type = INPUT_MOUSE;
        in.mi.dwExtraInfo = kMacrTag;
        switch (code) {
        case 0x201: in.mi.dwFlags = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP; break;
        case 0x202: in.mi.dwFlags = down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP; break;
        case 0x203: in.mi.dwFlags = down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP; break;
        case 0x204: in.mi.dwFlags = down ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP; in.mi.mouseData = XBUTTON1; break;
        case 0x205: in.mi.dwFlags = down ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP; in.mi.mouseData = XBUTTON2; break;
        default: return;
        }
        SendInput(1, &in, sizeof(in));
        engine_trace_emit(code, down);
        return;
    }
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = (WORD)(code & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((code & 0x100) ? KEYEVENTF_EXTENDEDKEY : 0) | (down ? 0 : KEYEVENTF_KEYUP);
    in.ki.dwExtraInfo = kMacrTag;
    SendInput(1, &in, sizeof(in));
    engine_trace_emit(code, down);
}

void down(Engine& e, int code) {
    if (code <= 0) return;
    if (e.held[code]++ == 0) send_edge(e, code, true);
}
void up(Engine& e, int code) {
    if (code <= 0 || e.held[code] <= 0) return;
    if (--e.held[code] == 0) send_edge(e, code, false);
}
void force_up(Engine& e, int code) {
    if (code <= 0 || e.held[code] <= 0) return;
    e.held[code] = 0;
    send_edge(e, code, false);
}

bool still_on(Engine& e, int f) {
    if (f < 0 || !e.running) return false;
    App* a = e.app;
    if (a->cfg.gate == 2 && !e.testMode && !foreground_is_game()) return false;
    return a->feats[f].on;
}

int weapon_for_pullout(Engine& e) {
    int pi = fidx(e, "pullout");
    if (pi < 0 || !e.app->feats[pi].on) return -1;
    const FeatureDef& p = e.app->feats[pi];
    return p.val("weapon") >= 1.5f ? e.app->binds[B_Shotgun] : e.app->binds[B_Pickaxe];
}

void schedule_pullout(Engine& e, double at) {
    int pi = fidx(e, "pullout");
    if (pi < 0 || !e.app->feats[pi].on) return;
    int code = weapon_for_pullout(e);
    if (!code) return;
    Job& j = add_job(e, pi, JK_PULLOUT, at);
    press(j, 0, code, 15);
}

// ---- feature jobs -----------------------------------------------------------
void start_single(Engine& e, double now) {
    App* a = e.app;
    Job& j = add_job(e, fidx(e, "single"), JK_SINGLE, now);
    int edit = a->binds[B_Edit], sel = a->binds[B_Select];
    press(j, 0, edit, 10);
    press(j, 15, sel, 20);
    press(j, 43, edit, 10);
}

void start_double(Engine& e, double now, int holdBind) {
    App* a = e.app;
    int fi = fidx(e, "double");
    double interval = a->feats[fi].val("interval");
    Job& j = add_job(e, fi, JK_DOUBLE, now, std::max(60.0, interval), holdBind);
    int edit = a->binds[B_Edit], sel = a->binds[B_Select];
    press(j, 0, edit, 10);
    press(j, 15, sel, 18);
    press(j, 42, edit, 10);
}

void start_simple(Engine& e, double now, int holdBind) {
    int fi = fidx(e, "simple");
    double interval = std::max(30.0, (double)e.app->feats[fi].val("interval"));
    Job& j = add_job(e, fi, JK_SIMPLE, now, interval, holdBind);
    press(j, 0, e.app->binds[B_Edit], 12);
}

void start_quickreset(Engine& e, double now) {
    App* a = e.app;
    int fi = fidx(e, "quickreset");
    double w = a->feats[fi].val("wait");
    Job& j = add_job(e, fi, JK_QR, now);
    int edit = a->binds[B_Edit], reset = a->binds[B_Reset];
    press(j, 0, edit, 10);
    press(j, 10 + w, reset, 14);
    press(j, 26 + 2 * w, edit, 10);
}

void start_shot_wall(Engine& e, const char* id, int kind, double now) {
    App* a = e.app;
    int fi = fidx(e, id);
    const FeatureDef& f = a->feats[fi];
    int shots = std::max(1, (int)f.val("shots"));
    double delay = f.val("delay");
    Job& j = add_job(e, fi, kind, now);
    const double TAP = 30.0, GAP = 14.0;
    double t = 0;
    for (int i = 0; i < shots; ++i) { press(j, t, a->binds[B_Fire], TAP); t += TAP + GAP; }
    t -= GAP;
    if (kind == JK_RETAKE) {
        t += GAP; press(j, t, a->binds[B_Wall], TAP); t += TAP + delay;
    } else {
        t += delay; press(j, t, a->binds[B_Wall], TAP); t += TAP + GAP;
    }
    press(j, t, a->binds[B_Place], TAP);
}

void start_quickfire(Engine& e, double now, int holdBind) {
    App* a = e.app;
    int fi = fidx(e, "quickfire");
    const FeatureDef& f = a->feats[fi];
    double equip = std::max(5.0, (double)f.val("equip"));
    double shoot = f.val("shoot");
    double pause = f.val("pause");
    bool heldThrough = f.val("hold") < 0.5f;
    double period = equip + shoot + pause;
    Job& j = add_job(e, fi, JK_QF, now, period, holdBind);
    int pick = a->binds[B_Pickaxe], sg = a->binds[B_Shotgun], fire = a->binds[B_Fire];
    press(j, 0, pick, equip);
    if (heldThrough) {
        step(j, 3, 0, fire);
        press(j, equip, sg, 12);
        step(j, equip + shoot, 1, fire);
    } else {
        press(j, 3, fire, std::max(1.0, equip - 5));
        press(j, equip, sg, 12);
        press(j, equip + shoot, fire, 15);
    }
}

void start_fastheal(Engine& e, double now) {
    App* a = e.app;
    int fi = fidx(e, "fastheal");
    double d = a->feats[fi].val("delay");
    Job& j = add_job(e, fi, JK_FH, now);
    press(j, 0, a->binds[B_HealSlot], 12);
    press(j, 14 + d, a->binds[B_Fire], 15);
}

void start_mantle(Engine& e, double now, int holdBind) {
    int fi = fidx(e, "mantle");
    double d = std::max(20.0, (double)e.app->feats[fi].val("delay"));
    Job& j = add_job(e, fi, JK_MANTLE, now, d, holdBind);
    press(j, 0, e.app->binds[B_Jump], 15);
}

void start_pickup(Engine& e, double now, int holdBind) {
    int fi = fidx(e, "pickup");
    double d = std::max(20.0, (double)e.app->feats[fi].val("delay"));
    Job& j = add_job(e, fi, JK_PICKUP, now, d, holdBind);
    press(j, 0, e.app->binds[B_Interact], std::min(12.0, d * 0.5));
}

void start_antiaim(Engine& e, double now) {
    int fi = fidx(e, "antiaim");
    if (fi < 0) return;
    for (auto& j : e.jobs) if (j.active && j.kind == JK_MANTLE && j.feat == fi) return; // reuse kind for a simple loop
    double d = std::max(25.0, (double)e.app->feats[fi].val("delay"));
    Job& j = add_job(e, fi, JK_MANTLE, now + 1, d, B_Crouch);
    press(j, 0, e.app->binds[B_Crouch], 12);
}

void start_combo(Engine& e, double now, int holdBind, int comboIdx) {
    App* a = e.app;
    int fi = comboIdx;
    const FeatureDef& f = a->feats[fi];
    if (a->combo.empty()) return;
    double speed = std::max(50.0, (double)f.val("speed"));
    double k = 100.0 / speed;
    bool whileHeld = f.val("repeat") < 0.5f;
    double lastT = 0;
    for (const auto& ev : a->combo) lastT = std::max(lastT, (double)ev.t * k);
    double loop = lastT + std::max(0.0, (double)f.val("pause")) + 30.0;
    Job& j = add_job(e, fi, JK_COMBO, now, loop, whileHeld ? holdBind : -2);
    for (const auto& ev : a->combo) step(j, ev.t * k, ev.down ? 0 : 1, ev.code);
}

void stop_kind(Engine& e, int kind) {
    for (auto& j : e.jobs) if (j.active && j.kind == kind) {
        for (size_t i = j.next; i < j.steps.size(); ++i) if (j.steps[i].act == 1) up(e, j.steps[i].code);
        j.active = false;
    }
}

// ---- drag edit ---------------------------------------------------------------
void drag_schedule_extras(Engine& e, double now) {
    App* a = e.app;
    DragRun& d = e.drag;
    int pcode = weapon_for_pullout(e);
    if (pcode < 0 && (d.extras & 2)) pcode = a->binds[B_Pickaxe];
    double pt = 60;
    if (pcode > 0 && weapon_for_pullout(e) > 0) pt = a->feats[fidx(e, "pullout")].val("delay");
    bool any = pcode > 0 || (d.extras & (4 | 8));
    if (!any) { d.extraAt = -1000; return; }
    double base = now + (pcode > 0 ? pt : 60);
    Job& j = add_job(e, -1, JK_PULLOUT, base);
    if (pcode > 0) press(j, 0, pcode, 15);
    if (d.extras & 4) press(j, 40, a->binds[B_Fire], 15);
    if (d.extras & 8) press(j, 70, a->binds[B_Sprint], 15);
    d.extraAt = now + pt + 200;
}

void drag_start(Engine& e, double now) {
    App* a = e.app;
    int fi = fidx(e, "drag");
    const FeatureDef& f = a->feats[fi];
    DragRun& d = e.drag;
    d = DragRun();
    d.active = true; d.start = now;
    d.delay = f.val("delay"); d.minHold = f.val("minHold"); d.releaseHold = f.val("release");
    d.clickAt = now + d.delay;
    d.extras = (f.val("resetFirst") > 0.5f ? 1 : 0) | (f.val("equipPickaxe") > 0.5f ? 2 : 0) |
               (f.val("shootAfter") > 0.5f ? 4 : 0) | (f.val("sprintAfter") > 0.5f ? 8 : 0);
    if (d.extras & 1) {
        Job& j = add_job(e, fi, 0, now);
        press(j, 0, a->binds[B_Reset], 6);   // finish before the select down (default delay 10 ms)
    }
}

void drag_tick(Engine& e, double now) {
    DragRun& d = e.drag;
    if (!d.active) return;
    App* a = e.app;
    int sel = a->binds[B_Select];
    if (!d.selDown && !d.look && !d.released && now >= d.clickAt) {
        down(e, sel);
        d.selDown = true; d.selDownAt = now;
    }
    if (d.released) {
        if (!d.doneSel && now >= d.upAt) {
            if (d.selDown) { up(e, sel); d.selDown = false; }
            d.doneSel = true;
            drag_schedule_extras(e, now);
        }
        if (d.doneSel && now > d.extraAt) {
            d.active = false;
        }
    }
}

void drag_end(Engine& e, double now) {
    DragRun& d = e.drag;
    if (!d.active || d.released) return;
    d.released = true;
    double t = now;
    if (d.selDown) t = std::max(now, d.selDownAt + d.minHold);
    d.upAt = t + d.releaseHold;
}

void fire_release(Engine& e, double now) {
    App* a = e.app;
    int cp = fidx(e, "crouchpeek");
    if (cp >= 0 && a->feats[cp].on) {
        int count = std::max(1, (int)a->feats[cp].val("count"));
        double d = std::max(10.0, (double)a->feats[cp].val("delay"));
        Job& j = add_job(e, cp, JK_CRPEEK, now + 1);
        for (int i = 0; i < count; ++i) press(j, i * d, a->binds[B_Crouch], std::min(15.0, d * 0.6));
    }
    int cs = fidx(e, "clicksprint");
    if (cs >= 0 && a->feats[cs].on) {
        Job& j = add_job(e, cs, JK_CLICKSPRINT, now + 1);
        press(j, a->feats[cs].val("delay"), a->binds[B_Sprint], 10);
    }
}

} // namespace

double engine_now_ms() { return qpc_ms(); }

void engine_send(Engine& e, int code, bool d) { send_edge(e, code, d); }

void engine_release_all(Engine& e) {
    for (int c = 1; c < 0x206; ++c) {
        if (e.held[c] > 0) { e.held[c] = 0; send_edge(e, c, false); }
    }
    for (auto& j : e.jobs) j.active = false;
    e.jobs.clear();
    e.drag = DragRun();
    for (int i = 0; i < B_COUNT; ++i) e.trigDown[i] = false;
    e.physFire = false;
}

void engine_init(Engine& e, App* app, bool testMode) {
    e.app = app; e.testMode = testMode; e.running = false; e.now = 0;
    e.jobs.clear(); e.sent.clear(); e.queue.clear(); e.rec.clear(); e.recording = false;
    memset(e.held, 0, sizeof(e.held));
    memset(e.trigDown, 0, sizeof(e.trigDown));
    e.drag = DragRun(); e.physFire = false; e.physCrouch = false; e.aimActive = false;
}

void engine_refresh_aim(Engine& e) {
    App* a = e.app;
    if (!a) return;
    int di = fidx(e, "dynamic");
    if (di < 0) { e.aimActive = false; return; }
    const FeatureDef& f = a->feats[di];
    bool keySet = a->binds[B_AimKey] != 0;
    e.aimActive = f.on && keySet && a->cfg.gate != 0;
}

void engine_record_stop(App& app) {
    Engine& e = app.eng;
    {
        std::lock_guard<std::mutex> lk(e.mu);
        if (e.recording) {
            e.recording = false;
            app.combo = e.rec;
            e.rec.clear();
        }
    }
    app.recordingCombo = false;
    if (app.combo.empty()) app.setToast("Nothing recorded");
}

void engine_post(Engine& e, int code, bool d) {
    std::lock_guard<std::mutex> lk(e.mu);
    e.queue.push_back({ code, d });
}

void engine_key(Engine& e, int code, bool d, double now) {
    App* a = e.app;
    if (!a || code == 0) return;
    if (e.recording) {
        e.rec.push_back({ (float)(now - e.recStart), code, d });
        return;
    }
    bool allowed = e.running && (a->cfg.gate == 1 || e.testMode || foreground_is_game());

    for (int i = 0; i < B_COUNT; ++i) if (a->binds[i] == code) e.trigDown[i] = d;
    if (code == a->binds[B_Fire] && code == 0x201) {
        if (d) e.physFire = true;
        else { e.physFire = false; if (allowed) fire_release(e, now); }
    }
    if (code == a->binds[B_LookKey] && e.drag.active) {
        DragRun& dr = e.drag;
        const FeatureDef* f = feat(e, "drag");
        int mode = f ? (int)f->val("lookMode") : 0;
        if (mode == 1) { if (d) dr.look = !dr.look; }
        else dr.look = d;
        if (dr.look && dr.selDown && now >= dr.selDownAt + dr.minHold) {
            up(e, a->binds[B_Select]); dr.selDown = false;
        } else if (!dr.look && !dr.selDown && !dr.released && now >= dr.clickAt) {
            down(e, a->binds[B_Select]); dr.selDown = true; dr.selDownAt = now;
        }
    }

    if (d) {
        // ---- per-feature triggers
        bool dragOn = false, singleOn = false, dblOn = false, simpleOn = false;
        int fi;
        if ((fi = fidx(e, "drag")) >= 0 && a->feats[fi].on && code == a->binds[B_Edit] && a->binds[B_Edit] != 0) dragOn = !e.drag.active;
        if (!dragOn && (fi = fidx(e, "single")) >= 0 && a->feats[fi].on) {
            int k = a->binds[B_SingleKey]; if (k == 0) k = a->binds[B_Edit];
            if (k == code && (a->binds[B_SingleKey] != 0 || !a->feats[fidx(e, "drag")].on)) singleOn = true;
        }
        if (!dragOn && !singleOn && (fi = fidx(e, "double")) >= 0 && a->feats[fi].on) {
            int k = a->binds[B_DoubleKey]; if (k == 0) k = a->binds[B_Edit];
            if (k == code && (a->binds[B_DoubleKey] != 0 || !a->feats[fidx(e, "drag")].on)) dblOn = true;
        }
        if (!dragOn && !singleOn && !dblOn && (fi = fidx(e, "simple")) >= 0 && a->feats[fi].on) {
            int k = a->binds[B_SimpleKey]; if (k == 0) k = a->binds[B_Edit];
            if (k == code && (a->binds[B_SimpleKey] != 0 || !a->feats[fidx(e, "drag")].on)) simpleOn = true;
        }
        if (allowed) {
            if (dragOn) drag_start(e, now);
            else if (singleOn) start_single(e, now);
            else if (dblOn) {
                int hb = a->binds[B_DoubleKey] != 0 ? B_DoubleKey : B_Edit;
                bool already = false; for (auto& j : e.jobs) if (j.active && j.kind == JK_DOUBLE) already = true;
                if (!already) start_double(e, now, hb);
            } else if (simpleOn) {
                int hb = a->binds[B_SimpleKey] != 0 ? B_SimpleKey : B_Edit;
                bool already = false; for (auto& j : e.jobs) if (j.active && j.kind == JK_SIMPLE) already = true;
                if (!already) start_simple(e, now, hb);
            }
            if ((fi = fidx(e, "quickreset")) >= 0 && a->feats[fi].on && code == a->binds[B_QuickResetKey] && !e.drag.active && a->binds[B_QuickResetKey] != 0) start_quickreset(e, now);
            if ((fi = fidx(e, "prefire")) >= 0 && a->feats[fi].on && code == a->binds[B_PrefireKey] && a->binds[B_PrefireKey] != 0) start_shot_wall(e, "prefire", JK_PREFIRE, now);
            if ((fi = fidx(e, "retake")) >= 0 && a->feats[fi].on && code == a->binds[B_RetakeKey] && a->binds[B_RetakeKey] != 0) start_shot_wall(e, "retake", JK_RETAKE, now);
            if ((fi = fidx(e, "mantle")) >= 0 && a->feats[fi].on && code == a->binds[B_MantleKey] && a->binds[B_MantleKey] != 0) start_mantle(e, now, B_MantleKey);
            if ((fi = fidx(e, "pickup")) >= 0 && a->feats[fi].on && code == a->binds[B_PickupKey] && code != 0) start_pickup(e, now, B_PickupKey);
            if ((fi = fidx(e, "fastheal")) >= 0 && a->feats[fi].on && code == a->binds[B_HealKey] && a->binds[B_HealKey] != 0) start_fastheal(e, now);
            if ((fi = fidx(e, "quickfire")) >= 0 && a->feats[fi].on && code == a->binds[B_QuickFireKey] && a->binds[B_QuickFireKey] != 0) {
                bool already = false; for (auto& j : e.jobs) if (j.active && j.kind == JK_QF) already = true;
                if (!already) start_quickfire(e, now, B_QuickFireKey);
            }
            if ((fi = fidx(e, "antiaim")) >= 0 && a->feats[fi].on && code == a->binds[B_Crouch]) start_antiaim(e, now);
            if ((fi = fidx(e, "combo")) >= 0 && a->feats[fi].on && code == a->binds[B_ComboKey] && code != 0) {
                bool active = false; for (auto& j : e.jobs) if (j.active && j.kind == JK_COMBO) active = true;
                bool pressOnce = a->feats[fi].val("repeat") >= 0.5f;
                if (pressOnce) {
                    if (active) stop_kind(e, JK_COMBO);
                    else start_combo(e, now, -1, fi);
                } else if (!active) {
                    start_combo(e, now, B_ComboKey, fi);
                }
            }
            // Instant build piece keys
            if ((fi = fidx(e, "instabuild")) >= 0 && a->feats[fi].on) {
                const FeatureDef& f = a->feats[fi];
                struct Piece { int bind; const char* key; const char* wait; };
                const Piece pieces[4] = { { B_Wall, "pieceWall", "wallWait" }, { B_Stairs, "pieceStairs", "stairsWait" },
                                          { B_Floor, "pieceFloor", "floorWait" }, { B_Cone, "pieceCone", "coneWait" } };
                for (const auto& pc : pieces) {
                    int key = a->binds[pc.bind];
                    if (!key || code != key || f.val(pc.key) < 0.5f) continue;
                    int place = a->binds[B_Place];
                    if (!place) break;
                    double wait = f.val(pc.wait);
                    int mode = (int)f.val("placement");
                    bool active = false; for (auto& j : e.jobs) if (j.active && j.kind == 0 && j.feat == fi) active = true;
                    if (active) break;
                    Job& j = add_job(e, fi, 0, now, (mode == 2 || mode == 0) ? std::max(15.0, (double)f.val("turbo")) : 0, pc.bind);
                    if (mode == 0) step(j, wait, 0, place);
                    else if (mode == 1) press(j, wait, place, 18);
                    else press(j, wait, place, 16);
                }
            }
        }
    } else {
        // release events
        if (e.drag.active && !e.drag.released && code == a->binds[B_Edit]) drag_end(e, now);
        if (code != 0) {
            for (auto& j : e.jobs) {
                if (!j.active) continue;
                if (j.kind == 0 && j.feat >= 0 && j.holdBind >= 0 && a->binds[j.holdBind] == code) {
                    // piece key let go: stop the Instant build job and let go of Place
                    force_up(e, a->binds[B_Place]);
                    j.active = false;
                }
            }
        }
    }
}

void engine_tick(Engine& e, double now) {
    e.now = now;
    App* a = e.app;
    if (!a) return;
    drag_tick(e, now);

    for (auto& j : e.jobs) {
        if (!j.active) continue;
        while (j.next < j.steps.size() && j.start + j.steps[j.next].t <= now) {
            const Step& s = j.steps[j.next++];
            if (s.act == 0) down(e, s.code); else up(e, s.code);
        }
        if (j.next >= j.steps.size()) {
            bool loop = false;
            if (j.loop > 0 && still_on(e, j.feat)) {
                if (j.holdBind == -2) loop = true;
                else if (j.holdBind >= 0) loop = e.trigDown[j.holdBind];
            }
            if (loop) {
                j.next = 0;
                j.start = j.start + j.loop;
                if (j.start < now) j.start = now;
            } else {
                j.active = false;
                int kind = j.kind, f = j.feat;
                if (kind == JK_SINGLE || kind == JK_QR || kind == JK_DOUBLE) {
                    if (!(kind == JK_DOUBLE && e.trigDown[B_DoubleKey])) schedule_pullout(e, now + 30);
                } else if (kind == JK_PULLOUT) {
                    (void)f;
                }
            }
        }
    }
    // prune dead jobs
    for (size_t i = 0; i < e.jobs.size();) {
        if (!e.jobs[i].active) e.jobs.erase(e.jobs.begin() + (ptrdiff_t)i); else ++i;
    }
}

void engine_set_running(App& app, bool on) {
    Engine& e = app.eng;
    bool was;
    {
        std::lock_guard<std::mutex> lk(e.mu);
        was = e.running;
        e.running = on;
        if (!on) engine_release_all(e);
    }
    if (was != on) {
        if (app.cfg.sound) sound_play(app, on);
        if (!on) app.setToast("Stopped. All keys released.");
    }
}

void engine_toggle_running(App& app) { engine_set_running(app, !app.eng.running); }

