// SPDX-License-Identifier: GPL-3.0-only
// The two tests of the plan 3 skeleton (contract 3.1, 3.6, 9 T0.7 item 5, Changes 107, 116, 117): p4t0_skeleton_links is a link guard over every public
// function of contract 4.1-4.18 that is declared and defined (a declaration without a definition fails the link, never the run); p4t0_status_val_kinds pins
// the pieces T0.7 implements and freezes at HO-0 (StatusVal, the two gcode_args.h helpers, the Module::get_status default, the 95 motion labels and the
// working default of PrinterGCodeMacro::load_template_handle).
#include "../kctest.h"
#include "p4_testenv.h"
#include "ph/gcode_rt/command.h"
#include "../../../src/kc/io/heaters.h"
#include "../../../src/kc/motion/extruder_impl.h"
#include "../../../src/kc/motion/homing_impl.h"
#include "../../../src/kc/motion/kinematics_impl.h"
#include "../../../src/kc/motion/manual_probe_impl.h"
#include "../../../src/kc/motion/move.h"
#include "../../../src/kc/motion/probe_impl.h"
#include "../../../src/kc/motion/probe_points_impl.h"
#include "../../../src/kc/motion/py_json.h"
#include "../../../src/kc/motion/rail_impl.h"
#include "../../../src/kc/motion/stepper_impl.h"
#include "../../../src/kc/motion/toolhead_impl.h"
#include <ph/kc/chan_json.h>
#include <ph/kc/chan_s.h>
#include <ph/kc/chan_t.h>
#include <ph/kc/chelper.h>
#include <ph/kc/configfile.h>
#include <ph/kc/dictionary.h>
#include <ph/kc/endstop.h>
#include <ph/kc/errors.h>
#include <ph/kc/gcode_args.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/probe_model.h>
#include <ph/kc/pynum.h>
#include <ph/kc/run.h>
#include <ph/kc/status.h>
#include <ph/kc/units/gcode_macro.h>
#include <ph/kc/units/heaters.h>
#include <ph/kc/units/stepper.h>
#include <ph/kc/units/stepper_enable.h>
#include <ph/kc/units/toolhead.h>
#include <ph/kc/units/tuning_tower.h>
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ph::kc;

// stores p in a volatile sink of its own type, so that the compiler keeps the reference and the linker must resolve it (Changes 117); [[maybe_unused]]
// because g++ 15 reports a volatile static that is only written as set-but-unused (-Werror)
template <class P> void keep(P p) { [[maybe_unused]] static P volatile sink; sink = p; }

