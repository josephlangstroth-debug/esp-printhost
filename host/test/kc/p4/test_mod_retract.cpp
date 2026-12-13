// SPDX-License-Identifier: GPL-3.0-only
// Mod MD.10 (contract 4.2, 4.4, 4.7, 3.8; K/extras/firmware_retraction.py:26-71; F2 0.8, 0.9, 11, 16; F6 3): FirmwareRetraction::get_status (REF/m05's
// four Floats), SET_RETRACTION (the Python read order, each field assigned as it is read; the INT bound of the speeds through get_float_int_minval),
// GET_RETRACTION, and G10 and G11, whose script runs through GCodeDispatch::run_script_from_command (HO-A) into recorders that stand for gcode_move's
// SAVE_GCODE_STATE, G91, G1 and RESTORE_GCODE_STATE. Every test builds the fixture of kMdMcu + kMdRetraction (bare1's values: 0.8, 35, 0.1, 25).
// Unit prefix p4mod_retract_.
#include "../kctest.h"
#include "mod_testenv.h"
#include "../../../src/kc/motion/firmware_retraction_impl.h"
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/step.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/pynum.h>
#include <ph/kc/status.h>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

using namespace ph::kc;

namespace {

// The G10 tests' stand-ins for the four commands of the script (none is registered by this fixture, and a command cannot be registered twice): each appends
// gcmd.commandline() to `ran` and returns done, except that G1 throws the toolhead's range error while `fail_g1` is true. The READY table is switched on.
void md_retract_recorders(MdFixture& f, std::vector<std::string>& ran, const bool& fail_g1) {
  f.printer->gcode().registry().set_ready(true);
  for (const char* name : {"SAVE_GCODE_STATE", "G91", "G1", "RESTORE_GCODE_STATE"}) {
    const std::string cmd(name);
    f.printer->gcode().register_command(cmd, "MdRecorder", [&ran, &fail_g1, cmd](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
      if (cmd == "G1" && fail_g1) throw ph::kc::CommandError("Move out of range: 500.000 0.000 0.000 [0.000]");
      ran.push_back(gcmd.commandline());
      return ph::gc::Step::done();
    });
  }
}

// Python's `%d` of a NaN or an infinity raises ValueError or OverflowError, a plain exception: the dispatch loop's bare except takes it ('Internal error on
// command:"<cmd>"', gcode_loop.cpp), never its command-error path. pynum::PyError is neither kc's nor the library's CommandError.
static_assert(!std::is_base_of_v<ph::kc::KcError, pynum::PyError> && !std::is_base_of_v<ph::gc::CommandError, pynum::PyError>,
              "pynum::PyError must not be a command error");

// md_run of `line` (it lets every exception but the two CommandError classes through): "ValueError: <what>" or "OverflowError: <what>" of a pynum::PyError
// the handler threw, "command error: <text>" of a command error, "" when the handler returned
std::string md_raised(MdFixture& f, const std::string& line) {
  try {
    const MdReply r = md_run(f, line);
    return r.error.empty() ? std::string() : "command error: " + r.error;
  } catch (const pynum::PyError& e) {
    const char* kind = e.kind() == pynum::PyError::Kind::Value ? "ValueError: " : e.kind() == pynum::PyError::Kind::Overflow ? "OverflowError: " : "PyError: ";
    return kind + std::string(e.what());
  }
}

}  // namespace

KC_TEST(p4mod_retract_get_status) {   // :26-32, REF/m05 S#0: 0.8, 35.0, 0.1, 25.0 in this order, all Float
  MdFixture f(kMdMcu + kMdRetraction); auto fr = md_load<FirmwareRetraction>(f, "firmware_retraction");
  StatusVal s = fr->get_status(0.); KC_CHECK_EQ(s.entries().size(), (size_t)4);
  const char* keys[] = {"retract_length", "retract_speed", "unretract_extra_length", "unretract_speed"}; const double vals[] = {0.8, 35.0, 0.1, 25.0};
  for (size_t i = 0; i < 4; i++) { KC_CHECK_EQ(s.entries()[i].first, std::string(keys[i])); CHECK(s.entries()[i].second.kind() == StatusVal::Kind::Float); KC_CHECK_BITS_EQ(s.entries()[i].second.as_real(), vals[i]); }
}

