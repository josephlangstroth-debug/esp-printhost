// SPDX-License-Identifier: GPL-3.0-only
// PrinterExtruder and ExtruderStepper (contract 4.17, 6.2, N.10): K/kinematics/extruder.py:9-133, 135-285, 305-314. See extruder_impl.h.
#include "extruder_impl.h"
#include "calc.h"
#include "motion_shell.h"
#include "move.h"
#include "rail_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_args.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/pynum.h>
#include <ph/kc/status.h>
#include <ph/kc/units/toolhead.h>
#include <cmath>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace ph::kc {

namespace {

constexpr const char* kSetPressureAdvanceHelp = "Set pressure advance parameters";        // K/kinematics/extruder.py:84 (cmd_SET_PRESSURE_ADVANCE_help)
constexpr const char* kSetERotationDistanceHelp = "Set extruder rotation distance";       // :105
constexpr const char* kSyncExtruderMotionHelp = "Set extruder stepper motion queue";      // :127
constexpr const char* kActivateExtruderHelp = "Change the active extruder";               // :275

// `config.getfloat(option, default, ...)` as a double
double read_float(Config& config, const char* option, double dflt, std::optional<PyNum> minval = {}, std::optional<PyNum> maxval = {},
                  std::optional<PyNum> above = {}) {
    return as_real(config.getfloat(option, Dflt(PyVal::real(dflt)), minval, maxval, above));
}

// the last word of the section name (config.get_name().split()[-1])
std::string last_word(const std::string& name) {
    const size_t at = name.rfind(' ');
    return at == std::string::npos ? name : name.substr(at + 1);
}

// a real for a "%f" format: Python's %-format prints every NaN as "nan", C prints a NaN with its sign bit set as "-nan" (glibc), so a NaN loses its sign bit;
// every other value is unchanged (the idiom of toolhead.cpp's fmt_6f)
double unsigned_nan(double value) { return std::isnan(value) ? std::fabs(value) : value; }

}  // namespace

// K/kinematics/extruder.py:10-40
ExtruderStepper::ExtruderStepper(Printer& printer, Config& config) : printer_(printer), name_(last_word(config.get_name())) {
    config_pa_ = read_float(config, "pressure_advance", 0., PyNum::real(0.));
    config_smooth_time_ = read_float(config, "pressure_advance_smooth_time", 0.040, {}, PyNum::real(.200), PyNum::real(0.));
    // setup stepper
    stepper_ = load_stepper(printer, config);
    stepper_->setup_itersolve_extruder();
    sk_extruder_ = stepper_->get_stepper_kinematics();
    // register commands
    printer.register_event_handler("klippy:connect", lbl::ExtruderStepperHandleConnect, [this](const EventArgs&) { handle_connect(); });
    GCodeDispatch& gcode = printer.gcode();
    if (name_ == "extruder")
        gcode.register_mux_command(
            "SET_PRESSURE_ADVANCE", "EXTRUDER", std::nullopt,
            [this](ph::gc::GCodeCommand& g) -> ph::gc::Step { cmd_default_set_pressure_advance(g); return ph::gc::Step::done(); }, std::string(kSetPressureAdvanceHelp));
    gcode.register_mux_command(
        "SET_PRESSURE_ADVANCE", "EXTRUDER", name_,
        [this](ph::gc::GCodeCommand& g) -> ph::gc::Step { cmd_set_pressure_advance(g); return ph::gc::Step::done(); }, std::string(kSetPressureAdvanceHelp));
    gcode.register_mux_command(
        "SET_EXTRUDER_ROTATION_DISTANCE", "EXTRUDER", name_,
        [this](ph::gc::GCodeCommand& g) -> ph::gc::Step { cmd_set_e_rotation_distance(g); return ph::gc::Step::done(); }, std::string(kSetERotationDistanceHelp));
    gcode.register_mux_command(
        "SYNC_EXTRUDER_MOTION", "EXTRUDER", name_,
        [this](ph::gc::GCodeCommand& g) -> ph::gc::Step { cmd_sync_extruder_motion(g); return ph::gc::Step::done(); }, std::string(kSyncExtruderMotionHelp));
}

