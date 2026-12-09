// SPDX-License-Identifier: GPL-3.0-only
// units/toolhead.h (owner N): registry name "toolhead", kLabel "ToolHead": what other tracks call in the config phase; contract 4.17.
// Plan 3 (contract 4.11, mva): the run-phase functions. ToolHead already has plan 2 test doubles, so each new function is non-pure with a throwing default
// (the declaration rule of 4.11); ToolHeadImpl overrides every one.
#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <ph/kc/errors.h>
#include <ph/kc/module.h>
#include <ph/kc/reactor.h>
namespace ph::kc {
class ToolHead : public Module {
public:
    static constexpr const char* kLabel = "ToolHead";
    virtual void flush_step_generation() = 0;                                        // toolhead.py:374-377
    virtual void note_step_generation_scan_time(double delay, double old_delay = 0.) = 0;   // :592-599
    virtual double get_last_move_time() = 0;                                         // :378-384 (sends toolhead:sync_print_time through _calc_print_time)
    virtual void register_lookahead_callback(std::function<void(double print_time)> cb) = 0;   // :600-605
    virtual void register_step_generator(std::function<void(double flush_time)> sg) = 0;
    // ---- plan 3 (contract 4.11; toolhead.py line in the comment) ----
    virtual void dwell(double) { throw NotPortedError("ToolHead.dwell", 3); }                                          // :491-494
    virtual void wait_moves() { throw NotPortedError("ToolHead.wait_moves", 3); }                                      // :495-502
    virtual std::vector<double> get_position() { throw NotPortedError("ToolHead.get_position", 3); }                   // :458-459, four elements; the same signature as MoveTransform::get_position, so one override serves both
    virtual void set_position(const std::vector<double>&, const std::vector<int>& = {}) { throw NotPortedError("ToolHead.set_position", 3); }   // :460-467
    virtual void manual_move(const std::vector<std::optional<double>>&, double) { throw NotPortedError("ToolHead.manual_move", 3); }           // :484-490, a nullopt entry keeps the commanded value
    virtual void drip_move(const std::vector<double>&, double, std::shared_ptr<Completion>) { throw NotPortedError("ToolHead.drip_move", 3); }   // :525-551
    virtual void note_mcu_movequeue_activity(double, bool = false) { throw NotPortedError("ToolHead.note_mcu_movequeue_activity", 3); }       // :606-612
    struct BusyInfo { double print_time; double est_print_time; bool lookahead_empty; };
    virtual BusyInfo check_busy(double) { throw NotPortedError("ToolHead.check_busy", 3); }                            // :565-568
    virtual double get_print_time() const { throw NotPortedError("ToolHead.get_print_time", 3); }                      // the attribute toolhead.print_time
    virtual std::vector<double> get_commanded_pos() const { throw NotPortedError("ToolHead.get_commanded_pos", 3); }   // the attribute toolhead.commanded_pos (four elements)
    virtual std::string get_extruder_name() { throw NotPortedError("ToolHead.get_extruder_name", 3); }                 // toolhead.get_extruder().get_name() (exclude_object.py:96; "" for the dummy extruder)
};
}  // namespace ph::kc
