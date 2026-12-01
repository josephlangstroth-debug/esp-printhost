// SPDX-License-Identifier: GPL-3.0-only
// ratos_diff: renders every golden case of host/tools/ratos_oracle (Klipper's own Jinja2) with kjinja
// and reports how far the engine is from Klipper. PC tool only. It measures, it never normalises:
// a case matches only if the output text is byte-identical and the recorded action_* calls are equal.
//
//   ratos_diff <golden-dir> [--macro NAME] [--ctx cold|ready|printing] [--kind ok|raise_error|exception]
//              [--show N] [--id CASE_ID] [--summary-json FILE] [--groups N] [--no-fork] [--strict-causes] [--raw]
//              [--skip-if-missing]
//   ratos_diff <golden-dir> --eval 'TEMPLATE' | --eval-file FILE [--ctx ready] [--macro NAME] [--param NAME=VALUE ...]
// --eval is the kjinja twin of `oracle.py --eval`: it renders one template text against a context and prints
// what the engine renders to stdout (ACTION lines and errors go to stderr), to compare the two by hand.
// --raw prints, for every selected case, the golden and the engine output with control characters escaped
// (use it with --id); --strict-causes also normalises bare identifiers and operators in error causes.
// --skip-if-missing exits 77 with a message when the golden files are absent (ctest turns 77 into "skipped").
// Exit status: 0 only at mismatch 0. A golden exception case where the engine fails for another reason than Python
// (WRONG_REASON: the engine's error must name the exception class Python raised) is a mismatch.
//
// Every case runs in a forked child process (results come back through a pipe), so a hard crash or an
// endless loop inside the engine becomes a CRASH mismatch for that case instead of killing the run.
// --no-fork renders in-process (use it with --id and a debugger). The golden format is documented in
// host/tools/ratos_oracle/README.md.
#include <kjinja/kjinja.h>

// the lexer and parser, run on their own so a syntax error is told apart from a run-time one by where it
// happened and not by how its message starts (kjinja.h silences -Wunused-function around its own includes)
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include <kjinja/lexer.h>
#include <kjinja/parser.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#define RD_HAVE_FORK 1
#else
#define RD_HAVE_FORK 0
#endif

using json = nlohmann::ordered_json;

