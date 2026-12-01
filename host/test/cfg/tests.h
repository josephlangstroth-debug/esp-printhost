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
void test_path_vectors();
void test_vfs_dotdot_leaves_only_existing_directories();
void test_vfs_longest_prefix_wins_and_mount_points_are_dirs();
void test_vfs_list_merges_child_mount_points();
void test_vfs_read_too_big_is_never_partial();
void test_vfs_read_directory_is_kFsIsDir();
void test_memback_sink_operations();
void test_dir_backend_matches_mem_backend();
void test_fnmatch_vectors();
void test_fnmatch_question_mark_matches_one_code_point();
void test_glob_vectors();
void test_glob_hidden_rule_depends_on_pattern_dot();
void test_glob_sorted_by_codepoint_dash_before_dot();
void test_glob_trailing_slash_matches_directories_only();
void test_glob_nonmagic_basename_after_magic_dir_uses_lexists();

}  // namespace cfgt
