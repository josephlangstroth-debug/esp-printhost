// SPDX-License-Identifier: GPL-3.0-only
// PrinterProbe and its helpers (contract 6.2, N.6): extras/probe.py:38-82, 112-173, 176-267, 366-372, 488-493, 501-580. See probe_impl.h.
#include "probe_impl.h"
#include "motion_shell.h"
#include "toolhead_impl.h"
#include <ph/kc/configfile.h>
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/pynum.h>
#include <ph/kc/status.h>
#include <ph/kc/units/gcode_macro.h>
#include <ph/kc/units/gcode_move.h>
#include <ph/kc/units/toolhead.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

namespace {

constexpr const char* kQueryProbeHelp = "Return the status of the z-probe";                      // K/extras/probe.py:69
constexpr const char* kProbeHelp = "Probe Z-height at current XY position";                      // :78
constexpr const char* kProbeCalibrateHelp = "Calibrate the probe's z_offset";                    // :94
constexpr const char* kProbeAccuracyHelp = "Probe Z-height accuracy at current XY position";     // :112
constexpr const char* kZOffsetApplyProbeHelp = "Adjust the probe's z_offset";                    // :158

// K/extras/probe.py:239-246: the position to move to during a probe; both reads leave no entry in the access tracker
double read_z_position(Config& config) {
    if (config.has_section("stepper_z")) {
        Config zconfig = config.getsection("stepper_z");
        return as_real(zconfig.getfloat("position_min", Dflt(PyVal::real(0.)), {}, {}, {}, {}, false));
    }
    Config pconfig = config.getsection("printer");
    return as_real(pconfig.getfloat("minimum_z_position", Dflt(PyVal::real(0.)), {}, {}, {}, {}, false));
}

// gcode.create_gcode_command("", "", params) (gcode.py:233-234): a command with an empty name and line, need_ack false, its responses into the dispatcher. The
// same object is built here because GCodeDispatch::create_gcode_command is run's body (a stub in this tree until HO-A); the session helper's dummy command
// (probe.py:236-237, no parameters) is built in the config phase, PROBE_ACCURACY's (:124-128, SAMPLES=1) in the run phase.
ph::gc::GCodeCommand make_gcode_cmd(GCodeDispatch& gcode, ph::gc::ParamMap params) {
    return ph::gc::GCodeCommand("", "", std::move(params), false, [&gcode](const std::string& text) { gcode.respond_raw(text); });
}

// K/extras/probe.py:236-237: create_gcode_command("", "", {})
ph::gc::GCodeCommand make_dummy_gcode_cmd(GCodeDispatch& gcode) { return make_gcode_cmd(gcode, ph::gc::ParamMap()); }

}  // namespace

// K/extras/probe.py:17-30
std::vector<double> calc_probe_z_average(const std::vector<std::vector<double>>& positions, const std::string& method) {
    if (method != "median") {
        // use mean average: sum() of each column, divided by the real len(positions) (an empty list raises the ZeroDivision of py_div)
        const double count = static_cast<double>(positions.size());
        std::vector<double> out;
        for (size_t i = 0; i < 3; i++) {
            std::vector<double> column;
            for (const std::vector<double>& pos : positions) column.push_back(pos.at(i));
            out.push_back(pynum::py_div(pynum::py_sum(column), count));
        }
        return out;
    }
    // use median: sorted() is stable, keyed on z
    std::vector<std::vector<double>> z_sorted = positions;
    std::stable_sort(z_sorted.begin(), z_sorted.end(), [](const std::vector<double>& a, const std::vector<double>& b) { return a.at(2) < b.at(2); });
    const size_t middle = positions.size() / 2;
    if ((positions.size() & 1) == 1) return z_sorted[middle];   // odd number of samples
    // even number of samples; the slice [middle-1:middle+1] of an empty list is empty, and its mean raises as above
    if (positions.empty()) return calc_probe_z_average({}, "average");
    return calc_probe_z_average(std::vector<std::vector<double>>(z_sorted.begin() + static_cast<std::ptrdiff_t>(middle - 1),
                                                                 z_sorted.begin() + static_cast<std::ptrdiff_t>(middle + 1)),
                                "average");
}

