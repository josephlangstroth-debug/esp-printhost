// SPDX-License-Identifier: GPL-3.0-only
// The C++ trace interpreter of gate G3: runs a trace script (format of contract section 4.6) through ph::kc::Reactor on a virtual clock and
// returns the event lines that host/tools/kc_g3/g3_trace.py prints for the same script through Klipper's reactor.py. A port of that file.
#pragma once
#include <cstddef>
#include <stdexcept>
#include <string>

namespace ph::kc::trace {

// A line the grammar does not allow, a name that is not defined, a body that does not exist, a bad number or time token.
struct TraceMalformed : std::runtime_error { using std::runtime_error::runtime_error; };

// Output lines are "%04d %016x %.9f | TEXT", each ended by '\n'. fiber_cap is the interpreter's cap (a body op pause, lock or wait ends the
// run with CAPPED when that many fibers exist); the reactor's own cap is max(64, fiber_cap + 1), so the interpreter's CAPPED comes first.
std::string run_trace_text(const std::string& trace, size_t fiber_cap = 16);

}  // namespace ph::kc::trace
