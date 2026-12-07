# SPDX-License-Identifier: GPL-3.0-only
# P3 (plan 2): the shared skeleton. ph_kc_units (one library for the constructors of motion, io and misc; the three track fragments extend it with
# target_sources), ph_kc_p3 (the frozen factory table and label table), the umbrella link and the one test executable kc_p3_tests.
# Contract 3.1. Frozen at the base merge. The libraries it links are created by p3_core.cmake and p3_mcu.cmake (CMake resolves the names at generate time).
add_library(ph_kc_units STATIC)
kc_target(ph_kc_units)   # right after add_library, as the libraries of p3_core.cmake and p3_mcu.cmake: -ffp-contract=off (cc_check.sh demands it)
target_link_libraries(ph_kc_units PUBLIC ph_kc_mcu ph_kc_core)
add_library(ph_kc_p3 STATIC src/kc/printer/factories.cpp src/kc/printer/labels.cpp)
kc_target(ph_kc_p3)
target_link_libraries(ph_kc_p3 PUBLIC ph_kc_units ph_kc_mcu ph_kc_core)
target_link_libraries(ph_kc INTERFACE ph_kc_p3)
kc_test_exe(kc_p3_tests DIR test/kc/p3 LIBS ph_kc_p3 ph_kc_runpc)
