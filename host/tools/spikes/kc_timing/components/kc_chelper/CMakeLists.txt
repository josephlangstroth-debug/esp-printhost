# sources outside the component directory, by absolute path (the vendored dir stays free of build files)
set(KC_CH "$ENV{KC_CHELPER_DIR}")
idf_component_register(SRCS "${KC_CH}/itersolve.c" "${KC_CH}/trapq.c" "${KC_CH}/stepcompress.c" "${KC_CH}/kin_cartesian.c"
                            "${KC_CH}/kin_extruder.c" "${KC_CH}/kin_shaper.c" "${KC_CH}/trdispatch.c" "${KC_CH}/msgblock.c"
                       INCLUDE_DIRS "${KC_CH}" REQUIRES pthread)
target_compile_options(${COMPONENT_LIB} PRIVATE -ffp-contract=off -fno-fast-math -Wno-error -w)
