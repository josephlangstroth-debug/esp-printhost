// SPDX-License-Identifier: GPL-3.0-only
// ExcludeObject (contract 6.2, N.12): K/extras/exclude_object.py:11-302. The constructor (the gcode_move load, the two event handlers, the state, the four commands)
// and the klippy:connect handler (the toolhead lookup) run in the config phase; the state of _reset_state, _reset_file (the virtual_sdcard:reset_file handler),
// the four command bodies, the object definitions and get_status run after the cut and are ported (plan 3, B.14). The move transform (_register_transform, the
// rest of _unregister_transform, get_position, move) is installed at command time only and is B.15's: _register_transform is still a shell (D2).
// Private to host/src/kc/motion; tests reach it through this header, so every accessor a test names is public here.
#pragma once
#include <optional>
#include <string>
#include <vector>
#include "ph/gcode_rt/command.h"
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/status.h>
#include <ph/kc/units/gcode_move.h>

namespace ph::kc {

class ExcludeObject : public Module {
public:
    static constexpr const char* kLabel = "ExcludeObject";
    // :12-36 in order: the gcode_move load (a load_object row of its own), klippy:connect, virtual_sdcard:reset_file, _reset_state, then the four commands
    explicit ExcludeObject(Config& config);
    ExcludeObject(const ExcludeObject&) = delete;                           // the handlers hold `this`
    ExcludeObject& operator=(const ExcludeObject&) = delete;
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    // :172-178: {objects (a List of Dicts), excluded_objects (a List of Str), current_object (Str or None)}
    StatusVal get_status(double eventtime) override;

    // :59-60: the klippy:connect handler. lookup_object('toolhead'): a ConfigError when there is none.
    void handle_connect();
    ModulePtr toolhead() const { return toolhead_; }                        // null until the connect handler has run

private:
    // Python's _name methods, without the leading underscore (the convention of this directory: _handle_connect is handle_connect)
    void register_transform();                                              // :38-57: B.15 (a shell here)
    void unregister_transform();                                            // :62-73: only the first statement here (B.15 completes it)
    void reset_state();                                                     // :75-79
    void reset_file();                                                      // :81-83: the virtual_sdcard:reset_file handler
    void add_object_definition(StatusVal definition);                       // :273-275: a stable sort by name
    void exclude_object(const std::string& name);                           // :277-281
    void unexclude_object(const std::string& name);                         // :283-288
    void list_objects(const ph::gc::GCodeCommand& gcmd) const;              // :290-295
    void list_excluded_objects(const ph::gc::GCodeCommand& gcmd) const;     // :297-299

    Printer& printer_;
    ModulePtr toolhead_;
    MoveTransform* next_transform_ = nullptr;                               // :20; nothing sets it before B.15
    StatusVal objects_ = StatusVal::list();                                 // :76: the definitions, each a Dict
    std::vector<std::string> excluded_objects_;                             // :77
    std::optional<std::string> current_object_;                             // :78: nullopt is None
    bool in_excluded_region_ = false;                                       // :79 (B.15's move reads it)
};

// the table row's load_config (K/extras/exclude_object.py:301-302)
ModulePtr exclude_object_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
