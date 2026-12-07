// SPDX-License-Identifier: GPL-3.0-only
// ToolHeadImpl and the skeleton of LookAheadQueue (contract 6.2, N.8): K/toolhead.py:117-128, 211-295, 458-459, 503-507, 586-591, 613-618, 676-678.
// See toolhead_impl.h.
#include "toolhead_impl.h"
#include "calc.h"
#include "motion_shell.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/pynum.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

namespace {

constexpr const char* kSetVelocityLimitHelp = "Set printer velocity limits";   // K/toolhead.py:626

// K/toolhead.py:291-295: the default modules, in order
constexpr const char* const kDefaultModules[] = {"gcode_move", "homing", "idle_timeout", "statistics", "manual_probe", "tuning_tower"};

}  // namespace

// the queue is empty in this plan, so no deleter ever runs; plan 3 defines Move and gives this its real body
void MoveDelete::operator()(Move*) const { throw NotPortedError("Move.release", 3); }

// K/toolhead.py:117-121
LookAheadQueue::LookAheadQueue(ToolHeadImpl& toolhead) : toolhead_(toolhead), junction_flush_(0.250) {}

// K/toolhead.py:123-124
void LookAheadQueue::set_flush_time(double flush_time) { junction_flush_ = flush_time; }

// K/toolhead.py:212-295
ToolHeadImpl::ToolHeadImpl(Printer& printer, Config& config) : printer_(printer), lookahead_(*this) {
    for (const ObjectEntry& e : printer.lookup_objects("mcu")) {
        McuModel* mcu = dynamic_cast<McuModel*>(e.obj.get());
        if (!mcu) throw KcError("ToolHead: the object '" + e.name + "' is not an mcu");
        all_mcus_.push_back(mcu);
    }
    if (all_mcus_.empty()) throw KcError("ToolHead: no mcu object");
    lookahead_.set_flush_time(BUFFER_TIME_HIGH);
    // velocity and acceleration control
    max_velocity_ = as_real(config.getfloat("max_velocity", std::nullopt, {}, {}, PyNum::real(0.)));
    max_accel_ = as_real(config.getfloat("max_accel", std::nullopt, {}, {}, PyNum::real(0.)));
    double min_cruise_ratio = 0.5;
    if (is_none(config.getfloat("minimum_cruise_ratio", Dflt(PyVal::none())))) {
        const PyVal req_accel_to_decel = config.getfloat("max_accel_to_decel", Dflt(PyVal::none()), {}, {}, PyNum::real(0.));
        if (!is_none(req_accel_to_decel)) {
            config.deprecate("max_accel_to_decel");
            const double ratio = pynum::py_div(as_real(req_accel_to_decel), max_accel_);
            min_cruise_ratio = 1. - (ratio < 1. ? ratio : 1.);   // 1. - min(1., req_accel_to_decel / max_accel)
        }
    }
    min_cruise_ratio_ = as_real(config.getfloat("minimum_cruise_ratio", Dflt(PyVal::real(min_cruise_ratio)), PyNum::real(0.), {}, {}, PyNum::real(1.)));
    square_corner_velocity_ = as_real(config.getfloat("square_corner_velocity", Dflt(PyVal::real(5.)), PyNum::real(0.)));
    const mcalc::JunctionCalc junction = mcalc::calc_junction(square_corner_velocity_, max_accel_, min_cruise_ratio_);
    junction_deviation_ = junction.junction_deviation;
    max_accel_to_decel_ = junction.max_accel_to_decel;
    // input pause tracking
    can_pause_ = !all_mcus_[0]->is_fileoutput();
    // flush tracking
    flush_timer_ = printer.register_timer(lbl::ToolHeadFlushHandler, motion_shell_timer(lbl::ToolHeadFlushHandler, 3), kNever);
    // the trapq is a member; the dummy extruder stands in until PrinterExtruder takes its place
    dummy_extruder_ = std::make_unique<DummyExtruder>();
    extruder_ = dummy_extruder_.get();
    // create the kinematics class (toolhead.py:270-281): a ConfigError, a PinError and a NotPortedError pass, anything else is the wrap's ConfigError
    const std::string kin_name = as_str(config.get("kinematics"));
    if (kin_name != "cartesian") throw ConfigError("Error loading kinematics '" + kin_name + "'");   // deviation: only cartesian is built
    try {
        kin_ = std::make_unique<CartKinematics>(*this, config);
    } catch (const ConfigError&) {
        throw;
    } catch (const PinError&) {
        throw;
    } catch (const NotPortedError&) {
        throw;
    } catch (const std::exception&) {
        throw ConfigError("Error loading kinematics '" + kin_name + "'");
    }
    // register commands: the bodies run after the cut
    GCodeDispatch& gcode = printer.gcode();
    gcode.register_command("G4", lbl::ToolHeadCmdG4, motion_shell_handler(lbl::ToolHeadCmdG4, 3));
    gcode.register_command("M400", lbl::ToolHeadCmdM400, motion_shell_handler(lbl::ToolHeadCmdM400, 3));
    gcode.register_command("SET_VELOCITY_LIMIT", lbl::ToolHeadCmdSETVELOCITYLIMIT, motion_shell_handler(lbl::ToolHeadCmdSETVELOCITYLIMIT, 3), false,
                           std::string(kSetVelocityLimitHelp));
    gcode.register_command("M204", lbl::ToolHeadCmdM204, motion_shell_handler(lbl::ToolHeadCmdM204, 3));
    printer.register_event_handler("klippy:shutdown", lbl::ToolHeadHandleShutdown, motion_shell_event(lbl::ToolHeadHandleShutdown, 3));
    // load some default modules
    for (const char* module_name : kDefaultModules) printer.load_object(config, module_name, Printer::OnMissing::Raise, lbl::ToolHeadInit);
}

// the stubs of the flush chain: N.9 gives them their bodies
void ToolHeadImpl::flush_step_generation() { throw NotPortedError("ToolHead.flush_step_generation", 3); }
void ToolHeadImpl::note_step_generation_scan_time(double, double) { throw NotPortedError("ToolHead.note_step_generation_scan_time", 3); }
double ToolHeadImpl::get_last_move_time() { throw NotPortedError("ToolHead.get_last_move_time", 3); }
void ToolHeadImpl::register_lookahead_callback(std::function<void(double)>) { throw NotPortedError("ToolHead.register_lookahead_callback", 3); }

// K/toolhead.py:590-591
void ToolHeadImpl::register_step_generator(std::function<void(double)> sg) { step_generators_.push_back(std::move(sg)); }

// K/toolhead.py:458-459
std::vector<double> ToolHeadImpl::get_position() { return commanded_pos_; }

void ToolHeadImpl::move(const std::vector<double>&, double) { throw NotPortedError("ToolHead.move", 3); }

// K/toolhead.py:503-505
void ToolHeadImpl::set_extruder(MotionExtruder& extruder, double extrude_pos) {
    extruder_ = &extruder;
    commanded_pos_[3] = extrude_pos;
}

// K/toolhead.py:676-678
void toolhead_add_printer_objects(Printer& printer, Config& config) {
    Config section = config.getsection("printer");
    printer.add_object("toolhead", std::make_shared<ToolHeadImpl>(printer, section), lbl::AddPrinterObjects);
}

}  // namespace ph::kc
