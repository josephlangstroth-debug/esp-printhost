// SPDX-License-Identifier: GPL-3.0-only
// Test helpers of the wrt track (contract 3.4, Changes 126): shared by the test_wrt_*.cpp files. Header-only, no test names; inline functions in an
// anonymous namespace, every name prefixed wr_ (all plan 3 tests link into the one kc_p4_tests, contract 3.7).
#pragma once
#include <string>
#include <ph/kc/chan_m.h>

namespace {
inline std::string wr_S(const char* s) { return s; }
inline std::string wr_row(int n, const char* t, const std::string& rest) { return "{\"n\":" + std::to_string(n) + ",\"t\":\"" + t + "\"," + rest + "}"; }   // a tape row: n, t, then the fields
inline double wr_hx(const char* s) { double d = 0.0; ph::kc::parse_hexfloat(s, d); return d; }
}  // namespace
