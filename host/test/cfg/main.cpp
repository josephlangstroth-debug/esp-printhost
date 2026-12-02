// SPDX-License-Identifier: GPL-3.0-only
// ./cfg_tests [name-substring]  runs every test, or those whose name contains the argument.
#include "tests.h"

#include <cstdio>
#include <cstring>

int g_fail = 0, g_pass = 0;

namespace {
struct TestEntry {
    const char* name;
    void (*fn)();
};
const TestEntry kTests[] = {
    {"pyrules_whitespace_set_is_29", cfgt::test_pyrules_whitespace_set_is_29},
    {"pyrules_strip_vectors", cfgt::test_pyrules_strip_vectors},
    {"pyrules_indent_counts_code_points_not_bytes", cfgt::test_pyrules_indent_counts_code_points_not_bytes},
    {"pyrules_utf8_valid_vectors", cfgt::test_pyrules_utf8_valid_vectors},
    {"pyrules_repr_vectors", cfgt::test_pyrules_repr_vectors},
    {"pyrules_ascii_lower_leaves_high_bytes", cfgt::test_pyrules_ascii_lower_leaves_high_bytes},
    {"limits_defaults_match_design_13", cfgt::test_limits_defaults_match_design_13},
    {"path_vectors", cfgt::test_path_vectors},
    {"vfs_dotdot_leaves_only_existing_directories", cfgt::test_vfs_dotdot_leaves_only_existing_directories},
    {"vfs_longest_prefix_wins_and_mount_points_are_dirs", cfgt::test_vfs_longest_prefix_wins_and_mount_points_are_dirs},
    {"vfs_list_merges_child_mount_points", cfgt::test_vfs_list_merges_child_mount_points},
    {"vfs_read_too_big_is_never_partial", cfgt::test_vfs_read_too_big_is_never_partial},
    {"vfs_read_directory_is_kFsIsDir", cfgt::test_vfs_read_directory_is_kFsIsDir},
    {"memback_sink_operations", cfgt::test_memback_sink_operations},
    {"dir_backend_matches_mem_backend", cfgt::test_dir_backend_matches_mem_backend},
    {"fnmatch_vectors", cfgt::test_fnmatch_vectors},
    {"fnmatch_question_mark_matches_one_code_point", cfgt::test_fnmatch_question_mark_matches_one_code_point},
    {"glob_vectors", cfgt::test_glob_vectors},
    {"glob_hidden_rule_depends_on_pattern_dot", cfgt::test_glob_hidden_rule_depends_on_pattern_dot},
    {"glob_sorted_by_codepoint_dash_before_dot", cfgt::test_glob_sorted_by_codepoint_dash_before_dot},
    {"glob_trailing_slash_matches_directories_only", cfgt::test_glob_trailing_slash_matches_directories_only},
    {"glob_nonmagic_basename_after_magic_dir_uses_lexists", cfgt::test_glob_nonmagic_basename_after_magic_dir_uses_lexists},
    {"parser_vectors", cfgt::test_parser_vectors},
    {"parser_tab_hash_adds_blank_line_semicolon_does_not", cfgt::test_parser_tab_hash_adds_blank_line_semicolon_does_not},
    {"parser_first_delimiter_wins", cfgt::test_parser_first_delimiter_wins},
    {"parser_header_is_greedy_and_trailing_text_ignored", cfgt::test_parser_header_is_greedy_and_trailing_text_ignored},
    {"parser_inline_comment_rules", cfgt::test_parser_inline_comment_rules},
    {"parser_repeated_option_keeps_first_position", cfgt::test_parser_repeated_option_keeps_first_position},
    {"parser_continuation_needs_deeper_indent_than_the_opening_line", cfgt::test_parser_continuation_needs_deeper_indent_than_the_opening_line},
    {"parser_default_section_is_not_a_section", cfgt::test_parser_default_section_is_not_a_section},
    {"parser_error_missing_header_text_and_midbuffer_state", cfgt::test_parser_error_missing_header_text_and_midbuffer_state},
    {"parser_error_parsing_errors_collects_every_bad_line", cfgt::test_parser_error_parsing_errors_collects_every_bad_line},
    {"parser_nonascii_name_is_host_issue_and_parsing_continues", cfgt::test_parser_nonascii_name_is_host_issue_and_parsing_continues},
    {"limit_sections_over_max_is_overflow", cfgt::test_limit_sections_over_max_is_overflow},
    {"limit_options_over_max_is_overflow", cfgt::test_limit_options_over_max_is_overflow},
    {"limit_line_over_max_is_host_issue", cfgt::test_limit_line_over_max_is_host_issue},
    {"limit_arena_over_max_is_overflow", cfgt::test_limit_arena_over_max_is_overflow},
    {"store_freeze_drops_orphans_and_keeps_order", cfgt::test_store_freeze_drops_orphans_and_keeps_order},
    {"include_vectors", cfgt::test_include_vectors},
    {"include_option_after_include_is_no_section_header", cfgt::test_include_option_after_include_is_no_section_header},
    {"include_diamond_reads_twice_later_wins", cfgt::test_include_diamond_reads_twice_later_wins},
    {"include_glob_order_dash_before_dot", cfgt::test_include_glob_order_dash_before_dot},
    {"include_recursive_text_names_raw_filename", cfgt::test_include_recursive_text_names_raw_filename},
    {"include_missing_nonmagic_is_error_but_empty_magic_is_fine", cfgt::test_include_missing_nonmagic_is_error_but_empty_magic_is_fine},
    {"include_directory_is_unable_to_open", cfgt::test_include_directory_is_unable_to_open},
    {"include_indented_header_is_continuation_text", cfgt::test_include_indented_header_is_continuation_text},
    {"include_header_with_dotdot_goes_through_physical_resolution", cfgt::test_include_header_with_dotdot_goes_through_physical_resolution},
    {"read_universal_newlines_cr_cr_lf_is_two_newlines", cfgt::test_read_universal_newlines_cr_cr_lf_is_two_newlines},
    {"read_invalid_utf8_is_unable_to_open", cfgt::test_read_invalid_utf8_is_unable_to_open},
    {"collect_all_continues_after_missing_include", cfgt::test_collect_all_continues_after_missing_include},
    {"limit_file_over_max_is_ph_limit_file", cfgt::test_limit_file_over_max_is_ph_limit_file},
    {"limit_files_read_over_max", cfgt::test_limit_files_read_over_max},
    {"limit_include_depth_17_chain_is_ph_limit_depth", cfgt::test_limit_include_depth_17_chain_is_ph_limit_depth},
    {"limit_glob_matches_over_max", cfgt::test_limit_glob_matches_over_max},
    {"diag_klipper_first_is_first_klipper_class_error", cfgt::test_diag_klipper_first_is_first_klipper_class_error},
    {"autosave_vectors", cfgt::test_autosave_vectors},
    {"autosave_find_return_values", cfgt::test_autosave_find_return_values},
    {"autosave_header_on_first_line_is_regular_text", cfgt::test_autosave_header_on_first_line_is_regular_text},
    {"autosave_no_header_but_marker_line_is_corrupt", cfgt::test_autosave_no_header_but_marker_line_is_corrupt},
    {"autosave_block_loses_to_regular_value_silently", cfgt::test_autosave_block_loses_to_regular_value_silently},
    {"autosave_parse_error_names_top_file", cfgt::test_autosave_parse_error_names_top_file},
    {"autosave_junk_after_block_is_a_regular_parse_error", cfgt::test_autosave_junk_after_block_is_a_regular_parse_error},
    {"strip_duplicates_tokenizer_cases", cfgt::test_strip_duplicates_tokenizer_cases},
    {"strip_duplicates_empty_section_name_tests_defaults", cfgt::test_strip_duplicates_empty_section_name_tests_defaults},
    {"autosave_default_section_in_block_leaves_autosave_sections_empty", cfgt::test_autosave_default_section_in_block_leaves_autosave_sections_empty},
    {"autosave_default_plus_section_in_block", cfgt::test_autosave_default_plus_section_in_block},
    {"getter_vectors", cfgt::test_getter_vectors},
    {"getter_default_object_kept_int_zero", cfgt::test_getter_default_object_kept_int_zero},
    {"getter_default_none_is_returned_but_not_recorded", cfgt::test_getter_default_none_is_returned_but_not_recorded},
    {"getter_records_before_bounds", cfgt::test_getter_records_before_bounds},
    {"getter_nan_passes_bounds", cfgt::test_getter_nan_passes_bounds},
    {"getter_bound_text_int_vs_float", cfgt::test_getter_bound_text_int_vs_float},
    {"getter_list_count_error_records_nothing", cfgt::test_getter_list_count_error_records_nothing},
    {"getlists_two_separators_split_comma_first", cfgt::test_getlists_two_separators_split_comma_first},
    {"getchoice_int_keys_use_getint", cfgt::test_getchoice_int_keys_use_getint},
    {"getchoice_none_key_default_none", cfgt::test_getchoice_none_key_default_none},
    {"has_option_missing_section_is_must_be_specified", cfgt::test_has_option_missing_section_is_must_be_specified},
    {"prefix_options_include_defaults", cfgt::test_prefix_options_include_defaults},
    {"tracker_reassign_keeps_first_position", cfgt::test_tracker_reassign_keeps_first_position},
    {"check_unused_errors_and_exemptions", cfgt::test_check_unused_errors_and_exemptions},
    {"check_unused_object_names_are_not_lowercased", cfgt::test_check_unused_object_names_are_not_lowercased},
    {"check_unused_builds_settings_only_without_error", cfgt::test_check_unused_builds_settings_only_without_error},
    {"deprecate_changed_message_replaces_in_place", cfgt::test_deprecate_changed_message_replaces_in_place},
    {"py_num_cmp_exact_int_vs_float", cfgt::test_py_num_cmp_exact_int_vs_float},
    {"pyval_repr_str_eq_and_same_as", cfgt::test_pyval_repr_str_eq_and_same_as},
    {"pins_vectors", cfgt::test_pins_vectors},
    {"board_pins_vectors", cfgt::test_board_pins_vectors},
    {"pins_alias_null_is_ordinary", cfgt::test_pins_alias_null_is_ordinary},
    {"pins_alias_chain_back_propagation", cfgt::test_pins_alias_chain_back_propagation},
    {"pins_invalid_description_modifier_order", cfgt::test_pins_invalid_description_modifier_order},
    {"pins_share_key_as_written", cfgt::test_pins_share_key_as_written},
    {"board_pins_blank_and_comment_lines_in_aliases", cfgt::test_board_pins_blank_and_comment_lines_in_aliases},
    {"board_pins_reserve_with_angle_brackets", cfgt::test_board_pins_reserve_with_angle_brackets},
    {"mcu_getter_order_and_registration", cfgt::test_mcu_getter_order_and_registration},
    {"mcu_duplicate_chip_name", cfgt::test_mcu_duplicate_chip_name},
    {"mcu_absent_chip_kinds", cfgt::test_mcu_absent_chip_kinds},
    {"module_runner_collects_pin_and_config_errors", cfgt::test_module_runner_collects_pin_and_config_errors},
    {"policy_table_is_sorted_unique_and_has_37_baseline_rows", cfgt::test_policy_table_is_sorted_unique_and_has_37_baseline_rows},
    {"policy_unlisted_kind_is_block_print", cfgt::test_policy_unlisted_kind_is_block_print},
    {"policy_one_diag_per_kind_with_section_count", cfgt::test_policy_one_diag_per_kind_with_section_count},
    {"policy_idle_timeout_is_block_all", cfgt::test_policy_idle_timeout_is_block_all},
    {"policy_skew_correction_depends_on_profile_section", cfgt::test_policy_skew_correction_depends_on_profile_section},
    {"policy_option_row_blocks_shutdown_speed", cfgt::test_policy_option_row_blocks_shutdown_speed},
    {"policy_override_waives_block_but_is_reported", cfgt::test_policy_override_waives_block_but_is_reported},
    {"policy_report_counts_unreviewed_rows", cfgt::test_policy_report_counts_unreviewed_rows},
    {"crc32_matches_zlib_vectors", cfgt::test_crc32_matches_zlib_vectors},
    {"pack_writer_bytes_equal_python_builder", cfgt::test_pack_writer_bytes_equal_python_builder},
    {"pack_header_fields_and_crc", cfgt::test_pack_header_fields_and_crc},
    {"pack_open_rejects_each_corruption", cfgt::test_pack_open_rejects_each_corruption},
    {"pack_pick_slot_prefers_higher_seq_and_survives_torn_header", cfgt::test_pack_pick_slot_prefers_higher_seq_and_survives_torn_header},
    {"pack_file_crc_mismatch_is_kFsIo", cfgt::test_pack_file_crc_mismatch_is_kFsIo},
    {"pack_read_too_big_and_is_dir_and_not_found", cfgt::test_pack_read_too_big_and_is_dir_and_not_found},
    {"pack_list_and_stat_match_mem_backend", cfgt::test_pack_list_and_stat_match_mem_backend},
    {"pack_path_equals_directory_path_for_reader_vectors", cfgt::test_pack_path_equals_directory_path_for_reader_vectors},
    {"specs_vectors", cfgt::test_specs_vectors},
    {"specs_gcode_option_required", cfgt::test_specs_gcode_option_required},
    {"specs_description_default_recorded", cfgt::test_specs_description_default_recorded},
    {"specs_variable_options_order_raw_text", cfgt::test_specs_variable_options_order_raw_text},
    {"specs_delayed_getfloat_minval", cfgt::test_specs_delayed_getfloat_minval},
    {"specs_illegal_whitespace_name", cfgt::test_specs_illegal_whitespace_name},
    {"specs_bare_factory_sections_skipped", cfgt::test_specs_bare_factory_sections_skipped},
    {"specs_delayed_name_allows_extra_words", cfgt::test_specs_delayed_name_allows_extra_words},
    {"section_whitespace_only_name_is_index_error", cfgt::test_section_whitespace_only_name_is_index_error},
    {"snapshot_settings_order_is_first_access", cfgt::test_snapshot_settings_order_is_first_access},
    {"save_vectors", cfgt::test_save_vectors},
    {"save_noop_when_no_autosave_sections", cfgt::test_save_noop_when_no_autosave_sections},
    {"save_strip_duplicates_in_top_file_only", cfgt::test_save_strip_duplicates_in_top_file_only},
    {"save_conflict_with_included_value_text", cfgt::test_save_conflict_with_included_value_text},
    {"save_corrupt_existing_autosave_text", cfgt::test_save_corrupt_existing_autosave_text},
    {"save_unable_to_read_main_text", cfgt::test_save_unable_to_read_main_text},
    {"save_unable_to_parse_after_merge_text", cfgt::test_save_unable_to_parse_after_merge_text},
    {"save_backup_and_temp_names_for_cfg_and_other_names", cfgt::test_save_backup_and_temp_names_for_cfg_and_other_names},
    {"save_blank_lines_become_bare_marker", cfgt::test_save_blank_lines_become_bare_marker},
    {"save_multiline_value_uses_tab_continuation", cfgt::test_save_multiline_value_uses_tab_continuation},
    {"save_seq_clock_names_by_scanning_backups", cfgt::test_save_seq_clock_names_by_scanning_backups},
    {"save_apply_final_state_equals_klipper", cfgt::test_save_apply_final_state_equals_klipper},
    {"save_apply_power_cut_old_or_new", cfgt::test_save_apply_power_cut_old_or_new},
    {"autosave_set_default_section_refused", cfgt::test_autosave_set_default_section_refused},
    {"autosave_set_lowercases_option_and_keeps_section", cfgt::test_autosave_set_lowercases_option_and_keeps_section},
    {"autosave_pending_status_shapes", cfgt::test_autosave_pending_status_shapes},
    {"store_write_config_string_default_first_and_tab_continuation", cfgt::test_store_write_config_string_default_first_and_tab_continuation},
};
}  // namespace

int main(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int ran = 0;
    for (const auto& t : kTests) {
        if (filter && !std::strstr(t.name, filter)) continue;
        int before = g_fail;
        t.fn();
        ++ran;
        std::printf("%s %s\n", g_fail == before ? "ok  " : "FAIL", t.name);
    }
    if (ran == 0) {
        std::printf("no test matches '%s'\n", filter ? filter : "");
        return 2;
    }
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