KC_TEST(p4mod_retract_set_retraction_values) {   // REF/m17 S#3: 1.0, 40.0, 0.0, 30.0 after the m17 line; unretract_length recomputed
  MdFixture f(kMdMcu + kMdRetraction); auto fr = md_load<FirmwareRetraction>(f, "firmware_retraction");
  KC_CHECK_EQ(md_run(f, "SET_RETRACTION RETRACT_LENGTH=1.0 RETRACT_SPEED=40 UNRETRACT_EXTRA_LENGTH=0.0 UNRETRACT_SPEED=30").error, std::string());
  KC_CHECK_BITS_EQ(fr->retract_length(), 1.0); KC_CHECK_BITS_EQ(fr->retract_speed(), 40.0); KC_CHECK_BITS_EQ(fr->unretract_extra_length(), 0.0); KC_CHECK_BITS_EQ(fr->unretract_speed(), 30.0); KC_CHECK_BITS_EQ(fr->unretract_length(), 1.0 + 0.0);
}

KC_TEST(p4mod_retract_set_retraction_bounds) {   // F2 0.9: the INT bound prints as 1, the real bound as 0.0; earlier reads stay assigned (:35-42)
  MdFixture f(kMdMcu + kMdRetraction); auto fr = md_load<FirmwareRetraction>(f, "firmware_retraction");
  KC_CHECK_EQ(md_run(f, "SET_RETRACTION RETRACT_SPEED=0").error, std::string("Error on 'SET_RETRACTION RETRACT_SPEED=0': RETRACT_SPEED must have minimum of 1"));
  KC_CHECK_EQ(md_run(f, "SET_RETRACTION UNRETRACT_SPEED=0.5").error, std::string("Error on 'SET_RETRACTION UNRETRACT_SPEED=0.5': UNRETRACT_SPEED must have minimum of 1"));
  KC_CHECK_EQ(md_run(f, "SET_RETRACTION RETRACT_LENGTH=-1").error, std::string("Error on 'SET_RETRACTION RETRACT_LENGTH=-1': RETRACT_LENGTH must have minimum of 0.0"));
  KC_CHECK_EQ(md_run(f, "SET_RETRACTION RETRACT_LENGTH=2.0 RETRACT_SPEED=0").error, std::string("Error on 'SET_RETRACTION RETRACT_LENGTH=2.0 RETRACT_SPEED=0': RETRACT_SPEED must have minimum of 1"));
  KC_CHECK_BITS_EQ(fr->retract_length(), 2.0); KC_CHECK_BITS_EQ(fr->retract_speed(), 35.0); KC_CHECK_BITS_EQ(fr->unretract_length(), 0.8 + 0.1);
}

KC_TEST(p4mod_retract_get_retraction_text) {   // :47-51
  MdFixture f(kMdMcu + kMdRetraction); auto fr = md_load<FirmwareRetraction>(f, "firmware_retraction");
  KC_CHECK_EQ(md_run(f, "GET_RETRACTION").out, (std::vector<std::string>{"// RETRACT_LENGTH=0.80000 RETRACT_SPEED=35.00000 UNRETRACT_EXTRA_LENGTH=0.10000 UNRETRACT_SPEED=25.00000"}));
}

KC_TEST(p4mod_retract_g10_script_text) {   // F2 11: 35 * 60 = 2100.0 prints 2100; the E value is %.5f of retract_length
  MdFixture f(kMdMcu + kMdRetraction); auto fr = md_load<FirmwareRetraction>(f, "firmware_retraction");
  std::vector<std::string> ran; bool fail_g1 = false; md_retract_recorders(f, ran, fail_g1);
  md_run(f, "G10"); KC_CHECK_EQ(ran, (std::vector<std::string>{"SAVE_GCODE_STATE NAME=_retract_state", "G91", "G1 E-0.80000 F2100", "RESTORE_GCODE_STATE NAME=_retract_state"})); CHECK(fr->is_retracted());
}

KC_TEST(p4mod_retract_g10_g11_toggle) {   // :54, 64: G11 first and G10 twice do nothing; G11 uses unretract_length 0.8 + 0.1 and speed 25 * 60
  MdFixture f(kMdMcu + kMdRetraction); auto fr = md_load<FirmwareRetraction>(f, "firmware_retraction");
  std::vector<std::string> ran; bool fail_g1 = false; md_retract_recorders(f, ran, fail_g1);
  md_run(f, "G11"); KC_CHECK_EQ(ran.size(), (size_t)0); md_run(f, "G10"); md_run(f, "G10"); KC_CHECK_EQ(ran.size(), (size_t)4);
  ran.clear(); md_run(f, "G11"); KC_CHECK_EQ(ran[2], std::string("G1 E0.90000 F1500")); CHECK(!fr->is_retracted()); md_run(f, "G11"); KC_CHECK_EQ(ran.size(), (size_t)4);
}

