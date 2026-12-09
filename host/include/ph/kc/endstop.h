// SPDX-License-Identifier: GPL-3.0-only
// The endstop protocol of Klipper (contract 4.12, D1, D5; frozen at HO-0), shared by MCU_endstop (mcu.py:287-353) and ProbeEndstopWrapper (probe.py:501-559):
// a pin object answers as_endstop() with itself, so the rail and the homing code reach it without RTTI (rule 6). A new class of plan 3: its functions are pure.
#pragma once
#include <memory>
#include <optional>
#include <vector>
#include <ph/kc/chips.h>
#include <ph/kc/reactor.h>
namespace ph::kc {
class McuModel; class McuStepper;
class EndstopObject : public PinObject {
public:
    virtual McuModel& get_mcu() = 0;
    virtual void add_stepper(McuStepper& stepper) = 0;
    virtual std::vector<McuStepper*> get_steppers() const = 0;
    virtual std::shared_ptr<Completion> home_start(double print_time, double sample_time, int sample_count, double rest_time, bool triggered = true) = 0;   // mcu.py:322-333
    virtual double home_wait(double home_end_time) = 0;      // :334-347: file mode returns home_end_time
    virtual int query_endstop(double print_time) = 0;        // :348-353: file mode returns 0 (an int, so query_endstops.last_query holds ints, F3 0.10)
    virtual std::optional<double> get_position_endstop() const { return std::nullopt; }   // the wrapper answers z_offset (probe.py:558-559); the rail uses it
    EndstopObject* as_endstop() override { return this; }
    const EndstopObject* as_endstop() const override { return this; }
};
}  // namespace ph::kc
