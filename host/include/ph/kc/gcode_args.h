// SPDX-License-Identifier: GPL-3.0-only
// The two getters ph_gcode_rt lacks (contract 4.7, F2 0.9): kc helpers, because ph_gcode_rt is not edited (D1). Both are inline, implemented by T0.7 and frozen
// at HO-0; their tests (p4run_args_*) are the run track's.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include "ph/gcode_rt/command.h"
namespace ph::kc {
// gcmd.get_float(name, None, minval=, maxval=, above=, below=) (gcode.py:54-85): nullopt when the parameter is absent, else the library's get_float (its texts)
inline std::optional<double> get_float_opt(const ph::gc::GCodeCommand& gcmd, const std::string& name, std::optional<double> minval = {}, std::optional<double> maxval = {},
                                           std::optional<double> above = {}, std::optional<double> below = {}) {
    if (gcmd.params().find(name) == nullptr) return std::nullopt;
    return gcmd.get_float(name, minval, maxval, above, below);
}
// gcmd.get_float(name, dflt, minval=<int>) where Python passes an INT bound: the text of a violation prints the bound as an int ("... must have minimum of 1", K/extras/firmware_retraction.py:38, 42),
// the library would print "1.0". Reads with get_float_or(name, dflt) (no bound), then checks value < minval and throws
// ph::gc::CommandError("Error on '<commandline>': <name> must have minimum of <minval as an int>"). Every other getter keeps the library's text.
// As in gcode.py's _get_wrapper, an absent parameter returns dflt unconverted and unchecked.
inline double get_float_int_minval(const ph::gc::GCodeCommand& gcmd, const std::string& name, double dflt, int64_t minval) {
    if (gcmd.params().find(name) == nullptr) return dflt;
    const double value = gcmd.get_float_or(name, dflt);
    if (value < static_cast<double>(minval))
        throw ph::gc::CommandError("Error on '" + gcmd.commandline() + "': " + name + " must have minimum of " + std::to_string(minval));
    return value;
}
}  // namespace ph::kc
