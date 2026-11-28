cmake_minimum_required(VERSION 3.22)
# C is required: the ported engine compiles the decompiled game modules, which
# are byte-matching C written for mwccarm.
project(hgport C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

# The platform layer. The game engine (decompilation built for this ABI)
# is linked into this library as a separate target when available; see
# docs/INTEGRATION.md.
add_library(hgport_platform STATIC
    src/hash.cpp
    src/rom.cpp
    src/layout.cpp
    src/widescreen.cpp
    src/timing.cpp
    src/input.cpp
    src/game_core.cpp
)
target_include_directories(hgport_platform PUBLIC include)
target_compile_options(hgport_platform PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_compile_features(hgport_platform PUBLIC cxx_std_17)

add_library(hgport SHARED
    src/jni.cpp
    src/renderer.cpp
)
target_link_libraries(hgport PRIVATE hgport_platform android log EGL GLESv3)
target_compile_options(hgport PRIVATE -Wall -Wextra -Wno-unused-parameter)

# If the ported engine is present in this tree, build and link it. The engine
# must expose hgport::hgport_linked_core().
# Repository root holding the decompiled sources. The engine target compiles
# selected game modules from here for this ABI.
set(HGPORT_DECOMP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../..")

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/engine/CMakeLists.txt")
    add_subdirectory(engine)
    target_link_libraries(hgport PRIVATE hgport_engine)
    target_include_directories(hgport PRIVATE engine/include)
    target_compile_definitions(hgport PRIVATE HGPORT_WITH_ENGINE=1)
endif()