KC_TEST(p4mod_retract_percent_d_truncates) {   // :58: 33.3 * 60 = 1997.9999999999998 in CPython 3.12.3 (measured; F2 11 says 1998.0000000000002, which is wrong), so %d prints 1997 where rounding would give 1998; %.5f of 0.123456789 is 0.12346
  MdFixture f(kMdMcu + kMdRetraction); auto fr = md_load<FirmwareRetraction>(f, "firmware_retraction");
  std::vector<std::string> ran; bool fail_g1 = false; md_retract_recorders(f, ran, fail_g1);
  md_run(f, "SET_RETRACTION RETRACT_LENGTH=0.123456789 RETRACT_SPEED=33.3"); md_run(f, "G10"); KC_CHECK_EQ(ran[2], std::string("G1 E-0.12346 F1997"));
}

KC_TEST(p4mod_retract_percent_d_nan_raises) {   // :58, 68 (final review residual): a NaN speed passes minval=1 (SET_RETRACTION and the config) and `%d` of it is CPython's ValueError, a plain exception (the internal-error path); it is raised while the script text is built, so no command of the script runs and the flag keeps its value
  {
    MdFixture f(kMdMcu + kMdRetraction); auto fr = md_load<FirmwareRetraction>(f, "firmware_retraction");
    std::vector<std::string> ran; bool fail_g1 = false; md_retract_recorders(f, ran, fail_g1);
    KC_CHECK_EQ(md_run(f, "SET_RETRACTION RETRACT_SPEED=-nan").error, std::string());
    KC_CHECK_EQ(md_raised(f, "G10"), std::string("ValueError: cannot convert float NaN to integer")); KC_CHECK_EQ(ran.size(), (size_t)0); CHECK(!fr->is_retracted());
    KC_CHECK_EQ(md_run(f, "SET_RETRACTION RETRACT_SPEED=35 UNRETRACT_SPEED=nan").error, std::string()); KC_CHECK_EQ(md_raised(f, "G10"), std::string()); CHECK(fr->is_retracted());
    ran.clear(); KC_CHECK_EQ(md_raised(f, "G11"), std::string("ValueError: cannot convert float NaN to integer")); KC_CHECK_EQ(ran.size(), (size_t)0); CHECK(fr->is_retracted());
  }
  {
    MdFixture f(kMdMcu + "[firmware_retraction]\nretract_speed: nan\n"); auto fr = md_load<FirmwareRetraction>(f, "firmware_retraction");
    std::vector<std::string> ran; bool fail_g1 = false; md_retract_recorders(f, ran, fail_g1);
    CHECK(std::isnan(fr->retract_speed())); KC_CHECK_EQ(md_raised(f, "G10"), std::string("ValueError: cannot convert float NaN to integer")); KC_CHECK_EQ(ran.size(), (size_t)0); CHECK(!fr->is_retracted());
  }
}

KC_TEST(p4mod_retract_percent_d_inf_raises) {   // :58, 68 (final review residual): an infinite speed * 60 (typed "inf", in the config, or a finite speed whose product overflows) passes minval=1 and `%d` of it is CPython's OverflowError, the same plain exception
  {
    MdFixture f(kMdMcu + kMdRetraction); auto fr = md_load<FirmwareRetraction>(f, "firmware_retraction");
    std::vector<std::string> ran; bool fail_g1 = false; md_retract_recorders(f, ran, fail_g1);
    KC_CHECK_EQ(md_run(f, "SET_RETRACTION RETRACT_SPEED=inf").error, std::string());
    KC_CHECK_EQ(md_raised(f, "G10"), std::string("OverflowError: cannot convert float infinity to integer"));
    KC_CHECK_EQ(md_run(f, "SET_RETRACTION RETRACT_SPEED=1e308").error, std::string());   // finite, but 1e308 * 60 is inf
    KC_CHECK_EQ(md_raised(f, "G10"), std::string("OverflowError: cannot convert float infinity to integer")); KC_CHECK_EQ(ran.size(), (size_t)0); CHECK(!fr->is_retracted());
  }
  {
    MdFixture f(kMdMcu + "[firmware_retraction]\nunretract_speed: inf\n"); auto fr = md_load<FirmwareRetraction>(f, "firmware_retraction");
    std::vector<std::string> ran; bool fail_g1 = false; md_retract_recorders(f, ran, fail_g1);
    KC_CHECK_EQ(md_raised(f, "G10"), std::string()); KC_CHECK_EQ(ran.size(), (size_t)4); KC_CHECK_EQ(ran[2], std::string("G1 E-0.00000 F1200")); CHECK(fr->is_retracted());   // the default speed 20
    ran.clear(); KC_CHECK_EQ(md_raised(f, "G11"), std::string("OverflowError: cannot convert float infinity to integer")); KC_CHECK_EQ(ran.size(), (size_t)0); CHECK(fr->is_retracted());
  }
}

