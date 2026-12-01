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
