// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstddef>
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
};
struct Recorders {                         // what a run records; owned by the caller of Printer, outlives it
    chan::EventLog events;                 // channel E
    chan::KLog k;                          // channel K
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
    int run();                                       // reactor().run(); 0 when the config_end row was written, 4 otherwise
    bool config_done() const;
private:                                             // core-private, not interface (the other private members are the implementer's); the connect and read_config bodies are in printer.cpp
    void connect();                                  // the start sequence below: the body of the callback that the constructor registers
    void read_config();                              // step 2 of the start sequence (klippy.py:114-127)
    static void check_label(const ModulePtr& obj, const char* want, const std::string& name);   // lookup_as and load_as: a null object passes, a wrong class label is a KcError
    void mark_sinks_ready();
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
