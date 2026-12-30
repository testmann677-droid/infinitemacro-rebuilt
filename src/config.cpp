// Config, profiles and share codes. Files: <exe_dir>/Macros.json and <exe_dir>/profiles/<Name>.json
// The original "hoursKey" field (work.ink time key) is gone: this build has no key system.
#include "app.h"
#include <nlohmann/json.hpp>
#include <shlobj.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <algorithm>

using nlohmann::json;

namespace {

std::string wide_to_utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), n);
    return w;
}

bool read_file(const std::wstring& path, std::string& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD size = GetFileSize(h, nullptr);
    out.resize(size);
    DWORD got = 0;
    if (size) ReadFile(h, out.data(), size, &got, nullptr);
    out.resize(got);
    CloseHandle(h);
    return true;
}

bool write_file_atomic(const std::wstring& path, const std::string& data) {
    std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0;
    WriteFile(h, data.data(), (DWORD)data.size(), &put, nullptr);
    CloseHandle(h);
    return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

std::string to_hex(float r, float g, float b) {
    char buf[16];
    snprintf(buf, sizeof(buf), "#%02X%02X%02X", (int)(r * 255.f + 0.5f), (int)(g * 255.f + 0.5f), (int)(b * 255.f + 0.5f));
    return buf;
}

bool from_hex(const std::string& s, float out[3]) {
    if (s.size() < 7 || s[0] != '#') return false;
    unsigned v = 0;
    if (sscanf(s.c_str() + 1, "%06x", &v) != 1) return false;
    out[0] = ((v >> 16) & 0xFF) / 255.f;
    out[1] = ((v >> 8) & 0xFF) / 255.f;
    out[2] = (v & 0xFF) / 255.f;
    return true;
}

float jnum(const json& j, const char* key, float def) {
    if (!j.is_object()) return def;
    auto it = j.find(key);
    if (it == j.end() || !it->is_number()) return def;
    return it->get<float>();
}
bool jbool(const json& j, const char* key, bool def) {
    if (!j.is_object()) return def;
    auto it = j.find(key);
    if (it == j.end() || !it->is_boolean()) return def;
    return it->get<bool>();
}
std::string jstr(const json& j, const char* key, const std::string& def) {
    if (!j.is_object()) return def;
    auto it = j.find(key);
    if (it == j.end() || !it->is_string()) return def;
    return it->get<std::string>();
}

const char* kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

std::string b64url_encode(const std::string& in) {
    std::string out;
    int val = 0, bits = -6;
    for (unsigned char c : in) {
        val = (val << 8) + c;
        bits += 8;
        while (bits >= 0) { out.push_back(kB64[(val >> bits) & 0x3F]); bits -= 6; }
    }
    if (bits > -6) out.push_back(kB64[((val << 8) >> (bits + 8)) & 0x3F]);
    return out;
}

bool b64url_decode(const std::string& in, std::string& out) {
    std::string clean;
    for (char c : in) { if (c == '=' || c == '\r' || c == '\n' || c == ' ') continue; clean.push_back(c); }
    int val = 0, bits = -8;
    out.clear();
    for (unsigned char c : clean) {
        const char* p = strchr(kB64, c);
        if (!p || !c) return false;
        val = (val << 6) + (int)(p - kB64);
        bits += 6;
        if (bits >= 0) { out.push_back((char)((val >> bits) & 0xFF)); bits -= 8; }
    }
    return true;
}

} // namespace

std::wstring exe_dir() {
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring p(buf, n);
    size_t pos = p.find_last_of(L"\\/");
    return pos == std::wstring::npos ? L"." : p.substr(0, pos);
}

std::wstring profiles_dir() { return exe_dir() + L"\\profiles"; }

void App::setToast(const std::string& s, double ms) { toast = s; toastUntil = now + ms; }

void config_defaults(Config& c, std::vector<FeatureDef>& feats, std::vector<int>& binds, int& menuKey) {
    c = Config();
    features_init(feats);
    binds.clear();
    binds.resize(B_COUNT);
    for (int i = 0; i < B_COUNT; ++i) binds[i] = bind_default(i);
    menuKey = 0x152; // Insert
}

void profile_reset_live(App& app) {
    for (int i = 0; i < B_COUNT; ++i) app.binds[i] = bind_default(i);
    for (auto& f : app.feats) {
        f.on = false;
        for (auto& s : f.settings) {
            if (s.kind == SKind::Key || s.kind == SKind::Button) continue;
            f.sv[s.key] = s.def;
        }
    }
    app.cfg.gate = 1;
    app.combo.clear();
    app.eng.drag = DragRun();
}