// K/extras/probe.py:502-523
ProbeEndstopWrapper::ProbeEndstopWrapper(Config& config) {
    Printer& printer = config.get_printer();
    position_endstop_ = as_real(config.getfloat("z_offset"));
    stow_on_each_sample_ = as_bool(config.getboolean("deactivate_on_each_sample", Dflt(PyVal::boolean(true))));
    std::shared_ptr<PrinterGCodeMacro> gcode_macro = printer.load_as<PrinterGCodeMacro>(config, "gcode_macro", lbl::ProbeEndstopWrapperInit);
    activate_gcode_ = gcode_macro->load_template(config, "activate_gcode", std::string());
    deactivate_gcode_ = gcode_macro->load_template(config, "deactivate_gcode", std::string());
    // create an "endstop" object to handle the probe pin
    mcu_endstop_ = printer.pins().setup_pin("endstop", as_str(config.get("pin")));
    if (!dynamic_cast<McuEndstop*>(mcu_endstop_.get())) throw KcError("ProbeEndstopWrapper: the endstop object of this pin type is not supported");
}

void ProbeEndstopWrapper::add_stepper(McuStepper& stepper) { mcu_endstop().add_stepper(stepper); }

std::vector<McuStepper*> ProbeEndstopWrapper::get_steppers() const { return static_cast<McuEndstop&>(*mcu_endstop_).get_steppers(); }

std::optional<double> ProbeEndstopWrapper::get_position_endstop() const { return position_endstop_; }

McuModel& ProbeEndstopWrapper::get_mcu() { return mcu_endstop().get_mcu(); }

// contract 4.12: the homing side of the wrapper is hom's (probe.py:524-557)
std::shared_ptr<Completion> ProbeEndstopWrapper::home_start(double, double, int, double, bool) { throw NotPortedError("ProbeEndstopWrapper.home_start", 3); }

double ProbeEndstopWrapper::home_wait(double) { throw NotPortedError("ProbeEndstopWrapper.home_wait", 3); }

int ProbeEndstopWrapper::query_endstop(double) { throw NotPortedError("ProbeEndstopWrapper.query_endstop", 3); }

// K/extras/probe.py:524-530: H.12 gives it its body
void ProbeEndstopWrapper::_raise_probe() { throw NotPortedError("ProbeEndstopWrapper._raise_probe", 3); }

// K/extras/probe.py:538-541
void ProbeEndstopWrapper::multi_probe_begin() {
    if (stow_on_each_sample_) return;
    multi_ = Multi::First;
}

// K/extras/probe.py:542-546
void ProbeEndstopWrapper::multi_probe_end() {
    if (stow_on_each_sample_) return;
    _raise_probe();
    multi_ = Multi::Off;
}

// K/extras/probe.py:547-549: H.12 forwards it to PrinterHoming::probing_move
std::vector<double> ProbeEndstopWrapper::probing_move(const std::vector<double>&, double) { throw NotPortedError("ProbeEndstopWrapper.probing_move", 3); }

McuEndstop& ProbeEndstopWrapper::mcu_endstop() { return static_cast<McuEndstop&>(*mcu_endstop_); }

// K/extras/probe.py:38-62: the bodies run after the cut
ProbeCommandHelper::ProbeCommandHelper(Config& config) : name(config.get_name()), printer_(config.get_printer()) {
    GCodeDispatch& gcode = printer_.gcode();
    gcode.register_command("QUERY_PROBE", lbl::ProbeCommandHelperCmdQUERYPROBE, [this](ph::gc::GCodeCommand& gcmd) { return cmd_QUERY_PROBE(gcmd); }, false,
                           std::string(kQueryProbeHelp));
    gcode.register_command("PROBE", lbl::ProbeCommandHelperCmdPROBE, [this](ph::gc::GCodeCommand& gcmd) { return cmd_PROBE(gcmd); }, false,
                           std::string(kProbeHelp));
    // contract 7.1: PROBE_CALIBRATE needs the interactive ManualProbeHelper (plan 4)
    gcode.register_command("PROBE_CALIBRATE", lbl::ProbeCommandHelperCmdPROBECALIBRATE, motion_shell_handler(lbl::ProbeCommandHelperCmdPROBECALIBRATE, 4), false,
                           std::string(kProbeCalibrateHelp));
    gcode.register_command("PROBE_ACCURACY", lbl::ProbeCommandHelperCmdPROBEACCURACY, [this](ph::gc::GCodeCommand& gcmd) { return cmd_PROBE_ACCURACY(gcmd); },
                           false, std::string(kProbeAccuracyHelp));
    gcode.register_command("Z_OFFSET_APPLY_PROBE", lbl::ProbeCommandHelperCmdZOFFSETAPPLYPROBE,
                           [this](ph::gc::GCodeCommand& gcmd) { return cmd_Z_OFFSET_APPLY_PROBE(gcmd); }, false, std::string(kZOffsetApplyProbeHelp));
}

// K/extras/probe.py:65-68
StatusVal ProbeCommandHelper::get_status(double) const {
    StatusVal s = StatusVal::dict();
    s.set("name", StatusVal::str(name));
    s.set("last_query", last_state);
    s.set("last_z_result", StatusVal::real(last_z_result));
    return s;
}

