// SPDX-License-Identifier: GPL-3.0-only
// kj_measure: the measurements the macro runtime design asks for, taken on the PC with the golden RatOS cases.
// PC tool only; never part of ctest. Every mode prints Markdown tables to the terminal; per-template and
// per-case rows are never written to a file (RatOS text carries no licence), only aggregates and macro NAMES.
//
//   kj_measure <golden-dir> parse-size
//   kj_measure <golden-dir> render-time [--macro NAME] [--ctx ready] [--runs 200]
//   kj_measure <golden-dir> limits
//   kj_measure <golden-dir> stack
//
// parse-size   retained heap bytes of every compiled template (counting operator new, tools/alloc_count.cpp)
// render-time  median and p95 of one macro's render, compile excluded, globals built per run
// limits       steps and depth of all golden cases, rendered with counting and no caps
// stack        how much stack a render needs: a painted high-water mark and the smallest stack that survives,
//              on an mmap'd pthread stack with a guard page (see the note at run_on_stack)
#include <kjinja/kjinja.h>
#include <kjinja/kjinja_rt.h>

#include "alloc_count.h"
#include "json_bridge.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include <csignal>
#include <sys/mman.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <pthread.h>
#include <unistd.h>

using json = nlohmann::ordered_json;

namespace {

// ---- golden files ------------------------------------------------------------------------------------
struct Golden {
    json macros;                              // upper-cased macro name -> {gcode, variables, ...}
    std::map<std::string, json> ctxs;         // cold / ready / printing
    std::map<std::string, jinja::value> printers;   // ctx -> the printer object as an engine value (converted once)
    std::vector<json> cases;
    std::map<std::string, std::map<std::string, std::string>> varkeys;   // ctx -> UPPER name -> "gcode_macro <name>"
};

Golden load_golden(const std::string& dir) {
    Golden g;
    std::ifstream mf(dir + "/macros.json");
    if (!mf) throw std::runtime_error("cannot open " + dir + "/macros.json (run: python3 host/tools/ratos_oracle/make_golden.py)");
    g.macros = json::parse(mf);
    for (const char* c : {"cold", "ready", "printing"}) {
        std::ifstream cf(dir + "/ctx_" + c + ".json");
        if (!cf) continue;
        g.ctxs[c] = json::parse(cf);
        g.printers[c] = json_to_value(g.ctxs[c]["printer"]);
        for (auto it = g.ctxs[c]["printer"].begin(); it != g.ctxs[c]["printer"].end(); ++it) {
            const std::string& k = it.key();
            if (k.rfind("gcode_macro ", 0) != 0) continue;
            std::string up = k.substr(12);
            for (char& ch : up) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            g.varkeys[c][up] = k;
        }
    }
    std::ifstream f(dir + "/cases.jsonl");
    if (!f) throw std::runtime_error("cannot open " + dir + "/cases.jsonl");
    std::string line;
    while (std::getline(f, line)) if (!line.empty()) g.cases.push_back(json::parse(line));
    return g;
}

// ---- globals of one render, as GCodeMacro.cmd builds them (the same as tools/ratos_diff.cpp) ---------------
struct Counter { size_t actions = 0; };

jinja::value make_globals(const Golden& g, const json& cs, Counter& cnt) {
    using namespace jinja;
    const std::string& name = cs["macro"].get_ref<const std::string&>();
    const std::string& ctx = cs["ctx"].get_ref<const std::string&>();
    const json& macro = g.macros[name];
    bool delayed = name.rfind("delayed_gcode ", 0) == 0;
    auto go = mk_val<value_object>();
    if (!delayed) {
        const json* vars = &macro["variables"];
        auto km = g.varkeys.find(ctx);
        if (km != g.varkeys.end()) {
            auto f = km->second.find(name);
            if (f != km->second.end()) vars = &g.ctxs.at(ctx)["printer"][f->second];
        }
        for (auto it = vars->begin(); it != vars->end(); ++it) go->insert(it.key(), json_to_value(it.value()));
    }
    go->insert("printer", g.printers.at(ctx));
    Counter* c = &cnt;
    for (const char* fname : {"action_respond_info", "action_emergency_stop", "action_call_remote_method"}) {
        std::string n = fname;
        go->insert(n, kj_func(n, [c](const func_args&) -> value { c->actions++; return kj_str(""); }));
    }
    go->insert("action_raise_error", kj_func("action_raise_error", [c](const func_args& a) -> value {
        c->actions++;
        throw std::runtime_error(a.count() ? value_to_py_str(a.get_pos(0)) : std::string("action_raise_error"));
    }));
    if (!delayed) {
        go->insert("params", json_to_value(cs["params"]));
        go->insert("rawparams", kj_str(cs["rawparams"].get<std::string>()));
    }
    return go;
}

// ---- helpers -----------------------------------------------------------------------------------------
double percentile(std::vector<double> v, double p) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    size_t i = static_cast<size_t>(p * static_cast<double>(v.size()) + 0.999999999);
    if (i < 1) i = 1;
    if (i > v.size()) i = v.size();
    return v[i - 1];
}
double median(std::vector<double> v) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    size_t n = v.size();
    return n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
}

