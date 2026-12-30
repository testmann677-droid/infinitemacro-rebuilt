// Infinity - reconstructed source (clean rebuild, no key system)
// Reverse-engineered from Infinity.exe 1.1 (SHA256 70e7cce857b5...).
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <string>
#include <vector>
#include <array>
#include <map>
#include <deque>
#include <mutex>
#include <cstdint>

#ifndef WS_EX_NOREDIRECTIONBITMAP
#define WS_EX_NOREDIRECTIONBITMAP 0x00200000L
#endif

struct App;
struct Engine;
struct Gfx;

// ---------------------------------------------------------------- bindings
// Order and names match the "keys" object of a profile JSON.
enum BindIdx {
    B_Edit = 0, B_Select, B_Reset, B_Pickaxe, B_Toggle, B_Wall, B_Stairs, B_Floor, B_Cone,
    B_Place, B_Sprint, B_PrefireKey, B_RetakeKey, B_MantleKey, B_QuickFireKey, B_HealKey,
    B_PickupKey, B_ComboKey, B_Fire, B_Shotgun, B_HealSlot, B_Jump, B_Crouch, B_Interact,
    B_AimKey, B_TurnKey, B_LookKey, B_SingleKey, B_DoubleKey, B_SimpleKey, B_QuickResetKey,
    B_COUNT
};

// Key codes: PS/2 set-1 scan code in the low byte, |0x100 for extended keys.
// Mouse buttons: 0x201 left, 0x202 right, 0x203 middle, 0x204, 0x205. 0 = unbound.
constexpr int KEY_F12 = 0x58;
constexpr int KEY_PAUSE = 0x45;

const char* bind_json_name(int i);
const char* bind_desc(int i);
const char* bind_row_label(int i);
int         bind_default(int i);
std::string key_name(int code);
int         key_parse(const std::string& text);
bool        key_valid(int code, bool isMenu);

// ---------------------------------------------------------------- features
enum class SKind { Toggle, Slider, Drop, Key, Button, Colour };

struct SettingDef {
    std::string key;          // JSON setting name
    std::string label;        // shown on the left
    std::string desc;         // tooltip line under the label
    SKind       kind = SKind::Toggle;
    float       def = 0.0f, mn = 0.0f, mx = 100.0f, step = 1.0f;
    std::string unit;         // " ms", " %", " px", " cm"
    std::vector<std::string> opts; // Drop options (or Toggle: 0=off,1=on)
    int         bind = -1;    // Key: which bind this keycap edits
    bool        stepless = false; // slider shows whole numbers only
    std::string group;        // section header shown above this row when it changes
    std::string groupDesc;    // small line under a new section header
    std::string btnText;      // Button: caption
};

struct FeatureDef {
    std::string id;
    std::string title;
    std::string shortDesc;
    std::string longDesc;
    int         tab = 0;          // 0 Editing, 1 Building, 2 Movement, 3 Utility, 4 Aim
    int         trigger = -1;     // bind index that triggers it, -1 = automatic
    bool        noTrigger = false;
    std::vector<SettingDef> settings;
    bool        on = false;
    std::map<std::string, float> sv; // live setting values
    float       val(const std::string& k) const {
        auto it = sv.find(k);
        return it == sv.end() ? 0.0f : it->second;
    }
};

void features_init(std::vector<FeatureDef>& feats);

// ---------------------------------------------------------------- HUD look
struct HudLook {
    int   style = 0;        // 0 Liquid, 1 Glass, 2 Key caps, 3 Text only
    float size = 100.0f;    // %
    float opacity = 90.0f;  // %
    float glow = 50.0f;     // %
    float flow = 50.0f;     // %
    float round = 55.0f;    // %
};

struct HudSettings {
    bool watermark = true;
    bool list = true;
    bool keys = false;
    bool mouse = false;
    bool ribbon = false;
    HudLook look;
};

