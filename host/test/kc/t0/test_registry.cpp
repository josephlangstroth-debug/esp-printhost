// SPDX-License-Identifier: GPL-3.0-only
// T0: proves the kc test registry (kctest.h, main.cpp) and the include directory of kctest_json.h.
#include "../kctest.h"
#include "../kctest_json.h"
#include <cstdlib>
#include <fstream>

KC_TEST(t0_check_eq_ints_and_strings) { KC_CHECK_EQ(2 + 2, 4); KC_CHECK_EQ(0u, 0u); KC_CHECK_EQ(0x47e4ce4b896cdd1dull, 0x47e4ce4b896cdd1dull); KC_CHECK_EQ(std::string("a"), std::string("a")); KC_CHECK_EQ(std::string("a"), "a"); KC_CHECK_EQ((long long)1, 1); KC_CHECK_BITS_EQ(0.5, 0.5); KC_CHECK_BITS_EQ(1.0, 1.0f); }
KC_TEST(t0_dirs_end_with_kc_subdirs) { std::string v = kct::vector_dir(); CHECK(v.size() > 16 && v.substr(v.size() - 16) == "/test/kc/vectors"); }
KC_TEST(t0_dir_env_override) { setenv("KCT_REF_DIR", "/x/ref", 1); KC_CHECK_EQ(kct::ref_dir(), std::string("/x/ref")); unsetenv("KCT_REF_DIR"); }
KC_TEST(t0_read_jsonl_skips_comments_and_blanks) {
    { std::ofstream f("/tmp/kct_t0.jsonl"); f << "# c\n\n{\"a\":1}\n"; }
    KC_CHECK_EQ(kct::read_jsonl("/tmp/kct_t0.jsonl").size(), (size_t)1);
}
// t0_demo_skip and t0_demo_fail assert nothing in a plain run (both count in "6 passed"); run_registry_checks.sh asserts their effect under KCT_T0_DEMO.
KC_TEST(t0_demo_skip) { if (getenv("KCT_T0_DEMO") && std::string(getenv("KCT_T0_DEMO")) == "skip") KC_SKIP("demo"); }
KC_TEST(t0_demo_fail) { if (getenv("KCT_T0_DEMO") && std::string(getenv("KCT_T0_DEMO")) == "fail") KC_CHECK_BITS_EQ(0.0, -0.0); }