// K/kinematics/extruder.py:41-44
void ExtruderStepper::handle_connect() {
    std::shared_ptr<ToolHead> toolhead = printer_.lookup_as<ToolHead>("toolhead");
    McuStepperImpl* raw = stepper_.get();   // the stepper lives as long as this object, which the registry keeps for as long as the toolhead
    toolhead->register_step_generator([raw](double flush_time) { raw->generate_steps(flush_time); });
    set_pressure_advance(config_pa_, config_smooth_time_);
}

// K/kinematics/extruder.py:45-48
StatusVal ExtruderStepper::get_status(double) const {
    StatusVal sts = StatusVal::dict();
    sts.set("pressure_advance", StatusVal::real(pressure_advance_));
    sts.set("smooth_time", StatusVal::real(pressure_advance_smooth_time_));
    sts.set("motion_queue", motion_queue_ ? StatusVal::str(*motion_queue_) : StatusVal::none());
    return sts;
}

// K/kinematics/extruder.py:52-65: the flush comes first; an empty name leaves the stepper on no trapq; a name that is no object or no PrinterExtruder is a
// printer.command_error; else the stepper takes the extruder's last position and its trapq
void ExtruderStepper::sync_to_extruder(const std::string& extruder_name) {
    std::shared_ptr<ToolHead> toolhead = printer_.lookup_as<ToolHead>("toolhead");
    toolhead->flush_step_generation();
    if (extruder_name.empty()) {
        stepper_->set_trapq(nullptr);
        motion_queue_.reset();
        return;
    }
    ModulePtr obj = printer_.lookup_object(extruder_name, nullptr);
    if (!obj || std::string(obj->class_label()) != PrinterExtruder::kLabel) throw ph::kc::CommandError("'" + extruder_name + "' is not a valid extruder.");
    std::shared_ptr<PrinterExtruder> extruder = std::static_pointer_cast<PrinterExtruder>(obj);
    stepper_->set_position({extruder->last_position(), 0., 0.});
    stepper_->set_trapq(extruder->get_trapq());
    motion_queue_ = extruder_name;
}

// K/kinematics/extruder.py:66-83
void ExtruderStepper::set_pressure_advance(double pressure_advance, double smooth_time) {
    double old_smooth_time = pressure_advance_smooth_time_;
    if (pressure_advance_ == 0.) old_smooth_time = 0.;
    double new_smooth_time = smooth_time;
    if (pressure_advance == 0.) new_smooth_time = 0.;
    std::shared_ptr<ToolHead> toolhead = printer_.lookup_as<ToolHead>("toolhead");
    if (new_smooth_time != old_smooth_time) toolhead->note_step_generation_scan_time(new_smooth_time * .5, old_smooth_time * .5);
    chelper::StepperKinematics* sk = sk_extruder_;
    toolhead->register_lookahead_callback([sk, pressure_advance, new_smooth_time](double print_time) { sk->set_pressure_advance(print_time, pressure_advance, new_smooth_time); });
    pressure_advance_ = pressure_advance;
    pressure_advance_smooth_time_ = smooth_time;
}

// K/kinematics/extruder.py:85-92
void ExtruderStepper::cmd_default_set_pressure_advance(ph::gc::GCodeCommand& gcmd) {
    std::shared_ptr<ToolHeadImpl> toolhead = printer_.lookup_as<ToolHeadImpl>("toolhead");
    std::shared_ptr<PrinterExtruder> extruder = printer_.lookup_as<PrinterExtruder>(toolhead->get_extruder().get_name());
    ExtruderStepper* es = extruder->extruder_stepper();
    if (!es) throw ph::gc::CommandError("Active extruder does not have a stepper");
    chelper::Trapq* strapq = es->stepper().get_trapq();
    if (strapq != extruder->get_trapq()) throw ph::gc::CommandError("Unable to infer active extruder stepper");
    es->cmd_set_pressure_advance(gcmd);
}

