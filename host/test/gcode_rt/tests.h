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
void test_parse_line_vectors();
void test_parse_line_fuzz_6000();
void test_get_vectors();
void test_params_duplicate_key_keeps_first_position();
void test_rawparams_keeps_case_and_comment();
void test_parse_first_token_truncation();
void test_parse_m117_space_redispatch();
void test_parse_nonascii_documented_deviation();
void test_ack_and_respond();
void test_registry_is_traditional_vectors();
void test_registry_cases_match_python();
void test_registry_take_put_keeps_help_and_flags();
void test_step_constructors();
void test_effects_replay_golden_matrix();
void test_effects_ops_by_hand();
void test_normalize_message_rule();
void test_strict_equal_and_diff();
void test_compare_streams_reports_first_difference();
void test_runner_scenarios_match_oracle();
void test_runner_scenarios_match_oracle_chaos_60_seeds();
void test_runner_mutex_fifo_order();
void test_runner_tick_budget_one_line();
void test_cmd_default_m117_space_redispatch();
void test_runner_effects_table_one_step_per_command();
void test_runtime_respond_error_multiline();
void test_runtime_shutdown_order_and_idempotence();
void test_runner_scenarios_match_oracle_all();
void test_runner_nested_error_echo_per_level();
void test_runner_console_continues_after_error();
void test_runner_catch_frame_stops_error();
void test_runner_internal_error_shuts_down();
void test_runner_depth_limit_32();
void test_runner_abort_all_leaves_no_state();
void test_runner_wait_failed_unwinds();
void test_cmd_default_blank_line_when_not_ready_raises();
void test_builtins_scenarios_match_oracle();
void test_builtins_echo_bare_word_is_malformed();
void test_builtins_m112_then_everything_errors();
void test_printer_lookup_basics();
void test_printer_missing_is_undefined();
void test_printer_cache_and_eventtime();
void test_printer_builder_throw_fails_render();
void test_printer_iteration_unsupported_and_attribute_quirk_documented();
void test_json_bridge_roundtrip();
void test_py_literal_accept_reject_vectors();
void test_py_literal_documented_deviations();
void test_py_literal_fuzz_20000();
void test_py_literal_tuple_survives();
void test_py_value_repr_of_cycles_is_pythons();
void test_py_value_repr_without_cycle_is_the_engines();
void test_py_value_deepcopy_keeps_the_cycle();
void test_py_value_deepcopy_too_deep_throws();
void test_py_value_break_cycles_leaves_a_tree_alone();
void test_macro_scenarios_match_oracle();
void test_config_errors_match_oracle();
void test_macro_in_script_cleared_after_unwind();
void test_emergency_stop_mid_render_aborts_chain();
void test_own_variable_mutation_survives_failed_render();
void test_macro_view_snapshot_at_first_access();
void test_macro_view_mutation_is_not_stored();
void test_rename_chain_two_macros_same_alias();
void test_rename_missing_base_is_config_error();
void test_set_gcode_variable_macro_is_case_sensitive();
void test_macro_variables_defaults_and_repr();
void test_macro_limits_are_errors();
void test_macro_bad_respond_info_argument();
void test_timer_scenarios_match_oracle();
void test_timer_render_has_no_params_or_variables();
void test_timer_update_inside_uses_duration_after_run();
void test_timer_never_interrupts_running_job();
void test_timer_update_outside_rearms_and_disarm_stops();
void test_timer_update_errors();
void test_timer_list_ordering_and_states();

// where the committed vector files live (env GCRT_VECTORS overrides the compiled-in default)
const char* vector_dir();

}  // namespace gcrt
