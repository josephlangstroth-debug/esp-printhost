// SPDX-License-Identifier: GPL-3.0-only
#include "ph/gcode_rt/macro.h"

#include "ph/gcode_rt/py_literal.h"
#include "ph/gcode_rt/py_value.h"

#include <memory>
#include <vector>
#include <stdexcept>

namespace ph::gc {

namespace {

bool is_ws(char c) { return c == ' ' || (c >= '\t' && c <= '\r') || (c >= 0x1c && c <= 0x1f); }

// str.split() on whitespace
std::vector<std::string> split_words(const std::string& s) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && is_ws(s[i])) i++;
        size_t j = i;
        while (j < s.size() && !is_ws(s[j])) j++;
        if (j > i) out.push_back(s.substr(i, j - i));
        i = j;
    }
    return out;
}

// What a template's own action_raise_error did, shared with the natives of one render
struct RenderFlags {
    bool raised = false;
    std::string message;
};

// The engine's error text spans several lines (a position and a source excerpt). Python's text for a failed render is
// one line ("<ExceptionClass>: <message>"), and a second line would add an info block to the echo, so the lines of
// the engine's text are joined with a space.
std::string one_line(std::string s) {
    for (char& c : s)
        if (c == '\n' || c == '\r') c = ' ';
    return s;
}

// The signature of one of the template functions, as Python binds a call to it (gcode_macro.py:97-107: methods of
// PrinterGCodeMacro, so `self` counts in the positional totals of the message). `names` are the parameters in order
// (positional or keyword), `required` of them have no default, `var_kw` is a trailing **kwargs.
struct ArgSpec {
    const char* fn;
    std::vector<const char*> names;
    size_t required;
    bool var_kw;
};

struct Bound {
    std::vector<jinja::value> v;                                   // per name; null when the call did not give it
    std::vector<std::pair<std::string, jinja::value>> extra;       // **kwargs, in call order
};

// Python's argument binding: too many positionals, an unknown or doubly given keyword and a missing argument are a
// TypeError, which fails the render (the template function never runs). The checks go in CPython's order: surplus
// positionals first, then each keyword in turn, then the missing ones.
Bound bind_args(const jinja::func_args& a, const ArgSpec& spec) {
    const std::string who = std::string("TypeError: PrinterGCodeMacro.") + spec.fn + "() ";
    Bound b;
    b.v.assign(spec.names.size(), jinja::value());
    size_t npos = 0;
    for (const jinja::value& arg : a.get_args())
        if (!jinja::is_val<jinja::value_kwarg>(arg)) npos++;
    if (npos > spec.names.size()) {
        const size_t lo = spec.required + 1, hi = spec.names.size() + 1;
        throw std::runtime_error(who + "takes " + (lo == hi ? std::to_string(hi) : "from " + std::to_string(lo) + " to " + std::to_string(hi)) +
                                 " positional argument" + (hi == 1 ? "" : "s") + " but " + std::to_string(npos + 1) +
                                 (npos + 1 == 1 ? " was" : " were") + " given");
    }
    size_t i = 0;
    for (const jinja::value& arg : a.get_args())
        if (!jinja::is_val<jinja::value_kwarg>(arg)) b.v[i++] = arg;
    for (const jinja::value& arg : a.get_args()) {
        if (!jinja::is_val<jinja::value_kwarg>(arg)) continue;
        auto* kw = jinja::cast_val<jinja::value_kwarg>(arg);
        size_t k = 0;
        while (k < spec.names.size() && kw->key != spec.names[k]) k++;
        if (k == spec.names.size()) {
            if (!spec.var_kw) throw std::runtime_error(who + "got an unexpected keyword argument '" + kw->key + "'");
            b.extra.emplace_back(kw->key, kw->val);
        } else if (b.v[k]) {
            throw std::runtime_error(who + "got multiple values for argument '" + kw->key + "'");
        } else {
            b.v[k] = kw->val;
        }
    }
    for (size_t k = 0; k < spec.required; k++)
        if (!b.v[k]) throw std::runtime_error(who + "missing 1 required positional argument: '" + spec.names[k] + "'");
    return b;
}