// K/kinematics/extruder.py:93-104: the rollover info (set_rollover_info) is a log only and has no counterpart here
void ExtruderStepper::cmd_set_pressure_advance(ph::gc::GCodeCommand& gcmd) {
    const double pressure_advance = gcmd.get_float_or("ADVANCE", pressure_advance_, 0.0);
    const double smooth_time = gcmd.get_float_or("SMOOTH_TIME", pressure_advance_smooth_time_, 0.0, 0.200);
    set_pressure_advance(pressure_advance, smooth_time);
    char buf[256];
    std::snprintf(buf, sizeof buf, "pressure_advance: %.6f\npressure_advance_smooth_time: %.6f", unsigned_nan(pressure_advance),
                  unsigned_nan(smooth_time));
    gcmd.respond_info(buf);
}

// K/kinematics/extruder.py:106-126
void ExtruderStepper::cmd_set_e_rotation_distance(ph::gc::GCodeCommand& gcmd) {
    const std::optional<double> opt_dist = get_float_opt(gcmd, "DISTANCE");
    double rotation_dist;
    if (opt_dist) {
        rotation_dist = *opt_dist;
        if (rotation_dist == 0.) throw ph::gc::CommandError("Rotation distance can not be zero");
        const std::pair<bool, bool> inverted = stepper_->get_dir_inverted();
        bool next_invert_dir = inverted.second;
        if (rotation_dist < 0.) {
            next_invert_dir = !inverted.second;
            rotation_dist = -rotation_dist;
        }
        std::shared_ptr<ToolHead> toolhead = printer_.lookup_as<ToolHead>("toolhead");
        toolhead->flush_step_generation();
        stepper_->set_rotation_distance(rotation_dist);
        stepper_->set_dir_inverted(next_invert_dir);
    } else {
        rotation_dist = stepper_->get_rotation_distance().first;
    }
    const std::pair<bool, bool> inverted = stepper_->get_dir_inverted();
    if (inverted.first != inverted.second) rotation_dist = -rotation_dist;
    char buf[256];
    std::snprintf(buf, sizeof buf, "Extruder '%s' rotation distance set to %0.6f", name_.c_str(), unsigned_nan(rotation_dist));
    gcmd.respond_info(buf);
}

// K/kinematics/extruder.py:128-132
void ExtruderStepper::cmd_sync_extruder_motion(ph::gc::GCodeCommand& gcmd) {
    const std::string ename = gcmd.get("MOTION_QUEUE");
    sync_to_extruder(ename);
    gcmd.respond_info("Extruder '" + name_ + "' now syncing with '" + ename + "'");
}

