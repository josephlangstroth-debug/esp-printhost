# SPDX-License-Identifier: GPL-3.0-only
# P1: the vendored Klipper chelper set (contract section 2.2, 2.4; amendments 2, 71, 72). Later P1 tasks append their targets here.
include(CheckCCompilerFlag)

# ph_kc_chelper: the 8 vendored .c files, unchanged. Not built under the repo's -Werror: gcc 15 rejects stepcompress.c:221,
# kin_cartesian.c:15,22, kin_shaper.c:44 and trdispatch.c:115. The include directory is PUBLIC: ph_kc_shim, ph_kc_chfacade and
# test_shim.cpp need the vendored headers.
add_library(ph_kc_chelper STATIC
    third_party/klipper_chelper/itersolve.c
    third_party/klipper_chelper/trapq.c
    third_party/klipper_chelper/stepcompress.c
    third_party/klipper_chelper/kin_cartesian.c
    third_party/klipper_chelper/kin_extruder.c
    third_party/klipper_chelper/kin_shaper.c
    third_party/klipper_chelper/trdispatch.c
    third_party/klipper_chelper/msgblock.c)
kc_target(ph_kc_chelper)   # also appends to KC_ALL_TARGETS (amendment 2)
target_include_directories(ph_kc_chelper PUBLIC third_party/klipper_chelper)
# after the global -Wall -Wextra -Werror (and kc_apply_flags' -O2 -ffp-contract=off -fno-fast-math)
target_compile_options(ph_kc_chelper PRIVATE -std=gnu99 -Wno-error -ffp-contract=off)
# Klipper's own x86 flags (klippy/chelper/__init__.py); the options do not exist on aarch64, so the flag check selects x86 only
check_c_compiler_flag(-mfpmath=sse KC_CC_HAS_MFPMATH_SSE)
check_c_compiler_flag(-msse2 KC_CC_HAS_MSSE2)
if(KC_CC_HAS_MFPMATH_SSE AND KC_CC_HAS_MSSE2)
    target_compile_options(ph_kc_chelper PRIVATE -mfpmath=sse -msse2)
endif()
# KC_CHELPER_LTO: the twin build of gate G2. Fat objects keep the plain ar archive linkable (amendment 71).
if(KC_CHELPER_LTO)
    target_compile_options(ph_kc_chelper PRIVATE -flto -ffat-lto-objects)
    target_link_options(ph_kc_chelper PUBLIC -flto)
endif()
target_link_libraries(ph_kc INTERFACE ph_kc_chelper)
# KC_SANITIZE: kin_extruder.c is left out of AddressSanitizer (UBSan stays on). Its pa_range_integrate (line 103, "start += prev->move_t")
# walks back past the trapq head sentinel when pressure advance is on and the first extruder move starts at print_time <= 1.0, and reads
# the memory in front of the trapq (a heap-buffer-overflow read). Real Klipper has the same latent read; the value never reaches a step
# (digests are identical on x86-64 musl, aarch64 and glibc), and the vendored file stays unchanged. The brief-mandated D2 scenario
# "squares with pressure advance" (test_chelper.cpp, chelper_d2_squares_pa_digest) starts its extruder at t = 1.0 and so triggers it;
# its twin chelper_d2_squares_pa_late_start (first move at t = 2.0) does not.
if(KC_SANITIZE)
    set_source_files_properties(third_party/klipper_chelper/kin_extruder.c PROPERTIES COMPILE_OPTIONS "-fno-sanitize=address")
endif()

# ph_kc_shim: the nine project symbols the vendored chelper leaves undefined, plus serialqueue_send and serialqueue_set_clock_est (contract 3.5).
# First-party C: it compiles under the global -Wall -Wextra -Werror (pre-flight ruling P1-08; contract 2.2 exempts only the two vendored C
# targets) with the numeric flags of ph_kc_chelper and no -Wno-error. src/kc/shim is PUBLIC so that chelper.cpp and test_shim.cpp find kc_shim.h.
add_library(ph_kc_shim STATIC src/kc/shim/kc_shim.c)
kc_target(ph_kc_shim)
target_include_directories(ph_kc_shim PUBLIC src/kc/shim)
target_compile_options(ph_kc_shim PRIVATE -std=gnu99 -ffp-contract=off)
if(KC_CC_HAS_MFPMATH_SSE AND KC_CC_HAS_MSSE2)
    target_compile_options(ph_kc_shim PRIVATE -mfpmath=sse -msse2)
