# SPDX-License-Identifier: GPL-3.0-only
# Stage 2 "kc" (Klipper-shaped core) build hook: options, helper functions, the per-track fragments in cmake/kc/*.cmake, the
# umbrella targets. Included once from host/CMakeLists.txt (after the ESP return(), so the ESP-IDF build never reaches it).
# Contract: docs/superpowers/plans/2026-12-02-stage2-plan1-contract.md section 2.1. Frozen after T0 merges; tracks add fragments only.
#
# Path trap: inside an included file CMAKE_CURRENT_LIST_DIR is host/cmake; test-data directories are defined from
# CMAKE_CURRENT_SOURCE_DIR (host/) instead.
option(KC_SANITIZE   "ASan+UBSan on kc targets"            OFF)
option(KC_COVERAGE   "gcov on kc targets"                   OFF)
option(KC_CHELPER_LTO "build the vendored chelper with -flto (twin of the default build, G2)" OFF)
set(KC_OWN_TARGETS "")
set(KC_ALL_TARGETS "")
set(KC_TEST_EXES "")

# kc_apply_flags(<tgt>): include dir, -O2 -ffp-contract=off -fno-fast-math, sanitizer and coverage options. Appends to no list, so any
# function may call it. Never -ffast-math, -mfma, -march=native, -flto (except the KC_CHELPER_LTO twin build of P1).
function(kc_apply_flags tgt)
    target_include_directories(${tgt} PUBLIC include)
    if(NOT MSVC)
        # after the global -Wall -Wextra -Werror -O2 of CMakeLists.txt
        target_compile_options(${tgt} PRIVATE -O2 -ffp-contract=off -fno-fast-math)
    endif()
    get_target_property(kc_type ${tgt} TYPE)
    # GCC >= 15: -Wfree-nonheap-object false positive on inlined std::vector<std::string> destructors (as in cmake/cfg.cmake)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 15)
        target_compile_options(${tgt} PRIVATE -Wno-error=free-nonheap-object)
    endif()
    if(KC_SANITIZE)
        target_compile_options(${tgt} PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
        if(kc_type STREQUAL "EXECUTABLE")
            target_link_options(${tgt} PRIVATE -fsanitize=address,undefined)
        endif()
    endif()
    if(KC_COVERAGE)
        target_compile_options(${tgt} PRIVATE --coverage -O0)
        if(kc_type STREQUAL "EXECUTABLE")
            target_link_options(${tgt} PRIVATE --coverage)
        endif()
    endif()
endfunction()

# Every function that appends does so with its own set(<LIST> ${<LIST>} <tgt> PARENT_SCOPE): an append made by a nested call lands in the
# nested function's scope and is lost, so kc_test_exe and kc_tool_exe do not call kc_target; they call kc_apply_flags themselves.

# kc_target(<tgt>): flags, then append to KC_OWN_TARGETS and KC_ALL_TARGETS.
function(kc_target tgt)
    kc_apply_flags(${tgt})
    set(KC_OWN_TARGETS ${KC_OWN_TARGETS} ${tgt} PARENT_SCOPE)
    set(KC_ALL_TARGETS ${KC_ALL_TARGETS} ${tgt} PARENT_SCOPE)
endfunction()

# kc_test_exe(<name> DIR <dir> LIBS <libs...>): DIR is relative to the host source dir; globs <dir>/test_*.cpp, links kc_testmain + LIBS.
function(kc_test_exe name)
    cmake_parse_arguments(ARG "" "DIR" "LIBS" ${ARGN})
    file(GLOB kc_srcs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${ARG_DIR}/test_*.cpp")
    list(SORT kc_srcs)
    add_executable(${name} ${kc_srcs})
    target_link_libraries(${name} PRIVATE kc_testmain ${ARG_LIBS})
    target_include_directories(${name} SYSTEM PRIVATE third_party)
    target_compile_definitions(${name} PRIVATE
        "KCT_VECTOR_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/test/kc/vectors\""
        "KCT_GOLDEN_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/test/kc/golden\""
        "KCT_REF_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/test/kc/ref\""
        "KCT_TAPE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/test/kc/tape\"")
    kc_apply_flags(${name})
    set(KC_TEST_EXES ${KC_TEST_EXES} ${name} PARENT_SCOPE)
    set(KC_OWN_TARGETS ${KC_OWN_TARGETS} ${name} PARENT_SCOPE)
    set(KC_ALL_TARGETS ${KC_ALL_TARGETS} ${name} PARENT_SCOPE)
endfunction()

# kc_tool_exe(<name> SOURCES <files...> LIBS <libs...>)
function(kc_tool_exe name)
    cmake_parse_arguments(ARG "" "" "SOURCES;LIBS" ${ARGN})
    add_executable(${name} ${ARG_SOURCES})
    target_link_libraries(${name} PRIVATE ${ARG_LIBS})
    target_include_directories(${name} SYSTEM PRIVATE third_party)
    kc_apply_flags(${name})
    set(KC_OWN_TARGETS ${KC_OWN_TARGETS} ${name} PARENT_SCOPE)
    set(KC_ALL_TARGETS ${KC_ALL_TARGETS} ${name} PARENT_SCOPE)
endfunction()

# the shared test main (registry, exit codes); kctest_json.h includes nlohmann, so the test executables and this library see third_party
add_library(kc_testmain STATIC test/kc/main.cpp)
kc_target(kc_testmain)
target_include_directories(kc_testmain SYSTEM PRIVATE third_party)

# umbrella for the per-track libraries; each fragment adds target_link_libraries(ph_kc INTERFACE <its libs>)
add_library(ph_kc INTERFACE)

file(GLOB KC_FRAGMENTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/kc/*.cmake")
list(SORT KC_FRAGMENTS)
foreach(f ${KC_FRAGMENTS})
    include(${f})
endforeach()

# the names of the test executables, one per line: G0 stage 2 compares them with the executables the gates name (KC_EXE_GATES of lib.sh)
string(REPLACE ";" "\n" kc_test_exes_text "${KC_TEST_EXES}")
file(WRITE ${CMAKE_BINARY_DIR}/kc_test_exes.txt "${kc_test_exes_text}\n")

add_custom_target(kc_tests DEPENDS ${KC_ALL_TARGETS})
