cmake_minimum_required(VERSION 3.24)
project(battinfo VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# CRT estático: o .exe roda sozinho, sem o redistribuível do Visual C++.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
add_compile_options(/utf-8 /W4 /permissive- /EHsc)

# Lógica pura, sem janela nem driver: é o que os testes cobrem.
add_library(battcore STATIC src/cells.cpp src/history.cpp src/segments.cpp)
target_include_directories(battcore PUBLIC src)

enable_testing()
add_executable(battinfo_tests tests/tests.cpp)
target_link_libraries(battinfo_tests PRIVATE battcore)
add_test(NAME battinfo_tests COMMAND battinfo_tests)