namespace {

// ---- JSON <-> engine values ----------------------------------------------------------------------
// numbers: integers -> int, anything with a fraction or exponent -> float (1.0 stays a float),
// true/false -> bool, null -> none. Object key order is kept (ordered_json and value_object both
// keep insertion order).
jinja::value to_val(const json& j) {
    switch (j.type()) {
        case json::value_t::null: return kj_none();
        case json::value_t::boolean: return kj_bool(j.get<bool>());
        case json::value_t::number_integer: return kj_int(j.get<long long>());
        case json::value_t::number_unsigned: return kj_int(static_cast<long long>(j.get<unsigned long long>()));
        case json::value_t::number_float: return kj_float(j.get<double>());
        case json::value_t::string: return kj_str(j.get_ref<const std::string&>());
        case json::value_t::array: {
            auto a = jinja::mk_val<jinja::value_array>();
            for (const auto& e : j) a->push_back(to_val(e));
            return a;
        }
        case json::value_t::object: {
            // {"__tuple__": [items]} is a Python tuple (ratos_oracle/README.md, "Lossy mappings")
            if (j.size() == 1 && j.begin().key() == "__tuple__" && j.begin().value().is_array()) {
                std::vector<jinja::value> items;
                for (const auto& e : j.begin().value()) items.push_back(to_val(e));
                return jinja::mk_val<jinja::value_tuple>(std::move(items));
            }
            auto o = jinja::mk_val<jinja::value_object>();
            for (auto it = j.begin(); it != j.end(); ++it) o->insert(it.key(), to_val(it.value()));
            return o;
        }
        default: return kj_none();
    }
}

// what a template handed to an action_* function, as JSON (the shape the golden uses)
json from_val(const jinja::value& v) {
    using jinja::value_kind;
    switch (v->kind) {
        case value_kind::INTEGER: return static_cast<long long>(v->as_int());
        case value_kind::REAL: return v->as_float();
        case value_kind::STRING: return v->as_string().str();
        case value_kind::BOOLEAN: return v->as_bool();
        case value_kind::ARRAY:
        case value_kind::TUPLE: {
            json a = json::array();
            for (const auto& e : v->as_array()) a.push_back(from_val(e));
            if (v->kind == value_kind::TUPLE) {
                json t = json::object();
                t["__tuple__"] = std::move(a);
                return t;
            }
            return a;
        }
        case value_kind::OBJECT: {
            json o = json::object();
            for (const auto& kv : v->as_ordered_object()) o[kv.first->as_string().str()] = from_val(kv.second);
            return o;
        }
        case value_kind::NONE:
        case value_kind::UNDEFINED: return nullptr;
        default: return v->as_string().str();
    }
}

// ---- the action functions, as Klipper's PrinterGCodeMacro defines them -----------------------------
struct Recorder {
    json actions = json::array();
    bool raised = false;   // set by action_raise_error: tells our abort from an engine error
};

// str(msg), which Klipper's recording of action_raise_error applies (the engine's own text for non-strings)
std::string py_str(const jinja::value& v) { return jinja::value_to_py_str(v); }

void add_actions(const jinja::value_object& g, Recorder& rec) {
    using namespace jinja;
    // Python's binding of one parameter that may be given by position or by keyword (def f(self, msg)): a surplus positional argument,
    // an unknown keyword, a name given twice and a missing required one are TypeErrors. Returns the argument or null (not given).
    auto bind_one = [](const func_args& a, const char* pname, bool required, const char* fname) -> value {
        std::vector<value> pos;
        value kw;
        for (const auto& x : a.get_args()) {
            if (auto* k = cast_val<value_kwarg>(x)) {
                if (k->key != pname) throw std::runtime_error(std::string("TypeError: ") + fname + "() got an unexpected keyword argument '" + k->key + "'");
                kw = k->val;
            } else pos.push_back(x);
        }
        if (pos.size() > 1) throw std::runtime_error(std::string("TypeError: ") + fname + "() takes 2 positional arguments but " + std::to_string(pos.size() + 1) + " were given");
        if (!pos.empty() && kw) throw std::runtime_error(std::string("TypeError: ") + fname + "() got multiple values for argument '" + pname + "'");
        if (!pos.empty()) return pos[0];
        if (kw) return kw;
        if (required) throw std::runtime_error(std::string("TypeError: ") + fname + "() missing 1 required positional argument: '" + pname + "'");
        return nullptr;
    };
    g->insert("action_respond_info", kj_func("action_respond_info", [&rec, bind_one](const func_args& a) -> value {
        value m = bind_one(a, "msg", true, "_action_respond_info");
        rec.actions.push_back(json::array({"action_respond_info", from_val(m)}));
        return kj_str("");   // Klipper's _action_respond_info returns ""
    }));
    g->insert("action_raise_error", kj_func("action_raise_error", [&rec, bind_one](const func_args& a) -> value {
        std::string msg = py_str(bind_one(a, "msg", true, "_action_raise_error"));
        rec.actions.push_back(json::array({"action_raise_error", msg}));
        rec.raised = true;
        throw std::runtime_error(msg);
    }));
    g->insert("action_emergency_stop", kj_func("action_emergency_stop", [&rec, bind_one](const func_args& a) -> value {
        value m = bind_one(a, "msg", false, "_action_emergency_stop");
        // "Shutdown due to %s" % (msg,): the message is str(msg)
        rec.actions.push_back(json::array({"action_emergency_stop", m ? json(py_str(m)) : json("action_emergency_stop")}));
        return kj_str("");
    }));
    g->insert("action_call_remote_method", kj_func("action_call_remote_method", [&rec](const func_args& a) -> value {
        // def _action_call_remote_method(self, method, **kwargs): the method by position or by name, the rest are kwargs
        std::vector<value> pos;
        value method;
        json kwargs = json::object();
        for (const auto& x : a.get_args()) {
            if (auto* kw = cast_val<value_kwarg>(x)) {
                if (kw->key == "method") method = kw->val; else kwargs[kw->key] = from_val(kw->val);
            } else pos.push_back(x);
        }
        if (pos.size() > 1) throw std::runtime_error("TypeError: _action_call_remote_method() takes 2 positional arguments but " + std::to_string(pos.size() + 1) + " were given");
        if (!pos.empty() && method) throw std::runtime_error("TypeError: _action_call_remote_method() got multiple values for argument 'method'");
        if (!pos.empty()) method = pos[0];
        if (!method) throw std::runtime_error("TypeError: _action_call_remote_method() missing 1 required positional argument: 'method'");
        json call = json::object();
        call["method"] = from_val(method);
        call["kwargs"] = kwargs;
        rec.actions.push_back(json::array({"action_call_remote_method", call}));
        return kj_str("");
    }));
}

// ---- one render ------------------------------------------------------------------------------------
struct Outcome {
    bool ok = false;
    std::string out, error;
    bool raised = false;
    bool parse_failed = false;   // the template does not lex or parse (checked before rendering)
    json actions = json::array();
};

// Globals as GCodeMacro.cmd builds them: every variable of the macro as a top-level name (its RUNTIME
// variables, i.e. what printer["gcode_macro NAME"] holds in this context, not the config defaults of
// macros.json: the oracle's contexts have the startup macros' SET_GCODE_VARIABLE effects applied), then printer,
// the action functions, params and rawparams. A delayed_gcode template gets only printer and the
// action functions (DelayedGcode renders with create_template_context() alone).
Outcome render_case(const json& macro, const json& vars, const json& printer_ctx, const json& cs) {
    Outcome o;
    Recorder rec;
    auto g = jinja::mk_val<jinja::value_object>();
    const std::string& name = cs["macro"].get_ref<const std::string&>();
    bool delayed = name.rfind("delayed_gcode ", 0) == 0;
    if (!delayed) {
        for (auto it = vars.begin(); it != vars.end(); ++it)
            g->insert(it.key(), to_val(it.value()));
    }
    {   // Klipper's printer is a GetStatusWrapper: item access, `in` and iteration only
        jinja::value pv = to_val(printer_ctx["printer"]);
        if (jinja::is_val<jinja::value_object>(pv)) jinja::cast_val<jinja::value_object>(pv)->is_status = true;
        g->insert("printer", pv);
    }
    add_actions(g, rec);
    if (!delayed) {
        g->insert("params", to_val(cs["params"]));
        g->insert("rawparams", kj_str(cs["rawparams"].get<std::string>()));
    }
    const std::string& text = macro["gcode"].get_ref<const std::string&>();
    try {
        jinja::lexer lx;
        jinja::lexer_result toks = lx.tokenize(text);
        jinja::program prog = jinja::parse_from_tokens(toks);
        (void)prog;
    } catch (const std::exception&) { o.parse_failed = true; }
    KjResult r = kj_render(text, g);
    o.ok = r.ok;
    o.out = std::move(r.out);
    o.error = std::move(r.error);
    o.raised = rec.raised;
    o.actions = std::move(rec.actions);
    return o;
}

json outcome_to_json(const Outcome& o) {
    json j;
    j["ok"] = o.ok; j["out"] = o.out; j["error"] = o.error; j["raised"] = o.raised; j["actions"] = o.actions;
    j["parse_failed"] = o.parse_failed;
    return j;
}

// A crash is reported, never hidden: crash is non-empty and says how the child ended.
bool run_isolated(const std::function<Outcome()>& fn, Outcome& o, std::string& crash, unsigned timeout_s) {
#if RD_HAVE_FORK
    int fd[2];
    if (pipe(fd) != 0) { crash = "pipe() failed"; return false; }
    fflush(stdout); fflush(stderr);
    pid_t pid = fork();
    if (pid < 0) { close(fd[0]); close(fd[1]); crash = "fork() failed"; return false; }
    if (pid == 0) {
        close(fd[0]);
        alarm(timeout_s);
        std::string s = outcome_to_json(fn()).dump();
        size_t off = 0;
        while (off < s.size()) {
            ssize_t n = write(fd[1], s.data() + off, s.size() - off);
            if (n <= 0) _exit(3);
            off += static_cast<size_t>(n);
        }
        close(fd[1]);
        _exit(0);
    }
    close(fd[1]);
    std::string buf;
    char tmp[65536];
    for (;;) {
        ssize_t n = read(fd[0], tmp, sizeof tmp);
        if (n > 0) buf.append(tmp, static_cast<size_t>(n));
        else if (n == 0) break;
        else if (errno != EINTR) break;
    }
    close(fd[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    if (WIFSIGNALED(st)) {
        int sg = WTERMSIG(st);
        crash = sg == SIGALRM ? "timeout (" + std::to_string(timeout_s) + " s, endless loop?)"
                              : std::string("killed by signal ") + std::to_string(sg) + " (" + strsignal(sg) + ")";
        return false;
    }
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) { crash = "child exited with status " + std::to_string(WEXITSTATUS(st)); return false; }
    try {
        json j = json::parse(buf);
        o.ok = j["ok"]; o.out = j["out"].get<std::string>(); o.error = j["error"].get<std::string>();
        o.raised = j["raised"]; o.actions = j["actions"]; o.parse_failed = j["parse_failed"];
    } catch (const std::exception& e) { crash = std::string("unreadable child result: ") + e.what(); return false; }
    return true;
#else
    (void)timeout_s;
    try { o = fn(); return true; } catch (const std::exception& e) { crash = e.what(); return false; }
#endif
}

// ---- classification --------------------------------------------------------------------------------
// the engine's error text has a source excerpt of the template in it; strip it down to the cause
std::string error_cause(const std::string& e) {
    if (e.rfind("lexer: ", 0) == 0 || e.rfind("parser: ", 0) == 0) return e.substr(0, e.find('\n'));
    std::string node = "?";
    size_t a = e.find("While executing ");
    if (a != std::string::npos) {
        size_t b = e.find(" at line", a);
        if (b != std::string::npos) node = e.substr(a + 16, b - a - 16);
    } else if ((a = e.find("Error executing ")) != std::string::npos) {
        size_t b = e.find(" at position", a);
        if (b != std::string::npos) node = e.substr(a + 16, b - a - 16);
    }
    size_t src = e.find("in source:\n");
    size_t m = e.find("\nError: ", src == std::string::npos ? 0 : src);
    std::string inner;
    if (m != std::string::npos) inner = e.substr(m + 8);
    else if ((a = e.find("Error executing ")) != std::string::npos) {
        size_t c = e.find(": ", a);
        inner = c == std::string::npos ? e : e.substr(c + 2);
    } else inner = e;
    return "[" + node + "] " + inner;
}

bool g_keep_names = true;   // keep bare identifiers ('round') and short operator literals ("%") in a cause; all other literals are normalised

std::string normalise(const std::string& s) {
    std::string r;
    size_t i = 0;
    while (i < s.size()) {
        char c = s[i];
        if (c == '\'' || c == '"') {
            size_t j = s.find(c, i + 1);
            if (j == std::string::npos) { r += c; i++; continue; }
            std::string lit = s.substr(i + 1, j - i - 1);
            bool ident = !lit.empty() && (std::isalpha(static_cast<unsigned char>(lit[0])) || lit[0] == '_');
            for (char ch : lit) if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '_') ident = false;
            bool punct = !lit.empty() && lit.size() <= 4;   // an operator such as "%" or "**" is a cause, not template text
            for (char ch : lit) if (std::isalnum(static_cast<unsigned char>(ch)) || std::isspace(static_cast<unsigned char>(ch))) punct = false;
            if (g_keep_names && ((ident && lit.size() <= 40) || punct)) r += std::string(1, c) + lit + c;
            else r += "'Q'";
            i = j + 1;
        } else if (std::isdigit(static_cast<unsigned char>(c))) {
            while (i < s.size() && (std::isdigit(static_cast<unsigned char>(s[i])))) i++;
            r += 'N';
        } else { r += c; i++; }
    }
    return r;
}

std::vector<std::string> split_lines(const std::string& s) {
    std::vector<std::string> v;
    size_t p = 0;
    for (;;) {
        size_t q = s.find('\n', p);
        if (q == std::string::npos) { v.push_back(s.substr(p)); break; }
        v.push_back(s.substr(p, q - p));
        p = q + 1;
    }
    return v;
}

std::string digits_to_hash(std::string s) {
    for (char& c : s) if (std::isdigit(static_cast<unsigned char>(c))) c = '#';
    return s;
}

std::vector<std::string> split_tokens(const std::string& s) {
    std::vector<std::string> v;
    std::istringstream is(s);
    std::string t;
    while (is >> t) v.push_back(t);
    return v;
}

// a token reduced to a shape that carries no template text: numbers keep their digit count
std::string tok_shape(const std::string& t) {
    if (t.empty()) return "<missing>";
    size_t i = 0;
    if (t[i] == '-' || t[i] == '+') i++;
    size_t d = 0;
    while (i < t.size() && std::isdigit(static_cast<unsigned char>(t[i]))) { i++; d++; }
    if (i < t.size() && t[i] == '.') { i++; while (i < t.size() && std::isdigit(static_cast<unsigned char>(t[i]))) { i++; d++; } }
    if (d && i < t.size() && (t[i] == 'e' || t[i] == 'E')) {
        i++;
        if (i < t.size() && (t[i] == '-' || t[i] == '+')) i++;
        while (i < t.size() && std::isdigit(static_cast<unsigned char>(t[i]))) i++;
    }
    if (d && i == t.size()) return digits_to_hash(t);
    if (t[0] == '[' || t[0] == '{' || t[0] == '(') return "<container>";
    if (t == "None" || t == "True" || t == "False") return t;
    return "<text>";
}

struct Diff {
    size_t line = 0;                 // 1-based line of the first difference
    std::string exp_line, act_line;  // the two lines ("<end of output>" if one side ran out)
    std::string tok_cause;           // first differing token pair as shapes, free of template text
};

Diff first_diff(const std::string& exp, const std::string& act) {
    auto e = split_lines(exp), a = split_lines(act);
    Diff d;
    size_t n = std::max(e.size(), a.size());
    for (size_t i = 0; i < n; i++) {
        bool he = i < e.size(), ha = i < a.size();
        if (he && ha && e[i] == a[i]) continue;
        d.line = i + 1;
        d.exp_line = he ? e[i] : "<end of output>";
        d.act_line = ha ? a[i] : "<end of output>";
        auto te = split_tokens(he ? e[i] : ""), ta = split_tokens(ha ? a[i] : "");
        size_t m = std::max(te.size(), ta.size());
        size_t k = 0;
        for (; k < m; k++) if (k >= te.size() || k >= ta.size() || te[k] != ta[k]) break;
        if (!he) d.tok_cause = "expected output ended, engine printed more";
        else if (!ha) d.tok_cause = "engine output ended, expected more";
        else if (k >= m) d.tok_cause = "same words, different whitespace";
        else d.tok_cause = tok_shape(k < te.size() ? te[k] : "") + " -> " + tok_shape(k < ta.size() ? ta[k] : "");
        return d;
    }
    return d;
}

std::string gout_raw(const json& cs) { return cs["out"].get<std::string>(); }

std::string trunc(const std::string& s, size_t n = 220) { return s.size() <= n ? s : s.substr(0, n) + "...(" + std::to_string(s.size()) + " chars)"; }

std::string hex8(const std::string& s) {
    unsigned long long h = 1469598103934665603ull;
    for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
    char b[17];
    snprintf(b, sizeof b, "%016llx", h);
    return std::string(b, 8);
}

struct Example { std::string id, a, b, err; };
struct Group {
    std::string cause;           // shown on the console
    std::string json_cause;      // goes into --summary-json (no template text)
    size_t count = 0;
    std::set<std::string> macros;
    std::vector<std::string> ids;
    std::vector<Example> ex;
};

const char* const CLASSES[] = {"PARSE", "RUNTIME", "SHOULD_FAIL", "WRONG_ABORT", "WRONG_REASON", "OUTPUT", "ACTIONS", "CRASH"};

// "N expected, M engine; first difference at call i (different function | same function, different argument)"
std::string action_diff(const json& g, const json& e) {
    size_t i = 0;
    while (i < g.size() && i < e.size() && g[i].dump() == e[i].dump()) i++;
    std::string s = std::to_string(g.size()) + " calls expected, " + std::to_string(e.size()) + " engine; ";
    if (i >= g.size() || i >= e.size()) return s + "one list is a prefix of the other";
    s += "first difference at call " + std::to_string(i + 1) + ": ";
    s += g[i][0] != e[i][0] ? "different function (" + g[i][0].get<std::string>() + " vs " + e[i][0].get<std::string>() + ")"
                            : "same function " + g[i][0].get<std::string>() + ", different argument";
    return s;
}

}  // namespace

