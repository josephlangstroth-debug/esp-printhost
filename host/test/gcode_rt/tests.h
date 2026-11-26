// SPDX-License-Identifier: GPL-3.0-only
// gcode_rt_tests: a table of {name, fn}; each test file declares its functions here and main.cpp lists them.
#pragma once
#include "../check.h"

namespace gcrt {

void test_py_num_vectors();
void test_py_float_repr_cases();
void test_py_num_documented_deviations();
void test_shlex_vectors();
void test_shlex_fuzz_20000();

// where the committed vector files live (env GCRT_VECTORS overrides the compiled-in default)
const char* vector_dir();

}  // namespace gcrt
