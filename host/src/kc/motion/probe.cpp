// SPDX-License-Identifier: GPL-3.0-only
// PrinterProbe and its helpers (contract 6.2, N.6): extras/probe.py:38-82, 112-173, 176-267, 366-372, 488-493, 501-580. See probe_impl.h.
#include "probe_impl.h"
#include "homing_impl.h"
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

// K/extras/probe.py:527, 534: toolhead.get_position()[:3] != start_pos[:3] (slices of up to three elements, compared element by element)
bool xyz_changed(const std::vector<double>& now, const std::vector<double>& start) {
    const size_t n = std::min<size_t>(3, now.size());
    if (n != std::min<size_t>(3, start.size())) return true;
    for (size_t i = 0; i < n; i++)
        if (now[i] != start[i]) return true;
    return false;
}

// K/extras/probe.py:208-209, 213-214: mcu_probe in [es for rail in rails for es, name in rail.get_endstops()] (identity)
bool rails_hold(const std::vector<std::shared_ptr<PrinterRail>>& rails, const PinObject* mcu_probe) {
    for (const std::shared_ptr<PrinterRail>& rail : rails)
        for (const std::pair<std::shared_ptr<PinObject>, std::string>& es : rail->get_endstops())
            if (es.first.get() == mcu_probe) return true;
    return false;
}

// the HomingMove* of a homing:homing_move_begin or _end event (contract 4.10); KcError when the event carries none
HomingMove* hmove_of(const EventArgs& args, const char* event) {
    if (args.object == nullptr) throw KcError(std::string(event) + " without a HomingMove object");
    return static_cast<HomingMove*>(args.object);
}

// the rails of a homing:home_rails_begin or _end event (object2, contract 4.10); KcError when the event carries none
const std::vector<std::shared_ptr<PrinterRail>>& rails_of(const EventArgs& args, const char* event) {
    if (args.object2 == nullptr) throw KcError(std::string(event) + " without a rails list");
    return *static_cast<const std::vector<std::shared_ptr<PrinterRail>>*>(args.object2);
}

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

// K/extras/probe.py:502-523: the templates through the handle (contract 4.11), the inner endstop through as_endstop() (contract 4.12, no cast)
ProbeEndstopWrapper::ProbeEndstopWrapper(Config& config) : printer_(config.get_printer()) {
    position_endstop_ = as_real(config.getfloat("z_offset"));
    stow_on_each_sample_ = as_bool(config.getboolean("deactivate_on_each_sample", Dflt(PyVal::boolean(true))));
    std::shared_ptr<PrinterGCodeMacro> gcode_macro = printer_.load_as<PrinterGCodeMacro>(config, "gcode_macro", lbl::ProbeEndstopWrapperInit);
    activate_gcode_ = gcode_macro->load_template_handle(config, "activate_gcode", std::string());
    deactivate_gcode_ = gcode_macro->load_template_handle(config, "deactivate_gcode", std::string());
    // create an "endstop" object to handle the probe pin
    mcu_endstop_ = printer_.pins().setup_pin("endstop", as_str(config.get("pin")));
    endstop_ = mcu_endstop_ ? mcu_endstop_->as_endstop() : nullptr;
    if (endstop_ == nullptr) throw KcError("ProbeEndstopWrapper: the endstop object of this pin type is not supported");
}

void ProbeEndstopWrapper::add_stepper(McuStepper& stepper) { endstop_->add_stepper(stepper); }

std::vector<McuStepper*> ProbeEndstopWrapper::get_steppers() const { return endstop_->get_steppers(); }

std::optional<double> ProbeEndstopWrapper::get_position_endstop() const { return position_endstop_; }

McuModel& ProbeEndstopWrapper::get_mcu() { return endstop_->get_mcu(); }

// K/extras/probe.py:519-521: the inner endstop's home_start, home_wait and query_endstop
std::shared_ptr<Completion> ProbeEndstopWrapper::home_start(double print_time, double sample_time, int sample_count, double rest_time, bool triggered) {
    return endstop_->home_start(print_time, sample_time, sample_count, rest_time, triggered);
}

double ProbeEndstopWrapper::home_wait(double home_end_time) { return endstop_->home_wait(home_end_time); }

int ProbeEndstopWrapper::query_endstop(double print_time) { return endstop_->query_endstop(print_time); }