struct Config {
    // Macros.json (app-wide)
    float accent[3] = { 0.949f, 0.663f, 0.494f }; // #F2A97E
    int   effect = 8;             // FX id, 8 = infinity
    float effectLevel = 100.0f;   // %
    float effectSpeed = 100.0f;   // %
    int   frost = 45;             // 0..100
    int   glass = 55;             // 0..100
    int   blur = 35;              // 0..100
    float scale = 100.0f;         // UI scale %
    bool  reducedMotion = false;
    bool  sound = true;           // sound on start and stop
    bool  intro = true;
    bool  hideCapture = false;
    bool  hideTaskbar = false;
    int   tutorial = 0;           // next tutorial step, -1 = done
    int   columns = 1;            // 1 or 2
    HudSettings hud;
    // profile-level
    int   gate = 1;               // 1 Everywhere, 2 In games only
    float tuningOn = 0.0f;
    float displayLimit = 0.0f;
    long long winX = -1, winY = -1;
    int   winW = 1280, winH = 820;
};

// ---------------------------------------------------------------- profiles
struct ComboEvent { float t = 0; int code = 0; bool down = false; };

struct Profile {
    std::string name;
    std::vector<int> binds;
    int menuKey = 0x152;
    bool on[B_COUNT + 0] = {};
    std::map<std::string, std::map<std::string, float>> feats;
    std::vector<ComboEvent> combo;
};

// ---------------------------------------------------------------- engine
struct Step {
    double t;     // ms from job start
    int    code;
    int    act;   // 0 = down, 1 = up
};

struct Job {
    int feat = -1;
    int kind = 0;
    std::vector<Step> steps;
    size_t next = 0;
    double start = 0;
    double loop = 0;      // >0: repeat every loop ms while its trigger is held
    int    holdBind = -1; // bind that must stay down for loop
    bool   active = false;
};

enum JobKind {
    JK_SINGLE = 1, JK_DOUBLE, JK_SIMPLE, JK_QR, JK_PREFIRE, JK_RETAKE, JK_QF, JK_FH,
    JK_MANTLE, JK_PICKUP, JK_CRPEEK, JK_CLICKSPRINT, JK_COMBO, JK_PULLOUT
};

struct DragRun {
    bool   active = false;
    double start = 0;
    double clickAt = 0;      // Select goes down here
    double minHold = 15;
    double releaseHold = 8;
    double delay = 12;
    double selDownAt = -1;
    bool   selDown = false;
    bool   look = false;     // look key currently suppresses selecting
    bool   released = false; // trigger let go
    double upAt = -1;        // when Select goes up
    bool   doneSel = false;
    int    extras = 0;       // bit0 reset, bit1 pickaxe, bit2 shoot, bit3 sprint
    double extraAt = -1;
    int    extraStart = 0;
};

struct Engine {
    App* app = nullptr;
    std::mutex mu;
    std::deque<std::pair<int, bool>> queue; // physical key events from hooks

    double now = 0;
    bool   running = false;
    bool   testMode = false;
    bool   threadRun = false;
    std::vector<std::pair<int, bool>> sent;  // test-mode log

    std::vector<Job> jobs;
    int    held[0x206] = {};       // synthetic key state (count of holds)
    bool   trigDown[B_COUNT] = {};
    bool   physFire = false;
    bool   physCrouch = false;
    DragRun drag;
    int    activeComboIdx = -1;

    // combo recording
    bool   recording = false;
    double recStart = 0;
    std::vector<ComboEvent> rec;

    // aim (dynamic sensitivity)
    bool   aimActive = false;
};

// ---------------------------------------------------------------- app
enum Page {
    PG_EDIT = 0, PG_BUILD, PG_MOVE, PG_UTIL, PG_AIM, PG_KEYS,
    PG_SETTINGS, PG_COLOURS, PG_PROFILES, PG_VISUALS, PG_TUTORIAL, PG_COUNT
};

struct Gfx;

struct App {
    HWND hwnd = nullptr;
    bool headless = false;       // --screenshots mode (offscreen render)
    int  width = 1280, height = 820;
    Config cfg;
    std::vector<FeatureDef> feats;
    std::vector<int> binds;      // B_COUNT
    int  menuKey = 0x152;
    std::string activeProfile = "Default";
    std::vector<ComboEvent> combo;
    Engine eng;
    Gfx* gfx = nullptr;

