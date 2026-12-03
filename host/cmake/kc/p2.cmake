# SPDX-License-Identifier: GPL-3.0-only
# P2: clocks, fibers, reactor, poller, feed (ph_kc_rt), the G3 trace interpreter (kc_p2_trace, kc_trace_run) and the unit tests (unit prefixes clock_ fiber_ reactor_ completion_ mutex_ poller_ feed_ trace_).
find_package(Threads REQUIRED)
file(GLOB KC_RT_SRCS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/kc/rt/*.cpp)
list(SORT KC_RT_SRCS)
add_library(ph_kc_rt STATIC ${KC_RT_SRCS})
kc_target(ph_kc_rt)
target_link_libraries(ph_kc_rt PUBLIC Threads::Threads)
target_link_libraries(ph_kc INTERFACE ph_kc_rt)
add_library(kc_p2_trace STATIC test/kc/reactor/trace_runner.cpp test/kc/reactor/script_poller.cpp)
kc_target(kc_p2_trace)
target_link_libraries(kc_p2_trace PUBLIC ph_kc_rt)
kc_test_exe(kc_p2_tests DIR test/kc/p2 LIBS kc_p2_trace ph_kc_rt)
kc_tool_exe(kc_trace_run SOURCES test/kc/reactor/trace_main.cpp LIBS kc_p2_trace ph_kc_rt)
