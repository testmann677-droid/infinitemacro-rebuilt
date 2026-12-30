// Shared declarations for the real-desktop test (Infinity.exe --desktop-test <dir>).
#pragma once
#include "app.h"
#include <string>
#include <vector>
#include <cstdio>

struct DeskTest {
    App* app = nullptr;
    std::wstring dir;
    FILE* log = nullptr;
    std::string logText;
    int shotNo = 0;
    std::vector<std::string> shots;
    struct Res { std::string name; bool pass; std::string detail; };
    std::vector<Res> macros;
    std::vector<Res> checks;
    void out(const std::string& s);
    void macro(const std::string& name, bool pass, const std::string& detail);
    void check(const std::string& name, bool pass, const std::string& detail);
};

std::string dt_fmt(const char* fmt, ...);

// desktop_test_macros.cpp
void desk_trace_start();
void desk_trace_clear();
int  desk_trace_count(int code, bool down);
int  desk_trace_count_any(int code);
void desk_key(int code, bool down);
void desk_tap(int code, int holdMs);
void desk_mouse_btn(bool down);
void desk_move_abs(int x, int y);
void desk_move_rel(int dx, int dy);
void desk_macro_tests(DeskTest& t);

// main.cpp helpers used by the macro tests
void desk_set_light_pump(bool on);
bool desk_light_pump();
