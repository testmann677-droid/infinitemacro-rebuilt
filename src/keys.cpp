// Key tables and key-code helpers (RE: bind table 31 entries, defaults from the default state block).
#include "app.h"
#include <cstdio>
#include <cstring>
#include <cctype>

namespace {

struct BindInfo { const char* json; const char* desc; int def; bool game; };

const BindInfo kBind[B_COUNT] = {
    { "Edit",          "Edit key in game",       0x2E, true  },
    { "Select",        "Select edit tiles",      0x18, true  },
    { "Reset",         "Reset edit",             0x202, true },
    { "Pickaxe",       "Pickaxe slot",           0x02, true  },
    { "Toggle",        "Start / stop",           0x42, false },
    { "Wall",          "Wall",                   0x10, false },
    { "Stairs",        "Stairs",                 0x12, false },
    { "Floor",         "Floor",                  0x21, false },
    { "Cone",          "Cone",                   0x2F, false },
    { "Place",         "Place building",         0x201, true },
    { "Sprint",        "Sprint",                 0x2A, true  },
    { "PrefireKey",    "Prefire trigger",        0x3E, false },
    { "RetakeKey",     "Wall Retake trigger",    0x3F, false },
    { "MantleKey",     "Zenn Mantle trigger",    0x40, false },
    { "QuickFireKey",  "Quick Fire trigger",     0x41, false },
    { "HealKey",       "Fast Heal trigger",      0x43, false },
    { "PickupKey",     "Pickup trigger",         0x44, false },
    { "ComboKey",      "Own combo trigger",      0x00, false },
    { "Fire",          "Fire / use item",        0x201, true },
    { "Shotgun",       "Shotgun slot",           0x03, true  },
    { "HealSlot",      "Heal slot",              0x05, true  },
    { "Jump",          "Jump / mantle",          0x39, true  },
    { "Crouch",        "Crouch",                 0x1D, true  },
    { "Interact",      "Pickup / interact",      0x22, true  },
    { "AimKey",        "Dynamic sensitivity",    0x00, false },
    { "TurnKey",       "Full turn finder",       0x57, false },
    { "LookKey",       "Look around",            0x38, false },
    { "SingleKey",     "Single edit trigger",    0x00, false },
    { "DoubleKey",     "Double edit trigger",    0x00, false },
    { "SimpleKey",     "Simple edit trigger",    0x00, false },
    { "QuickResetKey", "Quick reset trigger",    0x3D, false },
};

// Names for scan codes (matches the in-binary display table).
struct NameRow { int code; const char* name; };
const NameRow kNames[] = {
    { 0x01, "Esc" }, { 0x02, "1" }, { 0x03, "2" }, { 0x04, "3" }, { 0x05, "4" }, { 0x06, "5" },
    { 0x07, "6" }, { 0x08, "7" }, { 0x09, "8" }, { 0x0A, "9" }, { 0x0B, "0" }, { 0x0C, "-" },
    { 0x0D, "=" }, { 0x0E, "Backspace" }, { 0x0F, "Tab" }, { 0x10, "Q" }, { 0x11, "W" },
    { 0x12, "E" }, { 0x13, "R" }, { 0x14, "T" }, { 0x15, "Y" }, { 0x16, "U" }, { 0x17, "I" },
    { 0x18, "O" }, { 0x19, "P" }, { 0x1A, "[" }, { 0x1B, "]" }, { 0x1C, "Enter" },
    { 0x1D, "L Ctrl" }, { 0x1E, "A" }, { 0x1F, "S" }, { 0x20, "D" }, { 0x21, "F" },
    { 0x22, "G" }, { 0x23, "H" }, { 0x24, "J" }, { 0x25, "K" }, { 0x26, "L" }, { 0x27, ";" },
    { 0x28, "'" }, { 0x29, "`" }, { 0x2A, "L Shift" }, { 0x2B, "\\" }, { 0x2C, "Z" },
    { 0x2D, "X" }, { 0x2E, "C" }, { 0x2F, "V" }, { 0x30, "B" }, { 0x31, "N" }, { 0x32, "M" },
    { 0x33, "," }, { 0x34, "." }, { 0x35, "/" }, { 0x36, "R Shift" }, { 0x37, "Num *" },
    { 0x38, "L Alt" }, { 0x39, "Space" }, { 0x3A, "Caps Lock" },
    { 0x3B, "F1" }, { 0x3C, "F2" }, { 0x3D, "F3" }, { 0x3E, "F4" }, { 0x3F, "F5" },
    { 0x40, "F6" }, { 0x41, "F7" }, { 0x42, "F8" }, { 0x43, "F9" }, { 0x44, "F10" },
    { 0x57, "F11" }, { 0x58, "F12" },
    { 0x45, "Pause" }, { 0x46, "Scroll Lock" }, { 0x47, "Num 7" }, { 0x48, "Num 8" },
    { 0x49, "Num 9" }, { 0x4A, "Num -" }, { 0x4B, "Num 4" }, { 0x4C, "Num 5" },
    { 0x4D, "Num 6" }, { 0x4E, "Num +" }, { 0x4F, "Num 1" }, { 0x50, "Num 2" },
    { 0x51, "Num 3" }, { 0x52, "Num 0" }, { 0x53, "Num ." },
    { 0x15B, "L Win" }, { 0x15C, "R Win" }, { 0x15D, "Menu" },
    { 0x11C, "Num Enter" }, { 0x11D, "R Ctrl" }, { 0x135, "Num /" }, { 0x137, "Print" },
    { 0x138, "R Alt" }, { 0x145, "Num Lock" }, { 0x146, "Break" }, { 0x147, "Home" },
    { 0x148, "Up" }, { 0x149, "Page Up" }, { 0x14B, "Left" }, { 0x14D, "Right" },
    { 0x14F, "End" }, { 0x150, "Down" }, { 0x151, "Page Down" }, { 0x152, "Insert" },
    { 0x153, "Delete" },
    { 0x201, "LButton" }, { 0x202, "RButton" }, { 0x203, "MButton" }, { 0x204, "XButton1" },
    { 0x205, "XButton2" },
};

} // namespace