    // UI state
    int  page = PG_EDIT;
    int  pageOverride = -1;
    int  tutorialStep = -1;      // >=0 while the tutorial wizard is shown
    bool menuOpen = true;        // false: only the HUD overlay shows
    bool lockedHint = false;     // true: original locked-state footer text
    int  detailFeat = -1;        // feature opened in the detail view (-1 = list)
    bool gridOpen = false;       // full-screen page grid overview (original grid button)
    int  capturing = -1;         // bind index being captured, B_COUNT = menu key
    int  captureCode = -2;       // filled by the hook (UI thread)
    bool recordingCombo = false;
    std::string search;
    bool focusSearch = false;
    float sidebarAnim = 0;
    int  openDropdown = -1;      // widget id of the open dropdown
    float scroll[PG_COUNT] = {}; // manual scroll offset per page
    float contentH[PG_COUNT] = {};
    bool menuPopupOpen = false;
    int  anchorTrack[4] = {};
    std::string toast;
    double toastUntil = 0;
    double now = 0;              // ms since start (UI)
    double startMs = 0;
    int  hoverSetting = -1;
    bool showHudPreview = false;
    float hudPos[5][2] = { {0.03f,0.04f},{0.03f,0.14f},{0.03f,0.86f},{0.90f,0.88f},{0.70f,0.05f} };
    // profile dialogs
    bool newProfileOpen = false, renameProfileOpen = false, importOpen = false;
    char nameBuf[64] = {};
    char importBuf[1024] = {};
    std::string importMsg;
    // aim calibration
    bool calibrating = false;
    int  calibratePhase = 0;
    float calibrateTurn = 0;

    // helpers
    int  tabCount() const { return 5; }
    void setToast(const std::string& s, double ms = 2600);
};

// Tags written into dwExtraInfo of SendInput events. Hooks accept only TEST-tagged input from the desktop test.
constexpr ULONG_PTR kMacrTag = 0x4D414352; // "MACR" (macro output)
constexpr ULONG_PTR kTestTag = 0x54455354; // "TEST" (desktop test input)

// ---------------------------------------------------------------- keys.cpp
std::string key_capture_text(int code); // text shown in a keycap ("Press a key" handled by UI)

// window messages posted by the low-level hooks (UI thread handles them)
#define WM_APP_TOGGLE   (WM_APP + 3)
#define WM_APP_MENU     (WM_APP + 4)
#define WM_APP_PANIC    (WM_APP + 5)

double engine_now_ms();
bool   engine_install_hooks(App& app);
void   engine_remove_hooks();

// ---------------------------------------------------------------- features.cpp
int feature_index(const App& app, const std::string& id);

// ---------------------------------------------------------------- config.cpp
std::wstring exe_dir();
std::wstring profiles_dir();
void config_defaults(Config& c, std::vector<FeatureDef>& feats, std::vector<int>& binds, int& menuKey);
void config_load(App& app);
void config_save(const App& app);
void profile_reset_live(App& app);
std::string profile_serialize(const App& app);
bool profile_deserialize(App& app, const std::string& json, std::string* err);
void profiles_save(App& app, const std::string& name);
bool profiles_load(App& app, const std::string& name);
void profiles_delete(const std::string& name);
std::vector<std::string> profiles_list();
std::string make_share_code(const App& app);
bool read_share_code(App& app, const std::string& code, std::string* err);

// ---------------------------------------------------------------- engine.cpp
void engine_init(Engine& e, App* app, bool testMode);
void engine_shutdown(Engine& e);
void engine_start_thread(Engine& e);
void engine_post(Engine& e, int code, bool down);
void engine_tick(Engine& e, double now);
void engine_key(Engine& e, int code, bool down, double now);
void engine_send(Engine& e, int code, bool down);
void engine_release_all(Engine& e);
void engine_set_running(App& app, bool on);
void engine_toggle_running(App& app);
void engine_refresh_aim(Engine& e);
void engine_record_stop(App& app);
// ---------------------------------------------------------------- desktop_test.cpp
int desktop_test_run(App& app, const std::wstring& outDir);
int desktop_test_exit_code();
void engine_set_test_inject(bool on);
void engine_set_trace(void (*fn)(int, bool));
void engine_trace_emit(int code, bool down);
void sound_build();
void sound_play(App& app, bool start);
bool foreground_is_game();

