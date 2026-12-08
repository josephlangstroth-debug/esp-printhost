// SPDX-License-Identifier: GPL-3.0-only
// Shared helpers of the P2 reactor tests: the Rig (virtual clock, logging poller, reactor), a bit-exact double printer, the string-vector alias.
#pragma once
#include "../kctest.h"
#include <ph/kc/clock.h>
#include <ph/kc/poller.h>
#include <ph/kc/reactor.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

using V = std::vector<std::string>;

// the 16 hex digits of the IEEE bit pattern of d
inline std::string hex(double d) {
  uint64_t u; std::memcpy(&u, &d, sizeof u); char b[17]; std::snprintf(b, sizeof b, "%016llx", (unsigned long long)u); return b;
}

// a VirtualPoller that records the timeout of every wait() call, then delegates
struct LogPoller : ph::kc::VirtualPoller {
  std::vector<int> polls;
  using ph::kc::VirtualPoller::VirtualPoller;
  void wait(int timeout_ms, std::vector<ph::kc::PollEvent>& out) override { polls.push_back(timeout_ms); ph::kc::VirtualPoller::wait(timeout_ms, out); }
};

struct Rig {
  ph::kc::VirtualClock clock;
  std::vector<std::string> log;
  LogPoller poller;
  ph::kc::Reactor r;
  explicit Rig(double t0 = 0.0) : clock(t0), poller(clock, nullptr, -1), r(clock, poller) {}
  // a timer that ends the run at time t
  ph::kc::TimerPtr stop_at(double t) { return r.register_timer([this](double) { r.end(); return ph::kc::kNever; }, t); }
  // "<name> p=<number of poll calls so far>"
  std::string ev(const char* name) const { return std::string(name) + " p=" + std::to_string(poller.polls.size()); }
};
