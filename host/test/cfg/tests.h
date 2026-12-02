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
void test_vfs_dot_after_a_file_is_not_a_path();
void test_dir_backend_special_files_trailing_slash_root_and_io_errors();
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

void test_include_vectors();
void test_include_option_after_include_is_no_section_header();
void test_include_diamond_reads_twice_later_wins();
void test_include_glob_order_dash_before_dot();
void test_include_nul_in_path_is_host_refused();
void test_include_recursive_text_names_raw_filename();
void test_include_missing_nonmagic_is_error_but_empty_magic_is_fine();
void test_include_directory_is_unable_to_open();
void test_include_indented_header_is_continuation_text();
void test_include_header_with_dotdot_goes_through_physical_resolution();
void test_read_universal_newlines_cr_cr_lf_is_two_newlines();
void test_read_invalid_utf8_is_unable_to_open();
void test_collect_all_continues_after_missing_include();
void test_limit_file_over_max_is_ph_limit_file();
void test_limit_files_read_over_max();
void test_limit_include_depth_17_chain_is_ph_limit_depth();
void test_limit_glob_matches_over_max();
void test_diag_klipper_first_is_first_klipper_class_error();

void test_autosave_vectors();
void test_autosave_find_return_values();
void test_autosave_header_on_first_line_is_regular_text();
void test_autosave_no_header_but_marker_line_is_corrupt();
void test_autosave_block_loses_to_regular_value_silently();
void test_autosave_parse_error_names_top_file();
void test_autosave_junk_after_block_is_a_regular_parse_error();
void test_strip_duplicates_tokenizer_cases();
void test_strip_duplicates_empty_section_name_tests_defaults();
void test_autosave_default_section_in_block_leaves_autosave_sections_empty();
void test_autosave_default_plus_section_in_block();

void test_getter_vectors();
void test_getter_default_object_kept_int_zero();
void test_getter_default_none_is_returned_but_not_recorded();
void test_getter_records_before_bounds();
void test_getter_nan_passes_bounds();
void test_getter_bound_text_int_vs_float();
void test_getter_list_count_error_records_nothing();
void test_getlists_two_separators_split_comma_first();
void test_getchoice_int_keys_use_getint();
void test_getchoice_none_key_default_none();
void test_has_option_missing_section_is_must_be_specified();
void test_prefix_options_include_defaults();
void test_tracker_reassign_keeps_first_position();
void test_check_unused_errors_and_exemptions();
void test_check_unused_object_names_are_not_lowercased();
void test_check_unused_builds_settings_only_without_error();
void test_deprecate_changed_message_replaces_in_place();
void test_py_num_cmp_exact_int_vs_float();
void test_pyval_repr_str_eq_and_same_as();
void test_pyval_same_as_none_bool_and_tuple_branches();
void test_pyval_py_eq_str_and_tuple_branches();
void test_wrapper_where_finds_section_default_and_absent_options();
void test_getfloat_above_and_below_error_texts();

void test_pins_vectors();
void test_board_pins_vectors();
void test_pins_alias_null_is_ordinary();
void test_pins_alias_chain_back_propagation();
void test_pins_invalid_description_modifier_order();
void test_pins_share_key_as_written();
void test_board_pins_blank_and_comment_lines_in_aliases();
void test_board_pins_reserve_with_angle_brackets();
void test_mcu_getter_order_and_registration();
void test_mcu_duplicate_chip_name();
void test_mcu_absent_chip_kinds();
void test_module_runner_collects_pin_and_config_errors();

void test_policy_table_is_sorted_unique_and_has_37_baseline_rows();
void test_policy_unlisted_kind_is_block_print();
void test_policy_one_diag_per_kind_with_section_count();
void test_policy_idle_timeout_is_block_all();
void test_policy_skew_correction_depends_on_profile_section();
void test_policy_option_row_blocks_shutdown_speed();
void test_policy_override_waives_block_but_is_reported();
void test_policy_report_counts_unreviewed_rows();

void test_crc32_matches_zlib_vectors();
void test_pack_writer_bytes_equal_python_builder();
void test_pack_header_fields_and_crc();
void test_pack_open_rejects_each_corruption();
void test_pack_pick_slot_prefers_higher_seq_and_survives_torn_header();
void test_pack_file_crc_mismatch_is_kFsIo();
void test_pack_read_too_big_and_is_dir_and_not_found();
void test_pack_list_and_stat_match_mem_backend();
void test_pack_path_equals_directory_path_for_reader_vectors();

void test_specs_vectors();
void test_specs_gcode_option_required();
void test_specs_description_default_recorded();
void test_specs_variable_options_order_raw_text();
void test_specs_delayed_getfloat_minval();
void test_specs_illegal_whitespace_name();
void test_specs_bare_factory_sections_skipped();
void test_specs_delayed_name_allows_extra_words();
void test_section_whitespace_only_name_is_index_error();
void test_snapshot_settings_order_is_first_access();

void test_save_vectors();
void test_save_noop_when_no_autosave_sections();
void test_save_strip_duplicates_in_top_file_only();
void test_save_conflict_with_included_value_text();
void test_save_corrupt_existing_autosave_text();
void test_save_unable_to_read_main_text();
void test_save_unable_to_parse_after_merge_text();
void test_save_backup_and_temp_names_for_cfg_and_other_names();
void test_save_blank_lines_become_bare_marker();
void test_save_multiline_value_uses_tab_continuation();
void test_save_seq_clock_names_by_scanning_backups();
void test_save_apply_final_state_equals_klipper();
void test_save_apply_power_cut_old_or_new();
void test_autosave_set_default_section_refused();
void test_autosave_set_lowercases_option_and_keeps_section();
void test_autosave_pending_status_shapes();
void test_store_write_config_string_default_first_and_tab_continuation();
void test_autosave_failed_set_changes_nothing();
void test_autosave_replace_same_option_100k_times_keeps_arena_bounded();
void test_save_plan_refuses_merged_text_over_file_limit();
void test_store_get_raw_empty_section_is_no_section();
void test_wrapper_empty_section_get_is_no_section();
void test_snapshot_refused_for_failed_load();

void test_interp_vectors();
void test_vars_vectors();
void test_vars_percent_in_repr_is_set_value_error();
void test_vars_percent_percent_changes_on_reload();
void test_vars_missing_interpolation_reference_fails_reload();
void test_vars_uppercase_name_collides_with_old_lowercase();
void test_vars_names_lowercased_by_set();
void test_vars_read_duplicate_key_is_failure();
void test_vars_read_duplicate_section_is_failure();
void test_vars_read_missing_section_is_empty_ok();
void test_vars_read_inline_semicolon_stays_in_value();
void test_vars_sorted_by_name_byte_order();
void test_vars_write_format();
void test_vars_literal_rejected_covers_value_and_syntax_errors();
void test_vars_nonascii_name_is_host_refused();
void test_parser_strict_profile_duplicates();


void test_canon_json_matches_python();
void test_fuzz_apply_ops_by_hand();
void test_fuzz_slice_reader();
void test_fuzz_slice_getter();
void test_fuzz_slice_glob();
void test_fuzz_slice_pins();
void test_fuzz_slice_save();

}  // namespace cfgt