// What json.dumps refuses in the parameters of a remote call (webhooks.py, ClientConnection.send: the encoder's
// TypeError or ValueError becomes "json encoding error: <text>" and a shutdown). Returns "" when the value encodes.
// The encoder's own order and texts: a dict key must be str, int, float, bool or None (checked before its value), a
// container that holds itself is "Circular reference detected", any other object is "Object of type <class> is not JSON
// serializable". The engine has one function kind: its Python class is taken as a bound builtin, and a `range` or a
// view (dict.keys()) is an array here, which Python refuses and this does not (engine causes in the scoreboard).
std::string json_refusal(const jinja::value& v, std::vector<const void*>& open) {
    using jinja::value_kind;
    if (!v) return "";
    switch (v->kind) {
    case value_kind::INTEGER: case value_kind::REAL: case value_kind::STRING: case value_kind::BOOLEAN:
    case value_kind::NONE:
        return "";
    case value_kind::UNDEFINED: return "Object of type Undefined is not JSON serializable";
    case value_kind::ARRAY: case value_kind::TUPLE: case value_kind::OBJECT: {
        const void* id = v.get();
        for (const void* o : open)
            if (o == id) return "Circular reference detected";
        open.push_back(id);
        std::string r;
        if (v->kind == value_kind::OBJECT) {
            for (const auto& kv : v->as_ordered_object()) {
                const jinja::value& k = kv.first;
                const bool ok = k && (k->kind == value_kind::STRING || k->kind == value_kind::INTEGER ||
                                      k->kind == value_kind::REAL || k->kind == value_kind::BOOLEAN ||
                                      k->kind == value_kind::NONE);
                if (!ok) {
                    r = "keys must be str, int, float, bool or None, not ";
                    r += !k || k->kind == value_kind::UNDEFINED ? "Undefined"
                         : k->kind == value_kind::TUPLE         ? "tuple"
                                                                : "builtin_function_or_method";
                    break;
                }
                r = json_refusal(kv.second, open);
                if (!r.empty()) break;
            }
        } else {
            for (const jinja::value& e : v->as_array()) {
                r = json_refusal(e, open);
                if (!r.empty()) break;
            }
        }
        open.pop_back();
        return r;
    }
    default: return "Object of type builtin_function_or_method is not JSON serializable";
    }
}

// create_template_context (gcode_macro.py:94-125): printer and the action_* natives. `flags` records the template's
// own action_raise_error.
void add_template_context(jinja::value_object_t& g, GCodeRuntime& rt_ref, StatusRegistry& status,
                          const std::shared_ptr<RenderFlags>& flags) {
    RuntimeHost& host = rt_ref.host();
    g.insert("printer", make_printer_object(status, [&host] { return host.now(); }));
    GCodeRuntime* rt = &rt_ref;
    g.insert("action_emergency_stop", kj_func("action_emergency_stop", [rt](const jinja::func_args& a) {
        static const ArgSpec spec{"_action_emergency_stop", {"msg"}, 0, false};
        Bound b = bind_args(a, spec);
        const std::string text = b.v[0] ? jinja::value_to_py_str(b.v[0]) : std::string("action_emergency_stop");
        rt->shutdown("Shutdown due to " + text);
        return kj_str("");
    }));
    g.insert("action_respond_info", kj_func("action_respond_info", [rt](const jinja::func_args& a) {
        static const ArgSpec spec{"_action_respond_info", {"msg"}, 1, false};
        jinja::value msg = bind_args(a, spec).v[0];
        // Python calls msg.strip(): anything but a str is an AttributeError (an Undefined raises too)
        if (msg->kind != jinja::value_kind::STRING)
            throw std::runtime_error("AttributeError: '" + msg->type() + "' object has no attribute 'strip'");
        rt->respond_info(msg->as_string().str());
        return kj_str("");
    }));
    g.insert("action_raise_error", kj_func("action_raise_error", [flags](const jinja::func_args& a) -> jinja::value {
        static const ArgSpec spec{"_action_raise_error", {"msg"}, 1, false};
        jinja::value msg = bind_args(a, spec).v[0];
        flags->raised = true;
        flags->message = jinja::value_to_py_str(msg);
        throw std::runtime_error(flags->message);
    }));
    g.insert("action_call_remote_method", kj_func("action_call_remote_method", [rt](const jinja::func_args& a) {
        static const ArgSpec spec{"_action_call_remote_method", {"method"}, 1, true};
        Bound b = bind_args(a, spec);
        // Klipper encodes the call for every client that registered the method; the host stands for that client
        std::vector<const void*> open;
        for (const auto& kv : b.extra) {
            const std::string why = json_refusal(kv.second, open);
            if (!why.empty()) {
                rt->shutdown("json encoding error: " + why);
                return kj_str("");
            }
        }
        rt->host().remote_method(b.v[0], b.extra);
        return kj_str("");
    }));
}

