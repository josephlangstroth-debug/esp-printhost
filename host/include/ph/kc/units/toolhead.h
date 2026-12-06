// SPDX-License-Identifier: GPL-3.0-only
// units/toolhead.h (owner N): registry name "toolhead", kLabel "ToolHead": what other tracks call in the config phase; contract 4.17.
#pragma once
#include <functional>
#include <ph/kc/module.h>
namespace ph::kc {
class ToolHead : public Module {
public:
    static constexpr const char* kLabel = "ToolHead";
    virtual void flush_step_generation() = 0;                                        // toolhead.py:374-377
    virtual void note_step_generation_scan_time(double delay, double old_delay = 0.) = 0;   // :592-599
    virtual double get_last_move_time() = 0;                                         // :378-384 (sends toolhead:sync_print_time through _calc_print_time)
    virtual void register_lookahead_callback(std::function<void(double print_time)> cb) = 0;   // :600-605
    virtual void register_step_generator(std::function<void(double flush_time)> sg) = 0;
};
}  // namespace ph::kc
