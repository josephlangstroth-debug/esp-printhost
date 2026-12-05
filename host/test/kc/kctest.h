// SPDX-License-Identifier: GPL-3.0-only
// Test registry for the stage 2 "kc" tests (contract section 2.3). One executable per track; main() lives in library kc_testmain.
//   ./kc_pN_tests [name-substring]      run the tests whose name contains the substring (all when none given)
//   ./kc_pN_tests --list                print the test names
// Per test: "ok   <name>", "FAIL <name>" or "SKIP <name>: <why>". Last line "<n> passed, <n> failed, <n> skipped".
// Exit: 0 all ran and passed; 1 any failure; 2 "no test matches '<filter>'"; 77 no failure and at least one skip (every gate counts 77 as failure).
#pragma once
#include "../check.h"                 // CHECK, NEAR, g_fail, g_pass (the counters are defined in main.cpp)
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

// The KCT_*_DIR definitions exist on the test executable (kc_test_exe), not on the library kc_testmain, which compiles main.cpp without
// them; so the four directory functions below are inline here and main.cpp (which calls none of them) gets the empty defaults.
#ifndef KCT_VECTOR_DIR
#define KCT_VECTOR_DIR ""
#endif
#ifndef KCT_GOLDEN_DIR
#define KCT_GOLDEN_DIR ""
#endif
#ifndef KCT_REF_DIR
#define KCT_REF_DIR ""
#endif
#ifndef KCT_TAPE_DIR
#define KCT_TAPE_DIR ""
#endif

namespace kct {
using TestFn = void (*)();
struct Reg { Reg(const char* name, TestFn fn, const char* file); };   // appends to a function-local static vector (main.cpp)
void skip(const char* why);           // records a skip for the running test (use KC_SKIP, which also returns)
[[noreturn]] void skip_now(const char* why);   // records the skip and unwinds the running test (for helpers that cannot return for it)

// environment variable of the same name overrides the compile-time directory
inline std::string dir_or_env(const char* env, const char* compiled) {
    const char* e = std::getenv(env);
    return (e && *e) ? std::string(e) : std::string(compiled);
}
inline std::string vector_dir() { return dir_or_env("KCT_VECTOR_DIR", KCT_VECTOR_DIR); }
inline std::string golden_dir() { return dir_or_env("KCT_GOLDEN_DIR", KCT_GOLDEN_DIR); }
inline std::string ref_dir()    { return dir_or_env("KCT_REF_DIR", KCT_REF_DIR); }
inline std::string tape_dir()   { return dir_or_env("KCT_TAPE_DIR", KCT_TAPE_DIR); }

// show: text for a failure message; every integral type is accepted (decimal text), double prints as hex float (%a)
template <class T, class = std::enable_if_t<std::is_integral<T>::value>>
inline std::string show(T v) {
    return std::is_signed<T>::value ? std::to_string(static_cast<long long>(v)) : std::to_string(static_cast<unsigned long long>(v));
}
inline std::string show(double v) { char b[64]; std::snprintf(b, sizeof b, "%a", v); return b; }
inline std::string show(const std::string& s) { return "\"" + s + "\""; }
inline std::string show(const char* s) { return s ? "\"" + std::string(s) + "\"" : std::string("(null)"); }
inline std::string show(const void* p) { char b[32]; std::snprintf(b, sizeof b, "%p", p); return b; }
inline std::string show(const std::vector<std::string>& v) {
    std::string r = "[";
    for (size_t i = 0; i < v.size(); i++) { if (i) r += ", "; r += show(v[i]); }
    return r + "]";
}

// eq: a == b without -Wsign-compare trouble. Two integral operands (not bool) of different signedness compare by mathematical value
// (a negative value never equals an unsigned one); every other pair uses plain operator==.
template <class A, class B>
inline bool eq(const A& a, const B& b) {
    if constexpr (std::is_integral<A>::value && std::is_integral<B>::value && !std::is_same<A, bool>::value && !std::is_same<B, bool>::value
                  && std::is_signed<A>::value != std::is_signed<B>::value) {
        if constexpr (std::is_signed<A>::value) return a >= 0 && static_cast<std::make_unsigned_t<A>>(a) == b;
        else return b >= 0 && a == static_cast<std::make_unsigned_t<B>>(b);
    } else {
        return a == b;
    }
}

inline uint64_t bits_of(double d) { uint64_t u; std::memcpy(&u, &d, sizeof u); return u; }
inline std::string show_bits(double d) { char b[64]; std::snprintf(b, sizeof b, "%a (bits 0x%016llx)", d, (unsigned long long)bits_of(d)); return b; }
}  // namespace kct

#define KC_TEST(name)  static void kct_##name(); static ::kct::Reg kct_reg_##name(#name, kct_##name, __FILE__); static void kct_##name()
#define KC_SKIP(why)   do { ::kct::skip(why); return; } while (0)   // only inside KC_TEST bodies (return type void)

// each side keeps its own deduced type (mixed pairs such as std::string and const char*, or long long and int, compile; integer pairs of
// different signedness, such as v.size() and 0 or an int and a size_t, compare by value through kct::eq, so -Wsign-compare stays quiet)
#define KC_CHECK_EQ(a, b) do { \
    auto&& kct_a_ = (a); auto&& kct_b_ = (b); \
    if (::kct::eq(kct_a_, kct_b_)) g_pass++; \
    else { g_fail++; printf("FAIL %s:%d  KC_CHECK_EQ(%s, %s): %s != %s\n", __FILE__, __LINE__, #a, #b, \
                            ::kct::show(kct_a_).c_str(), ::kct::show(kct_b_).c_str()); } } while (0)

// each side is converted separately to double; compared by bit pattern (so 0.0 != -0.0 and NaN payloads count)
#define KC_CHECK_BITS_EQ(a, b) do { \
    double kct_a_ = static_cast<double>(a); double kct_b_ = static_cast<double>(b); \
    if (::kct::bits_of(kct_a_) == ::kct::bits_of(kct_b_)) g_pass++; \
    else { g_fail++; printf("FAIL %s:%d  KC_CHECK_BITS_EQ(%s, %s): %s != %s\n", __FILE__, __LINE__, #a, #b, \
                            ::kct::show_bits(kct_a_).c_str(), ::kct::show_bits(kct_b_).c_str()); } } while (0)