KC_TEST(p4mod_retract_percent_d_big_exact) {   // :58, 68 (final review residual): `%d` of a finite speed * 60 beyond the int range prints the exact integer of the truncated float (CPython's int(float)): 1e8 * 60 is 6000000000 and 1e30 * 60 the double 59999999999999997815377769791488
  MdFixture f(kMdMcu + kMdRetraction); auto fr = md_load<FirmwareRetraction>(f, "firmware_retraction");
  std::vector<std::string> ran; bool fail_g1 = false; md_retract_recorders(f, ran, fail_g1);
  KC_CHECK_EQ(md_run(f, "SET_RETRACTION RETRACT_SPEED=1e30 UNRETRACT_SPEED=1e30").error, std::string()); md_run(f, "G10"); md_run(f, "G11");
  KC_CHECK_EQ(ran, (std::vector<std::string>{"SAVE_GCODE_STATE NAME=_retract_state", "G91", "G1 E-0.80000 F59999999999999997815377769791488", "RESTORE_GCODE_STATE NAME=_retract_state",
                                            "SAVE_GCODE_STATE NAME=_retract_state", "G91", "G1 E0.90000 F59999999999999997815377769791488", "RESTORE_GCODE_STATE NAME=_retract_state"}));
  CHECK(!fr->is_retracted());
  ran.clear(); md_run(f, "SET_RETRACTION RETRACT_SPEED=1e8"); md_run(f, "G10"); KC_CHECK_EQ(ran.size(), (size_t)4); KC_CHECK_EQ(ran[2], std::string("G1 E-0.80000 F6000000000"));
}

KC_TEST(p4mod_retract_nan_prints_nan) {   // :47-51, 58-60, 68-70 (final review): a NaN passes minval (the comparison is false) and CPython's %.5f prints every NaN as "nan", the sign bit of "-nan" included (C prints "-nan"): GET_RETRACTION and the G1 lines of the G10 and G11 scripts
  MdFixture f(kMdMcu + kMdRetraction); auto fr = md_load<FirmwareRetraction>(f, "firmware_retraction");
  std::vector<std::string> ran; bool fail_g1 = false; md_retract_recorders(f, ran, fail_g1);
  KC_CHECK_EQ(md_run(f, "SET_RETRACTION RETRACT_LENGTH=-nan UNRETRACT_EXTRA_LENGTH=-nan").error, std::string()); CHECK(std::signbit(fr->retract_length()));
  MdReply got = md_run(f, "GET_RETRACTION"); KC_CHECK_EQ(got.out, (std::vector<std::string>{"// RETRACT_LENGTH=nan RETRACT_SPEED=35.00000 UNRETRACT_EXTRA_LENGTH=nan UNRETRACT_SPEED=25.00000"}));
  md_run(f, "G10"); md_run(f, "G11"); KC_CHECK_EQ(ran, (std::vector<std::string>{"SAVE_GCODE_STATE NAME=_retract_state", "G91", "G1 E-nan F2100", "RESTORE_GCODE_STATE NAME=_retract_state",
                                                                    "SAVE_GCODE_STATE NAME=_retract_state", "G91", "G1 Enan F1500", "RESTORE_GCODE_STATE NAME=_retract_state"}));
  KC_CHECK_EQ(md_run(f, "SET_RETRACTION RETRACT_SPEED=-nan UNRETRACT_SPEED=-nan").error, std::string());   // the speeds' INT bound passes a NaN too (no G10 after this: %d of a NaN speed is Python's ValueError)
  MdReply speeds = md_run(f, "GET_RETRACTION"); KC_CHECK_EQ(speeds.out, (std::vector<std::string>{"// RETRACT_LENGTH=nan RETRACT_SPEED=nan UNRETRACT_EXTRA_LENGTH=nan UNRETRACT_SPEED=nan"}));
}

KC_TEST(p4mod_retract_is_retracted_only_on_success) {   // :55-61: an inner error leaves the flag clear, is echoed once by the nested frame (one event) and reaches the caller
  MdFixture f(kMdMcu + kMdRetraction); auto fr = md_load<FirmwareRetraction>(f, "firmware_retraction");
  std::vector<std::string> ran; bool fail_g1 = false; md_retract_recorders(f, ran, fail_g1);
  fail_g1 = true; size_t n0 = f.rows().size(); MdReply r = md_run(f, "G10"); KC_CHECK_EQ(r.error, std::string("Move out of range: 500.000 0.000 0.000 [0.000]")); CHECK(!fr->is_retracted());
  int events = 0; for (const std::string& row : md_evs(f, n0)) if (row == "send_event|gcode:command_error|") events++; KC_CHECK_EQ(events, 1);
}