// K/kinematics/extruder.py:136-186
PrinterExtruder::PrinterExtruder(Printer& printer, Config& config, int extruder_num) : printer_(printer), name_(config.get_name()) {
    // setup hotend heater
    std::shared_ptr<PrinterHeaters> pheaters = printer.load_as<PrinterHeaters>(config, "heaters", lbl::PrinterExtruderInit);
    heater_ = pheaters->setup_heater(config, "T" + std::to_string(extruder_num));
    // setup kinematic checks
    nozzle_diameter_ = as_real(config.getfloat("nozzle_diameter", std::nullopt, {}, {}, PyNum::real(0.)));
    const double filament_diameter = as_real(config.getfloat("filament_diameter", std::nullopt, PyNum::real(nozzle_diameter_)));
    const mcalc::ExtruderBase base = mcalc::extruder_base(nozzle_diameter_, filament_diameter);
    filament_area_ = base.filament_area;
    const double max_cross_section = read_float(config, "max_extrude_cross_section", base.def_cross_section, {}, {}, PyNum::real(0.));
    max_extrude_ratio_ = pynum::py_div(max_cross_section, filament_area_);   // :153 (the quotient of :150 raised first when filament_area is 0.0)
    std::shared_ptr<ToolHeadImpl> toolhead = printer.lookup_as<ToolHeadImpl>("toolhead");
    const std::pair<double, double> limits = toolhead->get_max_velocity();
    max_e_velocity_ = read_float(config, "max_extrude_only_velocity", limits.first * base.def_extrude_ratio, {}, {}, PyNum::real(0.));
    max_e_accel_ = read_float(config, "max_extrude_only_accel", limits.second * base.def_extrude_ratio, {}, {}, PyNum::real(0.));
    max_e_dist_ = read_float(config, "max_extrude_only_distance", 50., PyNum::real(0.));
    instant_corner_v_ = read_float(config, "instantaneous_corner_velocity", 1., PyNum::real(0.));
    // setup extruder stepper: the three reads short-circuit as the Python `or` does
    if (!is_none(config.get("step_pin", Dflt(PyVal::none()))) || !is_none(config.get("dir_pin", Dflt(PyVal::none()))) ||
        !is_none(config.get("rotation_distance", Dflt(PyVal::none())))) {
        extruder_stepper_ = std::make_unique<ExtruderStepper>(printer, config);
        extruder_stepper_->stepper().set_trapq(&trapq_);
    }
    // register commands
    GCodeDispatch& gcode = printer.gcode();
    if (name_ == "extruder") {
        toolhead->set_extruder(*this, 0.);
        gcode.register_command("M104", lbl::PrinterExtruderCmdM104, motion_shell_handler(lbl::PrinterExtruderCmdM104, 4));
        gcode.register_command("M109", lbl::PrinterExtruderCmdM109, motion_shell_handler(lbl::PrinterExtruderCmdM109, 4));
    }
    gcode.register_mux_command(
        "ACTIVATE_EXTRUDER", "EXTRUDER", name_,
        [this](ph::gc::GCodeCommand& g) -> ph::gc::Step { cmd_activate_extruder(g); return ph::gc::Step::done(); }, std::string(kActivateExtruderHelp));
}

// K/kinematics/extruder.py:188-189
void PrinterExtruder::update_move_time(double flush_time, double clear_history_time) { trapq_.finalize_moves(flush_time, clear_history_time); }

// K/kinematics/extruder.py:190-195: sts.update(...) keeps the place of a key already present and appends the others in their order
StatusVal PrinterExtruder::get_status(double eventtime) {
    StatusVal sts = heater_->get_status(eventtime);
    sts.set("can_extrude", StatusVal::boolean(heater_->can_extrude()));
    if (extruder_stepper_) {
        const StatusVal stepper_sts = extruder_stepper_->get_status(eventtime);
        for (const auto& entry : stepper_sts.entries()) sts.set(entry.first, entry.second);
    }
    return sts;
}

// K/kinematics/extruder.py:276-284
void PrinterExtruder::cmd_activate_extruder(ph::gc::GCodeCommand& gcmd) {
    std::shared_ptr<ToolHeadImpl> toolhead = printer_.lookup_as<ToolHeadImpl>("toolhead");
    if (&toolhead->get_extruder() == this) {
        gcmd.respond_info("Extruder " + name_ + " already active");
        return;
    }
    gcmd.respond_info("Activating extruder " + name_);
    toolhead->flush_step_generation();
    toolhead->set_extruder(*this, last_position_);
    printer_.send_event("extruder:activate_extruder");
}

