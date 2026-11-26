// SPDX-License-Identifier: GPL-3.0-only
// Test kit: the effects table (host/tools/ratos_oracle/effects.json) and its interpreter, the C++ twin of
// effects.py. A recorder applies the ops listed for the command name it SEES (GCodeCommand::command()) to a small
// status tree. The two interpreters are cross-checked by replaying the committed effects_matrix golden.
#pragma once
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/step.h"
#include "stream.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace ph::gc::testkit {

struct EffectsTable {
    // Throws std::runtime_error on a bad file, an unknown op or wait kind, or a script op that is not last.
    static EffectsTable load(const std::string& path);
    json constants = json::object();
    json commands = json::object();  // name -> array of ops, in file order
    bool has(const std::string& cmd) const;
    const json* ops(const std::string& cmd) const;  // nullptr when the command has no entry
    std::vector<std::string> names() const;         // in table order
    // adds or replaces entries (same validation as load)
    void add_extra(const json& commands);
};

struct EffectsState {
    json status = json::object();
    std::map<std::string, json> saved;
    static EffectsState from_ctx(const json& ctx_printer);  // a deep copy, no saved states
};

struct EffectResult {
    json fx = json::object();  // path -> new value (final value per path, position of the first write)
    std::optional<std::string> script;
    bool script_catch = false;
    std::optional<Wait::Kind> wait;  // the last wait op, if any (the table has at most one per command)
};

// The ops of effects.py, applied in order. Throws CommandError (a failing op or parameter); the ops before it stay
// applied. A command name with no entry applies nothing.
EffectResult apply_effects(const EffectsTable&, EffectsState&, GCodeCommand&);

// Leaf paths "a/b/c" whose value in `after` differs from `before` (or is new), sorted by path. An empty object
// is a leaf, an array is a leaf, so is a {"__tuple__": [...]} tag. Equality is Python's !=, so 5 and 5.0 are the
// same value here (the golden `final.status` is built that way).
json status_diff(const json& before, const json& after);

}  // namespace ph::gc::testkit