const char* bind_json_name(int i) { return (i >= 0 && i < B_COUNT) ? kBind[i].json : ""; }
const char* bind_desc(int i)      { return (i >= 0 && i < B_COUNT) ? kBind[i].desc : ""; }
int         bind_default(int i)   { return (i >= 0 && i < B_COUNT) ? kBind[i].def : 0; }

const char* bind_row_label(int i) {
    if (i == B_Toggle) return "Start / stop";
    if (i == B_LookKey) return "Look key";
    return bind_desc(i);
}

std::string key_name(int code) {
    if (code == 0) return "";
    for (const auto& r : kNames) if (r.code == code) return r.name;
    char buf[32];
    snprintf(buf, sizeof(buf), "Key %d", code);
    return buf;
}

int key_parse(const std::string& in) {
    if (in.empty()) return 0;
    std::string s;
    for (char c : in) { if (c != ' ' && c != '\t') s.push_back((char)tolower((unsigned char)c)); }
    if (s == "lbutton" || s == "left" || s == "mouse1") return 0x201;
    if (s == "rbutton" || s == "right" || s == "mouse2") return 0x202;
    if (s == "mbutton" || s == "middle" || s == "mouse3") return 0x203;
    if (s == "xbutton1" || s == "x1" || s == "mouse4") return 0x204;
    if (s == "xbutton2" || s == "x2" || s == "mouse5") return 0x205;
    for (const auto& r : kNames) {
        std::string n;
        for (const char* p = r.name; *p; ++p) if (*p != ' ') n.push_back((char)tolower((unsigned char)*p));
        if (s == n) return r.code;
    }
    // "F13".."F24" and numeric fallbacks
    if (s.size() >= 2 && s[0] == 'f') {
        int n = atoi(s.c_str() + 1);
        if (n >= 13 && n <= 24) return 0x64 + (n - 13);
    }
    if (s.rfind("key", 0) == 0) {
        int v = atoi(s.c_str() + 3);
        if (v > 0) return v;
    }
    return 0;
}

bool key_valid(int code, bool isMenu) {
    if (code == 0) return true;
    if (code == KEY_PAUSE || code == KEY_F12) return false;
    if (isMenu) return code > 1 && code < 0x201 && code != KEY_PAUSE && code != KEY_F12;
    return code > 1 && code < 0x206;
}

std::string key_capture_text(int code) { return code ? key_name(code) : std::string("Press a key"); }