void print_env(const char* mode) {
    struct utsname u;
    uname(&u);
    printf("kj_measure %s on %s (%s, %s)\n", mode, u.nodename, u.sysname, u.machine);
#if defined(__GLIBC__)
    printf("compiler gcc %s, glibc %d.%d (x86-64 PC; the ESP32-S3 is not measured)\n", __VERSION__, __GLIBC__, __GLIBC_MINOR__);
#else
    printf("compiler gcc %s, libc: not glibc (musl on jogewindows) (x86-64 PC; the ESP32-S3 is not measured)\n", __VERSION__);
#endif
#ifdef __OPTIMIZE__
    printf("optimised build (__OPTIMIZE__ set)\n");
#else
    printf("NOT an optimised build\n");
#endif
    printf("\n");
}

// the case used as "the" hand case of a macro: hand:slicer-full if there is one, else the first hand case that
// renders ok, else the first case that renders ok, else the first case
const json* pick_case(const Golden& g, const std::string& macro, const std::string& ctx) {
    const json* hand_ok = nullptr; const json* any_ok = nullptr; const json* any = nullptr;
    for (const json& c : g.cases) {
        if (c["macro"] != macro || c["ctx"] != ctx) continue;
        const std::string& id = c["id"].get_ref<const std::string&>();
        if (id.find("|hand:slicer-full") != std::string::npos) return &c;
        if (!any) any = &c;
        if (c["kind"] == "ok") {
            if (!any_ok) any_ok = &c;
            if (!hand_ok && id.find("|hand:") != std::string::npos) hand_ok = &c;
        }
    }
    return hand_ok ? hand_ok : any_ok ? any_ok : any;
}

std::string up(std::string s) { for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); return s; }

