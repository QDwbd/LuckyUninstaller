cmake_minimum_required(VERSION 3.20)
project(LuckyUninstaller VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(LuckyUninstaller WIN32
    src/main.cpp
    src/app.rc
)

target_compile_definitions(LuckyUninstaller PRIVATE UNICODE _UNICODE)
target_link_libraries(LuckyUninstaller PRIVATE comctl32 comdlg32 shell32 advapi32 dwmapi uxtheme ole32 uuid)

if(MSVC)
    set_property(TARGET LuckyUninstaller PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_compile_options(LuckyUninstaller PRIVATE /O1 /GL /Gy /utf-8 /W3)
    target_link_options(LuckyUninstaller PRIVATE /OPT:REF /OPT:ICF /LTCG)
else()
    target_compile_options(LuckyUninstaller PRIVATE -Os -ffunction-sections -fdata-sections)
    target_link_options(LuckyUninstaller PRIVATE -static -s -Wl,--gc-sections)
endif()
