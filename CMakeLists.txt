cmake_minimum_required(VERSION 3.20)
project(LuckyUninstaller VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_FOUND)
    set(APP_ICON ${CMAKE_CURRENT_BINARY_DIR}/app.ico)
    add_custom_command(
        OUTPUT ${APP_ICON}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_icon.py ${APP_ICON}
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_icon.py
        COMMENT "Generating app.ico")
    set(APP_ICON_LINE "1 ICON \"app.ico\"")
else()
    message(WARNING "Python3 not found: building without custom icon")
    set(APP_ICON "")
    set(APP_ICON_LINE "")
endif()
configure_file(src/app.rc ${CMAKE_CURRENT_BINARY_DIR}/app.rc @ONLY)

add_executable(LuckyUninstaller WIN32
    src/main.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/app.rc
    ${APP_ICON}
)

target_compile_definitions(LuckyUninstaller PRIVATE UNICODE _UNICODE)
target_link_libraries(LuckyUninstaller PRIVATE comctl32 comdlg32 shell32 advapi32 dwmapi uxtheme ole32 uuid shlwapi windowscodecs msimg32 gdiplus)

if(MSVC)
    set_property(TARGET LuckyUninstaller PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_compile_options(LuckyUninstaller PRIVATE /O1 /GL /Gy /utf-8 /W3)
    target_link_options(LuckyUninstaller PRIVATE /OPT:REF /OPT:ICF /LTCG /MANIFEST:NO)
else()
    target_compile_options(LuckyUninstaller PRIVATE -Os -ffunction-sections -fdata-sections)
    target_link_options(LuckyUninstaller PRIVATE -static -s -municode -Wl,--gc-sections)
endif()
