// SPDX-License-Identifier: GPL-3.0-only
// GCodeDispatch (contract 4.10, 4.16, gcode.py:91-113): the three bus handlers, the library runtime with its private RuntimeHost, the A7 listener that turns
// registrations made inside library calls into E rows, and the wrappers that write exactly one row for a direct registration. The M112 builtin's body is a
// plan 4 shell (D10). GCodeIo is in gcode_io.cpp.
#include <ph/kc/gcode_object.h>
#include <ph/kc/errors.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/printer.h>
#include "ph/gcode_rt/step.h"
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

// What the library asks of the machine: the K channel for console output, the Reactor clock and the printer state text. Waiting for a job and restarting
// run after the cut (plan 4).
class GCodeDispatch::Host : public ph::gc::RuntimeHost {
public:
    explicit Host(Printer& p) : p_(p) {}
    ph::gc::WaitState wait_done(const ph::gc::Wait&, double, std::string*) override { throw NotPortedError("GCodeDispatch.wait_done", 4); }
    // hooks.py:347-349: a K row carries g = gline - 1, the index of the counted line now running (-1 before the first)
    void respond_raw(const std::string& text) override { p_.recorders().k.write(text, p_.recorders().gline - 1); }
    double now() override { return p_.reactor().monotonic(); }
    std::string state_message(bool, const std::string&) override { return p_.get_state_message().first; }
    std::string software_version() override { return p_.start_args().software_version; }   // D11: the M115 text ("?" in the reference)
    void request_restart(const std::string&) override { throw NotPortedError("GCodeDispatch.request_restart", 4); }
private:
    Printer& p_;
};

struct GCodeDispatch::Mute {
    explicit Mute(GCodeDispatch& g) : g_(g) { if (g_.mute_++ == 0) g_.muted_registers_ = 0; }
    ~Mute() { --g_.mute_; }
    Mute(const Mute&) = delete;
    Mute& operator=(const Mute&) = delete;
    GCodeDispatch& g_;
};

namespace {
struct Builtin { const char* cmd; const char* owner; };
// gcode.py:108-113 order
constexpr Builtin kBuiltins[] = {
    {"M110", lbl::GCodeDispatchCmdM110}, {"M112", lbl::GCodeDispatchCmdM112}, {"M115", lbl::GCodeDispatchCmdM115}, {"RESTART", lbl::GCodeDispatchCmdRESTART},
    {"FIRMWARE_RESTART", lbl::GCodeDispatchCmdFIRMWARERESTART}, {"ECHO", lbl::GCodeDispatchCmdECHO}, {"STATUS", lbl::GCodeDispatchCmdSTATUS}, {"HELP", lbl::GCodeDispatchCmdHELP},
};
}  // namespace

GCodeDispatch::GCodeDispatch(Printer& printer) : printer_(printer) {
    printer.register_event_handler("klippy:ready", lbl::GCodeDispatchHandleReady, [this](const EventArgs&) { handle_ready(); });
    printer.register_event_handler("klippy:shutdown", lbl::GCodeDispatchHandleShutdown, [this](const EventArgs&) { handle_shutdown(); });
    printer.register_event_handler("klippy:disconnect", lbl::GCodeDispatchHandleDisconnect, [this](const EventArgs&) { handle_disconnect(); });
    mutex_ = printer.reactor().mutex();                 // gcode.py:100
    host_ = std::make_unique<Host>(printer);
    runtime_ = std::make_unique<ph::gc::GCodeRuntime>(*host_);
    // The runtime registered its eight builtins without a row. Take them out before the listener exists and register them again through the wrapper:
    // same handlers (but M112's), same help texts, when_not_ready as gcode.py:108-113, in the same order, and now each one writes its row.
    std::vector<std::pair<std::string, ph::gc::Entry>> builtins;
    for (const Builtin& b : kBuiltins) {
        std::optional<ph::gc::Entry> e = runtime_->registry().take_command(b.cmd);
        if (!e) throw KcError(std::string("the runtime has no builtin ") + b.cmd);
        builtins.emplace_back(b.cmd, std::move(*e));
    }
    runtime_->registry().set_listener([this](const char* op, const std::string& name) { on_listener(op, name); });
    size_t i = 0;
    for (auto& b : builtins) {
        ph::gc::Handler fn = std::move(b.second.fn);
        // gcode.py:320-322: cmd_M112 calls printer.invoke_shutdown, a shutdown path of plan 4 (D10). The library's handler only switches the runtime's tables
        // (no Printer state, no E shutdown row, no klippy:shutdown handlers, no error_exit), so it is replaced by the shell; the row, label, help (none) and
        // when_not_ready stay those of the builtin.
        if (b.first == "M112") fn = [](ph::gc::GCodeCommand&) -> ph::gc::Step { throw NotPortedError("GCodeDispatch.cmd_M112", 4); };
        register_command(b.first, kBuiltins[i].owner, std::move(fn), true, std::move(b.second.help));
        ++i;
    }
}

ph::gc::GCodeRuntime& GCodeDispatch::runtime() { return *runtime_; }
ph::gc::CommandRegistry& GCodeDispatch::registry() { return runtime_->registry(); }
ph::gc::StatusRegistry& GCodeDispatch::status() { return status_; }

void GCodeDispatch::handle_ready() { runtime_->set_ready(); }
void GCodeDispatch::handle_shutdown() { runtime_->shutdown(printer_.get_state_message().first); }
void GCodeDispatch::handle_disconnect() { runtime_->respond_info("Klipper state: Disconnect", false); }   // gcode.py:182-183 (_respond_state)

