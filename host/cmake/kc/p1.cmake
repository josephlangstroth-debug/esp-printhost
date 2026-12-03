# SPDX-License-Identifier: GPL-3.0-only
# P1: the vendored Klipper chelper set (contract section 2.2, 2.4; amendments 2, 71, 72). Later P1 tasks append their targets here.
include(CheckCCompilerFlag)

# ph_kc_chelper: the 8 vendored .c files, unchanged. Not built under the repo's -Werror: gcc 15 rejects stepcompress.c:221,
# kin_cartesian.c:15,22, kin_shaper.c:44 and trdispatch.c:115. The include directory is PUBLIC: ph_kc_shim, ph_kc_chfacade and
# test_shim.cpp need the vendored headers.
add_library(ph_kc_chelper STATIC
    third_party/klipper_chelper/itersolve.c
    third_party/klipper_chelper/trapq.c
    third_party/klipper_chelper/stepcompress.c
    third_party/klipper_chelper/kin_cartesian.c
    third_party/klipper_chelper/kin_extruder.c
    third_party/klipper_chelper/kin_shaper.c
    third_party/klipper_chelper/trdispatch.c
    third_party/klipper_chelper/msgblock.c)
kc_target(ph_kc_chelper)   # also appends to KC_ALL_TARGETS (amendment 2)
target_include_directories(ph_kc_chelper PUBLIC third_party/klipper_chelper)
# after the global -Wall -Wextra -Werror (and kc_apply_flags' -O2 -ffp-contract=off -fno-fast-math)
target_compile_options(ph_kc_chelper PRIVATE -std=gnu99 -Wno-error -ffp-contract=off)
# Klipper's own x86 flags (klippy/chelper/__init__.py); the options do not exist on aarch64, so the flag check selects x86 only
check_c_compiler_flag(-mfpmath=sse KC_CC_HAS_MFPMATH_SSE)
check_c_compiler_flag(-msse2 KC_CC_HAS_MSSE2)
if(KC_CC_HAS_MFPMATH_SSE AND KC_CC_HAS_MSSE2)
    target_compile_options(ph_kc_chelper PRIVATE -mfpmath=sse -msse2)
endif()
# KC_CHELPER_LTO: the twin build of gate G2. Fat objects keep the plain ar archive linkable (amendment 71).
if(KC_CHELPER_LTO)
    target_compile_options(ph_kc_chelper PRIVATE -flto -ffat-lto-objects)
    target_link_options(ph_kc_chelper PUBLIC -flto)
endif()
target_link_libraries(ph_kc INTERFACE ph_kc_chelper)