std::string profile_serialize(const App& app) {
    json j;
    j["version"] = 2;
    j["name"] = app.activeProfile;
    j["gate"] = app.cfg.gate;
    j["tuning"] = { { "on", false }, { "fps", { 0, 0 } }, { "ping", { 0, 0 } }, { "displayLimit", 0 }, { "for", "" } };
    json keys = json::object();
    for (int i = 0; i < B_COUNT; ++i) keys[bind_json_name(i)] = key_name(app.binds[i]);
    j["keys"] = keys;
    json feats = json::object();
    for (const auto& f : app.feats) {
        json fj;
        fj["on"] = f.on;
        json sj = json::object();
        for (const auto& s : f.settings) {
            if (s.kind == SKind::Key || s.kind == SKind::Button) continue;
            auto it = f.sv.find(s.key);
            if (it == f.sv.end()) continue;
            if (s.kind == SKind::Toggle) sj[s.key] = it->second > 0.5f; else sj[s.key] = it->second;
        }
        fj["settings"] = sj;
        feats[f.id] = fj;
    }
    j["features"] = feats;
    j["aim"] = { { "points", json::array() }, { "flicks", json::array() } };
    json combo = json::array();
    for (const auto& e : app.combo) combo.push_back({ { "t", e.t }, { "code", e.code }, { "down", e.down } });
    j["combo"] = combo;
    return j.dump(2);
}

bool profile_deserialize(App& app, const std::string& text, std::string* err) {
    json j;
    try { j = json::parse(text); }
    catch (const std::exception& e) { if (err) *err = e.what(); return false; }
    if (!j.is_object()) { if (err) *err = "not a profile"; return false; }

    for (int i = 0; i < B_COUNT; ++i) app.binds[i] = bind_default(i);
    for (auto& f : app.feats) {
        f.on = false;
        for (auto& s : f.settings) {
            if (s.kind == SKind::Key || s.kind == SKind::Button) continue;
            f.sv[s.key] = s.def;
        }
    }
    app.cfg.gate = 1;
    app.combo.clear();

    if (j.contains("gate") && j["gate"].is_number()) {
        int g = j["gate"].get<int>();
        app.cfg.gate = (g == 2) ? 2 : 1;
    }
    if (j.contains("keys") && j["keys"].is_object()) {
        for (int i = 0; i < B_COUNT; ++i) {
            std::string nm = bind_json_name(i);
            for (auto it = j["keys"].begin(); it != j["keys"].end(); ++it) {
                if (_stricmp(it.key().c_str(), nm.c_str()) != 0) continue;
                if (!it->is_string()) continue;
                int code = key_parse(it->get<std::string>());
                if (key_valid(code, false)) app.binds[i] = code;
            }
        }
    }
    if (j.contains("features") && j["features"].is_object()) {
        for (auto& f : app.feats) {
            auto it = j["features"].find(f.id);
            if (it == j["features"].end() || !it->is_object()) continue;
            f.on = jbool(*it, "on", false);
            if (it->contains("settings") && (*it)["settings"].is_object()) {
                const json& sj = (*it)["settings"];
                for (auto& s : f.settings) {
                    if (s.kind == SKind::Key || s.kind == SKind::Button) continue;
                    if (!sj.contains(s.key)) continue;
                    const json& v = sj[s.key];
                    float val = 0.0f;
                    if (v.is_boolean()) val = v.get<bool>() ? 1.0f : 0.0f;
                    else if (v.is_number()) val = v.get<float>();
                    else continue;
                    if (s.kind == SKind::Slider) val = std::max(s.mn, std::min(s.mx, val));
                    else if (s.kind == SKind::Toggle) val = val > 0.5f ? 1.0f : 0.0f;
                    else if (s.kind == SKind::Drop) val = std::max(0.0f, std::min((float)s.opts.size() - 1, val));
                    f.sv[s.key] = val;
                }
            }
        }
    }
    if (j.contains("combo") && j["combo"].is_array()) {
        for (const auto& e : j["combo"]) {
            if (!e.is_object()) continue;
            ComboEvent ce;
            ce.t = jnum(e, "t", 0);
            ce.code = (int)jnum(e, "code", 0);
            ce.down = jbool(e, "down", false);
            if (ce.code > 0 && ce.code < 0x206) app.combo.push_back(ce);
        }
    }
    return true;
}

