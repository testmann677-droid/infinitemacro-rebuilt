cmake_minimum_required(VERSION 3.20)
project(Infinity VERSION 1.1 LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "Infinity is a Windows app. Build it on Windows (or with a mingw-w64 toolchain file).")
endif()

enable_language(RC)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_definitions(IMGUI_DEFINE_MATH_OPERATORS)

if(MSVC)
    add_compile_options(/utf-8 /W3 /permissive- /MP)
    add_compile_definitions(UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    add_compile_options(-O2 -Wall -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable)
    add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
endif()

include(FetchContent)
# Dear ImGui — same version as the original app (1.93.2 WIP, pin 34e18a4).
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG 34e18a4b854a19f7fe8bb4e1185d3e332ab0950f
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(imgui)
set(IMGUI_DIR ${imgui_SOURCE_DIR})

# nlohmann/json 3.12.0 (single header)
set(DEPS_DIR ${CMAKE_BINARY_DIR}/deps)
file(MAKE_DIRECTORY ${DEPS_DIR}/nlohmann)
if(NOT EXISTS ${DEPS_DIR}/nlohmann/json.hpp)
    file(DOWNLOAD https://github.com/nlohmann/json/releases/download/v3.12.0/json.hpp ${DEPS_DIR}/nlohmann/json.hpp
         TLS_VERIFY ON STATUS JSON_STATUS)
    list(GET JSON_STATUS 0 JSON_CODE)
    if(NOT JSON_CODE EQUAL 0)
        message(FATAL_ERROR "Could not download nlohmann/json: ${JSON_STATUS}")
    endif()
endif()

add_executable(Infinity WIN32
    src/main.cpp
    src/ui.cpp
    src/ui_widgets.cpp
    src/ui_root.cpp
    src/ui_more.cpp
    src/ui_pages.cpp
    src/hud.cpp
    src/gfx.cpp
    src/config.cpp
    src/keys.cpp
    src/features.cpp
    src/engine.cpp
    src/engine_hooks.cpp
    src/assist.cpp
    src/capture.cpp
    src/desktop_test.cpp
    src/desktop_test_macros.cpp
    src/shaders_embed.h
    src/app.rc
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_win32.cpp
    ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp
    ${IMGUI_DIR}/misc/cpp/imgui_stdlib.cpp
)

target_include_directories(Infinity PRIVATE
    src
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
    ${IMGUI_DIR}/misc/cpp
    ${DEPS_DIR})

target_link_libraries(Infinity PRIVATE
    d3d11 dxgi d3dcompiler dcomp dwmapi windowscodecs ole32 shell32 user32 gdi32 winmm wtsapi32 advapi32)

if(MSVC)
    target_compile_options(Infinity PRIVATE /EHsc)
    set_property(TARGET Infinity PROPERTY LINK_FLAGS "/SUBSYSTEM:WINDOWS /ENTRY:WinMainCRTStartup /MANIFEST:NO")
    set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT Infinity)
endif()
