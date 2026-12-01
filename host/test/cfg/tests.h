// SPDX-License-Identifier: GPL-3.0-only
// cfg_tests: a table of {name, fn}; each test file declares its functions here and main.cpp lists them.
#pragma once
#include "../check.h"

namespace cfgt {

void test_pyrules_whitespace_set_is_29();
void test_pyrules_strip_vectors();
void test_pyrules_indent_counts_code_points_not_bytes();
void test_pyrules_utf8_valid_vectors();
void test_pyrules_repr_vectors();
void test_pyrules_ascii_lower_leaves_high_bytes();
void test_limits_defaults_match_design_13();

}  // namespace cfgt