void config_load(App& app) {
    std::string text;
    if (read_file(exe_dir() + L"\\Macros.json", text)) {
        try {
            json j = json::parse(text);
            Config& c = app.cfg;
            if (j.contains("accent")) {
                if (j["accent"].is_string()) from_hex(j["accent"].get<std::string>(), c.accent);
                else if (j["accent"].is_array() && j["accent"].size() >= 3) {
                    for (int i = 0; i < 3; ++i) if (j["accent"][i].is_number()) c.accent[i] = j["accent"][i].get<float>();
                }
            }
            c.scale = std::max(80.0f, std::min(150.0f, jnum(j, "scale", c.scale)));
            c.blur = (int)std::max(0.0f, std::min(100.0f, jnum(j, "blur", (float)c.blur)));
            c.glass = (int)std::max(0.0f, std::min(100.0f, jnum(j, "glass", (float)c.glass)));
            c.frost = (int)std::max(0.0f, std::min(100.0f, jnum(j, "frost", (float)c.frost)));
            c.effect = (int)std::max(0.0f, std::min(14.0f, jnum(j, "effect", (float)c.effect)));
            c.effectLevel = std::max(0.0f, std::min(100.0f, jnum(j, "effectLevel", c.effectLevel)));
            c.effectSpeed = std::max(0.0f, std::min(200.0f, jnum(j, "effectSpeed", c.effectSpeed)));
            c.reducedMotion = jbool(j, "reducedMotion", c.reducedMotion);
            c.sound = jbool(j, "sound", c.sound);
            c.intro = jbool(j, "intro", c.intro);
            c.hideCapture = jbool(j, "hideCapture", c.hideCapture);
            c.hideTaskbar = jbool(j, "hideTaskbar", c.hideTaskbar);
            c.tutorial = (int)std::max(-1.0f, std::min(999.0f, jnum(j, "tutorial", (float)c.tutorial)));
            c.columns = jnum(j, "columns", 1) >= 2 ? 2 : 1;
            c.gate = jnum(j, "gate", 1) >= 2 ? 2 : 1;
            app.activeProfile = jstr(j, "profile", app.activeProfile);
            if (j.contains("menuKey") && j["menuKey"].is_string()) {
                int mc = key_parse(j["menuKey"].get<std::string>());
                if (key_valid(mc, true) && mc != 0) app.menuKey = mc;
            }
            if (j.contains("visuals") && j["visuals"].is_object()) {
                const json& v = j["visuals"];
                c.hud.watermark = jbool(v, "watermark", c.hud.watermark);
                c.hud.list = jbool(v, "list", c.hud.list);
                c.hud.keys = jbool(v, "keys", c.hud.keys);
                c.hud.mouse = jbool(v, "mouse", c.hud.mouse);
                c.hud.ribbon = jbool(v, "ribbon", c.hud.ribbon);
                if (v.contains("look") && v["look"].is_object()) {
                    const json& l = v["look"];
                    c.hud.look.style = (int)std::max(0.0f, std::min(3.0f, jnum(l, "style", 0)));
                    c.hud.look.size = std::max(60.0f, std::min(150.0f, jnum(l, "size", 100)));
                    c.hud.look.opacity = std::max(20.0f, std::min(100.0f, jnum(l, "opacity", 90)));
                    c.hud.look.glow = std::max(0.0f, std::min(100.0f, jnum(l, "glow", 50)));
                    c.hud.look.flow = std::max(0.0f, std::min(100.0f, jnum(l, "flow", 50)));
                    c.hud.look.round = std::max(0.0f, std::min(100.0f, jnum(l, "round", 55)));
                }
            }
            if (j.contains("window") && j["window"].is_object()) {
                c.winX = (long long)jnum(j["window"], "x", -1);
                c.winY = (long long)jnum(j["window"], "y", -1);
                c.winW = (int)std::max(900.0f, std::min(3000.0f, jnum(j["window"], "w", 1280)));
                c.winH = (int)std::max(620.0f, std::min(2000.0f, jnum(j["window"], "h", 820)));
            }
        } catch (...) {
            // A broken Macros.json is ignored; defaults stay.
        }
    }
    // Load the active profile if one is saved; otherwise start from defaults.
    if (app.activeProfile.empty()) app.activeProfile = "Default";
    std::string ptext;
    if (read_file(profiles_dir() + L"\\" + utf8_to_wide(app.activeProfile) + L".json", ptext)) {
        std::string err;
        if (!profile_deserialize(app, ptext, &err)) {
            // keep defaults on a broken profile
        }
    }
    if (app.eng.app == nullptr) engine_init(app.eng, &app, false);
    engine_refresh_aim(app.eng);
}

