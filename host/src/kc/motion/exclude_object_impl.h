// SPDX-License-Identifier: GPL-3.0-only
// ExcludeObject (contract 6.2, N.12): K/extras/exclude_object.py:11-60, 301-302. The constructor (the gcode_move load, the two event handlers, the four commands)
// and the klippy:connect handler (the toolhead lookup) run in the config phase and are real; the move transform is installed at command time only, so the
// transform methods, the state of _reset_state, _reset_file and the command bodies are plan 3's and are shells (D2). Private to host/src/kc/motion; tests reach it
// through this header, so every accessor a test names is public here.
#pragma once
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>

namespace ph::kc {

class ExcludeObject : public Module {
public:
    static constexpr const char* kLabel = "ExcludeObject";
    // :12-36 in order: the gcode_move load (a load_object row of its own), klippy:connect, virtual_sdcard:reset_file, then the four commands
    explicit ExcludeObject(Config& config);
    ExcludeObject(const ExcludeObject&) = delete;                           // the connect handler holds `this`
    ExcludeObject& operator=(const ExcludeObject&) = delete;
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }

    // :59-60: the klippy:connect handler. lookup_object('toolhead'): a ConfigError when there is none.
    void handle_connect();
    ModulePtr toolhead() const { return toolhead_; }                        // null until the connect handler has run

private:
    Printer& printer_;
    ModulePtr toolhead_;
};

// the table row's load_config (K/extras/exclude_object.py:301-302)
ModulePtr exclude_object_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
