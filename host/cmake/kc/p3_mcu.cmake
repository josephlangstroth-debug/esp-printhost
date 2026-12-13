# SPDX-License-Identifier: GPL-3.0-only
# P3 mcu track: ph_kc_mcu (the McuModel family and the mcu factory function).
file(GLOB KC_MCU_SRCS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/kc/mcu/*.cpp)
list(SORT KC_MCU_SRCS)
add_library(ph_kc_mcu STATIC ${KC_MCU_SRCS})
kc_target(ph_kc_mcu)
target_link_libraries(ph_kc_mcu PUBLIC ph_kc_core)
