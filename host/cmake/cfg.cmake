# ph_cfg: the configuration loader (PC library until phase 3; not in PH_SRCS, so the firmware build is untouched).
# Included as the last line of host/CMakeLists.txt; every later task of the loader plan appends its sources and tests below.
add_library(ph_cfg STATIC
    src/cfg/pyrules.cpp
    src/cfg/path.cpp
    src/cfg/vfs.cpp
    src/cfg/glob.cpp
    src/cfg/store.cpp
    src/cfg/reader.cpp
    src/cfg/autosave_read.cpp
    src/cfg/loader.cpp
    src/cfg/pyval.cpp
    src/cfg/wrapper.cpp
    src/cfg/validate.cpp
    src/cfg/pins.cpp
    src/cfg/modules.cpp
    src/cfg/policy.cpp
    src/cfg/policy_table.cpp
    src/cfg/crc32.cpp
    src/cfg/pack.cpp
    src/cfg/snapshot.cpp
    src/cfg/save.cpp
    src/cfg/interp.cpp
    # py_num.cpp is compiled into ph_cfg directly (it includes only py_num.h and the standard library), so ph_cfg stays free of kjinja.
    # A target that links ph_gcode_rt as well sees the same source twice: the first archive in link order wins, which is harmless.
    src/gcode_rt/py_num.cpp)
target_include_directories(ph_cfg PUBLIC include)
# POSIX directory code lives in its own library so the chip build never sees <dirent.h>.
add_library(ph_cfg_pc STATIC src/cfg/dir_backend.cpp)
target_link_libraries(ph_cfg_pc PUBLIC ph_cfg)
# ph_cfg_gcrt: the part of the loader that needs the macro runtime's spec types (ph_gcode_rt, and through it the template engine).
add_library(ph_cfg_gcrt STATIC src/cfg/specs.cpp src/cfg/savevars.cpp)
target_link_libraries(ph_cfg_gcrt PUBLIC ph_cfg ph_gcode_rt)
# ph_cfg_testkit: test-side helpers that turn loader state into the JSON of the oracle results (nlohmann/json is test-only and a SYSTEM header).
add_library(ph_cfg_testkit STATIC test/cfg/result_json.cpp test/cfg/compare.cpp test/cfg/pack_writer.cpp test/cfg/sha256.cpp
    test/cfg/replay.cpp test/cfg/fuzz_apply.cpp)
target_link_libraries(ph_cfg_testkit PUBLIC ph_cfg_gcrt ph_cfg)
target_include_directories(ph_cfg_testkit PUBLIC test/cfg)
target_include_directories(ph_cfg_testkit SYSTEM PUBLIC third_party)
target_compile_definitions(ph_cfg_testkit PRIVATE CFGT_VECTOR_DIR="${CMAKE_CURRENT_LIST_DIR}/../test/cfg/vectors")
# cfg_tests: own main, ./cfg_tests [name-substring]. nlohmann/json is test-only and a SYSTEM header.
add_executable(cfg_tests test/cfg/main.cpp
    test/cfg/test_pyrules.cpp
    test/cfg/test_path.cpp
    test/cfg/test_vfs.cpp
    test/cfg/test_glob.cpp
    test/cfg/test_parser.cpp
    test/cfg/test_include.cpp
    test/cfg/test_autosave.cpp
    test/cfg/test_wrapper.cpp
    test/cfg/test_pins.cpp
    test/cfg/test_policy.cpp
    test/cfg/test_pack.cpp
    test/cfg/test_specs.cpp
    test/cfg/test_save.cpp
    test/cfg/test_savevars.cpp
    test/cfg/test_fuzz.cpp)
target_link_libraries(cfg_tests ph_cfg_testkit ph_cfg_gcrt ph_cfg_pc ph_cfg)
target_include_directories(cfg_tests SYSTEM PRIVATE third_party)
target_compile_definitions(cfg_tests PRIVATE CFGT_VECTOR_DIR="${CMAKE_CURRENT_LIST_DIR}/../test/cfg/vectors")
add_test(NAME cfg_tests COMMAND cfg_tests)
# cfg_diff: replays reader vectors and the real chains against the oracle results. PC tool, not in ctest (built with --target cfg_diff).
# The counting operator new (tools/alloc_count.cpp) is linked into this tool only, never into a test.
add_executable(cfg_diff tools/cfg_diff.cpp tools/alloc_count.cpp)
target_link_libraries(cfg_diff ph_cfg_testkit ph_cfg_gcrt ph_cfg_pc ph_cfg)
target_include_directories(cfg_diff SYSTEM PRIVATE third_party)
target_include_directories(cfg_diff PRIVATE tools test/cfg)
target_compile_definitions(cfg_diff PRIVATE CFGT_CFG_DIR="${CMAKE_CURRENT_LIST_DIR}/../test/cfg")
# plan_dump: characterisation of today's board plan (reads boardcfg only). Golden: test/cfg/plans/plan_characterisation.json
add_executable(plan_dump tools/plan_dump.cpp)
target_link_libraries(plan_dump ph_core)
target_include_directories(plan_dump SYSTEM PRIVATE third_party)
target_include_directories(plan_dump PRIVATE test)
add_test(NAME cfg_plan_characterisation COMMAND plan_dump --docs ${CMAKE_CURRENT_SOURCE_DIR}/../docs/configs --check ${CMAKE_CURRENT_SOURCE_DIR}/test/cfg/plans/plan_characterisation.json)

# Sanitizer and coverage builds of the loader (plan Task 18, gates G7 and G9). Off by default; the cluster scripts configure a separate build
# directory with one of them. Only the loader's own targets are instrumented (the macro runtime and the template engine are not).
option(CFG_SANITIZE "build the loader and its tests with AddressSanitizer and UBSan" OFF)
option(CFG_COVERAGE "build the loader with gcov instrumentation at -O0 (src/cfg line coverage)" OFF)
set(CFG_OWN_TARGETS ph_cfg ph_cfg_pc ph_cfg_gcrt ph_cfg_testkit cfg_tests cfg_diff)
# GCC >= 15 reports -Wfree-nonheap-object for inlined std::vector<std::string> destructors (a known false positive, seen on the arm64
# macstudio node: "operator delete called on pointer '__result' with nonzero offset 32"). Keep the warning, only stop it failing the build,
# and only for the loader's own targets; -Werror stays on everywhere else.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 15)
    foreach(t ${CFG_OWN_TARGETS})
        target_compile_options(${t} PRIVATE -Wno-error=free-nonheap-object)
    endforeach()
endif()
if(CFG_SANITIZE)
    foreach(t ${CFG_OWN_TARGETS})
        target_compile_options(${t} PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    endforeach()
    target_link_options(cfg_tests PRIVATE -fsanitize=address,undefined)
    target_link_options(cfg_diff PRIVATE -fsanitize=address,undefined)
endif()
if(CFG_COVERAGE)
    foreach(t ${CFG_OWN_TARGETS})
        target_compile_options(${t} PRIVATE --coverage -O0)
    endforeach()
    target_link_options(cfg_tests PRIVATE --coverage)
    target_link_options(cfg_diff PRIVATE --coverage)
endif()
