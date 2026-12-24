# Programs that test the plugin against the real code of Blur.exe without starting the game.
# They need your own Blur.exe; nothing of the game is part of this project.
set(BLUR_EXE "F:/Games/BLUR/Blur.exe" CACHE FILEPATH "Your Blur.exe, only read")

add_library(rig STATIC rig/BlurImage.cpp rig/GameFiles.cpp rig/GameUi.cpp)
target_include_directories(rig PUBLIC rig)
target_link_libraries(rig PUBLIC project_options)

# The game's code only works at 0x00400000, so these programs have to stay out of the way.
function(add_rig_program name)
    add_executable(${name} ${ARGN} rig/rig.manifest)
    target_link_libraries(${name} PRIVATE rig)
    target_link_options(${name} PRIVATE /BASE:0x50000000 /FIXED /DYNAMICBASE:NO /NXCOMPAT:NO /SAFESEH:NO)
endfunction()

# Writes what the game knows about its natives and tuning variables (for tools/make_natives.py).
add_rig_program(blur_dump rig/DumpMain.cpp)

# Runs the plugin against the game's code, see tests/run.ps1.
add_rig_program(blur_rig rig/RigMain.cpp)
target_link_libraries(blur_rig PRIVATE d3d9)

# Lets the game's code read data packs, for example a new car (tools/flask_pack.py makes them).
add_rig_program(blur_packs rig/PacksMain.cpp ../src/AddOns.cpp ../src/Guard.cpp ../src/Log.cpp ../src/PakFile.cpp ../src/Text.cpp)
target_link_libraries(blur_packs PRIVATE minhook)

if(EXISTS "${BLUR_EXE}")
    cmake_path(GET BLUR_EXE PARENT_PATH blur_folder)
    add_test(NAME rig COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File "${CMAKE_CURRENT_SOURCE_DIR}/run.ps1"
                              -Game "${blur_folder}" -Configuration $<CONFIG>)
    set_tests_properties(rig PROPERTIES TIMEOUT 240)
endif()