PrinterProbe& ProbeCommandHelper::bound_probe() const {
    if (probe_ == nullptr) throw KcError("ProbeCommandHelper: no probe is bound");
    return *probe_;
}

// K/extras/probe.py:70-77: the missing query is reported before the print time is read
ph::gc::Step ProbeCommandHelper::cmd_QUERY_PROBE(ph::gc::GCodeCommand& gcmd) {
    if (!query_endstop) throw ph::gc::CommandError("Probe does not support QUERY_PROBE");
    const double print_time = printer_.lookup_as<ToolHead>("toolhead")->get_last_move_time();
    const int res = query_endstop(print_time);
    last_state = StatusVal::integer(res);
    gcmd.respond_info(std::string("probe: ") + (res != 0 ? "TRIGGERED" : "open"));   // ["open", "TRIGGERED"][not not res]
    return ph::gc::Step::done();
}

// K/extras/probe.py:79-82
ph::gc::Step ProbeCommandHelper::cmd_PROBE(ph::gc::GCodeCommand& gcmd) {
    const std::vector<double> pos = run_single_probe(bound_probe(), gcmd);
    char text[512];   // room for one real of any magnitude (at most 317 characters with six decimals)
    std::snprintf(text, sizeof text, "Result is z=%.6f", pos.at(2));
    gcmd.respond_info(text);
    last_z_result = pos.at(2);
    return ph::gc::Step::done();
}

// K/extras/probe.py:113-157: the parameters, SAMPLES and the toolhead position are read in the Python order, so a bad SAMPLES (get_probe_params reads it
// first, minval 1) is raised before any row and before any probe; one retract after every sample, the last included (_move: the toolhead's manual_move)
ph::gc::Step ProbeCommandHelper::cmd_PROBE_ACCURACY(ph::gc::GCodeCommand& gcmd) {
    PrinterProbe& probe = bound_probe();
    const ProbeParams params = probe.get_probe_params(&gcmd);
    const int64_t sample_count = gcmd.get_int_or("SAMPLES", 10, 1);
    std::shared_ptr<ToolHead> toolhead = printer_.lookup_as<ToolHead>("toolhead");
    std::vector<double> pos = toolhead->get_position();
    char text[2560];   // room for six reals of any magnitude (at most 317 characters each with six decimals) and the words
    std::snprintf(text, sizeof text, "PROBE_ACCURACY at X:%.3f Y:%.3f Z:%.3f (samples=%lld retract=%.3f speed=%.1f lift_speed=%.1f)\n", pos.at(0), pos.at(1), pos.at(2),
                  static_cast<long long>(sample_count), params.sample_retract_dist, params.probe_speed, params.lift_speed);
    gcmd.respond_info(text);
    // Create dummy gcmd with SAMPLES=1
    ph::gc::ParamMap fo_params = gcmd.params();   // dict(gcmd.get_command_parameters())
    fo_params.set("SAMPLES", "1");
    const ph::gc::GCodeCommand fo_gcmd = make_gcode_cmd(printer_.gcode(), std::move(fo_params));
    // Probe bed sample_count times
    ProbeSessionHelper& probe_session = probe.start_probe_session(fo_gcmd);
    int64_t probe_num = 0;
    while (probe_num < sample_count) {
        // Probe position
        probe_session.run_probe(fo_gcmd);
        probe_num += 1;
        // Retract
        pos = toolhead->get_position();
        toolhead->manual_move({std::nullopt, std::nullopt, pos.at(2) + params.sample_retract_dist}, params.lift_speed);
    }
    const std::vector<std::vector<double>> positions = probe_session.pull_probed_results();
    probe_session.end_probe_session();
    // Calculate maximum, minimum and average values: max() and min() keep the first of equal values, as Python's do
    double max_value = positions.at(0).at(2), min_value = positions.at(0).at(2);
    for (const std::vector<double>& p : positions) {
        if (p.at(2) > max_value) max_value = p.at(2);
        if (p.at(2) < min_value) min_value = p.at(2);
    }
    const double range_value = max_value - min_value;
    const double avg_value = calc_probe_z_average(positions, "average").at(2);
    const double median = calc_probe_z_average(positions, "median").at(2);
    // calculate the standard deviation: a plain left-to-right sum of the squares, then the square root as the power 0.5 (probe.py:149-152)
    double deviation_sum = 0.;
    for (const std::vector<double>& p : positions) deviation_sum += pynum::py_pow(p.at(2) - avg_value, 2.0);
    const double sigma = pynum::py_pow(deviation_sum / static_cast<double>(positions.size()), 0.5);
    // Show information
    std::snprintf(text, sizeof text, "probe accuracy results: maximum %.6f, minimum %.6f, range %.6f, average %.6f, median %.6f, standard deviation %.6f", max_value,
                  min_value, range_value, avg_value, median, sigma);
    gcmd.respond_info(text);
    return ph::gc::Step::done();
}

