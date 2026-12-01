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
