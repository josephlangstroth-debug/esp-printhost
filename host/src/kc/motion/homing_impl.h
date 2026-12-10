// SPDX-License-Identifier: GPL-3.0-only
// PrinterHoming (contract 4.17, N.4): extras/homing.py:238-243. The constructor runs in the config phase and is real; G28 and the helper methods (manual_home,
// probing_move, cmd_G28) run after the cut and are shells (D2). Private to host/src/kc/motion; tests reach it through this header.
#pragma once
#include <exception>
#include <optional>
#include <string>
#include <vector>
#include <ph/kc/config.h>
#include <ph/kc/errors.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include "ph/gcode_rt/command.h"

namespace ph::kc {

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

class PrinterHoming : public Module {
public:
    static constexpr const char* kLabel = "PrinterHoming";
    // the one command G28 (homing.py:238-243)
    explicit PrinterHoming(Printer& printer);
    const char* class_label() const override { return kLabel; }
    // has_get_status stays false: PrinterHoming has no get_status
};

// Plan 3 (contract 4.17, hom): the public part of Homing that other tracks see (homing.py:161-236). gcm's _handle_home_rails_end reads get_axes through the
// object pointer of the event (4.10); the rest (set_axes, home_rails, trigger_mcu_pos, adjust_pos) is hom-private. Stubs of T0.7 in homing_move.cpp.
class Homing {
public:
    const std::vector<int>& get_axes() const;                                 // :170-171
};
class HomingMove;                                                             // :44-152 (homing_move, probing_move), hom-private

// the table row's load_config (K/extras/homing.py:289-290)
ModulePtr homing_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