// K/kinematics/extruder.py:204-230: the minimum temperature first, then an extrude-only (or retraction) move is limited by the extrude-only velocity and accel
// (`not axes_d[0]` is `axes_d[0] == 0.`, a NaN being true as in Python), and an extrusion above max_extrude_ratio is an error unless it is tiny
void PrinterExtruder::check_move(Move& move) {
    const double axis_r = move.axes_r[3];
    if (!heater_->can_extrude())
        throw ph::kc::CommandError("Extrude below minimum temp\nSee the 'min_extrude_temp' config option for details");
    char buf[256];
    if ((move.axes_d[0] == 0. && move.axes_d[1] == 0.) || axis_r < 0.) {
        // Extrude only move (or retraction move) - limit accel and velocity
        if (std::fabs(move.axes_d[3]) > max_e_dist_) {   // false when either is a NaN, so neither value below is one
            std::snprintf(buf, sizeof buf, "Extrude only move too long (%.3fmm vs %.3fmm)\nSee the 'max_extrude_only_distance' config option for details",
                          move.axes_d[3], max_e_dist_);
            throw ph::kc::CommandError(buf);
        }
        const double inv_extrude_r = pynum::py_div(1., std::fabs(axis_r));
        move.limit_speed(max_e_velocity_ * inv_extrude_r, max_e_accel_ * inv_extrude_r);
    } else if (axis_r > max_extrude_ratio_) {
        if (move.axes_d[3] <= nozzle_diameter_ * max_extrude_ratio_) {
            // Permit extrusion if amount extruded is tiny
            return;
        }
        const double area = axis_r * filament_area_;   // the debug log of :225-226 has no counterpart here
        std::snprintf(buf, sizeof buf, "Move exceeds maximum extrusion (%.3fmm^2 vs %.3fmm^2)\nSee the 'max_extrude_cross_section' config option for details",
                      unsigned_nan(area), unsigned_nan(max_extrude_ratio_ * filament_area_));   // filament_diameter inf: 0.0 * inf
        throw ph::kc::CommandError(buf);
    }
}

// K/kinematics/extruder.py:231-235: a change of the extrusion ratio limits the junction to (instant_corner_v / abs(diff_r)) ** 2 (py_pow2, numerics_sites.txt row
// kinematics/extruder.py:234); an equal ratio leaves move.max_cruise_v2
double PrinterExtruder::calc_junction(const Move& prev_move, const Move& move) {
    const double diff_r = move.axes_r[3] - prev_move.axes_r[3];
    if (diff_r != 0.) return pynum::py_pow2(pynum::py_div(instant_corner_v_, std::fabs(diff_r)));
    return move.max_cruise_v2;
}

// K/kinematics/extruder.py:236-250: x is the extruder movement, y the pressure advance flag (1.0 for an extrusion with XY motion; `move.axes_d[0] or
// move.axes_d[1]` is `!= 0.`, a NaN being true as in Python); the products keep Python's order, axis_r on the right
void PrinterExtruder::move(double print_time, Move& move) {
    const double axis_r = move.axes_r[3];
    const double accel = move.accel * axis_r;
    const double start_v = move.start_v * axis_r;
    const double cruise_v = move.cruise_v * axis_r;
    const double can_pressure_advance = (axis_r > 0. && (move.axes_d[0] != 0. || move.axes_d[1] != 0.)) ? 1. : 0.;
    // Queue movement (x is extruder movement, y is pressure advance flag)
    trapq_.append(print_time, move.accel_t, move.cruise_t, move.decel_t, move.start_pos[3], 0., 0., 1., can_pressure_advance, 0., start_v, cruise_v, accel);
    last_position_ = move.end_pos[3];
}

// K/kinematics/extruder.py:305-314
void extruder_add_printer_objects(Printer& printer, Config& config) {
    for (int i = 0; i < 99; i++) {
        std::string section = "extruder";
        if (i) section += std::to_string(i);
        if (!config.has_section(section)) break;
        Config extruder_config = config.getsection(section);
        printer.add_object(section, std::make_shared<PrinterExtruder>(printer, extruder_config, i), lbl::AddPrinterObjects);
    }
}

// K/kinematics/extruder.py:287-303: DummyExtruder (declared in toolhead_impl.h, its behaviour is mve's)
void DummyExtruder::check_move(Move& move) { throw move.move_error("Extrude when no extruder present"); }   // :292-293

double DummyExtruder::calc_junction(const Move&, const Move& move) { return move.max_cruise_v2; }   // :296-297

// DummyExtruder has no move in Klipper: its check_move raises first, so toolhead.py:355-356 never reaches it
void DummyExtruder::move(double, Move&) { throw KcError("DummyExtruder.move: unreachable, check_move raises first"); }

const std::string& DummyExtruder::get_name() const {   // :298-299
    static const std::string kEmpty;
    return kEmpty;
}

}  // namespace ph::kc