// ---- parse-size --------------------------------------------------------------------------------------
int mode_parse_size(const Golden& g) {
    print_env("parse-size");
    struct Row { std::string name; size_t retained, transient, src; };
    std::vector<Row> rows;
    std::vector<KjTemplate> keep;   // the ASTs stay alive: this is "parse at load and keep every AST"
    keep.reserve(g.macros.size());
    ac_reset_peak();
    size_t base_all = ac_live();
    for (auto it = g.macros.begin(); it != g.macros.end(); ++it) {
        const std::string name = it.key();
        const std::string src = it.value()["gcode"].get<std::string>();
        // heap bytes a copy of each string costs (zero for short strings): subtracted so that only the AST counts
        size_t l0 = ac_live();
        { std::string c1(src); std::string c2(name); l0 = ac_live() - l0; }
        ac_reset_peak();
        size_t before = ac_live();
        keep.push_back(KjTemplate::compile(name, src));
        size_t after = ac_live(), pk = ac_peak();
        size_t strs = l0;
        rows.push_back({name, after - before - strs, pk > before ? pk - before : 0, src.size()});
    }
    size_t peak_all = ac_peak() - base_all;
    std::vector<double> ret, tr;
    size_t total = 0, srcs = 0;
    const Row* maxr = &rows[0]; const Row* maxt = &rows[0];
    for (const Row& r : rows) {
        ret.push_back(static_cast<double>(r.retained)); tr.push_back(static_cast<double>(r.transient));
        total += r.retained; srcs += r.src;
        if (r.retained > maxr->retained) maxr = &r;
        if (r.transient > maxt->transient) maxt = &r;
    }
    printf("| metric | value |\n|---|---|\n");
    printf("| templates compiled | %zu |\n", rows.size());
    printf("| total retained AST bytes | %zu |\n", total);
    printf("| total template source bytes | %zu |\n", srcs);
    printf("| retained bytes per source byte | %.1f |\n", srcs ? static_cast<double>(total) / static_cast<double>(srcs) : 0.0);
    printf("| median retained bytes per template | %.0f |\n", median(ret));
    printf("| p95 retained bytes per template | %.0f |\n", percentile(ret, 0.95));
    printf("| max retained bytes per template | %zu (%s) |\n", maxr->retained, maxr->name.c_str());
    printf("| max transient peak above baseline while compiling one template | %zu (%s) |\n", maxt->transient, maxt->name.c_str());
    printf("| peak live bytes above baseline while loading all templates with ASTs kept | %zu |\n", peak_all);
    printf("\nBytes are requested sizes seen by the counting operator new (16-byte header not counted, malloc's own "
           "overhead not counted). The source string and the template name are excluded.\n");
    return 0;
}

// ---- render-time -------------------------------------------------------------------------------------
int mode_render_time(const Golden& g, std::string macro, std::string ctx, int runs) {
    print_env("render-time");
    macro = up(macro);
    const json* cs = pick_case(g, macro, ctx);
    if (!cs) { fprintf(stderr, "kj_measure: no case for macro %s in context %s\n", macro.c_str(), ctx.c_str()); return 2; }
    const std::string text = g.macros[macro]["gcode"].get<std::string>();
    using clk = std::chrono::steady_clock;
    auto t0 = clk::now();
    KjTemplate t = KjTemplate::compile(macro, text);
    double compile_us = std::chrono::duration<double, std::micro>(clk::now() - t0).count();
    Counter cnt;
    KjLimits lim;
    KjResult first = kj_render(t, make_globals(g, *cs, cnt), &lim);
    std::vector<double> us;
    for (int i = 0; i < 5; i++) { Counter c; (void)kj_render(t, make_globals(g, *cs, c)); }   // warm-up
    for (int i = 0; i < runs; i++) {
        Counter c;
        auto a = clk::now();
        KjResult r = kj_render(t, make_globals(g, *cs, c));
        auto b = clk::now();
        us.push_back(std::chrono::duration<double, std::micro>(b - a).count());
        if (r.ok != first.ok) fprintf(stderr, "kj_measure: render result changed between runs\n");
    }
    printf("| metric | value |\n|---|---|\n");
    printf("| macro | %s |\n| case | %s |\n", macro.c_str(), (*cs)["id"].get_ref<const std::string&>().c_str());
    printf("| render ok | %s |\n| output bytes | %zu |\n| statement steps | %llu |\n", first.ok ? "yes" : "no (the case raises)",
           first.out.size(), static_cast<unsigned long long>(lim.steps));
    printf("| runs | %d |\n", runs);
    printf("| median render (us) | %.1f |\n| p95 render (us) | %.1f |\n| min / max (us) | %.1f / %.1f |\n", median(us), percentile(us, 0.95),
           *std::min_element(us.begin(), us.end()), *std::max_element(us.begin(), us.end()));
    printf("| compile once (us, cold) | %.1f |\n", compile_us);
    printf("\nThe render includes building the globals (variables, params, action natives) for every run and shares the "
           "already converted printer object; compile is excluded.\n");
    if (!first.ok) printf("\nNOTE: the chosen case ends in an error, so its time is the time to the error.\n");
    return 0;
}

// ---- limits ------------------------------------------------------------------------------------------
struct LimRow { std::string id, macro; unsigned long long steps; int depth; bool ok; };

