// SPDX-License-Identifier: GPL-3.0-only
// GCodeIo, the run phase (contract 4.4, D20; run): K/gcode.py:391-455. NotPortedError stubs of T0.7; run writes the feed reader here (the constructor stays in
// gcode_object.cpp until run moves it). See gcode_object.h.
#include <ph/kc/gcode_object.h>
#include <ph/kc/errors.h>
#include <cstddef>

namespace ph::kc {

// K/gcode.py:410-455
void GCodeIo::process_data(double) { throw NotPortedError("GCodeIO._process_data", 3); }

// GCodeIO.is_processing_data (the attribute)
bool GCodeIo::is_processing_data() const { throw NotPortedError("GCodeIO.is_processing_data", 3); }

// len(GCodeIO.pending_commands)
size_t GCodeIo::pending_count() const { throw NotPortedError("GCodeIO.pending_count", 3); }

}  // namespace ph::kc