// ---------------------------------------------------------------- assist.cpp
struct AssistTileView { float x0 = 0, y0 = 0, x1 = 0, y1 = 0, cx = 0, cy = 0; };
struct AssistStatsView {
    int tilesSeen = 0, scaledMoves = 0;
    int lastInDx = 0, lastInDy = 0, lastOutDx = 0, lastOutDy = 0;
    int lastScalePct = 100, lastDist = 0, lastBraked = 0;
    int captures = 0, lastFoundRaw = 0;
    double lastCaptureMs = 0;
};
void assist_start(App& app);
void assist_stop();
void assist_reset_drag();
bool assist_active(const App& app);
bool assist_choose_move(App& app, int curX, int curY, float dx, float dy, float* outScale, int* outDist, bool* outBraked);
void assist_note_move(int inDx, int inDy, int outDx, int outDy, float scale, int dist, bool braked);
int  assist_copy_active(AssistTileView* out, int maxOut);
void assist_stats(AssistStatsView* o);
void assist_stats_reset();

// ---------------------------------------------------------------- gfx.cpp
bool gfx_init(Gfx*& out, HWND hwnd, int w, int h, bool headless, std::string* err);
void gfx_set_ui_scale(Gfx* g, float s);
void gfx_shutdown(Gfx* g);
void gfx_resize(Gfx* g, int w, int h);
void gfx_frame(Gfx* g, App& app, bool drawBackground, float bgLevel);
void gfx_present(Gfx* g);
bool gfx_capture(Gfx* g, const std::wstring& pngPath);
bool gfx_composed(Gfx* g);
struct Gfx* gfx_create_offscreen(int w, int h);
void gfx_destroy_offscreen(Gfx* g);
void gfx_draw_background(Gfx* g, const float accent[3], int effect, float time, float level, float speed, int w, int h, float mouseX, float mouseY);
void gfx_ui_frame_begin(Gfx* g, int w, int h);
void gfx_ui_frame_end(Gfx* g);
void gfx_set_backdrop_rect(Gfx* g, float x0, float y0, float x1, float y1);
extern volatile int g_uiFrameSeq;   // incremented on every rendered frame
extern volatile int g_uiDrawnPage;  // page passed to ui_draw on the last rendered frame
UINT gfx_last_error();

// ---------------------------------------------------------------- fonts
struct Fonts {
    void* regular = nullptr;  // ImFont* : Inter Regular 15
    void* medium = nullptr;   // Inter Medium 15
    void* small = nullptr;    // Inter Regular 12.5
    void* smallMed = nullptr; // Inter Medium 12.5
    void* title = nullptr;    // Inter Medium 23
    void* big = nullptr;      // Inter Medium 34
    void* serif = nullptr;    // Inter Medium 14
    void* tiny = nullptr;     // Inter Medium 11.5
    void* body = nullptr;     // Inter Regular 15
    void* hero = nullptr;     // Inter Medium 28
};
extern Fonts g_fonts;

// ---------------------------------------------------------------- ui.cpp
void ui_init(App& app);
void ui_draw(App& app);
void ui_apply_style(App& app);
void hud_draw(App& app, float w, float h);
bool ui_wants_mouse(const App& app);

// ---------------------------------------------------------------- main.cpp
void app_toggle_menu(App& app);
void app_set_menu_open(App& app, bool open);
void app_apply_hud_window(App& app);
void app_begin_capture(App& app, int bindIdx);
void app_save_profile(App& app);

// ---------------------------------------------------------------- capture.cpp
int capture_run(const std::wstring& outDir);
int selftest_run();

// ---------------------------------------------------------------- demo state for screenshots
void demo_setup(App& app);
