// SPDX-License-Identifier: GPL-3.0-only
// FirmwareRetraction (contract 6.2, N.11): K/extras/firmware_retraction.py:7-74. See firmware_retraction_impl.h.
#include "firmware_retraction_impl.h"
#include "ph/gcode_rt/step.h"
#include <ph/kc/gcode_args.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/pynum.h>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

namespace ph::kc {

namespace {

constexpr const char* kSetRetractionHelp = "Set firmware retraction parameters";       // K/extras/firmware_retraction.py:33
constexpr const char* kGetRetractionHelp = "Report firmware retraction paramters";     // :46 (Klipper's spelling)

// the value snprintf gets for one argument of py_format: CPython's %-formatting prints every NaN as "nan" whatever its sign bit, C prints a sign-bit NaN
// as "-nan" (glibc), so a NaN loses its sign bit first (a NaN passes every minval check, so "-nan" typed by the user reaches these texts); a string (the
// text of py_pct_d for a `%d`) is as given
double py_pct_arg(double v) { return std::isnan(v) ? std::fabs(v) : v; }
const char* py_pct_arg(const char* v) { return v; }

// Python's `fmt % args` for the formats of this file (`%.5f` is snprintf's, with py_pct_arg's NaN), sized by a first snprintf so that no value is cut
template <class... Args> std::string py_format(const char* fmt, Args... args) {
    const int n = std::snprintf(nullptr, 0, fmt, py_pct_arg(args)...);
    std::string out(static_cast<size_t>(n) + 1, '\0');
    std::snprintf(&out[0], out.size(), fmt, py_pct_arg(args)...);
    out.resize(static_cast<size_t>(n));
    return out;
}

// Python's `'%d' % x` of a real x (CPython 3.12.3: PyNumber_Long, i.e. int(x)): a NaN raises ValueError and an infinity OverflowError, plain exceptions
// that the dispatch loop takes as an internal error, not as a command error (pynum::py_int throws both, with CPython's texts, for every non-finite x); any
// finite x prints the exact integer of its truncation toward zero, whatever its size (glibc's %.0f of an integral double prints it exactly; + 0. turns
// trunc's -0. into the 0 Python prints)
std::string py_pct_d(double x) {
    if (!std::isfinite(x)) (void)pynum::py_int(x);
    return py_format("%.0f", std::trunc(x) + 0.);
}

}  // namespace

// K/extras/firmware_retraction.py:8-24
FirmwareRetraction::FirmwareRetraction(Config& config) : printer_(config.get_printer()) {
    retract_length_ = as_real(config.getfloat("retract_length", Dflt(PyVal::real(0.)), PyNum::real(0.)));
    retract_speed_ = as_real(config.getfloat("retract_speed", Dflt(PyVal::real(20.)), PyNum::integer(1)));
    unretract_extra_length_ = as_real(config.getfloat("unretract_extra_length", Dflt(PyVal::real(0.)), PyNum::real(0.)));
    unretract_speed_ = as_real(config.getfloat("unretract_speed", Dflt(PyVal::real(10.)), PyNum::integer(1)));
    unretract_length_ = retract_length_ + unretract_extra_length_;
    is_retracted_ = false;
    GCodeDispatch& gcode = printer_.gcode();
    gcode.register_command("SET_RETRACTION", lbl::FirmwareRetractionCmdSETRETRACTION,
                           [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
                               cmd_SET_RETRACTION(gcmd);
                               return ph::gc::Step::done();
                           },
                           false, std::string(kSetRetractionHelp));
    gcode.register_command("GET_RETRACTION", lbl::FirmwareRetractionCmdGETRETRACTION,
                           [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
                               cmd_GET_RETRACTION(gcmd);
                               return ph::gc::Step::done();
                           },
                           false, std::string(kGetRetractionHelp));
    gcode.register_command("G10", lbl::FirmwareRetractionCmdG10, [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        cmd_G10(gcmd);
        return ph::gc::Step::done();
    });
    gcode.register_command("G11", lbl::FirmwareRetractionCmdG11, [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        cmd_G11(gcmd);
        return ph::gc::Step::done();
    });
}

// K/extras/firmware_retraction.py:26-32
StatusVal FirmwareRetraction::get_status(double) {
    StatusVal status = StatusVal::dict();
    status.set("retract_length", StatusVal::real(retract_length_));
    status.set("retract_speed", StatusVal::real(retract_speed_));
    status.set("unretract_extra_length", StatusVal::real(unretract_extra_length_));
    status.set("unretract_speed", StatusVal::real(unretract_speed_));
    return status;
}

// K/extras/firmware_retraction.py:34-45: each field is assigned as soon as it is read, so a later failing read keeps the earlier ones. The speeds pass an
// INT bound (minval=1), whose text prints "1" (F2 0.9, contract 4.7); the lengths a real one (minval=0.), printed "0.0" by the library.
void FirmwareRetraction::cmd_SET_RETRACTION(ph::gc::GCodeCommand& gcmd) {
    retract_length_ = gcmd.get_float_or("RETRACT_LENGTH", retract_length_, 0.);
    retract_speed_ = get_float_int_minval(gcmd, "RETRACT_SPEED", retract_speed_, 1);
    unretract_extra_length_ = gcmd.get_float_or("UNRETRACT_EXTRA_LENGTH", unretract_extra_length_, 0.);
    unretract_speed_ = get_float_int_minval(gcmd, "UNRETRACT_SPEED", unretract_speed_, 1);
    unretract_length_ = retract_length_ + unretract_extra_length_;
    is_retracted_ = false;
}

// K/extras/firmware_retraction.py:47-51
void FirmwareRetraction::cmd_GET_RETRACTION(ph::gc::GCodeCommand& gcmd) {
    gcmd.respond_info(py_format("RETRACT_LENGTH=%.5f RETRACT_SPEED=%.5f UNRETRACT_EXTRA_LENGTH=%.5f UNRETRACT_SPEED=%.5f", retract_length_, retract_speed_,
                                unretract_extra_length_, unretract_speed_));
}

// K/extras/firmware_retraction.py:53-61: `%d` of the real speed * 60 is py_pct_d's (it truncates toward zero, F2 11; a NaN or infinite product raises
// before the script runs); the flag is set only after the script returned (an error of an inner command leaves it unchanged)
void FirmwareRetraction::cmd_G10(ph::gc::GCodeCommand&) {
    if (is_retracted_) return;
    const std::string speed = py_pct_d(retract_speed_ * 60);
    printer_.gcode().run_script_from_command(py_format("SAVE_GCODE_STATE NAME=_retract_state\nG91\nG1 E-%.5f F%s\nRESTORE_GCODE_STATE NAME=_retract_state",
                                                       retract_length_, speed.c_str()));
    is_retracted_ = true;
}

// K/extras/firmware_retraction.py:63-71
void FirmwareRetraction::cmd_G11(ph::gc::GCodeCommand&) {
    if (!is_retracted_) return;
    const std::string speed = py_pct_d(unretract_speed_ * 60);
    printer_.gcode().run_script_from_command(py_format("SAVE_GCODE_STATE NAME=_retract_state\nG91\nG1 E%.5f F%s\nRESTORE_GCODE_STATE NAME=_retract_state",
                                                       unretract_length_, speed.c_str()));
    is_retracted_ = false;
}

// K/extras/firmware_retraction.py:73-74
ModulePtr firmware_retraction_load_config(Printer&, Config& config) { return std::make_shared<FirmwareRetraction>(config); }

}  // namespace ph::kc
