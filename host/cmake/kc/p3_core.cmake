# SPDX-License-Identifier: GPL-3.0-only
# P3 core track: ph_kc_core (the printer and channel-writer sources except the two frozen files of ph_kc_p3), ph_kc_runpc (PC only) and the kc_run tool.
file(GLOB KC_CORE_SRCS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/kc/printer/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/kc/chan/*.cpp)
list(FILTER KC_CORE_SRCS EXCLUDE REGEX "/src/kc/printer/(factories|labels)\\.cpp$")
list(SORT KC_CORE_SRCS)
add_library(ph_kc_core STATIC ${KC_CORE_SRCS})
kc_target(ph_kc_core)
target_link_libraries(ph_kc_core PUBLIC ph_cfg ph_cfg_gcrt ph_gcode_rt ph_kc_rt ph_kc_codec ph_kc_pynum ph_kc_chfacade)
add_library(ph_kc_runpc STATIC src/kc/run/run.cpp src/kc/run/fixed_hostenv.cpp src/kc/run/run_scenario.cpp src/kc/run/run_cli.cpp src/kc/run/probe_model.cpp)
kc_target(ph_kc_runpc)
target_link_libraries(ph_kc_runpc PUBLIC ph_kc_core ph_cfg_pc)
kc_tool_exe(kc_run SOURCES src/kc/run/kc_run_main.cpp LIBS ph_kc_p3 ph_kc_runpc)
