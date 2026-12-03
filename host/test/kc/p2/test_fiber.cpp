// SPDX-License-Identifier: GPL-3.0-only
// P2.3: thread-baton Fiber (unit prefix fiber_).
#include "../kctest.h"
#include <ph/kc/clock.h>
#include <ph/kc/fiber.h>
#include <stdexcept>
#include <string>
#include <type_traits>
using namespace ph::kc;

// recursion with volatile 1 KiB frames; returns n
static long use_stack(long n) {
  volatile char buf[1024]; buf[0] = (char)n;
  long r = n > 1024 ? use_stack(n - 1024) + 1024 : n;
  return r + (long)(buf[0] - (char)n);
}

KC_TEST(fiber_ping_pong_values) {
  Fiber* root = Fiber::current();
  auto f = Fiber::create([&] { Fiber* p = Fiber::current()->parent(); double v = p->switch_to(1.0); p->switch_to(v * 2); });
  CHECK(f->parent() == root); CHECK(!f->started());
  KC_CHECK_BITS_EQ(f->switch_to(0.0), 1.0);  KC_CHECK_BITS_EQ(f->switch_to(21.0), 42.0);   // first switch starts Entry, its value is ignored
  CHECK(f->started() && !f->dead());  f->switch_to(0.0);  CHECK(f->dead());
}
KC_TEST(fiber_current_follows_the_baton) { Fiber* root = Fiber::current(); Fiber* seen = nullptr;
  auto f = Fiber::create([&] { seen = Fiber::current(); Fiber::current()->parent()->switch_to(0.0); });
  f->switch_to(0.0); CHECK(seen == f.get()); CHECK(Fiber::current() == root); f->kill(); CHECK(f->dead()); }
KC_TEST(fiber_escaping_exception_is_rethrown_in_the_parent) { auto f = Fiber::create([] { throw std::runtime_error("boom"); });
  try { f->switch_to(0.0); CHECK(false); } catch (const std::runtime_error& e) { KC_CHECK_EQ(std::string(e.what()), std::string("boom")); }  CHECK(f->dead()); }
KC_TEST(fiber_non_std_exception_escapes_intact) {   // the thread entry catches `...` and stores a std::exception_ptr, not only std::exception
  auto f = Fiber::create([] { throw 42; });
  try { f->switch_to(0.0); CHECK(false); } catch (int v) { CHECK(v == 42); }  CHECK(f->dead()); }
KC_TEST(fiber_kill_unwinds_raii_and_is_not_a_std_exception) { static_assert(!std::is_base_of<std::exception, FiberKilled>::value, "");
  bool dtor = false, swallowed = false, after = false; struct G { bool& f; ~G() { f = true; } };
  auto f = Fiber::create([&] { G g{dtor}; try { Fiber::current()->parent()->switch_to(0.0); } catch (const std::exception&) { swallowed = true; } after = true; });
  f->switch_to(0.0); CHECK(!dtor); f->kill(); CHECK(dtor && f->dead() && !swallowed && !after); }
KC_TEST(fiber_kill_from_a_fiber_that_is_not_the_parent) { Fiber* root = Fiber::current(); bool done = false;   // the baton returns to the killer
  auto victim = Fiber::create([&] { Fiber::current()->parent()->switch_to(0.0); });  victim->switch_to(0.0);
  auto killer = Fiber::create([&] { victim->kill(); done = victim->dead(); root->switch_to(0.0); });  killer->switch_to(0.0); CHECK(done && victim->dead()); killer->kill(); }
KC_TEST(fiber_kill_is_a_noop_before_start_and_after_death) { auto a = Fiber::create([] {}); a->kill(); CHECK(!a->started() && !a->dead());
  auto b = Fiber::create([] {}); b->switch_to(0.0); CHECK(b->dead()); b->kill(); CHECK(b->dead()); }