// TemplateWrapper.render's error text for a failed render (gcode_macro.py:62-69)
std::string eval_error(const std::string& section, const RenderFlags& flags, const std::string& engine_error) {
    // traceback.format_exception_only prints only the class name when str(exception) is empty
    const std::string text = flags.raised ? "gcode.CommandError" + (flags.message.empty() ? std::string() : ": " + flags.message) + "\n"
                                          : "kjinja.RenderError: " + one_line(engine_error);
    return "Error evaluating '" + section + ":gcode': " + text;
}

// Renders with the limits of limits.h; an output over kRenderMaxOutput is a failure.
KjResult render_limited(const KjTemplate& tpl, const jinja::value& globals, RenderStats* stats = nullptr,
                        const std::string& section = std::string()) {
    KjLimits limits;
    limits.max_steps = kRenderMaxSteps;
    limits.max_depth = kRenderMaxDepth;
    KjResult r = kj_render(tpl, globals, &limits);
    if (stats) {
        if (limits.steps > stats->max_steps) {
            stats->max_steps = limits.steps;
            stats->steps_section = section;
        }
        if (limits.max_depth_seen > stats->max_depth) {
            stats->max_depth = limits.max_depth_seen;
            stats->depth_section = section;
        }
        if (r.ok && r.out.size() > stats->max_output) {
            stats->max_output = r.out.size();
            stats->output_section = section;
        }
    }
    if (r.ok && r.out.size() > kRenderMaxOutput) {
        r.ok = false;
        r.out.clear();
        r.error = "output limit exceeded (more than " + std::to_string(kRenderMaxOutput) + " characters)";
    }
    return r;
}

}  // namespace

const KjTemplate& TemplateCache::get(const std::string& name, const std::string& source) {
    auto key = std::make_pair(name, source);
    auto it = map_.find(key);
    if (it == map_.end()) it = map_.emplace(key, KjTemplate::compile(name, source)).first;
    return it->second;
}

MacroStore::MacroStore(GCodeRuntime& rt, StatusRegistry& status, TemplateCache* cache)
    : rt_(rt), status_(status), cache_(cache) {
    // GCodeMacro.get_status returns the variable dict and GetStatusWrapper deep-copies it at the first access of an
    // object in a render (C4); the printer object caches what this builder returns, so every render gets a fresh copy.
    // The section name is whatever the config wrote after "gcode_macro" (Klipper splits the header at any whitespace,
    // printer.py load_config_prefix), so the prefix is the bare word and the next character must be a whitespace.
    status_.add_prefix("gcode_macro", [this](const std::string& object, double) -> jinja::value {
        const size_t n = std::string("gcode_macro").size();
        const unsigned char c = object.size() > n ? static_cast<unsigned char>(object[n]) : 0;
        if (!(c == ' ' || (c >= '\t' && c <= '\r') || (c >= 0x1c && c <= 0x1f))) return jinja::value();
        const MacroState* m = find(object);
        if (!m) return jinja::value();
        auto o = jinja::mk_val<jinja::value_object>();
        for (const auto& kv : m->vars) o->insert(kv.first, py_deepcopy(kv.second));
        return o;
    });
}

// A macro can put a variable's list into itself; reference counting never frees that. The store owns its variables and
// their defaults, and nothing reads them after it is gone.
MacroStore::~MacroStore() {
    for (MacroState& m : states_) {
        for (auto& kv : m.vars) py_break_cycles(kv.second);
        for (auto& kv : m.defaults) py_break_cycles(kv.second);
    }
}

