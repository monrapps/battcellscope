cmake_minimum_required(VERSION 3.24)
# A versão do executável e a do pacote saem daqui.
project(battcellscope VERSION 1.0.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# CRT estático: o .exe roda sozinho, sem o redistribuível do Visual C++.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
add_compile_options(/utf-8 /W4 /permissive- /EHsc)

# Lógica pura, sem janela nem driver: é o que os testes cobrem.
add_library(battcore STATIC src/cells.cpp src/consumption.cpp src/history.cpp src/metrics.cpp src/segments.cpp src/text.cpp)
target_include_directories(battcore PUBLIC src)

add_executable(battcellscope WIN32
    src/main.cpp
    src/battery.cpp
    src/energy.cpp
    src/monitor.cpp
    src/panel.cpp
    src/power.cpp
    src/settings.cpp
    src/startup.cpp
    src/tray.cpp
    res/battcellscope.rc
    res/battcellscope.manifest)
set_target_properties(battcellscope PROPERTIES OUTPUT_NAME BattCellScope)
set_source_files_properties(res/battcellscope.rc PROPERTIES
    OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/res/battcellscope.ico
    COMPILE_DEFINITIONS "APP_MAJOR=${PROJECT_VERSION_MAJOR};APP_MINOR=${PROJECT_VERSION_MINOR};APP_PATCH=${PROJECT_VERSION_PATCH}")
target_link_libraries(battcellscope PRIVATE battcore setupapi powrprof pdh ntdll dxgi d2d1 dwrite dwmapi shcore shell32 user32 gdi32 advapi32 runtimeobject)

# Ferramenta de desenvolvimento: imagens do painel com dados de demonstração.
add_executable(battcellscope_shots EXCLUDE_FROM_ALL tools/shots.cpp src/panel.cpp)
target_link_libraries(battcellscope_shots PRIVATE battcore d2d1 dwrite windowscodecs ole32 user32)

enable_testing()
add_executable(battcellscope_tests tests/tests.cpp)
target_link_libraries(battcellscope_tests PRIVATE battcore)
add_test(NAME battcellscope_tests COMMAND battcellscope_tests)
