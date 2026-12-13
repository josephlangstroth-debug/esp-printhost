// SPDX-License-Identifier: GPL-3.0-only
// Printer (contract 4.11, klippy.py:28-227): construction, the object registry, load_object, events, timers and callbacks with their E rows, the
// state text and shutdown, the start sequence (read_config, connect with its failure branches) and the run mode of plan 3 (contract 4.3: the epilogue,
// end_kind, the READY event and the tape slot).
#include <ph/kc/printer.h>
#include "ph/cfg/modules.h"
#include <ph/kc/chelper.h>
#include <ph/kc/errors.h>
#include <ph/kc/labels_core.h>
#include <exception>
#include <memory>
#include <utility>

namespace ph::kc {

const char* const Printer::kMessageReady = "Printer is ready";
const char* const Printer::kMessageStartup = "\nPrinter is not ready\nThe klippy host software is attempting to connect.  Please\nretry in a few moments.\n";
const char* const Printer::kMessageRestart = "\nOnce the underlying issue is corrected, use the \"RESTART\"\ncommand to reload the config and restart the host software.\nPrinter is halted\n";

RecordingSink& Recorders::new_sink(const std::string& mcu_name) {
    mcus.push_back(Mcu{mcu_name, std::make_unique<RecordingSink>()});
    return *mcus.back().sink;
}

namespace {
// Removes the load_object row again unless it was disarmed. A destructor does it, so that a factory exception of any type (a non-std one and
// FiberKilled included) drops the row while it propagates unchanged, and so does every exit without a registered object.
struct RowGuard {
    chan::EventLog& events;
    size_t handle;
    bool armed = true;
    RowGuard(chan::EventLog& e, size_t h) : events(e), handle(h) {}
    RowGuard(const RowGuard&) = delete;
    RowGuard& operator=(const RowGuard&) = delete;
    ~RowGuard() { if (armed) events.drop(handle); }
};

template <class T> T& required(Printer& p, const char* name) {
    ModulePtr obj = p.registry().get(name);
    if (!obj) throw KcError(std::string("Printer object '") + name + "' does not exist yet");
    if (std::string(obj->class_label()) != T::kLabel) throw KcError(std::string("Printer object '") + name + "' is a '" + obj->class_label() + "', not a '" + T::kLabel + "'");
    return static_cast<T&>(*obj);
}
}  // namespace

Printer::Printer(Reactor& reactor, HostEnv& env, const FactoryTable& factories, Recorders& rec, StartArgs args, std::shared_ptr<const ph::cfg::Loaded> loaded)
    : reactor_(reactor), env_(env), factories_(factories), rec_(rec), args_(std::move(args)), loaded_(std::move(loaded)), bus_(rec.events) {
    // contract 4.5 and Changes 125: the facade rows of this run go to its tape; the slot is left alone when the tape is off (a seam test may hold it)
    if (rec_.tape.enabled()) {
        chelper::set_tape_log(&rec_.tape);
        tape_installed_ = true;
    }
    // ~Printer never runs for a constructor that throws, so the catch does its work in its order: the slot is cleared (else it would point at a Recorders
    // that the caller destroys, a use after free in the next facade call of the process), the connect callback's timer leaves the caller's Reactor (its
    // lambda captures this and rec_: a later run() of that Reactor would call into the dead Printer), then the objects die from the back. The slot stays
    // installed while the hooks run. Reactor::register_callback hands out only the Completion; its timer is the last of the list right after the call
    // (register_timer appends), which for_each_timer reads. The removal writes no E row: in Klipper the exception leaves main() and no reactor runs again.
    TimerPtr connect_timer;
    try {
        register_callback([this](double) -> Value { connect(); return Value{}; });   // klippy.py:32
        reactor_.for_each_timer([&connect_timer](const TimerPtr& t, bool) { connect_timer = t; });
        state_message_ = kMessageStartup;
        for (const auto& h : factories_.construction_hooks()) h.fn(*this);           // klippy.py:39-40: gcode, then webhooks
    } catch (...) {   // kc: rethrows FiberKilled (the handler ends in throw;)
        if (tape_installed_) chelper::set_tape_log(nullptr);
        bool listed = false;   // false only if a hook let a running Reactor fire the callback, which unregistered its timer itself
        if (connect_timer) reactor_.for_each_timer([&listed, &connect_timer](const TimerPtr& t, bool) { listed = listed || t == connect_timer; });
        if (listed) reactor_.unregister_timer(connect_timer);
        registry_.destroy_back_to_front();
        throw;
    }
}

// The registry dies first and from the back: a later-built unit shares objects of the units built before it (the pin objects of the McuModel, the runtime and status
// registry of GCodeDispatch that the MacroStore needs), and a std::vector would destroy its elements from the first to the last (early review EF4).
// The tape slot is cleared first, and only when this constructor installed it (Changes 125): Klipper writes no row at teardown.
Printer::~Printer() {
    if (tape_installed_) chelper::set_tape_log(nullptr);
    registry_.destroy_back_to_front();
}

Reactor& Printer::reactor() { return reactor_; }
HostEnv& Printer::env() { return env_; }
Recorders& Printer::recorders() { return rec_; }
const StartArgs& Printer::start_args() const { return args_; }
const FactoryTable& Printer::factories() const { return factories_; }
GCodeDispatch& Printer::gcode() { return required<GCodeDispatch>(*this, "gcode"); }
ChipRegistry& Printer::pins() { return required<ChipRegistry>(*this, "pins"); }
ConfigFileObject& Printer::configfile() { return required<ConfigFileObject>(*this, "configfile"); }
ModuleRegistry& Printer::registry() { return registry_; }
EventBus& Printer::events() { return bus_; }
chan::EventLog& Printer::event_log() { return rec_.events; }
ph::cfg::PinSpace& Printer::pin_space() { return space_; }

// ---- the registry ----

void Printer::add_object(const std::string& name, ModulePtr obj, const char* by) {
    registry_.add(name, std::move(obj));      // throws ConfigError before any row
    rec_.events.add_object(name, by);
}

ModulePtr Printer::lookup_object(const std::string& name) {
    if (!registry_.contains(name)) throw ConfigError("Unknown config object '" + name + "'");
    return registry_.get(name);
}

ModulePtr Printer::lookup_object(const std::string& name, std::nullptr_t) { return registry_.get(name); }

std::vector<ObjectEntry> Printer::lookup_objects(const std::string& module) {
    if (module.empty()) return registry_.entries();
    return registry_.with_module_prefix(module);
}

void Printer::check_label(const ModulePtr& obj, const char* want, const std::string& name) {
    if (!obj) return;                          // Python None
    if (std::string(obj->class_label()) != want)
        throw KcError("Printer object '" + name + "' is a '" + obj->class_label() + "', not a '" + want + "'");
}

ModulePtr Printer::load_object(Config& config, const std::string& section, OnMissing on_missing, const char* by) {
    if (registry_.contains(section)) {
        rec_.events.load_hit(section, by);
        return registry_.get(section);
    }
    const std::vector<std::string> words = ph::cfg::py_split_words(section);
    const std::string module = ph::cfg::py_first_word(section);
    RowGuard guard(rec_.events, rec_.events.load_object(section, module, by));
    const FactoryEntry* e = factories_.find(module);
    FactoryFn fn = nullptr;
    if (e) fn = words.size() > 1 ? e->load_config_prefix : e->load_config;
    if (!fn) {
        if (on_missing == OnMissing::ReturnNull) return nullptr;
        throw ConfigError("Unable to load module '" + section + "'");
    }
    Config sub = config.getsection(section);
    ModulePtr obj = fn(*this, sub);
    registry_.set(section, obj);               // klippy.py:112, after the factory returned
    guard.armed = false;
    return registry_.get(section);
}

// ---- events, timers, callbacks ----

void Printer::register_event_handler(const std::string& event, const char* owner, EventFn fn) {
    if (event == "klippy:shutdown") {          // klippy.py:211-215: every shutdown handler runs in its own try, and a std::exception is logged and dropped
        bus_.register_handler(event, owner, [fn = std::move(fn)](const EventArgs& a) {
            try { fn(a); } catch (const std::exception&) {}
        });
        return;
    }
    bus_.register_handler(event, owner, std::move(fn));
}

void Printer::send_event(const std::string& event, const EventArgs& args) { bus_.send(event, args); }

TimerPtr Printer::register_timer(const char* owner, Reactor::TimerFn fn, double waketime) {
    TimerPtr t = reactor_.register_timer(std::move(fn), waketime);
    timer_owners_[t.get()] = owner;
    rec_.events.timer("register", owner, t->waketime);
    return t;
}

void Printer::unregister_timer(const TimerPtr& t) {
    auto it = timer_owners_.find(t.get());
    if (it == timer_owners_.end()) throw KcError("unregister_timer: the timer was not registered through Printer");
    rec_.events.timer("unregister", it->second, kNever);
    reactor_.unregister_timer(t);
}

void Printer::update_timer(const TimerPtr& t, double waketime) {
    auto it = timer_owners_.find(t.get());
    if (it == timer_owners_.end()) throw KcError("update_timer: the timer was not registered through Printer");
    rec_.events.timer("update", it->second, waketime);
    reactor_.update_timer(t, waketime);
}

std::shared_ptr<Completion> Printer::register_callback(Reactor::CallbackFn fn, double waketime) {
    // reactor.py:41-47: ReactorCallback.invoke unregisters its timer first and then runs the callback
    auto wrapped = [this, fn = std::move(fn)](double eventtime) -> Value {
        rec_.events.timer("unregister", lbl::ReactorCallbackInvoke, kNever);
        return fn(eventtime);
    };
    auto completion = reactor_.register_callback(std::move(wrapped), waketime);
    rec_.events.timer("register", lbl::ReactorCallbackInvoke, waketime);
    return completion;
}

// ---- state and shutdown ----

std::pair<std::string, std::string> Printer::get_state_message() const {
    const char* category = "error";
    if (state_message_ == kMessageReady) category = "ready";
    else if (state_message_ == kMessageStartup) category = "startup";
    else if (in_shutdown_) category = "shutdown";
    return {state_message_, category};
}

bool Printer::is_shutdown() const { return in_shutdown_; }

void Printer::mark_sinks_ready() {
    for (auto& m : rec_.mcus) m.sink->mark_ready();
}

void Printer::set_state(const std::string& msg) {
    // hooks.py install_ready (632-637): the first call with kMessageReady writes READY before the original _set_state runs, whatever the state (contract 4.3);
    // connect calls set_state(kMessageReady) even when a klippy:connect handler has shut the printer down, and Klipper's tape then holds READY too
    if (msg == kMessageReady && !ready_seen_) {
        ready_seen_ = true;
        if (rec_.tape.enabled()) rec_.tape.event("READY");
    }
    const bool open = state_message_ == kMessageReady || state_message_ == kMessageStartup;
    if (open) state_message_ = msg;
    if (open && msg == kMessageReady) mark_sinks_ready();
    if (msg != kMessageReady && args_.debuginput) request_exit("error_exit");
}

void Printer::request_exit(const std::string& result) {
    if (!have_result_) { run_result_ = result; have_result_ = true; }
    reactor_.end();
}

const std::string& Printer::run_result() const { return run_result_; }

void Printer::invoke_shutdown(const std::string& msg) {
    if (in_shutdown_) return;
    rec_.events.shutdown(msg);
    in_shutdown_ = true;
    set_state(msg);
    bus_.run_loop("klippy:shutdown", [] { return true; });   // no row of its own; each handler is wrapped at registration (register_event_handler)
    EventArgs a;
    a.values.push_back(Value(std::string(msg)));
    // Best effort: error_mcu's handler of this event is a shell of plan 4 that throws NotPortedError, and Klipper's own handler (error_mcu.py:91) only logs. An
    // exception from it must not turn the shutdown (an error end that has set its state) into an abort of the run (early review EF2).
    try { bus_.send("klippy:notify_mcu_shutdown", a); } catch (const std::exception&) {}
}

// ---- the config phase ----

// Config mode: one reactor run (plan 2). Run mode (contract 4.3): the same run, then the epilogue whatever the end, also after a failed connect; an
// exception out of reactor_.run() propagates without it (Changes 20, 101: the second reactor.run() of klippy.py:177-186 is not modelled, 7.1).
int Printer::run() {
    reactor_.run();
    if (args_.run_after_ready) epilogue();
    return config_done_ ? 0 : 4;
}

// klippy.py:188-196: one try around both events, so a handler that throws stops the remaining handlers of its event and the disconnect after a throwing
// firmware_restart, as the list comprehension of send_event does. A FiberKilled is not a std::exception and passes.
void Printer::epilogue() {
    try {
        if (run_result_ == "firmware_restart") send_event("klippy:firmware_restart");
        send_event("klippy:disconnect");
    } catch (const std::exception&) {
    }
}

bool Printer::config_done() const { return config_done_; }

// ---- the start sequence (contract 4.11; klippy.py:114-170) ----

// klippy.py:114-127. The configfile object is a direct store (no add_object row).
void Printer::read_config() {
    registry_.set("configfile", std::make_shared<ConfigFileObject>(*this, loaded_));
    Config config = configfile().read_main_config();
    for (const auto& h : factories_.early_hooks()) h.fn(*this, config);
    // the section list is taken before the loop: a factory may load further objects, but the sections visited are the ones present now
    for (Config& s : config.get_prefix_sections("")) load_object(config, s.get_name(), OnMissing::ReturnNull, lbl::PrinterReadConfig);
    for (const auto& h : factories_.late_hooks()) h.fn(*this, config);
    configfile().check_unused_options(config);
}

// The callback body of the constructor's register_callback (klippy.py:128-170). The first error of read_config, the identify event or a connect handler ends the
// callback with the state text of its class (klippy.py:136-158, F1 2.5); a FiberKilled is not a std::exception and passes through every clause.
void Printer::connect() {
    // the state text, then klippy:notify_mcu_error with the text and the error's own message (values {message, what})
    auto notify_mcu_error = [this](const char* message, const char* what) {
        set_state(message);
        EventArgs a;
        a.values.push_back(Value(std::string(message)));
        a.values.push_back(Value(std::string(what)));
        // Best effort, for the reason of invoke_shutdown: error_mcu's handler (error_mcu.py:126 only logs) is a shell that throws NotPortedError until plan 4
        try { send_event("klippy:notify_mcu_error", a); } catch (const std::exception&) {}
    };
    try {
        read_config();
        send_event("klippy:mcu_identify");
        bus_.run_loop("klippy:connect", [this] { return state_message_ == kMessageStartup; });
    } catch (const ConfigError& e) {
        set_state(std::string(e.what()) + "\n" + kMessageRestart);
        return;
    } catch (const PinError& e) {
        set_state(std::string(e.what()) + "\n" + kMessageRestart);
        return;
    } catch (const ProtocolError& e) {   // EnumerationError is a ProtocolError
        notify_mcu_error("Protocol error", e.what());
        return;
    } catch (const McuError& e) {
        notify_mcu_error("MCU error during connect", e.what());
        return;
    } catch (const std::exception& e) {   // NotPortedError, CommandError and any other error
        set_state(std::string("Internal error during connect: ") + e.what() + "\n" + kMessageRestart);
        return;
    }
    set_state(kMessageReady);
    try {
        bus_.run_loop("klippy:ready", [this] { return state_message_ == kMessageReady; });
    } catch (const std::exception& e) {   // klippy.py:165-168
        invoke_shutdown(std::string("Internal error during ready callback: ") + e.what());
    }
    if (state_message_ != kMessageReady) return;
    rec_.events.config_end(rec_.k.size());
    config_done_ = true;
    if (!args_.run_after_ready) request_exit("config_done");   // run mode: the reactor keeps running for the feed (contract 4.3)
}

// hooks.py install_run: meta.json's end
std::string Printer::end_kind() const { return run_result_ == "exit" ? std::string("eof_restart") : run_result_; }

}  // namespace ph::kc
