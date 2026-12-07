// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <map>
#include <memory>
#include <optional>
#include <string>
#include "ph/gcode_rt/registry.h"
#include "ph/gcode_rt/runtime.h"
#include "ph/gcode_rt/status.h"
#include <ph/kc/module.h>
namespace ph::kc {
class GCodeDispatch : public Module {      // registry name "gcode"; wraps ph::gc::GCodeRuntime and its RuntimeHost (K channel, Reactor clock, Printer state text)
public:
    static constexpr const char* kLabel = "GCodeDispatch";
    // GCodeDispatch.__init__: (1) printer.register_event_handler klippy:ready, klippy:shutdown, klippy:disconnect with owners
    // GCodeDispatch._handle_ready, ._handle_shutdown, ._handle_disconnect (old rows 1-3); (2) construct the GCodeRuntime (its 8 builtins register with no row), install the
    // A7 listener; (3) write the 8 `gcode_cmd register` rows M110 M112 M115 RESTART FIRMWARE_RESTART ECHO STATUS HELP with owners GCodeDispatch.cmd_<NAME> (old rows 4-11).
    // _handle_ready body: runtime().set_ready() (the K row "// Klipper state: Ready"); _handle_shutdown: runtime().shutdown(msg); _handle_disconnect: NotPortedError plan 4.
    explicit GCodeDispatch(Printer& printer);
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }                 // gcode.py:165 (the body is plan 4's)
    ph::gc::GCodeRuntime& runtime();
    ph::gc::CommandRegistry& registry();
    ph::gc::StatusRegistry& status();
    // gcode.py:122-146. The E row is written AFTER a successful registration, owner = the label of fn. Errors: the library's ConfigError texts as kc::ConfigError.
    void register_command(const std::string& cmd, const char* owner, ph::gc::Handler fn, bool when_not_ready = false,
                          std::optional<std::string> desc = std::nullopt);
    // register_command(cmd, None): erases cmd from both tables and returns the READY entry (nullopt: nobody had it). E row `unregister`, owner = the label of the
    // removed handler, or null when nobody had it. The label is remembered for the put_command that follows.
    std::optional<ph::gc::Entry> take_command(const std::string& cmd);
    // register_command(cmd, prev) with a taken entry (never when_not_ready); E row `register`, owner = the label of the entry that was taken.
    void put_command(const std::string& cmd, ph::gc::Entry e);
    // gcode.py:147-162: the first value of a key registers cmd (E row `register`, owner "<anon>": the Python registers a lambda); later values add no row.
    void register_mux_command(const std::string& cmd, const std::string& key, std::optional<std::string> value, ph::gc::Handler fn,
                              std::optional<std::string> desc = std::nullopt);
    void respond_raw(const std::string& text);                        // K channel (the RuntimeHost)
    void respond_info(const std::string& msg, bool log = true);
    // Registrations made INSIDE ph_gcode_rt calls (MacroStore::load_macro and load_delayed register aliases, muxes and the renames) reach the E log through the A7 listener.
    // The four wrappers above (register_command, take_command, put_command, register_mux_command) write their own row and MUTE the listener (a depth counter) while they
    // call the registry, so a direct registration writes exactly one `gcode_cmd` row; the listener serves only registrations made inside library calls.
    // An OwnerScope sets the owner label the listener uses for every `register` or `put` it sees until the scope ends (GCodeMacro.cmd around load_macro, ...);
    // set_name_label fixes a label for one command name for good (SET_GCODE_VARIABLE and UPDATE_DELAYED_GCODE: "<anon>").
    class OwnerScope {
    public:
        OwnerScope(GCodeDispatch& g, const char* label); ~OwnerScope();
    private:
        OwnerScope(const OwnerScope&) = delete; OwnerScope& operator=(const OwnerScope&) = delete;
        GCodeDispatch& g_; const char* prev_;
    };
    void set_name_label(const std::string& cmd, const char* label);
private:                                   // private members only: the interface above is frozen
    class Host;                            // the private RuntimeHost (cpp)
    struct Mute;                           // depth counter that silences the listener while a wrapper calls the registry (cpp)
    void handle_ready(); void handle_shutdown(); void handle_disconnect();
    void row_register(const std::string& cmd, const char* owner);   // E row `register`; remembers the label of cmd
    void row_take(const std::string& cmd);                          // E row `unregister` with the label remembered for cmd (null: none); remembers it for the next put
    void row_put(const std::string& cmd);                           // E row `register` with the label of the most recent take, whatever the names (null: none)
    void on_listener(const char* op, const std::string& name);      // the A7 listener (4.16)
    Printer& printer_;
    std::unique_ptr<ph::gc::RuntimeHost> host_;                      // declared before runtime_: the runtime keeps a reference to it
    std::unique_ptr<ph::gc::GCodeRuntime> runtime_;
    ph::gc::StatusRegistry status_;        // what status() hands to the macro store of the misc track
    int mute_ = 0;                         // wrappers inside the library: the listener only counts
    int muted_registers_ = 0;              // `register` ops the listener saw while muted (the first register_mux_command of a command)
    const char* scope_label_ = nullptr;    // OwnerScope
    std::map<std::string, const char*> labels_;   // cmd -> the label of the handler now registered
    std::map<std::string, const char*> fixed_;    // set_name_label
    const char* taken_label_ = nullptr;    // the label the most recent take remembered (null: none), used up by the next put whatever its name
};
class GCodeIo : public Module {            // registry name "gcode_io"; a shell in plan 2 (the fd, chunking and the EOF restart are plan 4)
public:
    static constexpr const char* kLabel = "GCodeIO";
    explicit GCodeIo(Printer& printer);    // registers klippy:ready and klippy:shutdown with owners GCodeIO._handle_ready, GCodeIO._handle_shutdown (old rows 12-13); both bodies empty
    const char* class_label() const override { return kLabel; }
};
}
