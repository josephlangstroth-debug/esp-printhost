// SPDX-License-Identifier: GPL-3.0-only
// P2.7: the trace interpreter (unit prefix trace_): event counts of the 20 hand-written traces, exact lines, the fiber cap, malformed input.
#include "p2util.h"
#include "../reactor/trace_runner.h"
#include <fstream>
#include <iterator>
using namespace ph::kc;
using ph::kc::trace::run_trace_text;

static std::string trace_dir() {
  const char* e = std::getenv("KCT_TRACE_DIR");
  if (e && *e) return e;
  std::string v = kct::vector_dir(); const std::string tail = "vectors";
  if (v.size() >= tail.size() && v.compare(v.size() - tail.size(), tail.size(), tail) == 0) v.replace(v.size() - tail.size(), tail.size(), "reactor/traces");
  return v;
}
static std::string run_file(const char* name) {
  std::string p = trace_dir() + "/" + name + ".trace"; std::ifstream in(p, std::ios::binary);
  if (!in) { std::printf("cannot read %s\n", p.c_str()); g_fail++; return ""; }
  return run_trace_text(std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()));
}
static V split_lines(const std::string& s) { V r; size_t i = 0; while (i < s.size()) { size_t n = s.find('\n', i); if (n == std::string::npos) n = s.size(); r.push_back(s.substr(i, n - i)); i = n + 1; } return r; }
static V texts(const std::string& out) { V r; for (auto& l : split_lines(out)) { size_t k = l.find("| "); r.push_back(k == std::string::npos ? l : l.substr(k + 2)); } return r; }
static bool subseq(const V& hay, const V& want) { size_t j = 0; for (size_t i = 0; i < hay.size() && j < want.size(); i++) if (hay[i] == want[j]) j++; return j == want.size(); }

KC_TEST(trace_event_counts_of_the_20_traces) {          // F4 4.4 table
  static const std::pair<const char*, size_t> N[] = {{"t01_order_equal_wake", 42}, {"t02_register_during_pass", 25}, {"t03_update_timer_now", 25}, {"t04_unregister_in_pass", 20},
   {"t05_pause_from_timer_handoff", 63}, {"t06_second_pause_keeps_slot", 32}, {"t07_nested_pause_free_list", 61}, {"t08_mutex_three_waiters", 64}, {"t09_completion_timeouts", 48},
   {"t10_poll_rounding", 32}, {"t11_async", 61}, {"t12_end_from_nested_fiber", 19}, {"t13_exception_and_rerun", 28}, {"t14_sys_pause_before_run", 14}, {"t15_yield_interleave", 53},
   {"t16_mutex_with_pause_and_callback", 48}, {"t17_pause_now_yield", 28}, {"t18_locked_mutex_timer_unlock", 34}, {"t19_fd_read_callback_pauses", 86}, {"t20_fd_unregister_during_read", 30}};
  for (auto& n : N) KC_CHECK_EQ(texts(run_file(n.first)).size(), n.second); }
KC_TEST(trace_t01_state_and_order_lines) { V L = split_lines(run_file("t01_order_equal_wake"));   // a named vector: KC_CHECK_EQ keeps a reference to its operands, so no operator[] of a temporary
  KC_CHECK_EQ(L[11], std::string("0012 3f847ae147ae147b 0.010000000 | STATE C ntimers=5 next=3f9eb851eb851eb8 nfree=0 nall=1"));
  KC_CHECK_EQ(L[17], std::string("0018 3f8a9fbe76c8b43a 0.013000000 | ORDER D A@3f9eb851eb851eb8 B@4341c37937e08000 C@3f9fbe76c8b43958 D@4341c37937e08000 STOP@3fa999999999999a")); }
KC_TEST(trace_t05_pause_returns_the_pass_eventtime_not_the_wake_time) { CHECK(subseq(texts(run_file("t05_pause_from_timer_handoff")), {"PAUSE P until=3f8eb851eb851eb8", "PAUSERET P ret=3f8eb851eb851eb9", "STATE P ntimers=5 next=3f916872b020c49c nfree=0 nall=2"})); }
KC_TEST(trace_t07_free_list_counts) { CHECK(subseq(texts(run_file("t07_nested_pause_free_list")), {"STATE C ntimers=9 next=3f9999999999999a nfree=0 nall=4", "STATE B ntimers=8 next=3f9eb851eb851eb8 nfree=1 nall=4",
   "STATE A ntimers=7 next=3fb47ae147ae147b nfree=2 nall=4", "STATE D ntimers=6 next=4341c37937e08000 nfree=3 nall=4"})); }
KC_TEST(trace_t13_raise_recovery_and_final_counts) { CHECK(subseq(texts(run_file("t13_exception_and_rerun")), {"RUNRAISED boom", "RECOVERY ev=3f847ae147ae147b", "RUNRETURN", "FINAL ntimers=4 nfree=0 nall=2", "FINALIZED nall=0"})); }
KC_TEST(trace_runaway_pausing_timer_is_capped_and_the_cap_is_a_parameter) { std::string t = "clock 0.0\nmaxpoll 500\ntimer A @0.001 BA\nbody BA\nupd A now\npause +0.010\nreturn never\nend_body\n";
  auto a = texts(run_trace_text(t)); auto b = texts(run_trace_text(t, 4)); CHECK(subseq(a, {"CAPPED A", "RUNRETURN"})); CHECK(subseq(b, {"CAPPED A", "RUNRETURN"})); CHECK(a.size() > b.size()); KC_CHECK_EQ(a.back(), std::string("FINALIZED nall=0")); }
KC_TEST(trace_malformed_input_is_rejected) { for (const char* t : {"bogus line\n", "timer A @0.1 NOBODY\n", "clock 0.0\nbody B\nfrobnicate\nend_body\ntimer A @0.1 B\n"}) { try { run_trace_text(t); CHECK(false); } catch (const trace::TraceMalformed&) {} } }
