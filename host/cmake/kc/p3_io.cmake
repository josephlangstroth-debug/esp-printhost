# SPDX-License-Identifier: GPL-3.0-only
# P3 io track: adds its sources (`src/kc/io`) to the shared library ph_kc_units (created in p3.cmake).
file(GLOB KC_IO_SRCS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/kc/io/*.cpp)
list(SORT KC_IO_SRCS)
target_sources(ph_kc_units PRIVATE ${KC_IO_SRCS})