std::vector<LimRow> scan_limits(const Golden& g) {
    std::map<std::string, KjTemplate> tpl;
    for (auto it = g.macros.begin(); it != g.macros.end(); ++it)
        tpl.emplace(it.key(), KjTemplate::compile(it.key(), it.value()["gcode"].get<std::string>()));
    std::vector<LimRow> out;
    for (const json& cs : g.cases) {
        const std::string& m = cs["macro"].get_ref<const std::string&>();
        Counter cnt;
        KjLimits lim;
        KjResult r = kj_render(tpl.at(m), make_globals(g, cs, cnt), &lim);
        out.push_back({cs["id"].get<std::string>(), m, lim.steps, lim.max_depth_seen, r.ok});
    }
    return out;
}

int mode_limits(const Golden& g) {
    print_env("limits");
    std::vector<LimRow> rows = scan_limits(g);
    unsigned long long maxs = 0; int maxd = 0; size_t okc = 0;
    std::vector<double> st, dp;
    for (const LimRow& r : rows) {
        maxs = std::max(maxs, r.steps); maxd = std::max(maxd, r.depth); okc += r.ok;
        st.push_back(static_cast<double>(r.steps)); dp.push_back(r.depth);
    }
    auto holders = [&](auto pred) {
        std::set<std::string> s;
        for (const LimRow& r : rows) if (pred(r)) s.insert(r.macro);
        std::string t; size_t n = 0;
        for (const auto& x : s) { if (n++) t += ", "; if (n > 6) { t += "..."; break; } t += x; }
        return std::to_string(s.size()) + " macro(s): " + t;
    };
    printf("| metric | value |\n|---|---|\n");
    printf("| cases rendered | %zu (%zu render ok, %zu end in an error) |\n", rows.size(), okc, rows.size() - okc);
    printf("| max steps | %llu (%s) |\n", maxs, holders([&](const LimRow& r) { return r.steps == maxs; }).c_str());
    printf("| max depth seen | %d (%s) |\n", maxd, holders([&](const LimRow& r) { return r.depth == maxd; }).c_str());
    printf("| median / p95 steps | %.0f / %.0f |\n", median(st), percentile(st, 0.95));
    printf("| median / p95 depth | %.0f / %.0f |\n", median(dp), percentile(dp, 0.95));
    unsigned long long kSteps = 20 * maxs;
    int kDepth = std::max(64, 3 * maxd);
    printf("| kRenderMaxSteps = 20 x max steps | %llu |\n", kSteps);
    printf("| kRenderMaxDepth = max(64, 3 x max depth seen) | %d |\n", kDepth);
    printf("\nOne template per render, no caps; steps are statement::execute calls, depth is the wrapper nesting. A "
           "macro that calls another is a separate render, so nesting of macros is the runtime's frame limit.\n");
    return 0;
}

// ---- stack -------------------------------------------------------------------------------------------
// The render runs on a pthread whose stack is an mmap'd region of an exact size with a PROT_NONE guard page below
// it (pthread_attr_setstack). The plan names pthread_attr_setstacksize; setstack is the same experiment with a
// stack that is painted first (one run also gives the high-water mark) and a guard page that turns an overflow
// into a SIGSEGV. The thread's control block and TLS sit at the top of the given region (musl), so the high-water
// mark includes them, and so does every "smallest passing size".
struct StackJob { std::function<void()> fn; };
void* stack_thread(void* p) { static_cast<StackJob*>(p)->fn(); return nullptr; }

