# ph_cfg: the configuration loader (PC library until phase 3; not in PH_SRCS, so the firmware build is untouched).
# Included as the last line of host/CMakeLists.txt; every later task of the loader plan appends its sources and tests below.
add_library(ph_cfg STATIC
    src/cfg/pyrules.cpp
    src/cfg/path.cpp
    src/cfg/vfs.cpp
    src/cfg/glob.cpp
    src/cfg/store.cpp
    src/cfg/reader.cpp)
target_include_directories(ph_cfg PUBLIC include)
# POSIX directory code lives in its own library so the chip build never sees <dirent.h>.
add_library(ph_cfg_pc STATIC src/cfg/dir_backend.cpp)
target_link_libraries(ph_cfg_pc PUBLIC ph_cfg)
# ph_cfg_testkit: test-side helpers that turn loader state into the JSON of the oracle results (nlohmann/json is test-only and a SYSTEM header).
add_library(ph_cfg_testkit STATIC test/cfg/result_json.cpp)
target_link_libraries(ph_cfg_testkit PUBLIC ph_cfg)
target_include_directories(ph_cfg_testkit PUBLIC test/cfg)
target_include_directories(ph_cfg_testkit SYSTEM PUBLIC third_party)
target_compile_definitions(ph_cfg_testkit PRIVATE CFGT_VECTOR_DIR="${CMAKE_CURRENT_LIST_DIR}/../test/cfg/vectors")
# cfg_tests: own main, ./cfg_tests [name-substring]. nlohmann/json is test-only and a SYSTEM header.
add_executable(cfg_tests test/cfg/main.cpp
    test/cfg/test_pyrules.cpp
    test/cfg/test_path.cpp
    test/cfg/test_vfs.cpp
    test/cfg/test_glob.cpp
    test/cfg/test_parser.cpp)
target_link_libraries(cfg_tests ph_cfg_testkit ph_cfg_pc ph_cfg)
target_include_directories(cfg_tests SYSTEM PRIVATE third_party)
target_compile_definitions(cfg_tests PRIVATE CFGT_VECTOR_DIR="${CMAKE_CURRENT_LIST_DIR}/../test/cfg/vectors")
add_test(NAME cfg_tests COMMAND cfg_tests)
