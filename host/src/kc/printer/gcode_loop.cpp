// SPDX-License-Identifier: GPL-3.0-only
// The kc-owned dispatch loop of GCodeDispatch (contract 4.4, D1, D9, D20, D21; run): K/gcode.py:191-234, 331-340. NotPortedError stubs of T0.7; run writes
// the loop here. See gcode_object.h.
#include <ph/kc/gcode_object.h>
#include <ph/kc/errors.h>
#include <string>
#include <vector>

namespace ph::kc {

// K/gcode.py:191-225
void GCodeDispatch::process_commands(const std::vector<std::string>&, bool) { throw NotPortedError("GCodeDispatch._process_commands", 3); }

// K/gcode.py:226-227
void GCodeDispatch::run_script_from_command(const std::string&) { throw NotPortedError("GCodeDispatch.run_script_from_command", 3); }

// K/gcode.py:228-230
void GCodeDispatch::run_script(const std::string&) { throw NotPortedError("GCodeDispatch.run_script", 3); }

// K/gcode.py:331-340
void GCodeDispatch::request_restart(const std::string&) { throw NotPortedError("GCodeDispatch.request_restart", 3); }

}  // namespace ph::kc
