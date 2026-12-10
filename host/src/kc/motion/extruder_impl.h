// SPDX-License-Identifier: GPL-3.0-only
// PrinterExtruder and ExtruderStepper (contract 4.17, 6.2, N.10): K/kinematics/extruder.py:9-133, 135-285, 305-314. The constructors, ExtruderStepper._handle_connect
// (the step generator and _set_pressure_advance) and update_move_time run in the config phase and are real; the two heater commands run after the cut
// and are shells (D2); check_move, calc_junction, move, SET_PRESSURE_ADVANCE (both forms), SET_EXTRUDER_ROTATION_DISTANCE, SYNC_EXTRUDER_MOTION and ACTIVATE_EXTRUDER are real (plan 3). Private to
// host/src/kc/motion; tests reach it through this header, so every accessor a test names is public here.
#pragma once
#include <memory>
#include <optional>
#include <string>
#include "ph/gcode_rt/command.h"
#include <ph/kc/chelper.h>
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/status.h>
#include <ph/kc/units/heaters.h>
#include "stepper_impl.h"
#include "toolhead_impl.h"

namespace ph::kc {

// K/kinematics/extruder.py:9-133: the stepper of an extruder section (or of an extruder_stepper section: plan 2 builds the first kind only)
class ExtruderStepper {
public:
    // :10-40 in order: the name, pressure_advance and pressure_advance_smooth_time, PrinterStepper, the extruder stepper kinematics, the connect handler, then the
    // mux commands SET_PRESSURE_ADVANCE (first with the value None when the name is "extruder"), SET_EXTRUDER_ROTATION_DISTANCE and SYNC_EXTRUDER_MOTION
    ExtruderStepper(Printer& printer, Config& config);
    ExtruderStepper(const ExtruderStepper&) = delete;                 // the connect handler holds `this`
    ExtruderStepper& operator=(const ExtruderStepper&) = delete;

    const std::string& name() const { return name_; }
    McuStepperImpl& stepper() { return *stepper_; }
    double pressure_advance() const { return pressure_advance_; }
    double smooth_time() const { return pressure_advance_smooth_time_; }
    double config_pa() const { return config_pa_; }
    double config_smooth_time() const { return config_smooth_time_; }
    void handle_connect();                                            // :41-44: register_step_generator(stepper.generate_steps), then _set_pressure_advance
    StatusVal get_status(double eventtime) const;                     // :45-48: {pressure_advance, smooth_time (two reals), motion_queue (None or Str)}
    const std::optional<std::string>& motion_queue() const { return motion_queue_; }
    // :52-65: flush_step_generation first; "" is set_trapq(None) and motion_queue None; a name that is no object or no PrinterExtruder is "'<name>' is not a valid
    // extruder." (printer.command_error); else set_position([last_position, 0., 0.]), the extruder's trapq, and motion_queue the name
    void sync_to_extruder(const std::string& extruder_name);
    // :85-92: the PrinterExtruder of the active extruder; no stepper is "Active extruder does not have a stepper", a stepper on another trapq is "Unable to infer
    // active extruder stepper" (both gcmd.error); then the named body of that extruder's stepper
    void cmd_default_set_pressure_advance(ph::gc::GCodeCommand& gcmd);
    // :93-104: ADVANCE (minval 0.) and SMOOTH_TIME (minval 0., maxval .200), each defaulting to the current value, _set_pressure_advance, then the two %.6f lines
    void cmd_set_pressure_advance(ph::gc::GCodeCommand& gcmd);
    // :106-126: DISTANCE (None when absent): zero is "Rotation distance can not be zero" (gcmd.error); a negative value inverts the original direction; then
    // flush_step_generation, set_rotation_distance and set_dir_inverted. Without it the current distance; the answer is negated when the direction is inverted
    void cmd_set_e_rotation_distance(ph::gc::GCodeCommand& gcmd);
    // :128-132: MOTION_QUEUE (required, may be empty), sync_to_extruder, then "Extruder '<name>' now syncing with '<ename>'"
    void cmd_sync_extruder_motion(ph::gc::GCodeCommand& gcmd);

private:
    void set_pressure_advance(double pressure_advance, double smooth_time);   // :66-83