endif()
if(KC_CHELPER_LTO)
    target_compile_options(ph_kc_shim PRIVATE -flto -ffat-lto-objects)
endif()
target_link_libraries(ph_kc_shim PUBLIC ph_kc_chelper)
target_link_libraries(ph_kc INTERFACE ph_kc_shim)

# ph_kc_libm: musl v1.2.6 pow/exp/log/fma (host/third_party/klipper_libm, MIT) plus the first-party glue. Contract 2.2 and 3.1.
# Every defined symbol of the archive starts with kc_: pow exp log fma are renamed in kc_musl_compat.h (after the host headers, which
# the host's own declarations need unrenamed) and the __math_* helpers and data tables by -D, so the node's libm is never called or clashed
# with. libm_fma.c (task P1.3) is the first-party FMA twin of pow/exp/log built from the same data headers: it never reads __FP_FAST_FMA and fuses by
# hand with kc_fma. musl picks its algorithm by compiler macros: -U__FP_FAST_FMA(F) keeps the fused branches out on aarch64 (GCC predefines the macro
# there) and -ffp-contract=off keeps the compiler from fusing; the arch/generic fp_arch.h is used on every CPU, so TOINT_INTRINSICS stays 0.
set(KC_LIBM_DIR third_party/klipper_libm)
add_library(ph_kc_libm STATIC
    ${KC_LIBM_DIR}/src/math/pow.c
    ${KC_LIBM_DIR}/src/math/pow_data.c
    ${KC_LIBM_DIR}/src/math/exp.c
    ${KC_LIBM_DIR}/src/math/exp_data.c
    ${KC_LIBM_DIR}/src/math/log.c
    ${KC_LIBM_DIR}/src/math/log_data.c
    ${KC_LIBM_DIR}/src/math/fma.c
    ${KC_LIBM_DIR}/src/math/__math_divzero.c
    ${KC_LIBM_DIR}/src/math/__math_invalid.c
    ${KC_LIBM_DIR}/src/math/__math_oflow.c
    ${KC_LIBM_DIR}/src/math/__math_uflow.c
    ${KC_LIBM_DIR}/src/math/__math_xflow.c
    src/kc/pynum/kc_libm_glue.c
    src/kc/pynum/libm_fma.c)
kc_target(ph_kc_libm)
# src/math: libm_fma.c includes the vendored data headers (exp_data.h, pow_data.h, log_data.h) that the musl sources find next to themselves
target_include_directories(ph_kc_libm PRIVATE ${KC_LIBM_DIR}/src/internal ${KC_LIBM_DIR}/arch/generic ${KC_LIBM_DIR}/src/math)
# after the global -Wall -Wextra -Werror (and kc_apply_flags' -O2 -ffp-contract=off -fno-fast-math)
target_compile_options(ph_kc_libm PRIVATE -std=gnu99 -Wno-error -ffp-contract=off -U__FP_FAST_FMA -U__FP_FAST_FMAF -DTOINT_INTRINSICS=0
    -Wno-unused-but-set-variable -Wno-unknown-pragmas -Wno-parentheses   # warnings of the unchanged musl sources only
    -include ${CMAKE_CURRENT_SOURCE_DIR}/src/kc/pynum/kc_musl_compat.h)
target_compile_definitions(ph_kc_libm PRIVATE
    __math_divzero=kc_musl___math_divzero __math_invalid=kc_musl___math_invalid __math_oflow=kc_musl___math_oflow
    __math_uflow=kc_musl___math_uflow __math_xflow=kc_musl___math_xflow
    __pow_log_data=kc_musl___pow_log_data __exp_data=kc_musl___exp_data __log_data=kc_musl___log_data)
target_link_libraries(ph_kc INTERFACE ph_kc_libm)

