// SPDX-License-Identifier: GPL-3.0-only
// PrinterHoming (contract 4.17, N.4): extras/homing.py:238-243. The constructor runs in the config phase and is real; G28 and the helper methods run after the
// cut. Plan 3 (hom H.11): the homing arithmetic (cartesian.py:81-90, homing.py:55-66, 204-212), multi_complete (:13-23), StepperPosition (:26-42), the
// HomingMove frame (:45-54, 153-159), the Homing state (:162-172) and the guard of G28 (:280-287); H.13: HomingMove::homing_move and calc_toolhead_pos
// (:67-152), Homing::home_rails (:173-236) and PrinterHoming::cmd_G28 (:269-287); PrinterHoming::probing_move (declared by H.12) has its body
// since H.14 (:255-268). PrinterHoming.manual_home (:244-254) is not ported: its only caller, manual_stepper, is not a plan 3 unit. Private to host/src/kc/motion;
// tests reach it through this header.
#pragma once
#include <cstdint>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/config.h>
#include <ph/kc/endstop.h>
#include <ph/kc/errors.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/reactor.h>
#include "ph/gcode_rt/command.h"
#include "rail_impl.h"

namespace ph::kc {

class ToolHeadImpl;

// homing.py:8-10
inline constexpr double HOMING_START_DELAY = 0.001;
inline constexpr double ENDSTOP_SAMPLE_TIME = .000015;
inline constexpr int ENDSTOP_SAMPLE_COUNT = 4;

// The one shared body of every `except self.printer.command_error` site of hom (D9, contract Changes 133): Python's one command_error is two unrelated C++ types,
// so a site catches std::exception and asks this helper for the text: what() of a ph::kc::CommandError, text() of a ph::gc::CommandError, nullopt for any other
// std::exception (the site then rethrows it unchanged). `e` is the exception being handled (std::current_exception() inside the catch block).
inline std::optional<std::string> command_error_text(const std::exception_ptr& e) {
    try {
        std::rethrow_exception(e);
    } catch (const CommandError& err) {
        return std::string(err.what());
    } catch (const ph::gc::CommandError& err) {
        return err.text();
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

// ---- the homing arithmetic ----

// cartesian.py:81-90 (CartKinematics._home_axis up to the home_rails call): homepos and forcepos have four entries, None except at `axis`, where homepos is the
// endstop position and forcepos that position moved 1.5 times the endstop's distance to the far end of the axis range away from the endstop
struct HomeAxisPositions { std::vector<std::optional<double>> forcepos, homepos; };
HomeAxisPositions home_axis_positions(int axis, const HomingInfo& hi, double position_min, double position_max);

// homing.py:204-212 (the retract of Homing.home_rails): axes_d = homepos - startpos, move_d = sqrt(sum of the first three d*d), retract_r = min(1., retract_dist
// / move_d), retractpos = homepos - axes_d * retract_r, startpos (the start of the second homing move) = retractpos - axes_d * retract_r
struct RetractPlan { std::vector<double> retractpos, startpos; };
RetractPlan plan_retract(const std::vector<double>& startpos, const std::vector<double>& homepos, double retract_dist);

// homing.py:55-66 (HomingMove._calc_endstop_rate): move_t = move_d / speed over the first three axes; `steps` holds, per stepper of the endstop in
// get_steppers() order, abs(calc_position_from_coord(startpos) - calc_position_from_coord(movepos)) / get_step_dist(); returns .001 when their maximum is
// <= 0., else move_t / that maximum
double calc_endstop_rate(const std::vector<double>& startpos, const std::vector<double>& movepos, double speed, const std::vector<double>& steps);

// homing.py:13-23: completions[0] itself for a list of one; otherwise a reactor callback that waits for every completion, then one callback per completion that
// completes the first early (with 1) when that completion's result is true; each register_callback writes its E rows (Printer::register_callback)
std::shared_ptr<Completion> multi_complete(Printer& printer, const std::vector<std::shared_ptr<Completion>>& completions);

// ---- StepperPosition and HomingMove ----

// homing.py:26-42: the positions of one stepper of an endstop around a homing or probing move. The stepper of an endstop is an McuStepperImpl (every stepper a
// rail adds to an endstop is one, rail.cpp endstop_add_stepper), so the caller passes the endstop's McuStepper* after a static_cast.
class StepperPosition {
public:
    StepperPosition(McuStepperImpl* stepper, std::string endstop_name);      // :27-33
    std::string stepper_name;
    std::string endstop_name;
    int64_t start_pos = 0;
    std::optional<int64_t> halt_pos, trig_pos;                               // None until note_home_end
    void note_home_end(double trigger_time);                                  // :34-36
    void verify_no_probe_skew(const std::vector<double>& haltpos);           // :37-42
private:
    McuStepperImpl* stepper_;
    double start_cmd_pos_ = 0.;
};

class HomingMove {                                                            // :44-159
public:
    // :46-52: a null toolhead is looked up ("toolhead"; ConfigError "Unknown config object 'toolhead'" when there is none)
    HomingMove(Printer& printer, std::vector<std::pair<EndstopObject*, std::string>> endstops, ToolHeadImpl* toolhead = nullptr);
    std::vector<EndstopObject*> get_mcu_endstops() const;                     // :53-54
    const std::vector<StepperPosition>& stepper_positions() const { return stepper_positions_; }
    // :67-74: kin_spos (a copy) plus offsets[name] * step distance per stepper of the kinematics (in get_steppers() order; 0 for a name offsets lacks), then
    // the first three elements of kin.calc_position and the toolhead position from index 3 on
    std::vector<double> calc_toolhead_pos(std::map<std::string, double> kin_spos, const std::map<std::string, int64_t>& offsets);
    // :75-152: the homing or probing move toward movepos; returns trigpos. Every error ends as one ph::kc::CommandError, the first one found winning
    std::vector<double> homing_move(const std::vector<double>& movepos, double speed, bool probe_pos = false, bool triggered = true, bool check_triggered = true);
    std::optional<std::string> check_no_movement() const;                     // :153-159: nullopt when the start args hold debuginput
private:
    Printer& printer_;
    std::vector<std::pair<EndstopObject*, std::string>> endstops_;
    ToolHeadImpl* toolhead_;
    std::vector<StepperPosition> stepper_positions_;
};

// Plan 3 (contract 4.17, hom): the public part of Homing that other tracks see (homing.py:161-236). gcm's _handle_home_rails_end reads get_axes through the
// object pointer of the event (4.10); the rest is hom-private.
class Homing {
public:
    explicit Homing(Printer& printer);                                        // :163-168: looks up "toolhead"
    void set_axes(std::vector<int> axes);                                     // :169-170
    const std::vector<int>& get_axes() const;                                 // :171-172
    int64_t get_trigger_position(const std::string& stepper_name) const;      // :173-174 (std::out_of_range for a stepper the last home_rails did not move)
    void set_stepper_adjustment(const std::string& stepper_name, double adjustment);   // :175-176: read by home_rails after the home_rails_end event
    // :186-236: homing:home_rails_begin and _end carry (this, &rails) (contract 4.10); the endstops are those of the rails, or the hook's when it is set
    void home_rails(const std::vector<std::shared_ptr<PrinterRail>>& rails, const std::vector<std::optional<double>>& forcepos,
                    const std::vector<std::optional<double>>& movepos);
    // a testing seam (contract Changes 93): when set, home_rails takes its endstop list from the hook instead of rail.get_endstops() (homing.py:195)
    using HomingEndstopsFn = std::function<std::vector<std::pair<EndstopObject*, std::string>>()>;
    void set_endstops_hook(HomingEndstopsFn fn);
private:
    std::vector<double> fill_coord(const std::vector<std::optional<double>>& coord) const;   // :177-183

    Printer& printer_;
    ToolHeadImpl* toolhead_;
    std::vector<int> changed_axes_;
    std::map<std::string, int64_t> trigger_mcu_pos_;                          // :167, filled at the end of home_rails
    std::map<std::string, double> adjust_pos_;                                // :168, emptied before the home_rails_end event
    HomingEndstopsFn endstops_hook_;
};

class PrinterHoming : public Module {
public:
    static constexpr const char* kLabel = "PrinterHoming";
    // the one command G28 (homing.py:238-243)
    explicit PrinterHoming(Printer& printer);
    const char* class_label() const override { return kLabel; }
    // has_get_status stays false: PrinterHoming has no get_status
    // homing.py:269-287: the axes by presence of X, Y, Z in that order (all three when none is given), a new Homing, kin.home inside run_guarded
    void cmd_G28(ph::gc::GCodeCommand& gcmd);
    // homing.py:280-287 (the try of cmd_G28): runs fn; a command error of either C++ type (D9) during shutdown becomes "Homing failed due to printer shutdown",
    // otherwise stepper_enable.motor_off() runs and the same text is thrown again as a ph::kc::CommandError; any other exception passes unchanged
    void run_guarded(const std::function<void()>& fn);
    // homing.py:255-268 (H.14): one HomingMove on {{&mcu_probe, "probe"}}, homing_move(pos, speed, probe_pos true); a command error of either C++ type (D9)
    // during shutdown becomes "Probing failed due to printer shutdown", otherwise its text is thrown again as a ph::kc::CommandError; then "Probe triggered prior
    // to movement" when check_no_movement() is set; returns the trigger position (epos)
    std::vector<double> probing_move(EndstopObject& mcu_probe, const std::vector<double>& pos, double speed);
private:
    Printer& printer_;
};

// the table row's load_config (K/extras/homing.py:289-290)
ModulePtr homing_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