MacroState* MacroStore::find(const std::string& section) {
    auto it = by_section_.find(section);
    return it == by_section_.end() ? nullptr : it->second;
}

const MacroState* MacroStore::find(const std::string& section) const {
    auto it = by_section_.find(section);
    return it == by_section_.end() ? nullptr : it->second;
}

std::vector<std::string> MacroStore::sections() const {
    std::vector<std::string> out;
    for (const MacroState& m : states_) out.push_back(m.section);
    return out;
}

std::vector<std::pair<std::string, std::string>> MacroStore::variable_reprs(const std::string& section) const {
    std::vector<std::pair<std::string, std::string>> out;
    if (const MacroState* m = find(section))
        for (const auto& kv : m->vars) out.emplace_back(kv.first, py_repr(kv.second));
    return out;
}

std::vector<std::pair<std::string, std::string>> MacroStore::default_reprs(const std::string& section) const {
    std::vector<std::pair<std::string, std::string>> out;
    if (const MacroState* m = find(section))
        for (const auto& kv : m->defaults) out.emplace_back(kv.first, py_repr(kv.second));
    return out;
}

void MacroStore::take_snapshots(MacroState& m) {
    m.defaults.clear();
    m.last_reprs.clear();
    for (const auto& kv : m.vars) {
        m.defaults.emplace_back(kv.first, py_deepcopy(kv.second));
        m.last_reprs.emplace_back(kv.first, py_repr(kv.second));
    }
}

// The oracle's snapshot_vars: the `vars` event lists the variables whose repr differs from the previous snapshot.
void MacroStore::snapshot_vars(MacroState& m) {
    std::vector<std::pair<std::string, std::string>> cur, changed;
    for (const auto& kv : m.vars) cur.emplace_back(kv.first, py_repr(kv.second));
    for (const auto& c : cur) {
        const std::string* last = nullptr;
        for (const auto& l : m.last_reprs)
            if (l.first == c.first) last = &l.second;
        if (!last || *last != c.second) changed.push_back(c);
    }
    m.last_reprs = std::move(cur);
    if (!changed.empty())
        if (Observer* o = rt_.observer()) o->vars_changed(m.section, changed);
}

void MacroStore::load_macro(const MacroSpec& spec) {
    // (1) gcode_macro.py:128-132
    std::vector<std::string> words = split_words(spec.section);
    if (words.size() > 2)
        throw ConfigError("Name of section '" + spec.section + "' contains illegal whitespace");
    if (words.size() < 2) throw ConfigError("Section '" + spec.section + "' has no macro name");
    // (2)
    states_.emplace_back();
    MacroState* st = &states_.back();
    st->section = spec.section;
    st->name = words[1];
    st->alias = py_upper_ascii(st->name);
    st->rename_existing = spec.rename_existing;
    st->description = spec.description;
    // (3) the template
    const std::string tname = spec.section + ":gcode";
    try {
        st->tpl = cache_ ? cache_->get(tname, spec.gcode) : KjTemplate::compile(tname, spec.gcode);
    } catch (const std::runtime_error& e) {
        throw ConfigError("Error loading template '" + tname + "': " + e.what());
    }
    by_section_[spec.section] = st;
    // (4) rename_existing or a plain registration
    Handler handler = [this, st](GCodeCommand& g) { return run(*st, g); };
    if (spec.rename_existing) {
        if (CommandRegistry::is_traditional(st->alias) != CommandRegistry::is_traditional(*spec.rename_existing))
            throw ConfigError("G-Code macro rename of different types ('" + st->alias + "' vs '" +
                              *spec.rename_existing + "')");
        // handle_connect: take the command over, keep the old one under the new name
        rt_.on_connect([this, st, handler]() {
            CommandRegistry& reg = rt_.registry();
            std::optional<Entry> prev = reg.take_command(st->alias);
            if (!prev) throw ConfigError("Existing command '" + st->alias + "' not found in gcode_macro rename");
            prev->help = "Renamed builtin of '" + st->alias + "'";
            reg.put_command(*st->rename_existing, std::move(*prev));
            reg.register_command(st->alias, handler, false, st->description);
        });
    } else {
        rt_.registry().register_command(st->alias, handler, false, st->description);
    }
    // (5) SET_GCODE_VARIABLE MACRO=<name>
    rt_.registry().register_mux_command("SET_GCODE_VARIABLE", "MACRO", st->name,
                                        [this, st](GCodeCommand& g) { return set_variable(*st, g); },
                                        "Set the value of a G-Code macro variable");
    // (6) the variables
    for (const auto& v : spec.variables) {
        LiteralResult r = py_literal_eval(v.second);
        if (!r.ok)
            throw ConfigError("Option 'variable_" + v.first + "' in section '" + spec.section +
                              "' is not a valid literal: " + r.error);
        bool found = false;
        for (auto& kv : st->vars)
            if (kv.first == v.first) {
                kv.second = r.value;
                found = true;
            }
        if (!found) st->vars.emplace_back(v.first, r.value);
    }
    take_snapshots(*st);
}

