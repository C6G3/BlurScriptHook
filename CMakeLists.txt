cmake_minimum_required(VERSION 3.25)
project(BlurScriptHook VERSION 0.11.0 LANGUAGES C CXX)

# Blur.exe is a 32-bit program, and Windows never loads a 64-bit DLL or .asi into one.
# A 64-bit build would compile fine and then simply do nothing in the game.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "This plugin must be built for 32-bit (Win32). Use build.ps1, or: cmake --preset release")
endif()
if(NOT MSVC)
    message(FATAL_ERROR "This plugin needs Microsoft's compiler: it catches crashes with __try/__except.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Put the C++ runtime inside the plugin, so the game needs no extra DLLs.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(BLUR_BUILD_TESTS "Build the offline test programs" ON)

add_library(minhook STATIC
    third_party/minhook/src/buffer.c
    third_party/minhook/src/hook.c
    third_party/minhook/src/trampoline.c
    third_party/minhook/src/hde/hde32.c)
target_include_directories(minhook PUBLIC third_party/minhook/include)

add_library(imgui STATIC
    third_party/imgui/imgui.cpp
    third_party/imgui/imgui_draw.cpp
    third_party/imgui/imgui_tables.cpp
    third_party/imgui/imgui_widgets.cpp
    third_party/imgui/backends/imgui_impl_dx9.cpp
    third_party/imgui/backends/imgui_impl_win32.cpp)
target_include_directories(imgui PUBLIC third_party/imgui third_party/imgui/backends)
target_compile_definitions(imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS IMGUI_IMPL_WIN32_DISABLE_GAMEPAD)

add_library(project_options INTERFACE)
target_compile_options(project_options INTERFACE /W4 /WX /permissive- /utf-8 /EHsc)
target_compile_definitions(project_options INTERFACE
    NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS)
target_include_directories(project_options INTERFACE src)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/CMakeLists.txt")
    add_subdirectory(src)
endif()
if(BLUR_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
