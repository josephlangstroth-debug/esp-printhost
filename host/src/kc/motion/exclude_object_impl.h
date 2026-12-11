// SPDX-License-Identifier: GPL-3.0-only
// ExcludeObject (contract 6.2, N.12): K/extras/exclude_object.py:11-302. The constructor (the gcode_move load, the two event handlers, the state, the four commands)
// and the klippy:connect handler (the toolhead lookup) run in the config phase; the state of _reset_state, _reset_file (the virtual_sdcard:reset_file handler),
// the four command bodies, the object definitions and get_status run after the cut and are ported (plan 3, B.14). The move transform (_register_transform,
// _unregister_transform, get_position, move and its four helpers) is installed at command time only (the first EXCLUDE_OBJECT that excludes) and is ported too
// (plan 3, B.15).
// Private to host/src/kc/motion; tests reach it through this header, so every accessor a test names is public here.
#pragma once
#include <map>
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

class ExcludeObject : public Module, public MoveTransform {
public:
    static constexpr const char* kLabel = "ExcludeObject";
    // :12-36 in order: the gcode_move load (a load_object row of its own), klippy:connect, virtual_sdcard:reset_file, _reset_state, then the four commands
    explicit ExcludeObject(Config& config);
    ExcludeObject(const ExcludeObject&) = delete;                           // the handlers hold `this`, and gcode_move holds it as a transform
    ExcludeObject& operator=(const ExcludeObject&) = delete;
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    // :172-178: {objects (a List of Dicts), excluded_objects (a List of Str), current_object (Str or None)}
    StatusVal get_status(double eventtime) override;

    // :59-60: the klippy:connect handler. lookup_object('toolhead'): a ConfigError when there is none.
    void handle_connect();
    ModulePtr toolhead() const { return toolhead_; }                        // null until the connect handler has run

    // the move transform; only called while it is registered (next_transform_ set)
    std::vector<double> get_position() override;                            // :94-99: the next transform's position plus the extrusion offset
    void move(const std::vector<double>& newpos, double speed) override;    // :180-193

private:
    // Python's _name methods, without the leading underscore (the convention of this directory: _handle_connect is handle_connect)
    void register_transform();                                              // :38-57
    void unregister_transform();                                            // :62-73
    void reset_state();                                                     // :75-79
    void reset_file();                                                      // :81-83: the virtual_sdcard:reset_file handler
    std::vector<double>& get_extrusion_offsets();                           // :85-92: the entry of the current extruder, created as [0,0,0,0]
    void normal_move(const std::vector<double>& newpos, double speed);      // :101-142
    void ignore_move(const std::vector<double>& newpos, double speed);      // :144-151
    void move_into_excluded_region(const std::vector<double>& newpos, double speed);   // :153-155
    void move_from_excluded_region(const std::vector<double>& newpos, double speed);   // :157-165
    bool test_in_excluded_region() const;                                   // :167-170
    void add_object_definition(StatusVal definition);                       // :273-275: a stable sort by name
    void exclude_object(const std::string& name);                           // :277-281
    void unexclude_object(const std::string& name);                         // :283-288
    void list_objects(const ph::gc::GCodeCommand& gcmd) const;              // :290-295
    void list_excluded_objects(const ph::gc::GCodeCommand& gcmd) const;     // :297-299

    Printer& printer_;
    ModulePtr toolhead_;
    MoveTransform* next_transform_ = nullptr;                               // :20
    std::vector<double> last_position_extruded_{0., 0., 0., 0.};            // :21
    std::vector<double> last_position_excluded_{0., 0., 0., 0.};            // :22
    StatusVal objects_ = StatusVal::list();                                 // :76: the definitions, each a Dict
    std::vector<std::string> excluded_objects_;                             // :77
    std::optional<std::string> current_object_;                             // :78: nullopt is None
    bool in_excluded_region_ = false;                                       // :79
    // set by _register_transform (:48-53)
    std::map<std::string, std::vector<double>> extrusion_offsets_;          // :48: extruder name -> [x, y, z, e]
    double max_position_extruded_ = 0.;                                     // :49
    double max_position_excluded_ = 0.;                                     // :50
    double extruder_adj_ = 0.;                                              // :51
    int initial_extrusion_moves_ = 5;                                       // :52
    std::vector<double> last_position_{0., 0., 0., 0.};                     // :53
    double last_speed_ = 0.;                                                // :182 (never read, as in Python)
    bool was_excluded_at_start_ = false;                                    // :202 (never read, as in Python)
};

// the table row's load_config (K/extras/exclude_object.py:301-302)
ModulePtr exclude_object_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