# ph_kc_pynum: CPython-exact numerics (contract 2.2, 3.1). round.cpp and sum.cpp are filled by task P1.5.
add_library(ph_kc_pynum STATIC src/kc/pynum/pynum.cpp src/kc/pynum/round.cpp src/kc/pynum/sum.cpp)
kc_target(ph_kc_pynum)
target_link_libraries(ph_kc_pynum PUBLIC ph_kc_libm)
target_link_libraries(ph_kc INTERFACE ph_kc_pynum)

# ph_kc_codec: SHA-256, and later the PyVlq, dictionary, command and M-record codecs (src/kc/codec/*.cpp, contract 1.3), with the host's own
# wire, msgproto and json_mini leaves that the codec builds on. Later tasks add files to the directory, not to this list.
file(GLOB KC_CODEC_SRCS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/kc/codec/*.cpp)
list(SORT KC_CODEC_SRCS)
add_library(ph_kc_codec STATIC ${KC_CODEC_SRCS} src/wire.cpp src/msgproto.cpp src/json_mini.cpp)
kc_target(ph_kc_codec)
target_link_libraries(ph_kc INTERFACE ph_kc_codec)

# ph_kc_chfacade: the chelper facade and SinkQueue (contract 3.5, amendment 66): RAII wrappers over the vendored C and the adapter from the
# shim's per-message callback to McuSink. include/ph/kc/chelper.h declares opaque structs only; chelper.cpp includes the vendored headers in extern "C".
add_library(ph_kc_chfacade STATIC src/kc/chelper/chelper.cpp)
kc_target(ph_kc_chfacade)
target_link_libraries(ph_kc_chfacade PUBLIC ph_kc_chelper ph_kc_shim ph_kc_codec)
target_link_libraries(ph_kc INTERFACE ph_kc_chfacade)

# ph_kc_replay: the replay driver and the digest (contract 2.2, 3.6). An explicit list, not a glob: src/kc/replay also holds the two *_main.cpp
# files, whose main() must stay out of the library. nlohmann is a SYSTEM include of this library only.
add_library(ph_kc_replay STATIC src/kc/replay/digest.cpp src/kc/replay/replay.cpp)
kc_target(ph_kc_replay)
target_include_directories(ph_kc_replay SYSTEM PRIVATE third_party)
target_link_libraries(ph_kc_replay PUBLIC ph_kc_chfacade ph_kc_codec)
target_link_libraries(ph_kc INTERFACE ph_kc_replay)

# kc_p1_tests: the unit tests of track P1 (name prefixes pynum_ libm_ pyvlq_ dict_ cmdenc_ mcusink_ chelper_ shim_ replay_ digest_ sha256_ numstream_).
# Later tasks append their libraries to LIBS.
kc_test_exe(kc_p1_tests DIR test/kc/p1 LIBS ph_kc_replay ph_kc_pynum ph_kc_libm ph_kc_chfacade ph_kc_codec ph_kc_shim ph_kc_chelper)
# kc_pow_fma, kc_exp_fma and kc_log_fma (libm_fma.c) are declared weak in test/kc/p1/p1util.h, and a weak reference does not extract an archive member:
# force the three symbols in, so the vector runner finds them (a missing definition then fails the test by name instead of linking a null pointer).
target_link_options(kc_p1_tests PRIVATE -Wl,--undefined=kc_pow_fma -Wl,--undefined=kc_exp_fma -Wl,--undefined=kc_log_fma)

# kc_num_stream: the C++ side of the numerics sweeps (contract 4.7, 5.3); kc_tool_exe applies the kc flags itself. numstream.h is header-only and
# shared with test_numstream.cpp.
kc_tool_exe(kc_num_stream SOURCES test/kc/p1/num_stream_main.cpp LIBS ph_kc_pynum ph_kc_codec)

# kc_replay and kc_digest (contract 5.3): the replay CLI and the digest of an M file. kc_replay compiles the SKR2 dictionary in from
# test/kc/golden/skr2_dict.h (generated, gitignored; the source says how to make it when it is absent).
kc_tool_exe(kc_replay SOURCES src/kc/replay/kc_replay_main.cpp LIBS ph_kc_replay ph_kc_chfacade ph_kc_codec ph_kc_shim ph_kc_chelper)
target_include_directories(kc_replay PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/test/kc/golden)
kc_tool_exe(kc_digest SOURCES src/kc/replay/kc_digest_main.cpp LIBS ph_kc_replay ph_kc_codec)