KC_TEST(fiber_switch_to_a_dead_fiber_throws) { auto f = Fiber::create([] {}); f->switch_to(0.0); try { f->switch_to(0.0); CHECK(false); } catch (const std::logic_error&) {} }
KC_TEST(fiber_exception_state_is_per_fiber) {   // F4 5.4 (the case that corrupts ucontext fibers): A is inside a catch handler when main throws and catches
  std::string seen; auto a = Fiber::create([&] { try { throw std::runtime_error("A"); } catch (const std::exception& e) { Fiber::current()->parent()->switch_to(0.0); seen = e.what(); } });
  a->switch_to(0.0); try { throw std::runtime_error("main"); } catch (const std::exception&) { a->switch_to(0.0); }  KC_CHECK_EQ(seen, std::string("A")); CHECK(a->dead()); }
KC_TEST(fiber_stack_bytes_is_honoured) { Fiber::Options o; o.stack_bytes = 2u << 20; long r = 0;   // musl's default thread stack is 128 KiB
  auto f = Fiber::create([&] { r = use_stack(300 * 1024); }, o); f->switch_to(0.0); KC_CHECK_EQ(r, (long)(300 * 1024)); }
KC_TEST(fiber_twenty_thousand_switch_pairs) { Fiber* root = Fiber::current(); long n = 0; auto f = Fiber::create([&] { for (;;) { n++; root->switch_to(0.0); } });
  RealClock c; double t0 = c.monotonic(); for (int i = 0; i < 20000; i++) f->switch_to(0.0); double us = (c.monotonic() - t0) * 1e6 / 20000;
  KC_CHECK_EQ(n, 20000L); printf("bench fiber_switch_pair_us=%.2f\n", us); f->kill(); }
KC_TEST(fiber_kill_returns_to_the_killer_when_the_entry_swallows_the_kill) { Fiber* root = Fiber::current(); bool swallowed = false, done = false;   // the killer is not the parent
  auto victim = Fiber::create([&] { try { Fiber::current()->parent()->switch_to(0.0); } catch (...) { swallowed = true; } });  victim->switch_to(0.0);
  auto killer = Fiber::create([&] { victim->kill(); done = victim->dead(); root->switch_to(0.0); });  killer->switch_to(0.0);
  CHECK(swallowed && done && victim->dead()); killer->kill(); CHECK(killer->dead()); }
KC_TEST(fiber_kill_surfaces_an_exception_thrown_while_unwinding_in_the_killer) { Fiber* root = Fiber::current(); std::string seen; bool done = false;
  auto victim = Fiber::create([&] { try { Fiber::current()->parent()->switch_to(0.0); } catch (const FiberKilled&) { throw std::runtime_error("while unwinding"); } });  victim->switch_to(0.0);
  auto killer = Fiber::create([&] { try { victim->kill(); } catch (const std::runtime_error& e) { seen = e.what(); } done = victim->dead(); root->switch_to(0.0); });  killer->switch_to(0.0);
  KC_CHECK_EQ(seen, std::string("while unwinding")); CHECK(done && victim->dead()); killer->kill(); CHECK(killer->dead()); }
KC_TEST(fiber_a_victim_that_swallows_the_kill_and_runs_on_still_ends_into_its_killer) { Fiber* root = Fiber::current(); int stage = 0, killed_returned = 0;
  auto victim = Fiber::create([&] { try { Fiber::current()->parent()->switch_to(0.0); } catch (...) { stage = 1; }
    Fiber::current()->parent()->switch_to(0.0); stage = 2; });  victim->switch_to(0.0);
  auto killer = Fiber::create([&] { victim->kill(); killed_returned = 1; root->switch_to(0.0); });
  killer->switch_to(0.0); CHECK(stage == 1 && killed_returned == 0);   // the victim swallowed the kill and switched to the root while the killer still sits in kill()
  victim->switch_to(0.0); CHECK(stage == 2 && victim->dead() && killed_returned == 1);   // its end hands the baton to the killer, which finishes kill() and goes back to the root
  killer->kill(); CHECK(killer->dead()); }