// K/extras/probe.py:159-173: offset == 0 also holds for -0.0, as in Python
ph::gc::Step ProbeCommandHelper::cmd_Z_OFFSET_APPLY_PROBE(ph::gc::GCodeCommand& gcmd) {
    std::shared_ptr<GCodeMove> gcode_move = printer_.lookup_as<GCodeMove>("gcode_move");
    const StatusVal status = gcode_move->get_status(0.0);
    const StatusVal* homing_origin = status.find("homing_origin");
    if (homing_origin == nullptr) throw KcError("KeyError: 'homing_origin'");
    const double offset = homing_origin->items().at(2).as_real();   // .z
    if (offset == 0.) {
        gcmd.respond_info("Nothing to do: Z Offset is 0");
        return ph::gc::Step::done();
    }
    const double z_offset = bound_probe().get_offsets().at(2);
    const double new_calibrate = z_offset - offset;
    char value[512];   // room for one real of any magnitude (at most 313 characters with three decimals)
    std::snprintf(value, sizeof value, "%.3f", new_calibrate);
    gcmd.respond_info(name + ": z_offset: " + value + "\nThe SAVE_CONFIG command will update the printer config file\nwith the above and restart the printer.");
    std::shared_ptr<ConfigFileObject> configfile = printer_.lookup_as<ConfigFileObject>("configfile");
    configfile->set(name, "z_offset", PyVal::str(value));
    return ph::gc::Step::done();
}

// K/extras/probe.py:488-493
std::vector<double> run_single_probe(PrinterProbe& probe, const ph::gc::GCodeCommand& gcmd) {
    ProbeSessionHelper& probe_session = probe.start_probe_session(gcmd);
    probe_session.run_probe(gcmd);
    std::vector<double> pos = probe_session.pull_probed_results().at(0);
    probe_session.end_probe_session();
    return pos;
}

// K/extras/probe.py:367-370
ProbeOffsetsHelper::ProbeOffsetsHelper(Config& config)
    : x_offset(as_real(config.getfloat("x_offset", Dflt(PyVal::real(0.))))),
      y_offset(as_real(config.getfloat("y_offset", Dflt(PyVal::real(0.))))),
      z_offset(as_real(config.getfloat("z_offset"))) {}

// K/extras/probe.py:177-194
HomingViaProbeHelper::HomingViaProbeHelper(Config& config, std::shared_ptr<ProbeEndstopWrapper> mcu_probe) : mcu_probe_(std::move(mcu_probe)) {
    Printer& printer = config.get_printer();
    // register z_virtual_endstop pin
    printer.pins().register_chip("probe", this);
    // register event handlers; K/extras/probe.py:196-200: _handle_mcu_identify adds every stepper of the kinematics that is active on Z to the probe's endstop
    printer.register_event_handler("klippy:mcu_identify", lbl::HomingViaProbeHelperHandleMcuIdentify, [this, &printer](const EventArgs&) {
        std::shared_ptr<ToolHeadImpl> toolhead = printer.lookup_as<ToolHeadImpl>("toolhead");
        for (const std::shared_ptr<McuStepperImpl>& stepper : toolhead->get_kinematics().get_steppers())
            if (stepper->get_stepper_kinematics()->is_active_axis('z')) mcu_probe_->add_stepper(*stepper);
    });
    printer.register_event_handler("homing:homing_move_begin", lbl::HomingViaProbeHelperHandleHomingMoveBegin,
                                   motion_shell_event(lbl::HomingViaProbeHelperHandleHomingMoveBegin, 3));
    printer.register_event_handler("homing:homing_move_end", lbl::HomingViaProbeHelperHandleHomingMoveEnd,
                                   motion_shell_event(lbl::HomingViaProbeHelperHandleHomingMoveEnd, 3));
    printer.register_event_handler("homing:home_rails_begin", lbl::HomingViaProbeHelperHandleHomeRailsBegin,
                                   motion_shell_event(lbl::HomingViaProbeHelperHandleHomeRailsBegin, 3));
    printer.register_event_handler("homing:home_rails_end", lbl::HomingViaProbeHelperHandleHomeRailsEnd,
                                   motion_shell_event(lbl::HomingViaProbeHelperHandleHomeRailsEnd, 3));
    printer.register_event_handler("gcode:command_error", lbl::HomingViaProbeHelperHandleCommandError, [this](const EventArgs&) { _handle_command_error(); });
}

