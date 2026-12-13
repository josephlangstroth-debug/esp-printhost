idf_component_register(SRCS main.c driver_core.c p10_shim.c sha256.c wrap_counters.c INCLUDE_DIRS . REQUIRES kc_chelper
                       EMBED_FILES scenario.kcp1)
# the scenario id is a string constant of this image (build_idf.sbatch exports KC_P10_SCENARIO per image)
target_compile_definitions(${COMPONENT_LIB} PRIVATE "KC_P10_SCENARIO=\"$ENV{KC_P10_SCENARIO}\"")
target_compile_options(${COMPONENT_LIB} PRIVATE -ffp-contract=off -fno-fast-math)
# counting the libgcc soft-double entry points: every call to __X becomes a call to __wrap___X (wrap_counters.c), which counts and calls __real___X
foreach(s adddf3 subdf3 muldf3 divdf3 negdf2 eqdf2 nedf2 ltdf2 ledf2 gtdf2 gedf2 unorddf2 floatsidf floatunsidf floatdidf floatundidf fixdfsi fixdfdi fixunsdfdi fixunsdfsi)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=__${s}")
endforeach()
