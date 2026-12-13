# Copyright (C) 2026 Matthew Armstrong (https://github.com/The-Dorkknight)
# SPDX-License-Identifier: GPL-3.0-only. No warranty. Work in progress (0.1.0-wip).
# Dual-mode: ESP-IDF component when IDF is building, plain library + tests on PC.
set(PH_SRCS
    src/wire.cpp
    src/klink.cpp
    src/kboard.cpp
    src/board_session.cpp
    src/clocksync.cpp
    src/boardcfg.cpp
    src/thermistor.cpp
    src/machine.cpp
    src/toolhead.cpp
    src/json_mini.cpp
    src/msgproto.cpp
    src/config_ini.cpp
    src/gcode.cpp
    src/motion.cpp
    src/planner.cpp
    src/engine.cpp
    src/multipart.cpp
    src/shaping.cpp
    src/shaping_fx.cpp
    src/printbench.cpp
    src/bench.cpp
    src/resonance.cpp
    src/bedmesh.cpp
    src/machine_pro.cpp
    src/machine_moon.cpp
    src/machine_panel.cpp
    src/panel.cpp)

if(ESP_PLATFORM)
    idf_component_register(SRCS ${PH_SRCS} INCLUDE_DIRS include)
    # The motion hot path (step compression, shaping, planning) built for speed instead of size
    # (2026-10-27) on the builds with room for it; DECKHAND stays -Os.
    if(CONFIG_SKIPPER_PRO)
        set_source_files_properties(src/toolhead.cpp src/shaping.cpp src/shaping_fx.cpp src/planner.cpp
                                    PROPERTIES COMPILE_OPTIONS "-O2")
    endif()
    # The int32/int64 motion test build (2026-10-27, idf.py -DSF_FIXED=1): integer shaping and step times
    if(CONFIG_SKIPPER_FIXED)
        target_compile_definitions(${COMPONENT_LIB} PUBLIC PH_FIXED=1)
    endif()
    # DECKHAND (no CONFIG_SKIPPER_PRO): no shaping, calibration, mesh... (flash space)
    if(NOT CONFIG_SKIPPER_PRO)
        target_compile_definitions(${COMPONENT_LIB} PUBLIC PH_PRO=0)
    endif()
    # Kinematics (2026-10-31): the DECKHAND delta build has delta instead of CoreXY
    if(CONFIG_SKIPPER_KIN_DELTA)
        target_compile_definitions(${COMPONENT_LIB} PUBLIC PH_KIN_DELTA=1 PH_KIN_COREXY=0)
    endif()
    if(CONFIG_SKIPPER_BENCH_AT_BOOT)
        target_compile_definitions(${COMPONENT_LIB} PUBLIC PH_BENCH_LEGACY=1)
    endif()
    return()
endif()

cmake_minimum_required(VERSION 3.16)
project(printhost_core C CXX)
set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT MSVC)
    add_compile_options(-Wall -Wextra -Werror -O2)
endif()

add_library(ph_core STATIC ${PH_SRCS})
target_include_directories(ph_core PUBLIC include)

# kjinja: llama.cpp's Jinja engine, retargeted to Klipper's delimiters (third_party/kjinja/VENDORED.md).
# Third-party code: warnings stay on but never fail the build (-Wno-error after the global -Werror).
# Include dir is third_party/ (use <kjinja/kjinja.h>), never third_party/kjinja/ itself: the vendored
# string.h would shadow the C library's <string.h>.
add_library(ph_kjinja STATIC
    third_party/kjinja/lexer.cpp
    third_party/kjinja/parser.cpp
    third_party/kjinja/runtime.cpp
    third_party/kjinja/value.cpp
    third_party/kjinja/string.cpp
    third_party/kjinja/pyfmt.cpp
    third_party/kjinja/pymethods.cpp
    third_party/kjinja/kjinja.cpp
    third_party/kjinja/kjinja_rt.cpp)
target_include_directories(ph_kjinja PUBLIC third_party)
if(NOT MSVC)
    target_compile_options(ph_kjinja PRIVATE -Wno-error)