// ---- the rows ----

void GCodeDispatch::row_register(const std::string& cmd, const char* owner) {
    if (owner) labels_[cmd] = owner; else labels_.erase(cmd);   // a null label is "none": the same as no entry
    printer_.event_log().gcode_cmd("register", cmd, owner);
}

// Contract 4.16: a take writes the label remembered for ITS name (null if none) and remembers that label for the next put, whatever the put's name (a
// gcode_macro rename takes M84 and puts M84.1); the put writes the remembered label and uses it up.
void GCodeDispatch::row_take(const std::string& cmd) {
    const char* owner = nullptr;
    auto it = labels_.find(cmd);
    if (it != labels_.end()) { owner = it->second; labels_.erase(it); }
    taken_label_ = owner;                           // the most recent take decides; a take that found no label remembers none
    printer_.event_log().gcode_cmd("unregister", cmd, owner);
}

void GCodeDispatch::row_put(const std::string& cmd) {
    const char* owner = taken_label_;               // nothing remembered (no take before, or already used up): null, as a take with no label
    taken_label_ = nullptr;
    row_register(cmd, owner);
}

void GCodeDispatch::on_listener(const char* op, const std::string& name) {
    if (mute_ > 0) { if (std::string(op) == "register") ++muted_registers_; return; }   // a wrapper writes its own row
    const std::string o(op);
    if (o == "register") {
        const char* owner = lbl::Anon;
        auto f = fixed_.find(name);
        if (f != fixed_.end()) owner = f->second;
        else if (scope_label_) owner = scope_label_;
        row_register(name, owner);
    } else if (o == "take") {
        row_take(name);
    } else if (o == "put") {
        row_put(name);
    }
}

// ---- the wrappers ----

void GCodeDispatch::register_command(const std::string& cmd, const char* owner, ph::gc::Handler fn, bool when_not_ready, std::optional<std::string> desc) {
    {
        Mute m(*this);
        translate_errors([&] { runtime_->registry().register_command(cmd, std::move(fn), when_not_ready, std::move(desc)); });
    }
    row_register(cmd, owner);
}

std::optional<ph::gc::Entry> GCodeDispatch::take_command(const std::string& cmd) {
    std::optional<ph::gc::Entry> e;
    {
        Mute m(*this);
        e = translate_errors([&] { return runtime_->registry().take_command(cmd); });
    }
    row_take(cmd);
    return e;
}

void GCodeDispatch::put_command(const std::string& cmd, ph::gc::Entry e) {
    {
        Mute m(*this);
        translate_errors([&] { runtime_->registry().put_command(cmd, std::move(e)); });
    }
    row_put(cmd);
}

void GCodeDispatch::register_mux_command(const std::string& cmd, const std::string& key, std::optional<std::string> value, ph::gc::Handler fn,
                                         std::optional<std::string> desc) {
    bool first = false;
    {
        Mute m(*this);
        translate_errors([&] { runtime_->registry().register_mux_command(cmd, key, std::move(value), std::move(fn), std::move(desc)); });
        first = muted_registers_ > 0;               // only the first value of a command reaches register_command
    }
    if (first) row_register(cmd, lbl::Anon);        // the Python registers a lambda
}

void GCodeDispatch::respond_raw(const std::string& text) { runtime_->respond_raw(text); }
void GCodeDispatch::respond_info(const std::string& msg, bool log) { runtime_->respond_info(msg, log); }

GCodeDispatch::OwnerScope::OwnerScope(GCodeDispatch& g, const char* label) : g_(g), prev_(g.scope_label_) { g.scope_label_ = label; }
GCodeDispatch::OwnerScope::~OwnerScope() { g_.scope_label_ = prev_; }

void GCodeDispatch::set_name_label(const std::string& cmd, const char* label) { fixed_[cmd] = label; }

// ---- plan 3 (contract 4.4; run): the small members. The loop (process_commands, run_script_from_command, run_script, request_restart) is in
// gcode_loop.cpp, the GCodeIo members in gcode_io.cpp ----

// K/gcode.py:165-172: {"commands": {name: {} or {"help": text}}} over the ACTIVE table in dict order. Python stores a snapshot that register_command,
// _handle_ready and _handle_shutdown rebuild at every change; computing it at the call gives the same value.
StatusVal GCodeDispatch::get_status(double) {
    const ph::gc::CommandRegistry& reg = runtime_->registry();
    StatusVal commands = StatusVal::dict();
    for (const std::string& name : reg.names_in_order()) {
        StatusVal v = StatusVal::dict();
        const ph::gc::Entry* e = reg.find(name);
        if (e && e->help) v.set("help", StatusVal::str(*e->help));
        commands.set(name, std::move(v));
    }
    StatusVal out = StatusVal::dict();
    out.set("commands", std::move(commands));
    return out;
}

// the attribute GCodeDispatch.is_printer_ready (set by _handle_ready, cleared by _handle_shutdown): the runtime's ready flag, which set_ready and shutdown keep
bool GCodeDispatch::is_printer_ready() const { return runtime_->is_ready(); }

// K/gcode.py:231-232
Mutex& GCodeDispatch::get_mutex() { return *mutex_; }

// K/gcode.py:233-234: need_ack false, the respond callback into this dispatcher's K channel; no counter is touched (not a counted line)
ph::gc::GCodeCommand GCodeDispatch::create_gcode_command(const std::string& command, const std::string& commandline, ph::gc::ParamMap params) {
    return ph::gc::GCodeCommand(command, commandline, std::move(params), false, [this](const std::string& text) { host_->respond_raw(text); });
}

}  // namespace ph::kc