int main(int argc, char** argv) {
    bool skip_if_missing = false;
    std::vector<std::string> eval_texts; bool have_eval = false, eval_many = false; std::map<std::string, std::string> eval_params;
    std::string dir, only_macro, only_ctx, only_kind, only_id, summary_path, check_cases;
    size_t show = 0, max_groups = 40;
    bool fork_mode = RD_HAVE_FORK, raw = false;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto val = [&]() -> std::string {
            if (i + 1 >= argc) { fprintf(stderr, "ratos_diff: %s needs a value\n", a.c_str()); exit(2); }
            return argv[++i];
        };
        if (a == "--macro") only_macro = val();
        else if (a == "--ctx") only_ctx = val();
        else if (a == "--kind") only_kind = val();
        else if (a == "--id") only_id = val();
        else if (a == "--show") show = std::stoul(val());
        else if (a == "--groups") max_groups = std::stoul(val());
        else if (a == "--summary-json") summary_path = val();
        else if (a == "--no-fork") fork_mode = false;
        else if (a == "--skip-if-missing") skip_if_missing = true;
        else if (a == "--raw") raw = true;
        else if (a == "--eval") { eval_texts.push_back(val()); have_eval = true; }
        else if (a == "--check-cases") { check_cases = val(); have_eval = true; }   // JSON lines [template, ok, output, actions] computed by the oracle (tools/gen_action_cases.py)
        else if (a == "--eval-file") {   // one template per line, each rendered on its own, printed with its output
            std::ifstream ef(val()); std::string l;
            while (std::getline(ef, l)) if (!l.empty()) eval_texts.push_back(l);
            have_eval = true; eval_many = true;
        }
        else if (a == "--param") { std::string kv = val(); size_t q = kv.find('='); if (q == std::string::npos) { fprintf(stderr, "ratos_diff: --param needs NAME=VALUE\n"); return 2; } eval_params[kv.substr(0, q)] = kv.substr(q + 1); }
        else if (a == "--strict-causes") g_keep_names = false;
        else if (!a.empty() && a[0] != '-' && dir.empty()) dir = a;
        else { fprintf(stderr, "ratos_diff: unknown argument %s\n", a.c_str()); return 2; }
    }
    if (have_eval && dir.empty()) dir = ".";   // --eval needs the golden dir for its contexts: give it as the first argument
    if (skip_if_missing && !dir.empty() && !std::ifstream(dir + "/cases.jsonl")) {
        // ctest runs this with SKIP_RETURN_CODE 77: the golden files are generated, not committed (RatOS text carries no licence)
        printf("SKIPPED: no golden files in %s (generate them with: python3 host/tools/ratos_oracle/make_golden.py)\n", dir.c_str());
        return 77;
    }
    if (dir.empty()) {
        fprintf(stderr, "usage: ratos_diff <golden-dir> [--macro NAME] [--ctx cold|ready|printing] [--kind ok|raise_error|exception]\n"
                        "                  [--show N] [--id CASE_ID] [--summary-json FILE] [--groups N] [--no-fork] [--strict-causes] [--raw] [--skip-if-missing]\n");
        return 2;
    }
    for (char& c : only_macro) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));

    json macros;
    std::map<std::string, json> ctxs;
    try {
        std::ifstream mf(dir + "/macros.json");
        if (!mf) throw std::runtime_error("cannot open " + dir + "/macros.json");
        macros = json::parse(mf);
        for (const char* c : {"cold", "ready", "printing"}) {
            std::ifstream cf(dir + "/ctx_" + c + ".json");
            if (cf) ctxs[c] = json::parse(cf);
        }
    } catch (const std::exception& e) { fprintf(stderr, "ratos_diff: %s\n", e.what()); return 2; }

    // macros.json key (upper-cased name) -> the "gcode_macro <name as written>" key of each context
    std::map<std::string, std::map<std::string, std::string>> varkeys;
    for (const auto& c : ctxs) {
        for (auto it = c.second["printer"].begin(); it != c.second["printer"].end(); ++it) {
            const std::string& k = it.key();
            if (k.rfind("gcode_macro ", 0) != 0) continue;
            std::string up = k.substr(12);
            for (char& ch : up) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            varkeys[c.first][up] = k;
        }
    }

    if (!check_cases.empty()) {   // the action functions and anything else a unit test of the engine cannot reach: the oracle's rows against kjinja
        std::ifstream cf(check_cases);
        if (!cf) { fprintf(stderr, "ratos_diff: cannot open %s\n", check_cases.c_str()); return 2; }
        json cs = json::object();
        cs["macro"] = "EVAL"; cs["rawparams"] = ""; cs["params"] = json::object();
        std::string line;
        int n = 0, bad = 0;
        while (std::getline(cf, line)) {
            if (line.empty()) continue;
            json row = json::parse(line);
            json macro = json::object();
            macro["gcode"] = row[0];
            Outcome o = render_case(macro, json::object(), ctxs["ready"], cs);
            n++;
            const bool want_ok = row[1].get<bool>();
            if (o.ok != want_ok || (want_ok && o.out != row[2].get<std::string>()) || o.actions != row[3]) {
                bad++;
                printf("MISMATCH %s\n   oracle: ok=%d out=[%s] actions=%s\n   kjinja: ok=%d out=[%s] actions=%s %s\n", row[0].get<std::string>().c_str(), want_ok ? 1 : 0,
                       want_ok ? row[2].get<std::string>().c_str() : "", row[3].dump().c_str(), o.ok ? 1 : 0, o.out.c_str(), o.actions.dump().c_str(), o.ok ? "" : o.error.c_str());
            }
        }
        printf("action cases %d  mismatch %d\n", n, bad);
        return bad ? 1 : 0;
    }
    if (have_eval) {   // like oracle.py --eval: render one template text, print what it renders to stdout, errors and ACTION lines to stderr
        std::string cn = only_ctx.empty() ? "ready" : only_ctx;
        if (!ctxs.count(cn)) { fprintf(stderr, "ratos_diff: no context %s\n", cn.c_str()); return 2; }
        json cs = json::object(), vars = json::object();
        cs["macro"] = only_macro.empty() ? "EVAL" : only_macro; cs["rawparams"] = "";
        cs["params"] = json::object();
        for (const auto& kv : eval_params) cs["params"][kv.first] = kv.second;
        if (!only_macro.empty()) {
            auto f = varkeys[cn].find(only_macro);
            if (f == varkeys[cn].end()) { fprintf(stderr, "ratos_diff: no macro %s\n", only_macro.c_str()); return 2; }
            vars = ctxs[cn]["printer"][f->second];
        }
        int rc = 0;
        for (const std::string& text : eval_texts) {
            json macro = json::object();
            macro["gcode"] = text;
            Outcome o = render_case(macro, vars, ctxs[cn], cs);
            FILE* ef = eval_many ? stdout : stderr;
            if (eval_many) printf("=== %s\nkjinja: ", text.c_str());
            for (const auto& a : o.actions) fprintf(ef, "ACTION %s%s", a.dump().c_str(), eval_many ? " " : "\n");
            if (!o.ok) {
                std::string e = eval_many ? error_cause(o.error) : o.error;
                fprintf(ef, "kjinja error%s: %s\n", o.raised ? " (action_raise_error)" : "", e.c_str());
                rc = 1;
            } else {
                fwrite(o.out.data(), 1, o.out.size(), stdout);
                if (eval_many) printf("\n");
            }
        }
        return rc;
    }

    std::vector<json> cases;
    {
        std::ifstream f(dir + "/cases.jsonl");
        if (!f) { fprintf(stderr, "ratos_diff: cannot open %s/cases.jsonl\n", dir.c_str()); return 2; }
        std::string line;
        while (std::getline(f, line)) {
            if (line.empty()) continue;
            json c = json::parse(line);
            if (!only_macro.empty() && c["macro"] != only_macro) continue;
            if (!only_ctx.empty() && c["ctx"] != only_ctx) continue;
            if (!only_kind.empty() && c["kind"] != only_kind) continue;
            if (!only_id.empty() && c["id"] != only_id) continue;
            cases.push_back(std::move(c));
        }
    }
    if (cases.empty()) { fprintf(stderr, "ratos_diff: no case selected\n"); return 2; }

    std::map<std::string, std::map<std::string, Group>> groups;   // class -> cause -> group
    std::map<std::string, size_t> class_count;
    std::map<std::string, std::pair<size_t, size_t>> per_macro;   // macro -> (cases, matches)
    size_t matches = 0, vacuous = 0;
    std::vector<std::string> crash_ids;
    std::map<std::string, std::pair<size_t, std::set<std::string>>> exc_match_causes;   // engine failure cause of matched exception cases

    for (const json& cs : cases) {
        const std::string id = cs["id"], macro_name = cs["macro"], kind = cs["kind"];
        if (!macros.contains(macro_name) || !ctxs.count(cs["ctx"])) {
            fprintf(stderr, "ratos_diff: case %s refers to an unknown macro or context\n", id.c_str());
            return 2;
        }
        const json& macro = macros[macro_name];
        const json& pctx = ctxs[cs["ctx"].get<std::string>()];
        // the macro's runtime variables: the object "gcode_macro <name as written>" of this context
        const json* vars = &macro["variables"];
        {
            auto& km = varkeys[cs["ctx"].get<std::string>()];
            auto f = km.find(macro_name);
            if (f != km.end()) vars = &pctx["printer"][f->second];
        }
        Outcome o;
        std::string crash;
        bool ran;
        if (fork_mode) ran = run_isolated([&] { return render_case(macro, *vars, pctx, cs); }, o, crash, 60);
        else {
            try { o = render_case(macro, *vars, pctx, cs); ran = true; }
            catch (const std::exception& e) { ran = false; crash = std::string("uncaught exception: ") + e.what(); }
        }
        if (raw && ran) {
            auto esc = [](const std::string& t) { std::string r; for (char c : t) { if (c == '\n') r += "\\n\n"; else r += c; } return r; };
            printf("---- %s\n-- golden (%s) out, newlines marked:\n%s<EOF>\n-- engine ok=%d out:\n%s<EOF>\n-- engine error: %s\n-- golden actions %s\n-- engine actions %s\n",
                   id.c_str(), kind.c_str(), esc(gout_raw(cs)).c_str(), o.ok ? 1 : 0, esc(o.out).c_str(), o.error.c_str(),
                   cs["actions"].dump().c_str(), o.actions.dump().c_str());
        }
        auto& pm = per_macro[macro_name];
        pm.first++;

        const json& gact = cs["actions"];
        const std::string gout = cs["out"];
        std::string cls, cause, jcause;
        Example ex{id, "", "", ""};
        bool vac = false;
        const bool parse_fail = ran && !o.ok && o.parse_failed;
        const bool acts_eq = ran && o.actions.dump() == gact.dump();

        if (!ran) {
            cls = "CRASH"; cause = jcause = crash;
            ex.err = crash;
        } else if (kind == "ok") {
            if (o.ok && !o.raised && o.out == gout && acts_eq) { /* match */ }
            else if (parse_fail) { cls = "PARSE"; cause = normalise(error_cause(o.error)); ex.err = o.error; }
            else if (!o.ok && o.raised) { cls = "WRONG_ABORT"; cause = "golden ok, engine stopped through action_raise_error"; ex.err = o.error; }
            else if (!o.ok) { cls = "RUNTIME"; cause = normalise(error_cause(o.error)); ex.err = o.error; }
            else if (o.out != gout) {
                Diff d = first_diff(gout, o.out);
                cls = "OUTPUT";
                cause = digits_to_hash(d.exp_line) + "   =>   " + digits_to_hash(d.act_line);
                jcause = "first differing token: " + d.tok_cause + " [sig " + hex8(cause) + "]";
                ex.a = "line " + std::to_string(d.line) + " expected: " + trunc(d.exp_line);
                ex.b = "line " + std::to_string(d.line) + " engine:   " + trunc(d.act_line);
            } else {
                cls = "ACTIONS";
                cause = jcause = action_diff(gact, o.actions);
                ex.a = "expected " + trunc(gact.dump()); ex.b = "engine   " + trunc(o.actions.dump());
            }
        } else if (kind == "raise_error") {
            if (o.raised && !o.ok && o.out.empty() && acts_eq) { /* match */ }
            else if (parse_fail) { cls = "PARSE"; cause = normalise(error_cause(o.error)); ex.err = o.error; }
            else if (o.ok) { cls = "WRONG_ABORT"; cause = "golden raise_error, engine rendered ok"; ex.a = "engine out: " + trunc(o.out, 120); }
            else if (!o.raised) { cls = "RUNTIME"; cause = normalise(error_cause(o.error)); ex.err = o.error; }
            else { cls = "ACTIONS"; cause = jcause = action_diff(gact, o.actions);
                   ex.a = "expected " + trunc(gact.dump()); ex.b = "engine   " + trunc(o.actions.dump()); }
        } else {   // exception: real Jinja2 raised something other than action_raise_error
            if (o.ok) { cls = "SHOULD_FAIL"; cause = jcause = cs["exc_type"].get<std::string>(); ex.a = "golden: " + trunc(cs["error"].get<std::string>(), 160); ex.b = "engine out: " + trunc(o.out, 100); }
            else if (o.raised) { cls = "WRONG_ABORT"; cause = "golden exception, engine stopped through action_raise_error"; ex.err = o.error; }
            else if (!acts_eq) {
                if (parse_fail && o.actions.empty()) { cls = "PARSE"; cause = normalise(error_cause(o.error)); ex.err = o.error; }
                else { cls = "ACTIONS"; cause = jcause = action_diff(gact, o.actions) + " (before the failure)";
                       ex.a = "expected " + trunc(gact.dump()); ex.b = "engine   " + trunc(o.actions.dump()); }
            } else {
                // the engine failed too; it must fail for the reason Python failed: the engine's errors that stand for a
                // Python exception carry its name ("UndefinedError: ...", "KeyError: ..."), so a parse error or an unrelated
                // engine gap (an unknown filter, a type check) is a WRONG_REASON, not a match
                std::string want = cs["exc_type"].get<std::string>();
                want = want.substr(want.rfind('.') + 1);
                if (parse_fail || o.error.find(want) == std::string::npos) {
                    cls = "WRONG_REASON"; cause = "golden " + want + ", engine: " + normalise(error_cause(o.error)); ex.a = "golden: " + trunc(cs["error"].get<std::string>(), 160); ex.err = o.error;
                }
            }
        }
        if (cls.empty()) {
            matches++; pm.second++;
            if (vac) vacuous++;
            if (kind == "exception") {
                std::string want = cs["exc_type"].get<std::string>();
                auto& e = exc_match_causes[want.substr(want.rfind('.') + 1) + " <- " + normalise(error_cause(o.error))];
                e.first++; e.second.insert(macro_name);
            }
            continue;
        }
        if (jcause.empty()) jcause = cause;
        class_count[cls]++;
        Group& g = groups[cls][cause];
        if (g.cause.empty()) { g.cause = cause; g.json_cause = jcause; }
        g.count++;
        g.macros.insert(macro_name);
        if (g.ids.size() < 25) g.ids.push_back(id);
        if (g.ex.size() < std::max<size_t>(show, 0)) g.ex.push_back(ex);
        if (cls == "CRASH") crash_ids.push_back(id + "  " + crash);
    }

    const size_t N = cases.size(), K = N - matches;
    size_t macros_all = 0, macros_none = 0;
    for (const auto& kv : per_macro) {
        if (kv.second.second == kv.second.first) macros_all++;
        if (kv.second.second == 0) macros_none++;
    }

    printf("cases %zu  match %zu  mismatch %zu\n", N, matches, K);
    for (const char* c : CLASSES) printf("  %-12s %zu\n", c, class_count.count(c) ? class_count[c] : (size_t)0);
    printf("macros: %zu with cases, %zu match in all their cases, %zu match in none\n", per_macro.size(), macros_all, macros_none);
    printf("note: %zu of the %zu matches are exception cases in which the engine failed at parse time (a vacuous match: Klipper also failed, the engine for another reason)\n", vacuous, matches);
    {
        size_t n = 0;
        for (const auto& kv : exc_match_causes) n += kv.second.first;
        std::vector<std::pair<std::string, std::pair<size_t, std::set<std::string>>>> v(exc_match_causes.begin(), exc_match_causes.end());
        std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second.first != b.second.first ? a.second.first > b.second.first : a.first < b.first; });
        printf("\nmatched exception cases: %zu. The engine failed in each for the exception class Python raised (checked: its error names that class). Golden exception <- engine cause:\n", n);
        for (const auto& kv : v) printf("%5zu cases  %3zu macros  %s\n", kv.second.first, kv.second.second.size(), trunc(kv.first, 200).c_str());
    }
    if (!crash_ids.empty()) {
        printf("\n!!! %zu CASE(S) CRASHED THE ENGINE (each ran in its own child process):\n", crash_ids.size());
        for (const auto& s : crash_ids) printf("!!!   %s\n", s.c_str());
        fprintf(stderr, "ratos_diff: %zu case(s) crashed the engine, see CRASH above\n", crash_ids.size());
    }

    json sum;
    sum["cases"] = N; sum["match"] = matches; sum["mismatch"] = K; sum["vacuous_matches"] = vacuous;
    sum["macros_with_cases"] = per_macro.size(); sum["macros_all_match"] = macros_all; sum["macros_none_match"] = macros_none;
    sum["classes"] = json::object();
    sum["groups"] = json::array();
    sum["matched_exception_failure_causes"] = json::array();
    for (const auto& kv : exc_match_causes) {
        json e; e["cause"] = kv.first; e["count"] = kv.second.first; e["macros"] = kv.second.second.size();
        sum["matched_exception_failure_causes"].push_back(e);
    }
    sum["per_macro"] = json::object();
    for (const auto& kv : per_macro) sum["per_macro"][kv.first] = json::array({kv.second.first, kv.second.second});   // [cases, matching cases]
    for (const char* c : CLASSES) sum["classes"][c] = class_count.count(c) ? class_count[c] : (size_t)0;

    for (const char* c : CLASSES) {
        auto it = groups.find(c);
        if (it == groups.end()) continue;
        std::vector<const Group*> gs;
        for (const auto& kv : it->second) gs.push_back(&kv.second);
        std::sort(gs.begin(), gs.end(), [](const Group* a, const Group* b) {
            return a->count != b->count ? a->count > b->count : a->cause < b->cause; });
        printf("\n== %s: %zu cases in %zu groups\n", c, class_count[c], gs.size());
        size_t shown = 0;
        for (const Group* g : gs) {
            json jg;
            jg["class"] = c; jg["count"] = g->count; jg["macros"] = g->macros.size(); jg["cause"] = g->json_cause;
            jg["case_ids"] = g->ids;   // the first 25 only
            jg["macro_names"] = g->macros;
            sum["groups"].push_back(jg);
            if (shown++ >= max_groups) continue;
            printf("%5zu cases  %3zu macros  %s\n", g->count, g->macros.size(), trunc(g->cause, 240).c_str());
            for (const Example& e : g->ex) {
                printf("        e.g. %s\n", e.id.c_str());
                if (!e.a.empty()) printf("             %s\n", e.a.c_str());
                if (!e.b.empty()) printf("             %s\n", e.b.c_str());
                if (!e.err.empty()) {
                    std::string t = e.err;
                    for (size_t p = 0; (p = t.find('\n', p)) != std::string::npos; p += 6) t.replace(p, 1, "\n             ");
                    printf("             engine error: %s\n", t.c_str());
                }
            }
        }
        if (gs.size() > max_groups) printf("      ... %zu more groups (--groups N, or --summary-json for all)\n", gs.size() - max_groups);
    }

    if (!summary_path.empty()) {
        std::ofstream sf(summary_path);
        if (!sf) { fprintf(stderr, "ratos_diff: cannot write %s\n", summary_path.c_str()); return 2; }
        sf << sum.dump(1) << "\n";
    }
    return K == 0 ? 0 : 1;
}