endif()
# ratos_diff: renders the oracle's golden cases with kjinja and prints the scoreboard (docs/dev/ratos-template-scoreboard.md).
# PC tool only; nlohmann/json is MIT, vendored in third_party/nlohmann, and is not part of ph_core or the ESP-IDF build.
# In ctest (below) now that the scoreboard is at mismatch 0. The golden files are generated, not committed
# (python3 tools/ratos_oracle/make_golden.py), so the test is skipped when they are absent. json.hpp is a SYSTEM header so it cannot trip our -Werror.
add_executable(ratos_diff tools/ratos_diff.cpp)
target_link_libraries(ratos_diff ph_kjinja)
target_include_directories(ratos_diff SYSTEM PRIVATE third_party)
# Tests that fail only on a known Python-semantics gap are parked behind this (see VENDORED.md)
# kj_measure: the measurements of docs/dev/macro-runtime-measurements.md (AST size, render time, limits, stack).
# PC tool, not in ctest. The counting operator new (tools/alloc_count.cpp) is linked into this tool only.
add_executable(kj_measure tools/kj_measure.cpp tools/alloc_count.cpp)
target_link_libraries(kj_measure ph_kjinja)
target_include_directories(kj_measure SYSTEM PRIVATE third_party)
target_include_directories(kj_measure PRIVATE tools test/gcode_rt)

option(KJ_KNOWN_GAPS "compile the parked kjinja gap tests in test_kjinja.cpp" OFF)
if(KJ_KNOWN_GAPS)
    set_source_files_properties(test/test_kjinja.cpp PROPERTIES COMPILE_DEFINITIONS KJ_KNOWN_GAPS=1)
endif()

