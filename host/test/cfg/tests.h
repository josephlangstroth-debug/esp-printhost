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

void test_parser_vectors();
void test_parser_tab_hash_adds_blank_line_semicolon_does_not();
void test_parser_first_delimiter_wins();
void test_parser_header_is_greedy_and_trailing_text_ignored();
void test_parser_inline_comment_rules();
void test_parser_repeated_option_keeps_first_position();
void test_parser_continuation_needs_deeper_indent_than_the_opening_line();
void test_parser_default_section_is_not_a_section();
void test_parser_error_missing_header_text_and_midbuffer_state();
void test_parser_error_parsing_errors_collects_every_bad_line();
void test_parser_nonascii_name_is_host_issue_and_parsing_continues();
void test_limit_sections_over_max_is_overflow();
void test_limit_options_over_max_is_overflow();
void test_limit_line_over_max_is_host_issue();
void test_limit_arena_over_max_is_overflow();
void test_store_freeze_drops_orphans_and_keeps_order();

}  // namespace cfgt
