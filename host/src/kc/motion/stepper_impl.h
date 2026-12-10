// SPDX-License-Identifier: GPL-3.0-only
// McuStepperImpl (contract 4.17, N.2): stepper.MCU_stepper (K/stepper.py:20-234). The constructor, the config callback, the position arithmetic, the
// kinematics and trapq bookkeeping and generate_steps run in the config phase and are real; the methods that run after the cut are shells (D2).
// Private to host/src/kc/motion; tests reach it through this header, so every accessor a test names is public here.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/chelper.h>
#include <ph/kc/chips.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/stepper.h>

namespace ph::kc {

class McuStepperImpl : public McuStepper {
public:
    // K/stepper.py:21-54 in order: step distance, the chip of the step pin, create_oid, the config callback, the dir-pin chip check (ConfigError
    // "Stepper dir pin must be on same mcu as step pin", after the oid and the callback are taken), StepCompress(oid) with the dir inversion,
    // register_stepqueue, the klippy:connect handler.
    McuStepperImpl(Printer& printer, const std::string& name, KcPinParams& step_pin, KcPinParams& dir_pin, double rotation_dist, double steps_per_rotation,
                   std::optional<double> step_pulse_duration, bool units_in_radians = false);
    ~McuStepperImpl() override;
    McuStepperImpl(const McuStepperImpl&) = delete;              // the config callback and the connect handler hold `this`
    McuStepperImpl& operator=(const McuStepperImpl&) = delete;

    // ---- McuStepper (K/stepper.py:55-70) ----
    std::string get_name(bool short_name = false) const override;
    McuModel& get_mcu() const override;
    void setup_default_pulse_duration(double pulse_duration, bool step_both_edge) override;
    std::pair<double, bool> get_pulse_duration() const override;   // a None duration is 0.0 (none is read before the TMC sets it)
    int get_oid() const override;                                  // K/stepper.py:106-107 (contract 4.11): mcu's endstop and trsync read it through McuStepper&

    double step_dist() const;
    int oid() const;

    // ---- kinematics and trapq (K/stepper.py:70-73, 167-177, 206-229) ----
    void setup_itersolve_cartesian(char axis);                     // setup_itersolve with cartesian_stepper_alloc: no old kinematics
    void setup_itersolve_extruder();                               // extruder_stepper_alloc
    chelper::StepperKinematics* get_stepper_kinematics();
    // K/stepper.py:167-176: installs the new kinematics (kept alive in the stepper for good, the input shaper needs the replaced one) and returns the replaced one
    chelper::StepperKinematics* set_stepper_kinematics(std::unique_ptr<chelper::StepperKinematics> sk);
    // the same body for a kinematics the stepper already owns (InputShaper.connect puts the original back); std::logic_error for any other pointer
    chelper::StepperKinematics* set_stepper_kinematics(chelper::StepperKinematics* already_owned);
    chelper::Trapq* get_trapq() const;
    chelper::Trapq* set_trapq(chelper::Trapq* tq);                 // returns the old one
    void add_active_callback(std::function<void(double)> cb);
    size_t active_callback_count() const;
    void generate_steps(double flush_time);                        // StepperError "Internal error in stepcompress" on a non-zero result

    // ---- position arithmetic, real (K/stepper.py:144-162) ----
    double get_commanded_position() const;
    int64_t get_mcu_position(std::optional<double> cmd_pos = std::nullopt) const;
    void set_mcu_position(int64_t mcu_pos);

    // ---- shells (plan 3) ----
    void set_position(const std::vector<double>& coord);
    int64_t get_past_mcu_position(double print_time);
    double mcu_to_commanded_position(int64_t mcu_pos);
    // ---- plan 3 (contract 4.17, mvk; stepper.py lines): NotPortedError("MCU_stepper.<fn>", 3) stubs of T0.7 ----
    double calc_position_from_coord(const std::vector<double>& coord);           // :128-131 (itersolve_calc_position_from_coord)
    bool is_active_axis(char axis);                                              // :231-234
    bool units_in_radians() const;                                               // :61-63
    void set_rotation_distance(double rotation_dist);                            // :112-117 (rows of 5.2 for the tape)
    std::pair<double, int64_t> get_rotation_distance() const;                    // :110-111: (rotation_dist, steps_per_rotation); K/kinematics/extruder.py:121 reads both and ignores the second
    void set_dir_inverted(bool invert_dir);                                      // :120-127: stepcompress_set_invert_sdir, then send_event("stepper:set_dir_inverted")
    std::pair<bool, bool> get_dir_inverted() const;                              // :118-119: (invert_dir, orig_invert_dir)
    chelper::StepperKinematics* set_stepper_kinematics_borrowed(chelper::StepperKinematics& sk);   // F2 0.10: installs a kinematics the stepper does not own (ForceMove's shared one) and returns the replaced one; the previous (owned) one is put back with the existing set_stepper_kinematics(already_owned)

private:
    struct Alive { McuStepperImpl* self; };                        // what the config callback holds: it must not outlive a stepper that failed to construct or was destroyed
    void build_config();                                           // K/stepper.py:74-105
    void query_mcu_position();                                     // K/stepper.py:188-203: returns at once in file mode
    chelper::StepperKinematics* install(chelper::StepperKinematics* sk);   // the body of K/stepper.py:167-176 once sk is owned
    chelper::StepperKinematics& kinematics() const;                // KcError when none is set up yet

    Printer& printer_;
    std::string name_;
    double rotation_dist_;
    double steps_per_rotation_;
    std::optional<double> step_pulse_duration_;
    bool units_in_radians_;
    double step_dist_;
    std::shared_ptr<Alive> alive_;
    McuModel* mcu_;
    int oid_;
    std::string step_pin_;
    int invert_step_;
    std::string dir_pin_;
    int invert_dir_;
    int orig_invert_dir_;
    bool step_both_edge_ = false;
    bool req_step_both_edge_ = false;
    double mcu_position_offset_ = 0.;
    std::optional<uint32_t> reset_cmd_tag_;
    std::optional<QueryCommand> get_position_cmd_;
    std::vector<std::function<void(double)>> active_callbacks_;
    chelper::StepCompress stepcompress_;                           // after oid_: StepCompress(oid); its address is what the McuModel keeps
    std::vector<std::unique_ptr<chelper::StepperKinematics>> kinematics_;   // never dropped
    chelper::StepperKinematics* sk_ = nullptr;
    chelper::Trapq* trapq_ = nullptr;
};

}  // namespace ph::kc
