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
    kc_tool_exe(kc_p10_replay
        SOURCES ${KC_P10_TIMING}/main/pc_main.c ${KC_P10_TIMING}/main/sha256.c
        LIBS m)
endif()