void MacroStore::apply_overrides(const std::map<std::string, std::map<std::string, std::string>>& by_section) {
    for (const auto& sec : by_section) {
        MacroState* m = find(sec.first);
        if (!m) throw std::runtime_error("override of an unknown section '" + sec.first + "'");
        for (const auto& var : sec.second) {
            LiteralResult r = py_literal_eval(var.second);
            if (!r.ok)
                throw std::runtime_error("override of '" + var.first + "' in '" + sec.first + "': " + r.error);
            bool found = false;
            for (auto& kv : m->vars)
                if (kv.first == var.first) {
                    kv.second = r.value;
                    found = true;
                }
            if (!found) m->vars.emplace_back(var.first, r.value);
        }
        take_snapshots(*m);
    }
}

Step MacroStore::set_variable(MacroState& m, GCodeCommand& g) {
    // gcode_macro.py:181-193; the oracle snapshots the variables after every call, failed or not
    try {
        const std::string variable = g.get("VARIABLE");
        const std::string value = g.get("VALUE");
        std::pair<std::string, jinja::value>* slot = nullptr;
        for (auto& kv : m.vars)
            if (kv.first == variable) slot = &kv;
        if (!slot) throw CommandError("Unknown gcode_macro variable '" + variable + "'");
        LiteralResult r = py_literal_eval(value);
        if (!r.ok) throw CommandError("Unable to parse '" + value + "' as a literal: " + r.error);
        slot->second = r.value;
    } catch (...) {
        snapshot_vars(m);
        throw;
    }
    snapshot_vars(m);
    return Step::done();
}

Step MacroStore::run(MacroState& m, GCodeCommand& gcmd) {
    Observer* obs = rt_.observer();
    // The macro enter event is the first thing the oracle's cmd emits; every path out of here emits the exit event,
    // either below or, after a successful render, from the frame's on_pop (which also runs when the 32-frame limit
    // refuses the child frame).
    if (obs) obs->macro(m.alias, true);
    if (m.in_script) {
        if (obs) obs->macro(m.alias, false);
        throw CommandError("Macro " + m.alias + " called recursively");
    }

    // The render globals; a later insert replaces an earlier one (kwparams.update(context), then params, rawparams).
    auto flags = std::make_shared<RenderFlags>();
    auto g = jinja::mk_val<jinja::value_object>();
    for (const auto& kv : m.vars) g->insert(kv.first, kv.second);  // shared, not copied
    add_template_context(*g, rt_, status_, flags);
    // C5: a per-render copy of the parameters
    auto params = jinja::mk_val<jinja::value_object>();
    for (const auto& kv : gcmd.params().items()) params->insert(kv.first, kj_str(kv.second));
    g->insert("params", params);
    g->insert("rawparams", kj_str(gcmd.rawparams()));

    m.in_script = true;  // C2: set before the render
    KjResult r = render_limited(m.tpl, g, stats_, m.section);
    // a failing template may already have changed an own variable in place
    snapshot_vars(m);
    if (!r.ok) {
        m.in_script = false;
        if (obs) obs->macro(m.alias, false);
        throw CommandError(eval_error(m.section, *flags, r.error));
    }
    FrameOpts opts;
    MacroState* st = &m;
    opts.on_pop = [st, obs]() {
        st->in_script = false;
        if (obs) obs->macro(st->alias, false);
    };
    return Step::push(std::move(r.out), std::move(opts));
}

