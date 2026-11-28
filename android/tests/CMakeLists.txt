cmake_minimum_required(VERSION 3.16)
project(hgport_tests CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CPP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../app/src/main/cpp")

add_executable(hgport_tests
    tests.cpp
    ${CPP_DIR}/src/hash.cpp
    ${CPP_DIR}/src/rom.cpp
    ${CPP_DIR}/src/layout.cpp
    ${CPP_DIR}/src/widescreen.cpp
    ${CPP_DIR}/src/timing.cpp
    ${CPP_DIR}/src/input.cpp
    ${CPP_DIR}/src/game_core.cpp
)
target_include_directories(hgport_tests PRIVATE
    ${CPP_DIR}/include
    ${CPP_DIR}/src
)
target_compile_options(hgport_tests PRIVATE -Wall -Wextra -Wno-unused-parameter)

enable_testing()
add_test(NAME platform_layer COMMAND hgport_tests)
