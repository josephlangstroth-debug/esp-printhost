// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/registry.h"
#include "ph/gcode_rt/runtime.h"
#include "ph/gcode_rt/status.h"
#include <ph/kc/module.h>
#include <ph/kc/reactor.h>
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
    bool has_get_status() const override { return true; }                 // gcode.py:165 (the body is the run track's, 4.4)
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
    // ---- plan 3 (contract 4.4): the kc-owned dispatch loop (D1, D9, D20, D21) ----
    StatusVal get_status(double eventtime) override;        // gcode.py:165-172: {"commands": {name: {"help": text} or {}}} in registry().names_in_order() order of the ACTIVE table (ready table; base table after a shutdown), help from Entry::help.
                                                             // Computed at the call: it equals Python's stored snapshot because `register_command` rebuilds that at every registration and unregistration (gcode.py:129, 146) as `_handle_ready` and `_handle_shutdown` do (:180, :187)
    bool is_printer_ready() const;                           // GCodeDispatch.is_printer_ready: set by _handle_ready, cleared by _handle_shutdown
    Mutex& get_mutex();                                      // gcode.py:231: the Reactor mutex made in the constructor (reactor.mutex())
    // gcode.py:191-225: the one dispatch site. Lines are the elements of script.split('\n') (a trailing empty element is a line).
    void process_commands(const std::vector<std::string>& lines, bool need_ack = true);
    void run_script_from_command(const std::string& script); // gcode.py:226-227: process_commands(split(script), false), no mutex (the caller is a handler)
    void run_script(const std::string& script);              // gcode.py:228-230: the same under Mutex::Guard
    // gcode.py:233-234: need_ack false, respond_raw into this dispatcher; NOT a counted line (probe.py:128, 237, 478; bed_mesh.py:319)
    ph::gc::GCodeCommand create_gcode_command(const std::string& command, const std::string& commandline, ph::gc::ParamMap params);
    void request_restart(const std::string& result);         // gcode.py:331-340
    // gcode.py:182-183: the K row "// Klipper state: Disconnect" (respond_info, log false); a handler of klippy:disconnect, no longer a shell
    // (private) handle_disconnect()
private:                                   // private members only: the interface above is frozen
    class Host;                            // the private RuntimeHost (cpp)
    struct Mute;                           // depth counter that silences the listener while a wrapper calls the registry (cpp)
    void handle_ready(); void handle_shutdown(); void handle_disconnect();
    void row_register(const std::string& cmd, const char* owner);   // E row `register`; remembers the label of cmd
    void row_take(const std::string& cmd);                          // E row `unregister` with the label remembered for cmd (null: none); remembers it for the next put
    void row_put(const std::string& cmd);                           // E row `register` with the label of the most recent take, whatever the names (null: none)
    void on_listener(const char* op, const std::string& name);      // the A7 listener (4.16)
    // the counted line of the loop (contract 4.4, D20): valid from begin_line until end_line uses it up
    struct Token { bool valid = false; int64_t i = 0; std::string cmd; };
    Token begin_line(const ph::gc::GCodeCommand& gcmd);             // the cost charge, then GLINE i = gline++ (hooks.py _begin)
    void end_line(Token& tok);                                      // the S record of a valid token, once (hooks.py _end)
    void handle_command_error(Token& tok, const std::string& text, bool need_ack);   // gcode.py:211-215
    void respond_error(const std::string& msg);                     // gcode.py:244-251 (_respond_error; is_fileinput)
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
    std::shared_ptr<Mutex> mutex_;         // gcode.py:100 self.mutex = reactor.mutex(), made in the constructor; get_mutex() hands it out
};
class GCodeIo : public Module {            // registry name "gcode_io"; the fd, chunking and the EOF restart are the run track's (contract 4.4)
public:
    static constexpr const char* kLabel = "GCodeIO";
    explicit GCodeIo(Printer& printer);    // registers klippy:ready and klippy:shutdown with owners GCodeIO._handle_ready, GCodeIO._handle_shutdown (old rows 12-13); both bodies empty
    const char* class_label() const override { return kLabel; }
    void process_data(double eventtime);                     // GCodeIO._process_data: the fd callback; public so a unit test drives it
    bool is_processing_data() const;
    size_t pending_count() const;                            // len(pending_commands) of the current list
private:                                   // private members only: the interface above is frozen
    void handle_ready();                   // gcode.py:391-395: ready_ = true; register the feed when StartArgs::read_gcode is set and none is registered
    void handle_shutdown();                // gcode.py:402-408: only while ready_: clear it, request_exit("error_exit") (is_fileinput is always true in kc)
    void register_feed();                  // reactor.register_fd(StartArgs::gcode_fd, process_data)
    Printer& printer_;
    Reactor::FdHandlePtr fd_handle_;       // null while the feed is not registered
    std::string partial_input_;            // the unterminated tail of the reads so far
    std::vector<std::string> pending_commands_;
    bool is_processing_data_ = false;
    bool ready_ = false;                   // GCodeIO.is_printer_ready (its own flag, not the dispatcher's)
};
}