const DelayedState* MacroStore::find_delayed(const std::string& section) const {
    for (const DelayedState& d : delayed_)
        if (d.section == section) return &d;
    return nullptr;
}

void MacroStore::load_delayed(const DelayedSpec& spec) {
    // delayed_gcode.py:11-24, in its order
    std::vector<std::string> words = split_words(spec.section);
    if (words.size() < 2) throw ConfigError("Section '" + spec.section + "' has no delayed_gcode name");
    delayed_.emplace_back();
    DelayedState* st = &delayed_.back();
    st->section = spec.section;
    st->name = words[1];
    const std::string tname = spec.section + ":gcode";
    try {
        st->tpl = cache_ ? cache_->get(tname, spec.gcode) : KjTemplate::compile(tname, spec.gcode);
    } catch (const std::runtime_error& e) {
        delayed_.pop_back();
        throw ConfigError("Error loading template '" + tname + "': " + e.what());
    }
    if (spec.initial_duration < 0.0) {
        delayed_.pop_back();
        throw ConfigError("Option 'initial_duration' in section '" + spec.section + "' must have minimum of 0.0");
    }
    st->duration = spec.initial_duration;
    rt_.on_ready([this, st]() {
        const double waketime = st->duration != 0.0 ? rt_.host().now() + st->duration : kNever;
        st->handle = rt_.timers().add(
            st->section, [this, st](double eventtime, TimerList::Finished fin) { timer_event(*st, eventtime, std::move(fin)); },
            waketime);
        if (Observer* o = rt_.observer()) o->timer("register", st->section, waketime, std::nullopt);
    });
    rt_.registry().register_mux_command("UPDATE_DELAYED_GCODE", "ID", st->name,
                                        [this, st](GCodeCommand& g) { return update_delayed(*st, g); },
                                        "Update the duration of a delayed_gcode");
}

// DelayedGcode._gcode_timer_event (delayed_gcode.py:30-41). The template gets a fresh context with only `printer` and
// the action_* natives (create_template_context with no per-call additions): no `params`, no variables. A failure of
// the render or of the script is not echoed, only reported through the `fired` event.
void MacroStore::timer_event(DelayedState& d, double eventtime, TimerList::Finished finished) {
    d.inside_timer = true;
    DelayedState* st = &d;
    Observer* obs = rt_.observer();
    // nextwake is computed with the duration as it is after the run; repeat and inside_timer are cleared
    auto finish = [this, st, obs, eventtime, finished](const std::optional<std::string>& error) {
        const double next = st->repeat ? eventtime + st->duration : kNever;
        st->inside_timer = st->repeat = false;
        if (obs) obs->timer("fired", st->section, next, error);
        finished(next);
    };
    auto flags = std::make_shared<RenderFlags>();
    auto g = jinja::mk_val<jinja::value_object>();
    add_template_context(*g, rt_, status_, flags);
    KjResult r = render_limited(d.tpl, g, stats_, d.section);
    if (!r.ok) {
        finish(std::optional<std::string>(eval_error(d.section, *flags, r.error)));
        return;
    }
    rt_.runner().submit_script(r.out, [obs, finish](const JobResult& jr) {
        if (obs) obs->job("script", jr.ok, jr.ok ? std::string() : jr.error);
        finish(jr.ok ? std::nullopt : std::optional<std::string>(jr.error));
    });
}

// DelayedGcode.cmd_UPDATE_DELAYED_GCODE (delayed_gcode.py:44-52)
Step MacroStore::update_delayed(DelayedState& d, GCodeCommand& g) {
    d.duration = g.get_float("DURATION", 0.0);
    if (d.inside_timer) {
        d.repeat = d.duration != 0.0;
    } else if (d.handle >= 0) {
        const double waketime = d.duration != 0.0 ? rt_.host().now() + d.duration : kNever;
        rt_.timers().update(d.handle, waketime);
        if (Observer* o = rt_.observer()) o->timer("update", d.section, waketime, std::nullopt);
    }
    return Step::done();
}

}  // namespace ph::gc