void config_save(const App& app) {
    json j;
    j["accent"] = to_hex(app.cfg.accent[0], app.cfg.accent[1], app.cfg.accent[2]);
    j["scale"] = app.cfg.scale;
    j["blur"] = app.cfg.blur;
    j["glass"] = app.cfg.glass;
    j["frost"] = app.cfg.frost;
    j["reducedMotion"] = app.cfg.reducedMotion;
    j["effect"] = app.cfg.effect;
    j["effectLevel"] = app.cfg.effectLevel;
    j["effectSpeed"] = app.cfg.effectSpeed;
    j["sound"] = app.cfg.sound;
    j["intro"] = app.cfg.intro;
    j["hideCapture"] = app.cfg.hideCapture;
    j["hideTaskbar"] = app.cfg.hideTaskbar;
    j["tutorial"] = app.cfg.tutorial;
    j["columns"] = app.cfg.columns;
    j["gate"] = app.cfg.gate;
    j["profile"] = app.activeProfile;
    j["menuKey"] = key_name(app.menuKey);
    j["visuals"] = {
        { "watermark", app.cfg.hud.watermark }, { "list", app.cfg.hud.list }, { "keys", app.cfg.hud.keys },
        { "mouse", app.cfg.hud.mouse }, { "ribbon", app.cfg.hud.ribbon },
        { "look", { { "style", app.cfg.hud.look.style }, { "size", app.cfg.hud.look.size }, { "opacity", app.cfg.hud.look.opacity },
                    { "glow", app.cfg.hud.look.glow }, { "flow", app.cfg.hud.look.flow }, { "round", app.cfg.hud.look.round } } }
    };
    j["window"] = { { "x", app.cfg.winX }, { "y", app.cfg.winY }, { "w", app.cfg.winW }, { "h", app.cfg.winH } };
    write_file_atomic(exe_dir() + L"\\Macros.json", j.dump(2));
    CreateDirectoryW(profiles_dir().c_str(), nullptr);
    write_file_atomic(profiles_dir() + L"\\" + utf8_to_wide(app.activeProfile) + L".json", profile_serialize(app));
}

std::vector<std::string> profiles_list() {
    std::vector<std::string> out;
    out.push_back("Default");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((profiles_dir() + L"\\*.json").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            std::wstring w(fd.cFileName);
            if (w.size() > 5) {
                std::string n = wide_to_utf8(w.substr(0, w.size() - 5));
                if (!n.empty() && n != "Default") out.push_back(n);
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(out.begin() + 1, out.end());
    return out;
}

void profiles_save(App& app, const std::string& name) {
    CreateDirectoryW(profiles_dir().c_str(), nullptr);
    write_file_atomic(profiles_dir() + L"\\" + utf8_to_wide(name) + L".json", profile_serialize(app));
}

bool profiles_load(App& app, const std::string& name) {
    std::string text;
    if (!read_file(profiles_dir() + L"\\" + utf8_to_wide(name) + L".json", text)) {
        if (name == "Default") { profile_reset_live(app); app.activeProfile = "Default"; return true; }
        return false;
    }
    std::string err;
    if (!profile_deserialize(app, text, &err)) return false;
    app.activeProfile = name;
    return true;
}

void profiles_delete(const std::string& name) {
    if (name == "Default") return;
    DeleteFileW((profiles_dir() + L"\\" + utf8_to_wide(name) + L".json").c_str());
}

std::string make_share_code(const App& app) {
    return "infinity-profile:" + b64url_encode(profile_serialize(app));
}

bool read_share_code(App& app, const std::string& code, std::string* err) {
    std::string s = code;
    size_t pos = s.find("infinity-profile:");
    if (pos != std::string::npos) s = s.substr(pos + 17);
    // trim
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    std::string raw;
    if (!b64url_decode(s, raw)) { if (err) *err = "This code is not valid."; return false; }
    return profile_deserialize(app, raw, err);
}
