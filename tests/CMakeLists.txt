# Programs that test the plugin against the real code of Blur.exe without starting the game.
# They need your own Blur.exe; nothing of the game is part of this project.
set(BLUR_EXE "" CACHE FILEPATH "Your Blur.exe, only read")

add_library(rig STATIC rig/BlurImage.cpp rig/GameUi.cpp)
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
target_link_libraries(blur_rig PRIVATE d3d9 delayimp minhook)
target_link_options(blur_rig PRIVATE /DELAYLOAD:d3d9.dll) # only when the game's code is in its place

# Other plugins that this one talks to.
foreach(plugin BlurTriggers BlurAddOns BlurCef)
    add_library(fake_${plugin} MODULE rig/FakePlugins.cpp)
    target_link_libraries(fake_${plugin} PRIVATE project_options)
    set_target_properties(fake_${plugin} PROPERTIES OUTPUT_NAME ${plugin} SUFFIX .asi)
endforeach()
# One from before there was a tree with the files of all add-ons.
add_library(fake_BlurAddOns_old MODULE rig/FakePlugins.cpp)
target_link_libraries(fake_BlurAddOns_old PRIVATE project_options)
target_compile_definitions(fake_BlurAddOns_old PRIVATE WITHOUT_TREE)
set_target_properties(fake_BlurAddOns_old PROPERTIES OUTPUT_NAME BlurAddOns SUFFIX .asi LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/old")

if(EXISTS "${BLUR_EXE}")
    cmake_path(GET BLUR_EXE PARENT_PATH blur_folder)
    add_test(NAME rig COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File "${CMAKE_CURRENT_SOURCE_DIR}/run.ps1"
                              -Game "${blur_folder}" -Configuration $<CONFIG>)
    set_tests_properties(rig PROPERTIES TIMEOUT 240)
endif()
