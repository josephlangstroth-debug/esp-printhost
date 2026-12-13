// SPDX-License-Identifier: GPL-3.0-only
// resonance_generator (R/resonance_generator.py:81-94; K/extras/resonance_tester.py:50-54, 85-86; F2c 3.16, 6.3, 7.2): a stub that replays the reads of the
// phantom section resonance_tester (the section need not exist and every read takes its default) and registers OSCILLATE and GENERATE_RESONANCES.
// The section resonance_generator itself has no read. Execution is a shell (plan 4).
#include "../misc/shell.h"
#include <ph/kc/labels_misc.h>
#include <ph/kc/printer.h>
#include <ph/kc/stubs.h>
#include <map>
#include <memory>
#include <string>

namespace ph::kc {
namespace {

class ResonanceGenerator : public Module {
public:
    static constexpr const char* kLabel = "ResonanceGenerator";
    const char* class_label() const override { return kLabel; }
};

StubRead tester_row(const char* option, double dflt) {
    StubRead r{};
    r.section = "resonance_tester";
    r.option = option;
    r.kind = ReadKind::GetFloat;
    r.dflt = PyVal::real(dflt);
    return r;
}

ModulePtr finish_resonance_generator(Printer& printer, Config&, const std::map<std::string, PyVal>&) {
    printer.gcode().register_command("OSCILLATE", lbl::ResonanceGeneratorCmdOSCILLATE, shell_handler("ResonanceGenerator.cmd_OSCILLATE", 4), false,
                                     "Oscillate AXIS at the given FREQ for TIME amount of seconds.");
    printer.gcode().register_command("GENERATE_RESONANCES", lbl::ResonanceGeneratorCmdGENERATERESONANCES,
                                     shell_handler("ResonanceGenerator.cmd_GENERATE_RESONANCES", 4), false,
                                     "Generate resonances for AXIS from FREQ_START to FREQ_END hz.");
    return std::make_shared<ResonanceGenerator>();
}

StubSpec resonance_generator_spec() {
    StubRead vibration_accel = tester_row("accel_per_hz", 75.0);                 // VibrationGenerator (R/resonance_generator.py:17)
    vibration_accel.above = PyNum::real(0.0);
    StubRead min_freq = tester_row("min_freq", 5.0);                             // resonance_tester.py:50
    min_freq.minval = PyNum::real(1.0);
    StubRead max_freq = tester_row("max_freq", 135.0);                           // :51; Klipper's lower bound is the value of min_freq, the row bound is static (contract Changes 18b)
    max_freq.minval = PyNum::real(5.0);
    max_freq.maxval = PyNum::real(300.0);
    StubRead test_accel = tester_row("accel_per_hz", 60.0);                      // :53, the second read of the same option
    test_accel.above = PyNum::real(0.0);
    StubRead hz_per_sec = tester_row("hz_per_sec", 1.0);                         // :54
    hz_per_sec.minval = PyNum::real(0.1);
    hz_per_sec.maxval = PyNum::real(2.0);
    StubRead sweeping_accel = tester_row("sweeping_accel", 400.0);               // :85
    sweeping_accel.above = PyNum::real(0.0);
    StubRead sweeping_period = tester_row("sweeping_period", 1.2);               // :86
    sweeping_period.minval = PyNum::real(0.0);
    return StubSpec{"resonance_generator", "stub", UnitStatus::Stub,
                    {vibration_accel, min_freq, max_freq, test_accel, hz_per_sec, sweeping_accel, sweeping_period}, &finish_resonance_generator};
}

}  // namespace

ModulePtr make_resonance_generator(Printer& printer, Config& config) {
    static const StubSpec spec = resonance_generator_spec();
    return replay_stub(spec, printer, config);
}

}  // namespace ph::kc
