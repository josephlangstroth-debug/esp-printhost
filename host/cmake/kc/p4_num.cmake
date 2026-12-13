# SPDX-License-Identifier: GPL-3.0-only
# P4 num track (stage 2 plan 3): the trig and isclose sources of ph_kc_pynum (contract 3.5, 3.6). Created by T0.7; the num track owns it afterwards.
target_sources(ph_kc_pynum PRIVATE src/kc/pynum/trig.cpp src/kc/pynum/isclose.cpp)

# glibc 2.39 tan and acos, the SSE2 variants (task NU.8; host/third_party/klipper_libm/VENDORED.md, section "glibc 2.39 files"): byte copies,
# built with the target flags of ph_kc_libm in p1.cmake (-std=gnu99 -Wno-error -ffp-contract=off -U__FP_FAST_FMA: contract 3.6, never -mfma).
# kc_glibc_compat.h is force-included after kc_musl_compat.h and replaces glibc's internal headers; glibc_stubs/ holds one forwarding stub per
# internal header that the sources name in an #include line.
set(KC_GLIBC_DIR third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64)
set(KC_GLIBC_SRCS ${KC_GLIBC_DIR}/s_tan.c ${KC_GLIBC_DIR}/branred.c ${KC_GLIBC_DIR}/e_asin.c)
target_sources(ph_kc_libm PRIVATE ${KC_GLIBC_SRCS} src/kc/pynum/libm_trig_glue.c)
set_source_files_properties(${KC_GLIBC_SRCS} PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/src/kc/pynum/kc_glibc_compat.h")
target_include_directories(ph_kc_libm PRIVATE ${KC_GLIBC_DIR} src/kc/pynum/glibc_stubs)
# The plan 1 method (p1.cmake, ph_kc_libm): every symbol the vendored objects define gets the prefix kc_glibc_, so the node's libm is never
# called or clashed with. These are the names a build without renames defines; __tan is renamed in kc_glibc_compat.h (kc_musl_compat.h,
# force-included after the command line, would override a -D of it).
target_compile_definitions(ph_kc_libm PRIVATE
    __branred=kc_glibc___branred __ieee754_acos=kc_glibc___ieee754_acos __ieee754_asin=kc_glibc___ieee754_asin)

# glibc 2.39 tan, the FMA variant (task NU.10; VENDORED.md, section "glibc 2.39 FMA twins"): glibc's __tan_fma is s_tan.c compiled with
# -mfma -mavx2 (sysdeps/x86_64/fpu/multiarch); its twin is a modified copy whose fused sites are kc_fma calls, built with the same target flags
# and the same forced kc_glibc_compat.h as the SSE2 sources (never -mfma, contract 3.6, 4.15). It names itself kc_glibc___tan_fma and calls
# the SSE2 build of __branred (kc_glibc___branred), as glibc's FMA variant calls the generic one; dla_fma.h sits next to it.
# glibc 2.39 acos, the FMA variant (task NU.11): glibc's __ieee754_acos_fma is e_asin.c compiled with -mfma -mavx2 in one object with
# __ieee754_asin_fma; the twin e_asin_fma.c is built the same way and names itself kc_glibc___ieee754_acos_fma and kc_glibc___ieee754_asin_fma
# (an #undef of the -D renames above, which the SSE2 e_asin.c keeps).
set(KC_GLIBC_FMA_SRCS third_party/klipper_libm/glibc_fma/s_tan_fma.c third_party/klipper_libm/glibc_fma/e_asin_fma.c)
target_sources(ph_kc_libm PRIVATE ${KC_GLIBC_FMA_SRCS})
set_source_files_properties(${KC_GLIBC_FMA_SRCS} PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/src/kc/pynum/kc_glibc_compat.h")