# test/segq_core.c: test-only step replay (C99), used by test_engine.cpp to check the planner
if(NOT MSVC)
    set_source_files_properties(test/segq_core.c PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror;-pedantic")
endif()
add_executable(ph_tests test/segq_core.c test/test_main.cpp test/test_segq_core.cpp test/test_engine.cpp test/test_kboard.cpp test/test_machine.cpp test/test_toolhead.cpp test/test_multipart.cpp test/test_shaping.cpp test/test_resonance.cpp test/test_kjinja.cpp test/test_kjinja_py.cpp test/test_kjinja_rt.cpp)
target_link_libraries(ph_tests ph_core ph_kjinja)

# ph_gcode_rt: the G-code command runtime (parser, registry, script runner, macro store), PC-only until it is
# wired into Machine; not in PH_SRCS, so the firmware build is untouched. Links the template engine.
add_library(ph_gcode_rt STATIC
    src/gcode_rt/py_num.cpp
    src/gcode_rt/py_literal.cpp
    src/gcode_rt/py_value.cpp
    src/gcode_rt/shlex.cpp
    src/gcode_rt/command.cpp
    src/gcode_rt/registry.cpp
    src/gcode_rt/runtime.cpp
    src/gcode_rt/runner.cpp
    src/gcode_rt/status.cpp
    src/gcode_rt/macro.cpp)
target_link_libraries(ph_gcode_rt PUBLIC ph_kjinja)
target_include_directories(ph_gcode_rt PUBLIC include)
# ph_gcode_rt_testkit: the test-side helpers (effects interpreter, stream comparison) that the runner tests and the
# differential tool share; every .cpp of test/gcode_rt/ that is not test_*.cpp or main.cpp goes here, never in both.
add_library(ph_gcode_rt_testkit STATIC
    test/gcode_rt/effects.cpp
    test/gcode_rt/scenario.cpp
    test/gcode_rt/stream.cpp)
target_link_libraries(ph_gcode_rt_testkit PUBLIC ph_gcode_rt)
target_include_directories(ph_gcode_rt_testkit SYSTEM PUBLIC third_party)
target_include_directories(ph_gcode_rt_testkit PUBLIC test/gcode_rt)
# gcode_rt_tests: own main, ./gcode_rt_tests [name-substring]. Each later task appends its test file here.
# nlohmann/json is test-only and a SYSTEM header, as for ratos_diff.
add_executable(gcode_rt_tests test/gcode_rt/main.cpp
    test/gcode_rt/test_py_num.cpp
    test/gcode_rt/test_shlex.cpp
    test/gcode_rt/test_command.cpp
    test/gcode_rt/test_registry.cpp
    test/gcode_rt/test_effects.cpp
    test/gcode_rt/test_runner.cpp
    test/gcode_rt/test_unwind.cpp
    test/gcode_rt/test_builtins.cpp
    test/gcode_rt/test_status.cpp
    test/gcode_rt/test_json_bridge.cpp
    test/gcode_rt/test_py_literal.cpp
    test/gcode_rt/test_py_value.cpp
    test/gcode_rt/test_macro.cpp
    test/gcode_rt/test_timers.cpp)
target_link_libraries(gcode_rt_tests ph_gcode_rt_testkit)
target_include_directories(gcode_rt_tests SYSTEM PRIVATE third_party)
target_compile_definitions(gcode_rt_tests PRIVATE GCRT_VECTOR_DIR="${CMAKE_CURRENT_LIST_DIR}/test/gcode_rt/vectors")
# gcode_rt_diff: the differential tool and scoreboard (docs/dev/macro-runtime-scoreboard.md). PC tool; its --synthetic self-test is in ctest.
# The counting operator new (tools/alloc_count.cpp) is linked into this tool and kj_measure only, never into a test.
add_executable(gcode_rt_diff tools/gcode_rt_diff.cpp tools/alloc_count.cpp)
target_link_libraries(gcode_rt_diff ph_gcode_rt_testkit)
target_include_directories(gcode_rt_diff SYSTEM PRIVATE third_party)
target_include_directories(gcode_rt_diff PRIVATE tools test/gcode_rt)

add_executable(bench_gcode tools/bench_gcode.cpp)
target_link_libraries(bench_gcode ph_core)

# The same tests on the int32/int64 motion path (2026-10-27): the whole library built again with
# PH_FIXED=1. Both must pass.
add_library(ph_core_fixed STATIC ${PH_SRCS})
target_include_directories(ph_core_fixed PUBLIC include)
target_compile_definitions(ph_core_fixed PUBLIC PH_FIXED=1)
add_executable(ph_tests_fixed test/segq_core.c test/test_main.cpp test/test_segq_core.cpp test/test_engine.cpp test/test_kboard.cpp test/test_machine.cpp test/test_toolhead.cpp test/test_multipart.cpp test/test_shaping.cpp test/test_resonance.cpp test/test_kjinja.cpp test/test_kjinja_py.cpp test/test_kjinja_rt.cpp)
target_link_libraries(ph_tests_fixed ph_core_fixed ph_kjinja)

# The little OLED's drawing code (firmware/esp32s3/components/ktft_oled, from KlipperTFT-Pico): plain
# C++, tested on the PC like the rest; the I2C driver part is ESP-IDF only.
set(OLED_DIR ${CMAKE_CURRENT_LIST_DIR}/../firmware/esp32s3/components/ktft_oled)
add_executable(oled_tests ${OLED_DIR}/oled.cpp ${OLED_DIR}/oled_fonts.cpp ${OLED_DIR}/tests/oled_test.cpp)
target_include_directories(oled_tests PRIVATE ${OLED_DIR}/include)

find_package(ZLIB)
if(ZLIB_FOUND AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(mcu_probe tools/mcu_probe.cpp)
    target_link_libraries(mcu_probe ph_core ZLIB::ZLIB)
    target_compile_options(mcu_probe PRIVATE -Wno-missing-field-initializers)
    add_executable(klink_probe tools/klink_probe.cpp)
    target_link_libraries(klink_probe ph_core ZLIB::ZLIB)
    target_compile_options(klink_probe PRIVATE -Wno-missing-field-initializers)
endif()

enable_testing()
add_test(NAME ph_tests COMMAND ph_tests)
add_test(NAME ph_tests_fixed COMMAND ph_tests_fixed)
add_test(NAME oled_tests COMMAND oled_tests)
add_test(NAME gcode_rt_tests COMMAND gcode_rt_tests)
# the committed synthetic scenarios against Klipper's goldens (needs no RatOS files)
add_test(NAME gcode_rt_diff_synthetic COMMAND gcode_rt_diff --synthetic)
# kjinja against Klipper's Jinja2 on every golden RatOS macro case: passes only at mismatch 0, SKIPPED (exit 77) when the
# gitignored golden directory test/ratos/golden is not there
add_test(NAME ratos_diff COMMAND ratos_diff ${CMAKE_CURRENT_LIST_DIR}/test/ratos/golden --skip-if-missing --groups 10)
set_tests_properties(ratos_diff PROPERTIES SKIP_RETURN_CODE 77)
# the action_* functions' calling conventions (positional or keyword, surplus and duplicate arguments, the recorded text), replayed from
# the oracle's rows in test/action_cases.jsonl (tools/gen_action_cases.py); needs the golden contexts too
add_test(NAME ratos_diff_actions COMMAND ratos_diff ${CMAKE_CURRENT_LIST_DIR}/test/ratos/golden --skip-if-missing --check-cases ${CMAKE_CURRENT_LIST_DIR}/test/action_cases.jsonl)
set_tests_properties(ratos_diff_actions PROPERTIES SKIP_RETURN_CODE 77)
include(cmake/cfg.cmake)
include(cmake/kc.cmake)