// returns the bytes of the stack touched (high-water mark); the caller says whether the job's result was right
size_t run_on_stack(size_t size, const std::function<void()>& fn) {
    const size_t guard = 4096;
    void* base = mmap(nullptr, size + guard, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_STACK, -1, 0);
    if (base == MAP_FAILED) { perror("mmap"); _exit(4); }
    if (mprotect(base, guard, PROT_NONE) != 0) { perror("mprotect"); _exit(4); }
    unsigned char* stk = static_cast<unsigned char*>(base) + guard;
    std::memset(stk, 0xA5, size);
    StackJob job{fn};
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    int rc = pthread_attr_setstack(&attr, stk, size);
    if (rc != 0) { fprintf(stderr, "kj_measure: pthread_attr_setstack(%zu): %s\n", size, strerror(rc)); _exit(4); }
    pthread_t th;
    rc = pthread_create(&th, &attr, stack_thread, &job);
    if (rc != 0) { fprintf(stderr, "kj_measure: pthread_create on a %zu byte stack: %s\n", size, strerror(rc)); _exit(4); }
    pthread_join(th, nullptr);
    pthread_attr_destroy(&attr);
    size_t untouched = 0;
    while (untouched < size && stk[untouched] == 0xA5) untouched++;
    munmap(base, size + guard);
    return size - untouched;
}

struct Subject {
    std::string label;      // the macro NAME (real templates) or a synthetic label; never template text
    std::string text;
    jinja::value globals;
};

std::string nested_if(int d) {
    std::string s;
    for (int i = 0; i < d; i++) s += "{% if 1 %}";
    s += "x";
    for (int i = 0; i < d; i++) s += "{% endif %}";
    return s;
}

// result of a render, reduced to something comparable
std::string render_sig(const KjTemplate& t, const jinja::value& g) {
    KjResult r = kj_render(t, g);
    return (r.ok ? "ok:" : "err:") + r.out + "|" + r.error;
}

