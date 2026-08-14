cmake_minimum_required(VERSION 3.24)
project(DragonVMTools VERSION 1.1.7 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(DVM_GENERATED "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(DVM_ICON "${CMAKE_CURRENT_SOURCE_DIR}/resources/DragonVMTools.ico")
configure_file(src/version.hpp.in "${DVM_GENERATED}/version.hpp" @ONLY)
configure_file(resources/DragonVMTools.rc.in "${DVM_GENERATED}/DragonVMTools.rc" @ONLY)

set(DVM_CORE_SOURCES src/core.cpp src/providers.cpp src/strings.cpp src/net.cpp)

add_executable(DragonVMTools WIN32
    src/main.cpp
    ${DVM_CORE_SOURCES}
    src/ui.cpp
    src/ui_render.cpp
    "${DVM_GENERATED}/DragonVMTools.rc")
target_include_directories(DragonVMTools PRIVATE src "${DVM_GENERATED}")
target_compile_definitions(DragonVMTools PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(DragonVMTools PRIVATE /W4 /permissive- /utf-8 /EHsc)
target_link_options(DragonVMTools PRIVATE
    "/MANIFEST:EMBED"
    "/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/resources/app.manifest")
option(DVM_ELEVATE "Exiger l'élévation UAC au démarrage" OFF)
if(DVM_ELEVATE)
    target_link_options(DragonVMTools PRIVATE "/MANIFESTUAC:level='requireAdministrator' uiAccess='false'")
endif()
target_link_libraries(DragonVMTools PRIVATE comctl32 shell32 shlwapi ole32 advapi32 dwmapi uxtheme d2d1 dwrite user32 gdi32 winmm winhttp bcrypt)

enable_testing()
add_executable(DragonVMToolsTests tests/tests.cpp ${DVM_CORE_SOURCES})
target_include_directories(DragonVMToolsTests PRIVATE src "${DVM_GENERATED}")
target_compile_definitions(DragonVMToolsTests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(DragonVMToolsTests PRIVATE /W4 /permissive- /utf-8 /EHsc)
target_link_libraries(DragonVMToolsTests PRIVATE shell32 shlwapi ole32 advapi32 winhttp bcrypt)
add_test(NAME core COMMAND DragonVMToolsTests)

install(TARGETS DragonVMTools RUNTIME DESTINATION .)