// K/extras/probe.py:524-530
void ProbeEndstopWrapper::_raise_probe() {
    std::shared_ptr<ToolHead> toolhead = printer_.lookup_as<ToolHead>("toolhead");
    const std::vector<double> start_pos = toolhead->get_position();
    deactivate_gcode_->run_gcode_from_command();
    if (xyz_changed(toolhead->get_position(), start_pos)) throw CommandError("Toolhead moved during probe deactivate_gcode script");
}

// K/extras/probe.py:531-537
void ProbeEndstopWrapper::_lower_probe() {
    std::shared_ptr<ToolHead> toolhead = printer_.lookup_as<ToolHead>("toolhead");
    const std::vector<double> start_pos = toolhead->get_position();
    activate_gcode_->run_gcode_from_command();
    if (xyz_changed(toolhead->get_position(), start_pos)) throw CommandError("Toolhead moved during probe activate_gcode script");
}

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

// K/extras/probe.py:547-549
std::vector<double> ProbeEndstopWrapper::probing_move(const std::vector<double>& pos, double speed) {
    return printer_.lookup_as<PrinterHoming>("homing")->probing_move(*this, pos, speed);
}

// K/extras/probe.py:550-554
void ProbeEndstopWrapper::probe_prepare(HomingMove*) {
    if (multi_ == Multi::Off || multi_ == Multi::First) {
        _lower_probe();
        if (multi_ == Multi::First) multi_ = Multi::On;
    }
}

// K/extras/probe.py:555-557
void ProbeEndstopWrapper::probe_finish(HomingMove*) {
    if (multi_ == Multi::Off) _raise_probe();
}

EndstopObject& ProbeEndstopWrapper::mcu_endstop() { return *endstop_; }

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
                                   [this](const EventArgs& args) { _handle_homing_move_begin(hmove_of(args, "homing:homing_move_begin")); });
    printer.register_event_handler("homing:homing_move_end", lbl::HomingViaProbeHelperHandleHomingMoveEnd,
                                   [this](const EventArgs& args) { _handle_homing_move_end(hmove_of(args, "homing:homing_move_end")); });
    printer.register_event_handler("homing:home_rails_begin", lbl::HomingViaProbeHelperHandleHomeRailsBegin,
                                   [this](const EventArgs& args) { _handle_home_rails_begin(rails_of(args, "homing:home_rails_begin")); });
    printer.register_event_handler("homing:home_rails_end", lbl::HomingViaProbeHelperHandleHomeRailsEnd,
                                   [this](const EventArgs& args) { _handle_home_rails_end(rails_of(args, "homing:home_rails_end")); });
    printer.register_event_handler("gcode:command_error", lbl::HomingViaProbeHelperHandleCommandError, [this](const EventArgs&) { _handle_command_error(); });
}

// K/extras/probe.py:201-203
void HomingViaProbeHelper::_handle_homing_move_begin(HomingMove* hmove) {
    const std::vector<EndstopObject*> endstops = hmove->get_mcu_endstops();
    const EndstopObject* self = mcu_probe_.get();
    if (std::find(endstops.begin(), endstops.end(), self) != endstops.end()) mcu_probe_->probe_prepare(hmove);
}

// K/extras/probe.py:204-206
void HomingViaProbeHelper::_handle_homing_move_end(HomingMove* hmove) {
    const std::vector<EndstopObject*> endstops = hmove->get_mcu_endstops();
    const EndstopObject* self = mcu_probe_.get();
    if (std::find(endstops.begin(), endstops.end(), self) != endstops.end()) mcu_probe_->probe_finish(hmove);
}

// K/extras/probe.py:207-211
void HomingViaProbeHelper::_handle_home_rails_begin(const std::vector<std::shared_ptr<PrinterRail>>& rails) {
    if (rails_hold(rails, mcu_probe_.get())) {
        mcu_probe_->multi_probe_begin();
        multi_probe_pending_ = true;
    }
}

// K/extras/probe.py:212-216
void HomingViaProbeHelper::_handle_home_rails_end(const std::vector<std::shared_ptr<PrinterRail>>& rails) {
    const bool held = rails_hold(rails, mcu_probe_.get());
    if (multi_probe_pending_ && held) {
        multi_probe_pending_ = false;
        mcu_probe_->multi_probe_end();
    }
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
