// SPDX-License-Identifier: GPL-3.0-only
// The command tables of Klipper's GCodeDispatch (gcode.py:114-188, 306-316): the ready table, the base
// (not-ready) table, take/put for rename_existing and Python takeovers, and mux commands.
// Documented deviation: the name rule for non-traditional commands is ASCII-only (Python's isalnum()
// and upper() also accept Unicode letters).
#pragma once
#include "ph/gcode_rt/step.h"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ph::gc {

struct Entry {
    Handler fn;
    bool extended = false;  // non-traditional name: the dispatcher calls reparse_extended() first
    // gcode.py:144: the help is registered when desc is not None, so an empty string is a help text (HELP lists
    // the command with nothing after the colon); std::nullopt is a command without help (not listed)
    std::optional<std::string> help;
};

class CommandRegistry {
public:
    CommandRegistry() = default;
    CommandRegistry(const CommandRegistry&) = delete;
    CommandRegistry& operator=(const CommandRegistry&) = delete;

    // GCodeDispatch.is_traditional_gcode
    static bool is_traditional(std::string_view cmd);

    // throws ConfigError "gcode command X already registered" / "Can't register 'x' as it is an invalid name"
    void register_command(const std::string& name, Handler fn, bool when_not_ready = false,
                          std::optional<std::string> help = std::nullopt);
    // register_command(name, None): erases the name from both tables, returns the READY entry (with its help)
    std::optional<Entry> take_command(const std::string& name);
    // register_command(name, prev) for an entry taken earlier: same checks, never when_not_ready
    void put_command(const std::string& name, Entry e);
    // Called after each change with op "register" (register_command, which the first register_mux_command of a command also reaches), "take"
    // (take_command, also when nothing was there) or "put" (put_command), and the command name. A throwing call is not reported.
    void set_listener(std::function<void(const char* op, const std::string& name)> fn) { listener_ = std::move(fn); }
    void register_mux_command(const std::string& cmd, const std::string& key, std::optional<std::string> value,
                              Handler fn, std::optional<std::string> help = std::nullopt);

    // searches the active table
    const Entry* find(const std::string& name) const;
    void set_ready(bool ready) { ready_flag_ = ready; }
    bool ready() const { return ready_flag_; }
    // names in the active table, sorted
    std::vector<std::string> names() const;
    // the same names in Python dict order: the order of registration, where a name that was taken and registered
    // again counts from its new registration (status_commands, gcode.py:167-172, iterates gcode_handlers)
    std::vector<std::string> names_in_order() const;

private:
    struct Mux {
        std::string key;
        std::map<std::optional<std::string>, Handler> values;
    };
    void insert(const std::string& name, Entry e, bool when_not_ready);
    Step run_mux(const std::string& cmd, GCodeCommand& gcmd);

    std::map<std::string, Entry> ready_table_, base_table_;
    std::map<std::string, uint64_t> ready_seq_, base_seq_;  // registration number of every name in each table
    uint64_t seq_ = 0;
    std::map<std::string, Mux> mux_;  // keyed by the ORIGINAL command name, never erased
    std::function<void(const char*, const std::string&)> listener_;
    bool ready_flag_ = false;
};

}  // namespace ph::gc
