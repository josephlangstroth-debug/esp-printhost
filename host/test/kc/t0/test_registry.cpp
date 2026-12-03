// SPDX-License-Identifier: GPL-3.0-only
// T0: proves the kc test registry (kctest.h, main.cpp) and the include directory of kctest_json.h.
#include "../kctest.h"
#include "../kctest_json.h"
#include <cstdlib>
#include <fstream>

KC_TEST(t0_check_eq_ints_and_strings) { KC_CHECK_EQ(2 + 2, 4); KC_CHECK_EQ(0u, 0u); KC_CHECK_EQ(0x47e4ce4b896cdd1dull, 0x47e4ce4b896cdd1dull); KC_CHECK_EQ(std::string("a"), std::string("a")); KC_CHECK_EQ(std::string("a"), "a"); KC_CHECK_EQ((long long)1, 1); KC_CHECK_BITS_EQ(0.5, 0.5); KC_CHECK_BITS_EQ(1.0, 1.0f);
    // mixed signedness compiles under -Wall -Wextra -Werror (-Wsign-compare) and compares by value; kct::eq pins the negative cases a passing KC_CHECK_EQ cannot show
    std::vector<int> v; int i = 3; size_t n = 3; unsigned u = 7; long long ll = 7; short sh = -2; unsigned char uc = 200; int8_t s8 = -1; uint64_t big = ~0ull;
    KC_CHECK_EQ(v.size(), 0); KC_CHECK_EQ(0, v.size()); KC_CHECK_EQ(v.size(), 0u); KC_CHECK_EQ(i, n); KC_CHECK_EQ(n, i); KC_CHECK_EQ(u, ll); KC_CHECK_EQ(ll, u);
    KC_CHECK_EQ(uc, 200); KC_CHECK_EQ(sh, -2); KC_CHECK_EQ(true, 1); KC_CHECK_EQ(big, (uint64_t)~0ull);
    CHECK(!kct::eq(-1, ~0u)); CHECK(!kct::eq(~0u, -1)); CHECK(!kct::eq(s8, big)); CHECK(!kct::eq(big, s8)); CHECK(!kct::eq(-1LL, ~0ull)); CHECK(!kct::eq(sh, uc));
    CHECK(kct::eq(0, 0u)); CHECK(kct::eq(0u, 0)); CHECK(kct::eq((long long)5, (unsigned char)5)); CHECK(kct::eq((unsigned char)5, (long long)5)); CHECK(!kct::eq(i, n + 1));
}
KC_TEST(t0_dirs_end_with_kc_subdirs) { std::string v = kct::vector_dir(); CHECK(v.size() > 16 && v.substr(v.size() - 16) == "/test/kc/vectors"); }
KC_TEST(t0_dir_env_override) { setenv("KCT_REF_DIR", "/x/ref", 1); KC_CHECK_EQ(kct::ref_dir(), std::string("/x/ref")); unsetenv("KCT_REF_DIR"); }
KC_TEST(t0_read_jsonl_skips_comments_and_blanks) {
    { std::ofstream f("/tmp/kct_t0.jsonl"); f << "# c\n\n{\"a\":1}\n"; }
    KC_CHECK_EQ(kct::read_jsonl("/tmp/kct_t0.jsonl").size(), (size_t)1);
}
// t0_demo_skip and t0_demo_fail assert nothing in a plain run (both count in "6 passed"); run_registry_checks.sh asserts their effect under KCT_T0_DEMO.
KC_TEST(t0_demo_skip) { if (getenv("KCT_T0_DEMO") && std::string(getenv("KCT_T0_DEMO")) == "skip") KC_SKIP("demo"); }
KC_TEST(t0_demo_fail) { if (getenv("KCT_T0_DEMO") && std::string(getenv("KCT_T0_DEMO")) == "fail") KC_CHECK_BITS_EQ(0.0, -0.0); }