    Printer& printer_;
    std::string name_;
    double pressure_advance_ = 0.;
    double pressure_advance_smooth_time_ = 0.;
    double config_pa_ = 0.;
    double config_smooth_time_ = 0.;
    std::optional<std::string> motion_queue_;                         // :23 self.motion_queue = None (sync_to_extruder, :52-65, sets it)
    std::shared_ptr<McuStepperImpl> stepper_;
    chelper::StepperKinematics* sk_extruder_ = nullptr;               // owned by the stepper for good (set_stepper_kinematics keeps what it replaces)
};

// K/kinematics/extruder.py:135-285: the hotend heater, the extrusion limits, the extruder trapq and the stepper
class PrinterExtruder : public Module, public MotionExtruder {
public:
    static constexpr const char* kLabel = "PrinterExtruder";
    // :136-186 in order: the heater (load_object heaters, setup_heater "T<n>"), the kinematic reads, the trapq, the stepper when step_pin, dir_pin or rotation_distance
    // is present, then (for the section named "extruder") set_extruder on the toolhead, M104 and M109, then the mux command ACTIVATE_EXTRUDER
    PrinterExtruder(Printer& printer, Config& config, int extruder_num);
    PrinterExtruder(const PrinterExtruder&) = delete;
    PrinterExtruder& operator=(const PrinterExtruder&) = delete;

    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }

    // :188-189 (and the MotionExtruder of N.8): trapq_finalize_moves on the extruder's own queue
    void update_move_time(double flush_time, double clear_history_time) override;
    // :190-195: the heater status, can_extrude, then (when the stepper exists) the stepper status merged in its key order (dict.update)
    StatusVal get_status(double eventtime) override;
    chelper::Trapq* get_trapq() { return &trapq_; }                   // :200-201
    double last_position() const { return last_position_; }
    const std::string& get_name() const override { return name_; }    // :196-197 (contract 4.17: the override of MotionExtruder::get_name)
    std::shared_ptr<Heater> get_heater() const { return heater_; }    // :198-199
    ExtruderStepper* extruder_stepper() const { return extruder_stepper_.get(); }

    double nozzle_diameter() const { return nozzle_diameter_; }
    double filament_area() const { return filament_area_; }
    double max_extrude_ratio() const { return max_extrude_ratio_; }
    double max_e_velocity() const { return max_e_velocity_; }
    double max_e_accel() const { return max_e_accel_; }
    double max_e_dist() const { return max_e_dist_; }
    double instant_corner_v() const { return instant_corner_v_; }

    // :276-284: the active extruder answers "Extruder <name> already active"; otherwise "Activating extruder <name>", flush_step_generation, set_extruder with
    // last_position, then the event extruder:activate_extruder
    void cmd_activate_extruder(ph::gc::GCodeCommand& gcmd);

    // K/kinematics/extruder.py:204-273 (check_move, calc_junction and move are real). Move is the look-ahead queue's move (move.h);
    // the overrides of MotionExtruder (contract 4.17, mve)
    void check_move(Move& move) override;                                     // :204-230: the minimum temp, the extrude-only limits, the extrusion errors
    double calc_junction(const Move& prev_move, const Move& move) override;   // :231-235: (instant_corner_v / abs(diff_r)) ** 2 when the extrusion ratio changes, else move.max_cruise_v2
    void move(double print_time, Move& move) override;                        // :236-250: trapq_append on the extruder trapq, then last_position

private:
    Printer& printer_;
    std::string name_;
    double last_position_ = 0.;
    std::shared_ptr<Heater> heater_;
    double nozzle_diameter_ = 0.;
    double filament_area_ = 0.;
    double max_extrude_ratio_ = 0.;
    double max_e_velocity_ = 0.;
    double max_e_accel_ = 0.;
    double max_e_dist_ = 0.;
    double instant_corner_v_ = 0.;
    chelper::Trapq trapq_;                                            // declared before the stepper: the stepper's kinematics reference it and die first
    std::unique_ptr<ExtruderStepper> extruder_stepper_;
};

// the late hook `extruder` (extruder.py:305-314; klippy.py:124-125): PrinterExtruder(config.getsection(section), i) and add_object, for extruder, extruder1, ...
void extruder_add_printer_objects(Printer& printer, Config& config);

}  // namespace ph::kc