int mode_stack(const Golden& g) {
    print_env("stack");
    std::vector<LimRow> rows = scan_limits(g);
    const LimRow* deep = &rows[0];
    for (const LimRow& r : rows) if (r.depth > deep->depth) deep = &r;
    std::vector<Subject> subj;
    static Counter cnt;
    for (const json& cs : g.cases) {
        if (cs["id"] == deep->id) {
            subj.push_back({deep->macro + " (deepest real template, depth " + std::to_string(deep->depth) + ")",
                            g.macros[deep->macro]["gcode"].get<std::string>(), make_globals(g, cs, cnt)});
            break;
        }
    }
    if (const json* sp = pick_case(g, "START_PRINT", "ready"))
        subj.push_back({"START_PRINT (hand:slicer-full, ready)", g.macros["START_PRINT"]["gcode"].get<std::string>(), make_globals(g, *sp, cnt)});
    const int depths[] = {8, 16, 32, 64};
    for (int d : depths) subj.push_back({"nested if x" + std::to_string(d), nested_if(d), kj_obj()});

    const size_t sizes_kb[] = {4, 6, 8, 12, 16, 24, 32, 48, 64, 128};
    struct Res { size_t hw_render, hw_both; long smallest_render, smallest_both; };
    std::vector<Res> res;
    for (const Subject& s : subj) {
        KjTemplate t = KjTemplate::compile("subject", s.text);
        const std::string want = render_sig(t, s.globals);
        Res r{0, 0, -1, -1};
        // high-water marks on a generous stack
        bool good = false;
        r.hw_render = run_on_stack(1 << 20, [&] { good = render_sig(t, s.globals) == want; });
        if (!good) { fprintf(stderr, "kj_measure: render differs on the custom stack (%s)\n", s.label.c_str()); return 3; }
        r.hw_both = run_on_stack(1 << 20, [&] {
            try { KjTemplate t2 = KjTemplate::compile("subject", s.text); good = render_sig(t2, s.globals) == want; }
            catch (...) { good = false; }
        });
        if (!good) { fprintf(stderr, "kj_measure: compile+render differs on the custom stack (%s)\n", s.label.c_str()); return 3; }
        // the smallest passing size: one forked child per trial; a signal is a failure
        for (int mode = 0; mode < 2; mode++) {
            for (size_t kb : sizes_kb) {
                fflush(stdout); fflush(stderr);
                pid_t pid = fork();
                if (pid < 0) { perror("fork"); return 4; }
                if (pid == 0) {
                    bool ok = false;
                    run_on_stack(kb * 1024, [&] {
                        if (mode == 0) ok = render_sig(t, s.globals) == want;
                        else {
                            try { KjTemplate t2 = KjTemplate::compile("subject", s.text); ok = render_sig(t2, s.globals) == want; }
                            catch (...) { ok = false; }
                        }
                    });
                    _exit(ok ? 0 : 1);
                }
                int st = 0;
                waitpid(pid, &st, 0);
                if (WIFEXITED(st) && WEXITSTATUS(st) == 0) { (mode == 0 ? r.smallest_render : r.smallest_both) = static_cast<long>(kb); break; }
            }
        }
        res.push_back(r);
    }
    auto kbs = [](long v) { return v < 0 ? std::string("> 128 KB") : std::to_string(v) + " KB"; };
    printf("| subject | max depth (wrapper) | high-water, render only (bytes) | high-water, compile+render (bytes) | smallest passing stack, render only | smallest passing stack, compile+render |\n|---|---|---|---|---|---|\n");
    for (size_t i = 0; i < subj.size(); i++) {
        std::string dep = "";
        {   // depth of this subject, measured with the limits hook
            KjTemplate t = KjTemplate::compile("subject", subj[i].text);
            KjLimits lim;
            (void)kj_render(t, subj[i].globals, &lim);
            dep = std::to_string(lim.max_depth_seen);
        }
        printf("| %s | %s | %zu | %zu | %s | %s |\n", subj[i].label.c_str(), dep.c_str(), res[i].hw_render, res[i].hw_both,
               kbs(res[i].smallest_render).c_str(), kbs(res[i].smallest_both).c_str());
    }
    // bytes per nesting level of nested if: (depth 64 - depth 8) / 56
    size_t i8 = 0, i64 = 0;
    for (size_t i = 0; i < subj.size(); i++) { if (subj[i].label == "nested if x8") i8 = i; if (subj[i].label == "nested if x64") i64 = i; }
    printf("\n| per nested `if` level | value |\n|---|---|\n");
    printf("| from high-water marks, render only (bytes) | %.0f |\n", (static_cast<double>(res[i64].hw_render) - static_cast<double>(res[i8].hw_render)) / 56.0);
    printf("| from high-water marks, compile+render (bytes) | %.0f |\n", (static_cast<double>(res[i64].hw_both) - static_cast<double>(res[i8].hw_both)) / 56.0);
    if (res[i64].smallest_render > 0 && res[i8].smallest_render > 0)
        printf("| from smallest passing sizes, render only (bytes, coarse: sizes are steps of the list) | %.0f |\n",
               (static_cast<double>(res[i64].smallest_render) - static_cast<double>(res[i8].smallest_render)) * 1024.0 / 56.0);
    printf("\nStack sizes tried (KB): 4, 6, 8, 12, 16, 24, 32, 48, 64, 128. The high-water mark includes the "
           "thread control block and TLS that the C library puts at the top of the stack.\n");
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: kj_measure <golden-dir> parse-size | render-time [--macro NAME] [--ctx ready] [--runs 200] | limits | stack\n");
        return 2;
    }
    std::string dir = argv[1], mode = argv[2], macro = "START_PRINT", ctx = "ready";
    int runs = 200;
    for (int i = 3; i < argc; i++) {
        std::string a = argv[i];
        auto val = [&]() -> std::string {
            if (i + 1 >= argc) { fprintf(stderr, "kj_measure: %s needs a value\n", a.c_str()); exit(2); }
            return argv[++i];
        };
        if (a == "--macro") macro = val();
        else if (a == "--ctx") ctx = val();
        else if (a == "--runs") runs = std::atoi(val().c_str());
        else { fprintf(stderr, "kj_measure: unknown argument %s\n", a.c_str()); return 2; }
    }
    if (runs < 1) runs = 1;
    try {
        Golden g = load_golden(dir);
        if (mode == "parse-size") return mode_parse_size(g);
        if (mode == "render-time") return mode_render_time(g, macro, ctx, runs);
        if (mode == "limits") return mode_limits(g);
        if (mode == "stack") return mode_stack(g);
        fprintf(stderr, "kj_measure: unknown mode %s\n", mode.c_str());
        return 2;
    } catch (const std::exception& e) {
        fprintf(stderr, "kj_measure: %s\n", e.what());
        return 2;
    }
}
