# SPDX-License-Identifier: GPL-3.0-only
# P3 misc track: adds its sources (`src/kc/misc and src/kc/stubs`) to the shared library ph_kc_units (created in p3.cmake).
file(GLOB KC_MISC_SRCS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/kc/misc/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/kc/stubs/*.cpp)
list(SORT KC_MISC_SRCS)
target_sources(ph_kc_units PRIVATE ${KC_MISC_SRCS})
