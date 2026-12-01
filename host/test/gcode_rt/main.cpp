// SPDX-License-Identifier: GPL-3.0-only
// ./gcode_rt_tests [name-substring]  runs every test, or those whose name contains the argument.
#include "tests.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

int g_fail = 0, g_pass = 0;

namespace gcrt {

const char* vector_dir() {
    const char* e = std::getenv("GCRT_VECTORS");
    return e && *e ? e : GCRT_VECTOR_DIR;
}

}  // namespace gcrt

namespace {
struct TestEntry {
    const char* name;
    void (*fn)();
};
const TestEntry kTests[] = {
    {"py_num_vectors", gcrt::test_py_num_vectors},
    {"py_float_repr_cases", gcrt::test_py_float_repr_cases},
    {"py_num_documented_deviations", gcrt::test_py_num_documented_deviations},
    {"shlex_vectors", gcrt::test_shlex_vectors},
    {"shlex_fuzz_20000", gcrt::test_shlex_fuzz_20000},
    {"parse_line_vectors", gcrt::test_parse_line_vectors},
    {"parse_line_fuzz_6000", gcrt::test_parse_line_fuzz_6000},
    {"get_vectors", gcrt::test_get_vectors},
    {"params_duplicate_key_keeps_first_position", gcrt::test_params_duplicate_key_keeps_first_position},
    {"rawparams_keeps_case_and_comment", gcrt::test_rawparams_keeps_case_and_comment},
    {"parse_first_token_truncation", gcrt::test_parse_first_token_truncation},
    {"parse_m117_space_redispatch", gcrt::test_parse_m117_space_redispatch},
    {"parse_nonascii_documented_deviation", gcrt::test_parse_nonascii_documented_deviation},
    {"ack_and_respond", gcrt::test_ack_and_respond},
    {"registry_is_traditional_vectors", gcrt::test_registry_is_traditional_vectors},
    {"registry_cases_match_python", gcrt::test_registry_cases_match_python},
    {"registry_take_put_keeps_help_and_flags", gcrt::test_registry_take_put_keeps_help_and_flags},
    {"step_constructors", gcrt::test_step_constructors},
    {"effects_replay_golden_matrix", gcrt::test_effects_replay_golden_matrix},
    {"effects_ops_by_hand", gcrt::test_effects_ops_by_hand},
    {"normalize_message_rule", gcrt::test_normalize_message_rule},
    {"strict_equal_and_diff", gcrt::test_strict_equal_and_diff},
    {"compare_streams_reports_first_difference", gcrt::test_compare_streams_reports_first_difference},
    {"runner_scenarios_match_oracle", gcrt::test_runner_scenarios_match_oracle},
    {"runner_scenarios_match_oracle_chaos_60_seeds", gcrt::test_runner_scenarios_match_oracle_chaos_60_seeds},
    {"runner_mutex_fifo_order", gcrt::test_runner_mutex_fifo_order},
    {"runner_tick_budget_one_line", gcrt::test_runner_tick_budget_one_line},
    {"cmd_default_m117_space_redispatch", gcrt::test_cmd_default_m117_space_redispatch},
    {"runner_effects_table_one_step_per_command", gcrt::test_runner_effects_table_one_step_per_command},
    {"runtime_respond_error_multiline", gcrt::test_runtime_respond_error_multiline},
    {"runtime_shutdown_order_and_idempotence", gcrt::test_runtime_shutdown_order_and_idempotence},
    {"runner_scenarios_match_oracle_all", gcrt::test_runner_scenarios_match_oracle_all},
    {"runner_nested_error_echo_per_level", gcrt::test_runner_nested_error_echo_per_level},
    {"runner_console_continues_after_error", gcrt::test_runner_console_continues_after_error},
    {"runner_catch_frame_stops_error", gcrt::test_runner_catch_frame_stops_error},
    {"runner_internal_error_shuts_down", gcrt::test_runner_internal_error_shuts_down},
    {"runner_depth_limit_32", gcrt::test_runner_depth_limit_32},
    {"runner_abort_all_leaves_no_state", gcrt::test_runner_abort_all_leaves_no_state},
    {"runner_wait_failed_unwinds", gcrt::test_runner_wait_failed_unwinds},
    {"cmd_default_blank_line_when_not_ready_raises", gcrt::test_cmd_default_blank_line_when_not_ready_raises},
    {"builtins_scenarios_match_oracle", gcrt::test_builtins_scenarios_match_oracle},
    {"builtins_echo_bare_word_is_malformed", gcrt::test_builtins_echo_bare_word_is_malformed},
    {"builtins_m112_then_everything_errors", gcrt::test_builtins_m112_then_everything_errors},
    {"printer_lookup_basics", gcrt::test_printer_lookup_basics},
    {"printer_missing_is_undefined", gcrt::test_printer_missing_is_undefined},
    {"printer_cache_and_eventtime", gcrt::test_printer_cache_and_eventtime},
    {"printer_builder_throw_fails_render", gcrt::test_printer_builder_throw_fails_render},
    {"printer_iteration_unsupported_and_attribute_quirk_documented", gcrt::test_printer_iteration_unsupported_and_attribute_quirk_documented},
    {"json_bridge_roundtrip", gcrt::test_json_bridge_roundtrip},
    {"py_literal_accept_reject_vectors", gcrt::test_py_literal_accept_reject_vectors},
    {"py_literal_documented_deviations", gcrt::test_py_literal_documented_deviations},
    {"py_literal_fuzz_20000", gcrt::test_py_literal_fuzz_20000},
    {"py_literal_tuple_survives", gcrt::test_py_literal_tuple_survives},
    {"py_value_repr_of_cycles_is_pythons", gcrt::test_py_value_repr_of_cycles_is_pythons},
    {"py_value_repr_without_cycle_is_the_engines", gcrt::test_py_value_repr_without_cycle_is_the_engines},
    {"py_value_deepcopy_keeps_the_cycle", gcrt::test_py_value_deepcopy_keeps_the_cycle},
    {"py_value_deepcopy_too_deep_throws", gcrt::test_py_value_deepcopy_too_deep_throws},
    {"py_value_break_cycles_leaves_a_tree_alone", gcrt::test_py_value_break_cycles_leaves_a_tree_alone},
    {"macro_scenarios_match_oracle", gcrt::test_macro_scenarios_match_oracle},
    {"config_errors_match_oracle", gcrt::test_config_errors_match_oracle},
    {"macro_in_script_cleared_after_unwind", gcrt::test_macro_in_script_cleared_after_unwind},
    {"emergency_stop_mid_render_aborts_chain", gcrt::test_emergency_stop_mid_render_aborts_chain},
    {"own_variable_mutation_survives_failed_render", gcrt::test_own_variable_mutation_survives_failed_render},
    {"macro_view_snapshot_at_first_access", gcrt::test_macro_view_snapshot_at_first_access},
    {"macro_view_mutation_is_not_stored", gcrt::test_macro_view_mutation_is_not_stored},
    {"rename_chain_two_macros_same_alias", gcrt::test_rename_chain_two_macros_same_alias},
    {"rename_missing_base_is_config_error", gcrt::test_rename_missing_base_is_config_error},
    {"set_gcode_variable_macro_is_case_sensitive", gcrt::test_set_gcode_variable_macro_is_case_sensitive},
    {"macro_variables_defaults_and_repr", gcrt::test_macro_variables_defaults_and_repr},
    {"macro_limits_are_errors", gcrt::test_macro_limits_are_errors},
    {"macro_bad_respond_info_argument", gcrt::test_macro_bad_respond_info_argument},
    {"timer_scenarios_match_oracle", gcrt::test_timer_scenarios_match_oracle},
    {"timer_render_has_no_params_or_variables", gcrt::test_timer_render_has_no_params_or_variables},
    {"timer_update_inside_uses_duration_after_run", gcrt::test_timer_update_inside_uses_duration_after_run},
    {"timer_never_interrupts_running_job", gcrt::test_timer_never_interrupts_running_job},
    {"timer_update_outside_rearms_and_disarm_stops", gcrt::test_timer_update_outside_rearms_and_disarm_stops},
    {"timer_update_errors", gcrt::test_timer_update_errors},
    {"timer_list_ordering_and_states", gcrt::test_timer_list_ordering_and_states},
};
}  // namespace

int main(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int ran = 0;
    for (const auto& t : kTests) {
        if (filter && !std::strstr(t.name, filter)) continue;
        int before = g_fail;
        t.fn();
        printf("%s %s\n", g_fail == before ? "ok  " : "FAIL", t.name);
        ran++;
    }
    if (filter && ran == 0) {
        printf("no test matches '%s'\n", filter);
        return 1;
    }
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