// K/extras/probe.py:217-222: a failure of multi_probe_end is swallowed (the Python logs it under a bare except)
void HomingViaProbeHelper::_handle_command_error() {
    if (multi_probe_pending_) {
        multi_probe_pending_ = false;
        try {
            mcu_probe_->multi_probe_end();
        } catch (const NotPortedError&) {   // D10: a shell is not the bare except, it fails loudly (contract 4.4)
            throw;
        } catch (const std::exception&) {   // "Homing multi-probe end"
        }
    }
}

// K/extras/probe.py:224-229
std::shared_ptr<PinObject> HomingViaProbeHelper::setup_pin(const std::string& pin_type, KcPinParams& params) {
    if (pin_type != "endstop" || params.p.pin != "z_virtual_endstop") throw PinError("Probe virtual endstop only useful as endstop pin");
    if (params.p.invert != 0 || params.p.pullup != 0) throw PinError("Can not pullup/invert probe virtual endstop");
    return mcu_probe_;
}

// K/extras/probe.py:233-267
ProbeSessionHelper::ProbeSessionHelper(Config& config, std::shared_ptr<ProbeEndstopWrapper> mcu_probe)
    : printer_(config.get_printer()),
      mcu_probe_(mcu_probe),
      dummy_gcode_cmd_(make_dummy_gcode_cmd(config.get_printer().gcode())),
      z_position_(read_z_position(config)),
      homing_helper_(config, std::move(mcu_probe)) {
    // configurable probing speeds
    speed_ = as_real(config.getfloat("speed", Dflt(PyVal::real(5.0)), {}, {}, PyNum::real(0.)));
    lift_speed_ = as_real(config.getfloat("lift_speed", Dflt(PyVal::real(speed_)), {}, {}, PyNum::real(0.)));
    // multi-sample support (for improved accuracy)
    sample_count_ = static_cast<int>(as_int(config.getint("samples", Dflt(PyVal::integer(1)), PyNum::integer(1))));
    sample_retract_dist_ = as_real(config.getfloat("sample_retract_dist", Dflt(PyVal::real(2.)), {}, {}, PyNum::real(0.)));
    const std::vector<std::pair<PyVal, PyVal>> atypes = {{PyVal::str("median"), PyVal::str("median")}, {PyVal::str("average"), PyVal::str("average")}};
    samples_result_ = as_str(config.getchoice("samples_result", atypes, Dflt(PyVal::str("average"))));
    samples_tolerance_ = as_real(config.getfloat("samples_tolerance", Dflt(PyVal::real(0.100)), PyNum::real(0.)));
    samples_retries_ = static_cast<int>(as_int(config.getint("samples_tolerance_retries", Dflt(PyVal::integer(0)), PyNum::integer(0))));
    // register event handlers
    config.get_printer().register_event_handler("gcode:command_error", lbl::ProbeSessionHelperHandleCommandError,
                                                [this](const EventArgs&) { _handle_command_error(); });
}

// K/extras/probe.py:563-569: the helper takes the probe and the wrapper's query_endstop (:565-566) once the members are built
PrinterProbe::PrinterProbe(Config& config)
    : mcu_probe_(std::make_shared<ProbeEndstopWrapper>(config)), cmd_helper_(config), probe_offsets_(config), probe_session_(config, mcu_probe_) {
    cmd_helper_.bind(*this);
    cmd_helper_.query_endstop = [mcu_probe = mcu_probe_](double print_time) { return mcu_probe->query_endstop(print_time); };
}

// K/extras/probe.py:570-571
ProbeParams PrinterProbe::get_probe_params(const ph::gc::GCodeCommand* gcmd) const { return probe_session_.get_probe_params(gcmd); }

// K/extras/probe.py:572-573
std::vector<double> PrinterProbe::get_offsets() const { return {probe_offsets_.x_offset, probe_offsets_.y_offset, probe_offsets_.z_offset}; }

// K/extras/probe.py:574-575
StatusVal PrinterProbe::get_status(double eventtime) { return cmd_helper_.get_status(eventtime); }

// K/extras/probe.py:576-577
ProbeSessionHelper& PrinterProbe::start_probe_session(const ph::gc::GCodeCommand& gcmd) { return probe_session_.start_probe_session(gcmd); }

// K/extras/probe.py:579-580
ModulePtr probe_load_config(Printer&, Config& config) { return std::make_shared<PrinterProbe>(config); }

}  // namespace ph::kc
