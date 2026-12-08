# SPDX-License-Identifier: GPL-3.0-only
# P3 motion track: adds its sources (`src/kc/motion`) to the shared library ph_kc_units (created in p3.cmake).
file(GLOB KC_MOTION_SRCS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/kc/motion/*.cpp)
list(SORT KC_MOTION_SRCS)
target_sources(ph_kc_units PRIVATE ${KC_MOTION_SRCS})
