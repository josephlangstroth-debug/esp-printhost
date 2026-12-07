// SPDX-License-Identifier: GPL-3.0-only
// PrinterSkew (contract 4.17, 6.2, N.12): K/extras/skew_correction.py:19-71, 161-162. See skew_impl.h.
#include "skew_impl.h"
#include "motion_shell.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace ph::kc {

namespace {

constexpr const char* kGetCurrentSkewHelp = "Report current printer skew";                         // K/extras/skew_correction.py:78
constexpr const char* kCalcMeasuredSkewHelp = "Calculate skew from measured print";                // :88
constexpr const char* kSetSkewHelp = "Set skew based on lengths of measured object";               // :96
constexpr const char* kSkewProfileHelp = "Profile management for skew_correction";                 // :116

}  // namespace

// K/extras/skew_correction.py:20-41
PrinterSkew::PrinterSkew(Config& config) : printer_(config.get_printer()), name_(config.get_name()) {
    load_storage(config);
    printer_.register_event_handler("klippy:connect", lbl::PrinterSkewHandleConnect, [this](const EventArgs&) { handle_connect(); });
    GCodeDispatch& gcode = printer_.gcode();
    gcode.register_command("GET_CURRENT_SKEW", lbl::PrinterSkewCmdGETCURRENTSKEW, motion_shell_handler(lbl::PrinterSkewCmdGETCURRENTSKEW, 3), false,
                           std::string(kGetCurrentSkewHelp));
    gcode.register_command("CALC_MEASURED_SKEW", lbl::PrinterSkewCmdCALCMEASUREDSKEW, motion_shell_handler(lbl::PrinterSkewCmdCALCMEASUREDSKEW, 3), false,
                           std::string(kCalcMeasuredSkewHelp));
    gcode.register_command("SET_SKEW", lbl::PrinterSkewCmdSETSKEW, motion_shell_handler(lbl::PrinterSkewCmdSETSKEW, 3), false, std::string(kSetSkewHelp));
    gcode.register_command("SKEW_PROFILE", lbl::PrinterSkewCmdSKEWPROFILE, motion_shell_handler(lbl::PrinterSkewCmdSKEWPROFILE, 3), false,
                           std::string(kSkewProfileHelp));
}

// K/extras/skew_correction.py:42-44
void PrinterSkew::handle_connect() {
    std::shared_ptr<GCodeMove> gcode_move = printer_.lookup_as<GCodeMove>("gcode_move");
    next_transform_ = gcode_move->set_move_transform(this, true);
}

// K/extras/skew_correction.py:45-56: every section whose name starts with the primary name, the primary section itself not being a profile
void PrinterSkew::load_storage(Config& config) {
    for (Config& profile : config.get_prefix_sections(name_)) {
        if (profile.get_name() == name_) continue;   // Remove primary skew_correction section, as it is not a stored profile
        const std::string::size_type space = profile.get_name().find(' ');
        if (space == std::string::npos) throw std::out_of_range("list index out of range");   // Python: split(' ', 1)[1] of a name without a space
        SkewProfile p;
        p.xy_skew = as_real(profile.getfloat("xy_skew"));
        p.xz_skew = as_real(profile.getfloat("xz_skew"));
        p.yz_skew = as_real(profile.getfloat("yz_skew"));
        skew_profiles_[profile.get_name().substr(space + 1)] = p;
    }
}

// K/extras/skew_correction.py:62-66, in Python's order of operations
std::vector<double> PrinterSkew::calc_unskew(const std::vector<double>& pos) const {
    const double skewed_x = pos.at(0) + pos.at(1) * xy_factor_ + pos.at(2) * xz_factor_;
    const double skewed_y = pos.at(1) + pos.at(2) * yz_factor_;
    return {skewed_x, skewed_y, pos.at(2), pos.at(3)};
}

// K/extras/skew_correction.py:67-68
std::vector<double> PrinterSkew::get_position() {
    if (next_transform_ == nullptr) throw KcError("PrinterSkew.get_position: no next transform (klippy:connect has not run or found none)");
    return calc_unskew(next_transform_->get_position());
}

// K/extras/skew_correction.py:69-71
void PrinterSkew::move(const std::vector<double>&, double) { throw NotPortedError("PrinterSkew.move", 3); }

// K/extras/skew_correction.py:161-162
ModulePtr skew_correction_load_config(Printer&, Config& config) { return std::make_shared<PrinterSkew>(config); }

}  // namespace ph::kc
