// SPDX-License-Identifier: GPL-3.0-only
// The macro store: Klipper's GCodeMacro (gcode_macro.py:127-206) for every [gcode_macro X] section, with the
// template context (PrinterGCodeMacro.create_template_context, 94-125) and SET_GCODE_VARIABLE.
// A macro's variables are kept as engine values; a render shares them with the template (an own list or dict
// changed in place stays changed, even when the render then fails), while printer["gcode_macro X"] is a copy taken
// at the first access of a render (the whole variable dict, gcode_macro.py:33).
#pragma once
#include "ph/gcode_rt/limits.h"
#include "ph/gcode_rt/runtime.h"
#include "ph/gcode_rt/status.h"

#include <kjinja/kjinja.h>
#include <kjinja/kjinja_rt.h>

#include <deque>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ph::gc {

struct MacroSpec {
    std::string section;  // "gcode_macro NAME", as written
    std::string gcode;
    // (name without the "variable_" prefix, raw literal text), in config order
    std::vector<std::pair<std::string, std::string>> variables;
    std::optional<std::string> rename_existing;
    std::string description = "G-Code macro";
};

struct DelayedSpec {
    std::string section;
    std::string gcode;
    double initial_duration = 0.0;
};

struct MacroState {
    std::string section;
    std::string name;   // the second word of the section as written (the SET_GCODE_VARIABLE MACRO= value)
    std::string alias;  // name upper-cased: the command
    std::optional<std::string> rename_existing;
    std::string description;
    KjTemplate tpl;
    std::vector<std::pair<std::string, jinja::value>> vars;      // current values, config order
    std::vector<std::pair<std::string, jinja::value>> defaults;  // a deep copy of vars at the last snapshot of defaults
    bool in_script = false;
    // py_repr of vars at the last snapshot (a `vars` event lists what differs from it)
    std::vector<std::pair<std::string, std::string>> last_reprs;
};

// One [delayed_gcode NAME] section (delayed_gcode.py): a template and a timer
struct DelayedState {
    std::string section;
    std::string name;  // the second word of the section as written (the UPDATE_DELAYED_GCODE ID= value)
    KjTemplate tpl;
    double duration = 0.0;
    bool inside_timer = false, repeat = false;
    int handle = -1;  // the TimerList handle, from klippy:ready on
};

// Compiles each (name, source) once, so the gate (Task 19) does not compile a template per scenario.
// What the renders of a MacroStore needed, for the differential tool (gcode_rt_diff): the maxima over every macro and
// timer render, and the section that held each maximum (the first to reach it). Optional; see set_render_stats.
struct RenderStats {
    uint64_t max_steps = 0;
    int max_depth = 0;
    size_t max_output = 0;  // characters of rendered text, before the output cap is applied
    std::string steps_section, depth_section, output_section;
};

class TemplateCache {
public:
    // throws std::runtime_error like KjTemplate::compile (failures are not cached)
    const KjTemplate& get(const std::string& name, const std::string& source);

private:
    std::map<std::pair<std::string, std::string>, KjTemplate> map_;
};

class MacroStore {
public:
    // Installs the status provider of "gcode_macro <section>" objects on `status`. `rt` and `status` must outlive the
    // store, and the store must outlive every command it registered.
    MacroStore(GCodeRuntime& rt, StatusRegistry& status, TemplateCache* cache = nullptr);
    ~MacroStore();
    MacroStore(const MacroStore&) = delete;
    MacroStore& operator=(const MacroStore&) = delete;

    // GCodeMacro.__init__ in Klipper's order; throws ConfigError. With rename_existing the take-over runs at
    // connect (rt.on_connect), so a rename of a missing command is a ConfigError of rt.connect().
    void load_macro(const MacroSpec& spec);
    // DelayedGcode.__init__ (delayed_gcode.py:11-24) in its order; throws ConfigError. The timer is registered with
    // rt.timers() at klippy:ready, with waketime host.now() + initial_duration (kNever when that is 0).
    void load_delayed(const DelayedSpec& spec);
    const DelayedState* find_delayed(const std::string& section) const;
    // by_section: section -> {variable -> literal text}. Replaces the default and the current value (adds the
    // variable when it does not exist) and takes the snapshots of the defaults and of the `vars` events anew.
    // Throws std::runtime_error for an unknown section or a bad literal.
    void apply_overrides(const std::map<std::string, std::map<std::string, std::string>>& by_section);
    MacroState* find(const std::string& section);
    const MacroState* find(const std::string& section) const;
    // Every later render adds its steps, depth and output size to *stats (nullptr: off). The pointer must outlive the
    // store's renders.
    void set_render_stats(RenderStats* stats) { stats_ = stats; }
    // sections in load order
    std::vector<std::string> sections() const;
    // py_repr of every variable, in order; empty for an unknown section
    std::vector<std::pair<std::string, std::string>> variable_reprs(const std::string& section) const;
    // py_repr of the defaults (the state after load_macro / apply_overrides), in order
    std::vector<std::pair<std::string, std::string>> default_reprs(const std::string& section) const;

private:
    Step run(MacroState& m, GCodeCommand& gcmd);
    Step set_variable(MacroState& m, GCodeCommand& gcmd);
    void timer_event(DelayedState& d, double eventtime, TimerList::Finished finished);
    Step update_delayed(DelayedState& d, GCodeCommand& gcmd);
    void snapshot_vars(MacroState& m);
    void take_snapshots(MacroState& m);

    GCodeRuntime& rt_;
    StatusRegistry& status_;
    TemplateCache* cache_;
    RenderStats* stats_ = nullptr;
    std::deque<MacroState> states_;  // stable addresses: handlers capture a MacroState*
    std::map<std::string, MacroState*> by_section_;
    std::deque<DelayedState> delayed_;
};

}  // namespace ph::gc
