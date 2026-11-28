# Ported game engine. The decompiled sources are compiled unmodified for the
# target ABI against the NitroSDK replacement in ./shim; the platform layer only
# sees hgport::engine::* (see include/hgport/port_engine.h).
#
# This target grows one module at a time. It is deliberately NOT a GameCore: the
# app keeps reporting that no engine is linked until enough of the engine exists
# to actually boot and draw the game.
set(HGPORT_GAME_ROOT "${HGPORT_DECOMP_ROOT}")
if(NOT HGPORT_GAME_ROOT)
    set(HGPORT_GAME_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../..")
endif()
message(STATUS "hgport: decomp root ${HGPORT_GAME_ROOT}")

add_library(hgport_engine STATIC src/port_engine.cpp)

target_include_directories(hgport_engine PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/shim"
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

# Decompiled modules ported so far. Each one is compiled unmodified; the shim
# grows to satisfy them rather than the game sources being edited.
foreach(HGPORT_MODULE camera fx_util)
    set(HGPORT_MODULE_PATH "${HGPORT_GAME_ROOT}/src/${HGPORT_MODULE}.c")
    if(EXISTS "${HGPORT_MODULE_PATH}")
        target_sources(hgport_engine PRIVATE "${HGPORT_MODULE_PATH}")
        target_include_directories(hgport_engine PRIVATE "${HGPORT_GAME_ROOT}/include")
        set(HGPORT_PORTED "${HGPORT_PORTED} ${HGPORT_MODULE}")
    else()
        message(WARNING "hgport: ${HGPORT_MODULE}.c not found at ${HGPORT_MODULE_PATH}")
    endif()
endforeach()
message(STATUS "hgport: decompiled modules built for this ABI:${HGPORT_PORTED}")

# The decompilation is byte-matching C written for mwccarm; clang is stricter and
# noisier about it. Stay quiet rather than editing game sources.
target_compile_options(hgport_engine PRIVATE -w)
target_compile_features(hgport_engine PUBLIC cxx_std_17)
