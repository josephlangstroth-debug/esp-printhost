// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "ph/cfg/loader.h"
#include "ph/cfg/pins.h"
#include <ph/kc/chan_e.h>
#include <ph/kc/chan_k.h>
#include <ph/kc/chan_s.h>
#include <ph/kc/chan_t.h>
#include <ph/kc/chips.h>
#include <ph/kc/configfile.h>
#include <ph/kc/events.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/hostenv.h>
#include <ph/kc/mcu_msg.h>
#include <ph/kc/module.h>
#include <ph/kc/reactor.h>
#include <ph/kc/registry.h>
namespace ph::kc {
struct StartArgs {                         // start_args (klippy.py:284-302)
    bool debuginput = true;                // file input: every non-ready state requests error_exit (klippy.py:60-62)
    std::map<std::string, std::string, std::less<>> dictionary_json;   // the dictionary file bytes by MCU name: "" = main (`-d path`), "rpi" = `-d rpi=path`
    // ---- plan 3 (D1, D11, D17): the post-ready run ----
    bool run_after_ready = false;       // true: Printer::connect does NOT request_exit("config_done") after the config_end row; GCodeIo registers the feed at klippy:ready; Printer::run() runs the epilogue
    int gcode_fd = -1;                  // the descriptor id GCodeIo registers (the id the VirtualPoller was built with for the Feed); -1 when there is no feed
    // os.read(fd, cap) on the feed (K/gcode.py:413): all unread bytes that have arrived, up to cap, like a pipe; 0 at EOF. `now` = Reactor::monotonic() at the call
    std::function<size_t(double now, uint8_t* buf, size_t cap)> read_gcode;
    double cost_per_command_ms = 0.0;   // VTB 6: once per counted line, before its handler, charge_clock(cost_per_command_ms / 1000.0)
    std::function<void(double seconds)> charge_clock;   // VirtualClock::advance; empty = no charge (cost 0)
    std::string software_version = "?"; // D11: GCodeDispatch's M115 text; the reference prints "?"
    const class ProbeModel* probe_model = nullptr;      // PC only (4.14): when set, ProbeSessionHelper::run_probe takes z from it (seam S1, D5)
};
struct Recorders {                         // what a run records; owned by the caller of Printer, outlives it
    chan::EventLog events;                 // channel E
    chan::KLog k;                          // channel K
    chan::SLog s;                          // channel S (4.5); disabled until run_scenario enables it (only when channel `s` is listed)
    chan::TapeLog tape;                    // tape T (4.5); disabled until begin()
    int64_t gline = 0;                     // the counted-line counter (hooks.py gline): the next GLINE index; K rows carry gline - 1 as g
    struct Mcu { std::string name; std::unique_ptr<RecordingSink> sink; };
    std::vector<Mcu> mcus;                 // creation order: main, then each `mcu <name>` section in file order
    RecordingSink& new_sink(const std::string& mcu_name);   // one sink per MCU (SPEC 5.4.3); command-queue ordinals are per sink (D30)
};
class Printer {
public:
    static const char* const kMessageReady;     // "Printer is ready"
    static const char* const kMessageStartup;   // "\nPrinter is not ready\nThe klippy host software is attempting to connect.  Please\nretry in a few moments.\n"
    static const char* const kMessageRestart;   // "\nOnce the underlying issue is corrected, use the \"RESTART\"\ncommand to reload the config and restart the host software.\nPrinter is halted\n"
    // Printer.__init__ (klippy.py:28-40), in this order: register_callback(connect body) (E row `timer register ReactorCallback.invoke`), state = startup,
    // the construction hooks of the table in order (gcode, then webhooks: old rows 1-13). `loaded` has been classified (contract 4.14) and its report is loaded().
    Printer(Reactor& reactor, HostEnv& env, const FactoryTable& factories, Recorders& rec, StartArgs args, std::shared_ptr<const ph::cfg::Loaded> loaded);
    ~Printer();
    Printer(const Printer&) = delete; Printer& operator=(const Printer&) = delete;
    Reactor& reactor();  HostEnv& env();  Recorders& recorders();  const StartArgs& start_args() const;  const FactoryTable& factories() const;
    GCodeDispatch& gcode();  ChipRegistry& pins();  ConfigFileObject& configfile();     // throw KcError until the object exists
    ModuleRegistry& registry();  EventBus& events();  chan::EventLog& event_log();
    ph::cfg::PinSpace& pin_space();                                                     // member; ChipRegistry wraps it
    // ---- the registry (klippy.py:70-113) ----
    void add_object(const std::string& name, ModulePtr obj, const char* by);           // E row `add_object` after success; ConfigError "Printer object '<n>' already created"
    ModulePtr lookup_object(const std::string& name);                                    // ConfigError "Unknown config object '<n>'"
    ModulePtr lookup_object(const std::string& name, std::nullptr_t);                    // the `default=None` form
    template <class T> std::shared_ptr<T> lookup_as(const std::string& name);            // lookup_object, then class_label() must equal T::kLabel (else KcError), static_pointer_cast
    std::vector<ObjectEntry> lookup_objects(const std::string& module = "");
    enum class OnMissing { Raise, ReturnNull };
    // load_object (klippy.py:90-113). Already loaded: E row `load_hit`, return it. Else E row `load_object` (name, module = ph::cfg::py_first_word, by), look the module up in the
    // table, call load_config (one word) or load_config_prefix (more words) with config.getsection(section), and registry().set the result AFTER the call returns.
    // If the section is not in the registry afterwards (no row, both functions null, or the factory threw) the `load_object` row is removed again (EventLog::drop).
    // No row / null function: OnMissing::ReturnNull returns nullptr, Raise throws ConfigError("Unable to load module '<section>'").
    ModulePtr load_object(Config& config, const std::string& section, OnMissing on_missing, const char* by);
    // A Python `printer.load_object(config, name)` site (K4): load_object(config, section, OnMissing::Raise, by) (a real row or a `load_hit` row), then the same label check
    // and cast as lookup_as. Rule for every unit (contract 4.17): a Python load_object is a C++ load_as or load_object (it writes a row), a Python lookup_object is a C++
    // lookup_as or lookup_object (it writes none), never the reverse.
    template <class T> std::shared_ptr<T> load_as(Config& config, const std::string& section, const char* by);
    // ---- events, timers, callbacks: units call ONLY these (D35) ----
    void register_event_handler(const std::string& event, const char* owner, EventFn fn);
    void send_event(const std::string& event, const EventArgs& args = {});
    TimerPtr register_timer(const char* owner, Reactor::TimerFn fn, double waketime = kNever);   // E `timer register`, wake = the timer's waketime after registering
    void unregister_timer(const TimerPtr& t);                      // E `timer unregister` (wake NEVER) with the owner it was registered with, then Reactor::unregister_timer
    void update_timer(const TimerPtr& t, double waketime);         // E `timer update` (wake = the new time), then Reactor::update_timer
    // reactor.register_callback: E `timer register` owner "ReactorCallback.invoke" now; the wrapped callback writes `timer unregister` first (reactor.py:41-47)
    std::shared_ptr<Completion> register_callback(Reactor::CallbackFn fn, double waketime = kNow);
    // ---- state and shutdown (klippy.py:57-69, 203-227) ----
    std::pair<std::string, std::string> get_state_message() const;     // (text, category): ready, startup, shutdown or error
    bool is_shutdown() const;
    void set_state(const std::string& msg);          // only while ready or startup; for msg != ready and debuginput also request_exit("error_exit"); Ready also marks every sink (mark_ready)
    void request_exit(const std::string& result);    // run_result set once, then reactor().end()
    void invoke_shutdown(const std::string& msg);    // no-op when already shut down; E `shutdown` row; klippy:shutdown handlers each in try (a std::exception is swallowed); then send_event klippy:notify_mcu_shutdown
    const std::string& run_result() const;
    // ---- the config phase (klippy.py:114-170) ----
    // run(): config mode (run_after_ready false) exactly as plan 2: reactor().run() once, 0 when config_end was written, else 4.
    //        run mode: reactor().run() once, then the epilogue of K/klippy.py:175-197, then the same return value: if run_result() is "firmware_restart" send_event("klippy:firmware_restart");
    //        send_event("klippy:disconnect"); both inside one try that swallows a std::exception (a shell that throws stops the remaining handlers, as Python's list comprehension does).
    //        The epilogue runs whenever reactor().run() returns, whatever the end (also after a failed connect); an exception out of reactor().run() propagates without it (Changes 20). FiberKilled is not caught (kc: rethrows FiberKilled).
    int run();
    bool config_done() const;
    // set_state(msg): the first call with kMessageReady writes the tape event READY (t = the virtual time now) BEFORE it marks the sinks (hooks.py install_ready)
    // the end of the run as meta.json writes it (hooks.py install_run): "eof_restart" for run_result "exit", else run_result ("error_exit"); "limit" is set by the caller
    std::string end_kind() const;
    // the S record, the one place that builds it (4.5): called by GCodeDispatch at the end of every counted line. Defined in chan/chan_s.cpp (wrt, Changes 22)
    void write_s_record(int64_t i, const std::string& cmd);
private:                                             // core-private, not interface (the other private members are the implementer's); the connect and read_config bodies are in printer.cpp
    void connect();                                  // the start sequence below: the body of the callback that the constructor registers
    void read_config();                              // step 2 of the start sequence (klippy.py:114-127)
    static void check_label(const ModulePtr& obj, const char* want, const std::string& name);   // lookup_as and load_as: a null object passes, a wrong class label is a KcError
    void mark_sinks_ready();
    void epilogue();                                 // the run mode's end of run() (klippy.py:188-196): firmware_restart (when it is the result), then disconnect, in one try
    Reactor& reactor_;
    HostEnv& env_;
    const FactoryTable& factories_;
    Recorders& rec_;
    StartArgs args_;
    std::shared_ptr<const ph::cfg::Loaded> loaded_;
    ph::cfg::PinSpace space_;
    ModuleRegistry registry_;
    EventBus bus_;
    std::map<const Timer*, const char*> timer_owners_;   // the owner label each timer was registered with (rows of update and unregister)
    std::string state_message_;
    bool in_shutdown_ = false;
    std::string run_result_;
    bool have_result_ = false;
    bool config_done_ = false;
    bool ready_seen_ = false;                        // set_state has seen kMessageReady once (hooks.py ready_t0), whatever the state: READY is written only then
    bool tape_installed_ = false;                    // the constructor installed rec_.tape in the chelper slot, so the destructor clears it (Changes 125)
};

template <class T> std::shared_ptr<T> Printer::lookup_as(const std::string& name) {
    ModulePtr obj = lookup_object(name);
    check_label(obj, T::kLabel, name);
    return std::static_pointer_cast<T>(obj);
}

template <class T> std::shared_ptr<T> Printer::load_as(Config& config, const std::string& section, const char* by) {
    ModulePtr obj = load_object(config, section, OnMissing::Raise, by);
    check_label(obj, T::kLabel, section);
    return std::static_pointer_cast<T>(obj);
}
}
