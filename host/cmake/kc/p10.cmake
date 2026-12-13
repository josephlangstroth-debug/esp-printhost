# SPDX-License-Identifier: GPL-3.0-only
# P10: the PC build of the chip-check replay driver (kc_p10_replay, x86-64 and aarch64). A spike tool: it does not link into ph_kc.
# KC_P10_CH is the chelper directory it uses: P1's vendored third_party/klipper_chelper if present, else the gitignored copy that
# `kc_p10_cluster.sh stage-chelper` makes in test/kc/out/p10-chelper, else nothing (a STATUS line, no target, so the other tracks'
# branches still configure). Paths below are relative to host/ (CMAKE_CURRENT_SOURCE_DIR), see the path trap in kc.cmake.
set(KC_P10_TIMING tools/spikes/kc_timing)
set(KC_P10_CH "")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/klipper_chelper/itersolve.c")
    set(KC_P10_CH "${CMAKE_CURRENT_SOURCE_DIR}/third_party/klipper_chelper")
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/test/kc/out/p10-chelper/itersolve.c")
    set(KC_P10_CH "${CMAKE_CURRENT_SOURCE_DIR}/test/kc/out/p10-chelper")
endif()
if(KC_P10_CH STREQUAL "")
    message(STATUS "kc p10: no chelper directory (third_party/klipper_chelper or test/kc/out/p10-chelper): kc_p10_replay not defined")
else()
    message(STATUS "kc p10: chelper directory ${KC_P10_CH}")
    # m: the vendored C calls sqrt and an all-C target is linked by gcc, which does not add -lm (contract 2.2)
    set(KC_P10_VENDORED "")
    foreach(f itersolve stepcompress trapq kin_cartesian kin_extruder kin_shaper trdispatch msgblock)
        list(APPEND KC_P10_VENDORED ${KC_P10_CH}/${f}.c)
    endforeach()
    kc_tool_exe(kc_p10_replay
        SOURCES ${KC_P10_TIMING}/main/pc_main.c ${KC_P10_TIMING}/main/driver_core.c ${KC_P10_TIMING}/main/p10_shim.c
                ${KC_P10_TIMING}/main/sha256.c ${KC_P10_VENDORED}
        LIBS m)
    # the vendored headers are SYSTEM: no -Werror on them (gcc 15 fails stepcompress.c:221, kin_cartesian.c:15,22, kin_shaper.c:44,
    # trdispatch.c:115); the driver and the shim are first-party and build under the global -Wall -Wextra -Werror
    target_include_directories(kc_p10_replay SYSTEM PRIVATE ${KC_P10_CH})
    target_include_directories(kc_p10_replay PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/${KC_P10_TIMING}/main)
    target_compile_options(kc_p10_replay PRIVATE -std=gnu99 -ffp-contract=off -fno-fast-math)
    set_source_files_properties(${KC_P10_VENDORED} PROPERTIES COMPILE_OPTIONS "-Wno-error")
    # Klipper's own x86 flags (K/chelper/__init__.py:15-18), as for ph_kc_chelper (contract 2.2)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|i[3-6]86)$")
        include(CheckCCompilerFlag)
        check_c_compiler_flag("-mfpmath=sse -msse2" KC_P10_HAVE_SSE_MATH)
        if(KC_P10_HAVE_SSE_MATH)
            target_compile_options(kc_p10_replay PRIVATE -mfpmath=sse -msse2)
        endif()
    endif()
endif()

# kc_p10_d2pack: generator of the five D2 synthetic scenarios as KCP1 packs (tools/d2_scenarios.c). No vendored code, so it is defined
# whether or not a chelper directory exists; m for cos, sin and sqrt (contract 2.2: m is linkable on this target and kc_p10_replay only).
kc_tool_exe(kc_p10_d2pack SOURCES ${KC_P10_TIMING}/tools/d2_scenarios.c LIBS m)
target_compile_options(kc_p10_d2pack PRIVATE -std=gnu99 -ffp-contract=off -fno-fast-math)
