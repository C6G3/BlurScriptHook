add_library(BlurScriptHook MODULE
    Plugin.cpp
    ConsoleWindow.cpp
    GameCheck.cpp
    Guard.cpp
    Keys.cpp
    Log.cpp
    Music.cpp
    NativeList.cpp
    Overlay.cpp
    RemoteConsole.cpp
    ScriptFiles.cpp
    ScriptHost.cpp
    Settings.cpp
    Text.cpp
    Tuning.cpp
    plugin.rc)
target_link_libraries(BlurScriptHook PRIVATE project_options minhook imgui user32)

configure_file(version.h.in version.h @ONLY)
target_include_directories(BlurScriptHook PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
# The built-in texts belong to the resource file: build it again when they change.
set_source_files_properties(plugin.rc PROPERTIES OBJECT_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/lua/prelude.lua;${CMAKE_CURRENT_SOURCE_DIR}/generated/natives.txt;${CMAKE_CURRENT_SOURCE_DIR}/BlurScriptHook.json")
set_target_properties(BlurScriptHook PROPERTIES SUFFIX ".asi")