// One entry per public function of contract 4.1-4.18 that is declared and defined, in the order of the sections; a virtual or overloaded name carries its
// pointer type explicitly. Not here: pure functions (no definition), constructors other than Move's (no address; Move's is reached through a thunk), the
// four C functions of kc_libm.h (num defines them, Changes 116) and the private functions, which the stubs of their public callers link.
void skeleton_table() {
    // 4.1 StatusVal
    keep(&StatusVal::none); keep(&StatusVal::boolean); keep(&StatusVal::integer); keep(&StatusVal::real); keep(&StatusVal::str); keep(&StatusVal::list);
    keep(&StatusVal::dict); keep(&StatusVal::coord); keep(&StatusVal::kind); keep(&StatusVal::is_coord); keep(&StatusVal::push); keep(&StatusVal::set);
    keep(&StatusVal::items); keep(&StatusVal::entries); keep(&StatusVal::find); keep(&StatusVal::as_bool); keep(&StatusVal::as_int); keep(&StatusVal::as_real);
    keep(&StatusVal::as_str);
    // 4.2 Module
    keep<StatusVal (Module::*)(double)>(&Module::get_status);
    // 4.3 Printer, Recorders
    keep(&Printer::run); keep(&Printer::end_kind); keep(&Printer::write_s_record); keep(&Recorders::new_sink);
    // 4.4 GCodeDispatch, GCodeIo
    keep<bool (GCodeDispatch::*)() const>(&GCodeDispatch::has_get_status); keep<StatusVal (GCodeDispatch::*)(double)>(&GCodeDispatch::get_status);
    keep(&GCodeDispatch::is_printer_ready); keep(&GCodeDispatch::get_mutex); keep(&GCodeDispatch::process_commands); keep(&GCodeDispatch::run_script_from_command);
    keep(&GCodeDispatch::run_script); keep(&GCodeDispatch::create_gcode_command); keep(&GCodeDispatch::request_restart);
    keep(&GCodeIo::process_data); keep(&GCodeIo::is_processing_data); keep(&GCodeIo::pending_count);
    // 4.5 SLog, TapeLog, the chelper tape slot
    keep(&chan::SLog::record); keep(&chan::SLog::enable); keep(&chan::SLog::enabled); keep(&chan::SLog::size); keep(&chan::SLog::lines); keep(&chan::SLog::write_jsonl);
    keep(&chan::TapeLog::begin); keep(&chan::TapeLog::enabled); keep(&chan::TapeLog::event); keep(&chan::TapeLog::gline); keep(&chan::TapeLog::call);
    keep(&chan::TapeLog::call_i); keep(&chan::TapeLog::call_d); keep(&chan::TapeLog::call_new); keep(&chan::TapeLog::size); keep(&chan::TapeLog::lines);
    keep(&chan::TapeLog::write_jsonl);
    keep(&chan::TapeLog::Arg::i); keep(&chan::TapeLog::Arg::u); keep(&chan::TapeLog::Arg::ch); keep(&chan::TapeLog::Arg::d); keep(&chan::TapeLog::Arg::h);
    keep(&chan::TapeLog::Arg::bytes); keep(&chan::TapeLog::Arg::u32s); keep(&chan::TapeLog::Arg::dbls); keep(&chan::TapeLog::Arg::handles); keep(&chan::TapeLog::Arg::buf);
    keep(&chelper::set_tape_log); keep(&chelper::tape_log);
    // 4.6 run
    keep(&run_scenario); keep(&parse_cli);
    // 4.7 gcode_args.h
    keep(&get_float_opt); keep(&get_float_int_minval);
    // 4.8 chan_json.h
    keep(&chan::json_status);
    // 4.9 ConfigFileObject
    keep<StatusVal (ConfigFileObject::*)(double)>(&ConfigFileObject::get_status); keep(&ConfigFileObject::set); keep(&ConfigFileObject::remove_section);
    keep(&ConfigFileObject::save_config_pending);
    // 4.11 units/: ToolHead, McuStepper, EnableTracking, PrinterStepperEnable, Heater, PrinterHeaters, TextTemplate, PrinterGCodeMacro; HeatersUnit
    keep<void (ToolHead::*)(double)>(&ToolHead::dwell); keep<void (ToolHead::*)()>(&ToolHead::wait_moves);
    keep<std::vector<double> (ToolHead::*)()>(&ToolHead::get_position);
    keep<void (ToolHead::*)(const std::vector<double>&, const std::vector<int>&)>(&ToolHead::set_position);
    keep<void (ToolHead::*)(const std::vector<std::optional<double>>&, double)>(&ToolHead::manual_move);
    keep<void (ToolHead::*)(const std::vector<double>&, double, std::shared_ptr<Completion>)>(&ToolHead::drip_move);
    keep<void (ToolHead::*)(double, bool)>(&ToolHead::note_mcu_movequeue_activity); keep<ToolHead::BusyInfo (ToolHead::*)(double)>(&ToolHead::check_busy);
    keep<double (ToolHead::*)() const>(&ToolHead::get_print_time); keep<std::vector<double> (ToolHead::*)() const>(&ToolHead::get_commanded_pos);
    keep<std::string (ToolHead::*)()>(&ToolHead::get_extruder_name);
    keep<int (McuStepper::*)() const>(&McuStepper::get_oid);
    keep<void (EnableTracking::*)(double)>(&EnableTracking::motor_enable); keep<void (EnableTracking::*)(double)>(&EnableTracking::motor_disable);
    keep<void (PrinterStepperEnable::*)()>(&PrinterStepperEnable::motor_off);
    keep<void (PrinterStepperEnable::*)(const std::string&, bool)>(&PrinterStepperEnable::motor_debug_enable);
    keep<StatusVal (Heater::*)(double)>(&Heater::get_status); keep<bool (Heater::*)() const>(&Heater::can_extrude); keep<void (Heater::*)(double)>(&Heater::set_temp);
    keep<void (PrinterHeaters::*)(double)>(&PrinterHeaters::turn_off_all_heaters);
    keep<const std::string& (TextTemplate::*)() const>(&TextTemplate::text); keep<void (TextTemplate::*)()>(&TextTemplate::run_gcode_from_command);
    keep<std::shared_ptr<GCodeTemplate> (PrinterGCodeMacro::*)(Config&, const std::string&, const std::optional<std::string>&)>(&PrinterGCodeMacro::load_template_handle);
    keep<void (HeatersUnit::*)(double)>(&HeatersUnit::turn_off_all_heaters);
    // 4.12 PinObject, EndstopObject, McuModel, McuTrsync, TriggerDispatch, McuEndstop, McuDigitalOut, ProbeEndstopWrapper
    keep<EndstopObject* (PinObject::*)()>(&PinObject::as_endstop); keep<const EndstopObject* (PinObject::*)() const>(&PinObject::as_endstop);
    keep<std::optional<double> (EndstopObject::*)() const>(&EndstopObject::get_position_endstop);
    keep<EndstopObject* (EndstopObject::*)()>(&EndstopObject::as_endstop); keep<const EndstopObject* (EndstopObject::*)() const>(&EndstopObject::as_endstop);
    keep<StatusVal (McuModel::*)(double)>(&McuModel::get_status); keep(&McuModel::raw_send);
    keep(&McuTrsync::start); keep(&McuTrsync::set_home_end_time); keep(&McuTrsync::stop);
    keep(&TriggerDispatch::start); keep(&TriggerDispatch::wait_end); keep(&TriggerDispatch::stop);
    keep<std::shared_ptr<Completion> (McuEndstop::*)(double, double, int, double, bool)>(&McuEndstop::home_start);
    keep<double (McuEndstop::*)(double)>(&McuEndstop::home_wait); keep<int (McuEndstop::*)(double)>(&McuEndstop::query_endstop);
    keep(&McuDigitalOut::set_digital);
    keep<McuModel& (ProbeEndstopWrapper::*)()>(&ProbeEndstopWrapper::get_mcu); keep<void (ProbeEndstopWrapper::*)(McuStepper&)>(&ProbeEndstopWrapper::add_stepper);
    keep<std::vector<McuStepper*> (ProbeEndstopWrapper::*)() const>(&ProbeEndstopWrapper::get_steppers);
    keep<std::optional<double> (ProbeEndstopWrapper::*)() const>(&ProbeEndstopWrapper::get_position_endstop);
    keep<std::shared_ptr<Completion> (ProbeEndstopWrapper::*)(double, double, int, double, bool)>(&ProbeEndstopWrapper::home_start);
    keep<double (ProbeEndstopWrapper::*)(double)>(&ProbeEndstopWrapper::home_wait); keep<int (ProbeEndstopWrapper::*)(double)>(&ProbeEndstopWrapper::query_endstop);
    // 4.13 Dictionary
    keep(&Dictionary::typed_constants); keep(&Dictionary::build_versions);
    // 4.14 the probe seam
    keep(&make_probe_model);
    // 4.15 pynum
    keep(&pynum::py_tan); keep(&pynum::py_acos); keep(&pynum::py_degrees); keep(&pynum::py_radians); keep(&pynum::py_isclose);
    // 4.17 Move (the constructor through a thunk), LookAheadQueue, MotionExtruder, DummyExtruder, PrinterExtruder, ToolHeadImpl, CartKinematics, McuStepperImpl,
    // PrinterRail, Homing, ProbePointsHelper, verify_no_manual_probe
    keep(+[](ToolHeadImpl& th) { Move m(th, {0., 0., 0., 0.}, {0., 0., 0., 0.}, 0.); (void)m; });
    keep(&Move::limit_speed); keep(&Move::limit_next_junction_speed); keep(&Move::move_error); keep(&Move::calc_junction); keep(&Move::set_junction);
    keep(&LookAheadQueue::reset); keep(&LookAheadQueue::add_move); keep(&LookAheadQueue::flush); keep(&LookAheadQueue::empty);
    keep<void (MotionExtruder::*)(Move&)>(&MotionExtruder::check_move); keep<double (MotionExtruder::*)(const Move&, const Move&)>(&MotionExtruder::calc_junction);
    keep<void (MotionExtruder::*)(double, Move&)>(&MotionExtruder::move); keep<const std::string& (MotionExtruder::*)() const>(&MotionExtruder::get_name);
    keep<void (DummyExtruder::*)(Move&)>(&DummyExtruder::check_move); keep<double (DummyExtruder::*)(const Move&, const Move&)>(&DummyExtruder::calc_junction);
    keep<void (DummyExtruder::*)(double, Move&)>(&DummyExtruder::move); keep<const std::string& (DummyExtruder::*)() const>(&DummyExtruder::get_name);
    keep<void (PrinterExtruder::*)(Move&)>(&PrinterExtruder::check_move); keep<double (PrinterExtruder::*)(const Move&, const Move&)>(&PrinterExtruder::calc_junction);
    keep<void (PrinterExtruder::*)(double, Move&)>(&PrinterExtruder::move); keep<const std::string& (PrinterExtruder::*)() const>(&PrinterExtruder::get_name);
    keep<void (ToolHeadImpl::*)(double)>(&ToolHeadImpl::dwell); keep<void (ToolHeadImpl::*)()>(&ToolHeadImpl::wait_moves);
    keep<std::vector<double> (ToolHeadImpl::*)()>(&ToolHeadImpl::get_position);
    keep<void (ToolHeadImpl::*)(const std::vector<double>&, const std::vector<int>&)>(&ToolHeadImpl::set_position);
    keep<void (ToolHeadImpl::*)(const std::vector<std::optional<double>>&, double)>(&ToolHeadImpl::manual_move);
    keep<void (ToolHeadImpl::*)(const std::vector<double>&, double, std::shared_ptr<Completion>)>(&ToolHeadImpl::drip_move);
    keep<void (ToolHeadImpl::*)(double, bool)>(&ToolHeadImpl::note_mcu_movequeue_activity); keep<ToolHead::BusyInfo (ToolHeadImpl::*)(double)>(&ToolHeadImpl::check_busy);
    keep<double (ToolHeadImpl::*)() const>(&ToolHeadImpl::get_print_time); keep<std::vector<double> (ToolHeadImpl::*)() const>(&ToolHeadImpl::get_commanded_pos);
    keep<std::string (ToolHeadImpl::*)()>(&ToolHeadImpl::get_extruder_name);
    keep<void (ToolHeadImpl::*)(const std::vector<double>&, double)>(&ToolHeadImpl::move); keep(&ToolHeadImpl::limit_next_junction_speed);
    keep<StatusVal (ToolHeadImpl::*)(double)>(&ToolHeadImpl::get_status);
    keep(&CartKinematics::calc_position); keep(&CartKinematics::set_position); keep(&CartKinematics::note_z_not_homed); keep(&CartKinematics::check_move);
    keep(&CartKinematics::get_status); keep(&CartKinematics::home_axis); keep(&CartKinematics::home);
    keep(&McuStepperImpl::set_position); keep(&McuStepperImpl::get_past_mcu_position); keep(&McuStepperImpl::mcu_to_commanded_position);
    keep(&McuStepperImpl::calc_position_from_coord); keep(&McuStepperImpl::is_active_axis); keep(&McuStepperImpl::units_in_radians);
    keep(&McuStepperImpl::set_rotation_distance); keep(&McuStepperImpl::get_rotation_distance); keep(&McuStepperImpl::set_dir_inverted);
    keep(&McuStepperImpl::get_dir_inverted); keep(&McuStepperImpl::set_stepper_kinematics_borrowed);
    keep(&PrinterRail::set_position); keep(&PrinterRail::get_commanded_position); keep(&PrinterRail::calc_position_from_coord);
    keep(&Homing::get_axes);
    keep(&ProbePointsHelper::set_finalize_callback); keep(&ProbePointsHelper::start_probe);
    keep(&verify_no_manual_probe);
    // 4.18 py_json.h
    keep(&py_json_loads); keep(&py_json_dumps);
}

