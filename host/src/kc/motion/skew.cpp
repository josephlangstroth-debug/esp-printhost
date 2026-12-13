// SPDX-License-Identifier: GPL-3.0-only
// PrinterSkew (contract 4.17, 6.2, N.12): K/extras/skew_correction.py:14-162. See skew_impl.h.
#include "skew_impl.h"
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/py_num.h"
#include "ph/gcode_rt/step.h"
#include <ph/kc/configfile.h>
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/pynum.h>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace ph::kc {

namespace {

constexpr const char* kGetCurrentSkewHelp = "Report current printer skew";                         // K/extras/skew_correction.py:78
constexpr const char* kCalcMeasuredSkewHelp = "Calculate skew from measured print";                // :88
constexpr const char* kSetSkewHelp = "Set skew based on lengths of measured object";               // :96
constexpr const char* kSkewProfileHelp = "Profile management for skew_correction";                 // :116

// K/extras/skew_correction.py:106-109: lengths.strip().split(",", 2), py_float of each stripped part, exactly three numbers; false where Python raises
bool parse_lengths(const std::string& raw, std::vector<double>& out) {
    const std::string_view s = ph::gc::py_strip(raw);
    std::vector<std::string_view> parts;
    std::string_view::size_type start = 0;
    while (parts.size() < 2) {   // maxsplit 2
        const std::string_view::size_type comma = s.find(',', start);
        if (comma == std::string_view::npos) break;
        parts.push_back(s.substr(start, comma - start));
        start = comma + 1;
    }
    parts.push_back(s.substr(start));
    out.clear();
    for (std::string_view part : parts) {
        double v = 0.;
        if (!ph::gc::py_float(ph::gc::py_strip(part), v)) return false;
        out.push_back(v);
    }
    return out.size() == 3;
}

// a NaN without its sign bit: Python's %-formatting prints 'nan' for every NaN, glibc's printf '-nan' for a NaN with the sign bit
double unsigned_nan(double x) { return std::isnan(x) ? std::fabs(x) : x; }

// K/extras/skew_correction.py:84-85, 94-95: fmt % (factor, math.degrees(factor)), fmt holding one %.6f and one %.2f
std::string skew_text(const char* fmt, double factor) {
    const double deg = unsigned_nan(pynum::py_degrees(factor));
    factor = unsigned_nan(factor);
    const int n = std::snprintf(nullptr, 0, fmt, factor, deg);
    std::string s(static_cast<size_t>(n), '\0');
    std::snprintf(&s[0], s.size() + 1, fmt, factor, deg);
    return s;
}

}  // namespace

// K/extras/skew_correction.py:14-17
double calc_skew_factor(double ac, double bd, double ad) {
    // side = math.sqrt(2*ac*ac + 2*bd*bd - 4*ad*ad) / 2., each operation one rounding, left to right
    const double side = pynum::py_sqrt(2. * ac * ac + 2. * bd * bd - 4. * ad * ad) / 2.;
    // math.tan(math.pi/2 - math.acos((ac*ac - side*side - ad*ad) / (2*side*ad))): a zero divisor raises ZeroDivisionError, a negative radicand
    // ValueError("math domain error"), both plain exceptions (pynum::PyError) that the caller does not catch
    return pynum::py_tan(pynum::kPyPi / 2. - pynum::py_acos(pynum::py_div(ac * ac - side * side - ad * ad, 2. * side * ad)));
}

// K/extras/skew_correction.py:20-41
PrinterSkew::PrinterSkew(Config& config) : printer_(config.get_printer()), name_(config.get_name()) {
    load_storage(config);
    printer_.register_event_handler("klippy:connect", lbl::PrinterSkewHandleConnect, [this](const EventArgs&) { handle_connect(); });
    GCodeDispatch& gcode = printer_.gcode();
    // :79-87
    gcode.register_command("GET_CURRENT_SKEW", lbl::PrinterSkewCmdGETCURRENTSKEW, [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        std::string out = "Current Printer Skew:";
        const char* planes[] = {"XY", "XZ", "YZ"};
        const double factors[] = {xy_factor_, xz_factor_, yz_factor_};
        for (size_t i = 0; i < 3; i++) {
            out += std::string("\n") + planes[i];
            out += skew_text(" Skew: %.6f radians, %.2f degrees", factors[i]);
        }
        gcmd.respond_info(out);
        return ph::gc::Step::done();
    }, false, std::string(kGetCurrentSkewHelp));
    // :89-95
    gcode.register_command("CALC_MEASURED_SKEW", lbl::PrinterSkewCmdCALCMEASUREDSKEW, [](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        const double ac = gcmd.get_float("AC", {}, {}, 0.);
        const double bd = gcmd.get_float("BD", {}, {}, 0.);
        const double ad = gcmd.get_float("AD", {}, {}, 0.);
        const double factor = calc_skew_factor(ac, bd, ad);
        gcmd.respond_info(skew_text("Calculated Skew: %.6f radians, %.2f degrees", factor));
        return ph::gc::Step::done();
    }, false, std::string(kCalcMeasuredSkewHelp));
    // :97-115
    gcode.register_command("SET_SKEW", lbl::PrinterSkewCmdSETSKEW, [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        if (gcmd.get_int_or("CLEAR", 0)) {
            update_skew(0., 0., 0.);
            return ph::gc::Step::done();
        }
        const char* planes[] = {"XY", "XZ", "YZ"};
        double* factors[] = {&xy_factor_, &xz_factor_, &yz_factor_};   // plane.lower() + '_factor'
        for (size_t i = 0; i < 3; i++) {
            const std::optional<std::string> lengths = gcmd.get_opt(planes[i]);
            if (!lengths) continue;
            std::vector<double> l;
            if (!parse_lengths(*lengths, l))
                throw CommandError(std::string("skew_correction: improperly formatted entry for plane [") + planes[i] + "]\n" + gcmd.commandline());
            *factors[i] = calc_skew_factor(l[0], l[1], l[2]);
        }
        return ph::gc::Step::done();
    }, false, std::string(kSetSkewHelp));
    // :117-158
    gcode.register_command("SKEW_PROFILE", lbl::PrinterSkewCmdSKEWPROFILE, [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        if (gcmd.get_opt("LOAD")) {
            const std::string name = gcmd.get("LOAD");
            auto prof = skew_profiles_.find(name);
            if (prof == skew_profiles_.end()) {
                gcmd.respond_info("skew_correction:  Load failed, unknown profile [" + name + "]");
                return ph::gc::Step::done();
            }
            update_skew(prof->second.xy_skew, prof->second.xz_skew, prof->second.yz_skew);
        } else if (gcmd.get_opt("SAVE")) {   // :127-146
            const std::string name = gcmd.get("SAVE");
            ConfigFileObject& configfile = printer_.configfile();
            const std::string cfg_name = name_ + " " + name;
            configfile.set(cfg_name, "xy_skew", PyVal::real(xy_factor_));
            configfile.set(cfg_name, "xz_skew", PyVal::real(xz_factor_));
            configfile.set(cfg_name, "yz_skew", PyVal::real(yz_factor_));
            // Copy to local storage
            skew_profiles_[name] = SkewProfile{xy_factor_, xz_factor_, yz_factor_};
            gcmd.respond_info("Skew Correction state has been saved to profile [" + name +
                              "]\nfor the current session.  The SAVE_CONFIG command will\nupdate the printer config file and restart the printer.");
        } else if (gcmd.get_opt("REMOVE")) {   // :147-158
            const std::string name = gcmd.get("REMOVE");
            auto prof = skew_profiles_.find(name);
            if (prof != skew_profiles_.end()) {
                printer_.configfile().remove_section("skew_correction " + name);
                skew_profiles_.erase(prof);
                gcmd.respond_info("Profile [" + name +
                                  "] removed from storage for this session.\nThe SAVE_CONFIG command will update the printer\nconfiguration and restart the printer");
            } else {
                gcmd.respond_info("skew_correction: No profile named [" + name + "] to remove");
            }
        }
        return ph::gc::Step::done();
    }, false, std::string(kSkewProfileHelp));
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

// K/extras/skew_correction.py:57-61, in Python's order of operations
std::vector<double> PrinterSkew::calc_skew(const std::vector<double>& pos) const {
    const double skewed_x = pos.at(0) - pos.at(1) * xy_factor_ - pos.at(2) * (xz_factor_ - (xy_factor_ * yz_factor_));
    const double skewed_y = pos.at(1) - pos.at(2) * yz_factor_;
    return {skewed_x, skewed_y, pos.at(2), pos.at(3)};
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
void PrinterSkew::move(const std::vector<double>& newpos, double speed) {
    const std::vector<double> corrected_pos = calc_skew(newpos);
    if (next_transform_ == nullptr) throw KcError("PrinterSkew.move: no next transform (klippy:connect has not run or found none)");
    next_transform_->move(corrected_pos, speed);
}

// K/extras/skew_correction.py:72-77
void PrinterSkew::update_skew(double xy_factor, double xz_factor, double yz_factor) {
    xy_factor_ = xy_factor;
    xz_factor_ = xz_factor;
    yz_factor_ = yz_factor;
    printer_.lookup_as<GCodeMove>("gcode_move")->reset_last_position();
}

// K/extras/skew_correction.py:161-162
ModulePtr skew_correction_load_config(Printer&, Config& config) { return std::make_shared<PrinterSkew>(config); }

}  // namespace ph::kc
