cmake_minimum_required(VERSION 3.24)
project(battinfo VERSION 0.1.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# CRT estático: o .exe roda sozinho, sem o redistribuível do Visual C++.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
add_compile_options(/utf-8 /W4 /permissive- /EHsc)

# Lógica pura, sem janela nem driver: é o que os testes cobrem.
add_library(battcore STATIC src/cells.cpp src/consumption.cpp src/history.cpp src/segments.cpp)
target_include_directories(battcore PUBLIC src)

add_executable(battinfo WIN32
    src/main.cpp
    src/battery.cpp
    src/energy.cpp
    src/monitor.cpp
    src/panel.cpp
    src/settings.cpp
    src/tray.cpp
    res/battinfo.rc
    res/battinfo.manifest)
set_source_files_properties(res/battinfo.rc PROPERTIES OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/res/battinfo.ico)
target_link_libraries(battinfo PRIVATE battcore setupapi pdh ntdll dxgi d2d1 dwrite dwmapi shcore shell32 user32 gdi32 advapi32)

enable_testing()
add_executable(battinfo_tests tests/tests.cpp)
target_link_libraries(battinfo_tests PRIVATE battcore)
add_test(NAME battinfo_tests COMMAND battinfo_tests)