// a module without a get_status body: the Module default answers (contract 4.2)
struct T0Mod : Module {
    const char* class_label() const override { return "T0Mod"; }
};

// a PrinterGCodeMacro whose load_template returns the text given to its constructor; load_template_handle is the working default (Changes 107)
struct T0Macro : PrinterGCodeMacro {
    explicit T0Macro(std::string text) : text_(std::move(text)) {}
    const char* class_label() const override { return PrinterGCodeMacro::kLabel; }
    std::string load_template(Config&, const std::string&, const std::optional<std::string>& = std::nullopt) override { return text_; }
    std::string text_;
};

// the what() of a ph::gc::CommandError thrown by f, "" when none is thrown
template <class F> std::string gc_error_of(F f) {
    try { f(); } catch (const ph::gc::CommandError& e) { return e.text(); }
    return std::string();
}

}  // namespace

KC_TEST(p4t0_skeleton_links) {
    skeleton_table();   // a link guard only (Changes 117): nothing about the pointers or the number of entries is asserted
}

KC_TEST(p4t0_status_val_kinds) {
    StatusVal d = StatusVal::dict();
    d.set("b", StatusVal::integer(1)).set("a", StatusVal::real(1.0)).set("b", StatusVal::integer(2));
    KC_CHECK_EQ(d.entries().size(), 2u); KC_CHECK_EQ(d.entries()[0].first, std::string("b"));     // set of an existing key keeps its place
    KC_CHECK_EQ(d.find("b")->as_int(), int64_t{2}); KC_CHECK_EQ(d.find("zz") == nullptr, true);
    KC_CHECK_EQ(d.find("a")->kind() == StatusVal::Kind::Float, true);                              // an Int 0 and a Float 0.0 are different kinds
    KC_CHECK_EQ(StatusVal::integer(0).kind() == StatusVal::Kind::Int && StatusVal::boolean(true).kind() == StatusVal::Kind::Bool, true);
    StatusVal c = StatusVal::coord(1, 2, 3, 4);
    KC_CHECK_EQ(c.is_coord() && c.kind() == StatusVal::Kind::List && c.items().size() == 4 && c.items()[3].kind() == StatusVal::Kind::Float, true);
    KC_CHECK_EQ(StatusVal::list().is_coord(), false);
    bool threw = false; try { StatusVal::integer(1).as_str(); } catch (const std::logic_error&) { threw = true; } KC_CHECK_EQ(threw, true);
    threw = false; try { StatusVal::str("x").push(StatusVal::none()); } catch (const std::logic_error&) { threw = true; } KC_CHECK_EQ(threw, true);

    // (i) the two helpers of gcode_args.h (contract 4.7) on a command built directly
    ph::gc::ParamMap params; params.set("RETRACT_SPEED", "0");
    ph::gc::GCodeCommand cmd("SET_RETRACTION", "SET_RETRACTION RETRACT_SPEED=0", params, false, {});
    KC_CHECK_EQ(get_float_opt(cmd, "RETRACT_LENGTH").has_value(), false);                                   // absent: None
    { std::optional<double> v = get_float_opt(cmd, "RETRACT_SPEED"); KC_CHECK_EQ(v.has_value(), true); KC_CHECK_BITS_EQ(v.value_or(-1.), 0.0); }
    KC_CHECK_EQ(gc_error_of([&] { get_float_opt(cmd, "RETRACT_SPEED", 1.); }), std::string("Error on 'SET_RETRACTION RETRACT_SPEED=0': RETRACT_SPEED must have minimum of 1.0"));
    KC_CHECK_EQ(gc_error_of([&] { get_float_opt(cmd, "RETRACT_SPEED", {}, {}, 0.); }), std::string("Error on 'SET_RETRACTION RETRACT_SPEED=0': RETRACT_SPEED must be above 0.0"));
    KC_CHECK_EQ(gc_error_of([&] { get_float_int_minval(cmd, "RETRACT_SPEED", 20., 1); }),
                std::string("Error on 'SET_RETRACTION RETRACT_SPEED=0': RETRACT_SPEED must have minimum of 1"));   // the int bound prints as an int
    KC_CHECK_BITS_EQ(get_float_int_minval(cmd, "RETRACT_LENGTH", -5., 1), -5.0);                            // absent: the default, unchecked
    KC_CHECK_BITS_EQ(get_float_int_minval(cmd, "RETRACT_SPEED", 20., 0), 0.0);                              // at the bound: passes

    // (ii) the throwing default of Module::get_status (contract 4.2)
    {
        T0Mod m; std::string site; int plan = 0;
        try { m.get_status(0.); } catch (const NotPortedError& e) { site = e.site; plan = e.plan; }
        KC_CHECK_EQ(site, std::string("T0Mod.get_status")); KC_CHECK_EQ(plan, 3);
    }

    // (iii) the motion labels: 95, pairwise distinct (contract 4.16)
    KC_CHECK_EQ(std::size(lbl::kLabelsMotion), 95u);
    {
        std::vector<std::string> labels(std::begin(lbl::kLabelsMotion), std::end(lbl::kLabelsMotion));
        std::sort(labels.begin(), labels.end());
        KC_CHECK_EQ(std::adjacent_find(labels.begin(), labels.end()) == labels.end(), true);
        KC_CHECK_EQ(std::binary_search(labels.begin(), labels.end(), std::string("ToolHead._priming_handler")), true);
    }

    // (iv) the working default of PrinterGCodeMacro::load_template_handle (Changes 107)
    {
        TestPrinter tp(""); TestRoot r = tp.root("[sec]\nopt: 1\n");
        T0Macro abc("abc"); std::shared_ptr<GCodeTemplate> h = abc.load_template_handle(r.cfg, "opt");
        KC_CHECK_EQ(h != nullptr, true);
        if (h) {
            KC_CHECK_EQ(h->text(), std::string("abc"));
            std::string site; int plan = 0;
            try { h->run_gcode_from_command(); } catch (const NotPortedError& e) { site = e.site; plan = e.plan; }
            KC_CHECK_EQ(site, std::string("GCodeTemplate.run_gcode_from_command")); KC_CHECK_EQ(plan, 4);
        }
        T0Macro empty(""); std::shared_ptr<GCodeTemplate> e = empty.load_template_handle(r.cfg, "opt", std::string());
        bool threw = true;
        if (e) { try { e->run_gcode_from_command(); threw = false; } catch (const std::exception&) {} }
        KC_CHECK_EQ(e != nullptr && e->text().empty() && !threw, true);                                      // the empty text runs nothing
    }
}
