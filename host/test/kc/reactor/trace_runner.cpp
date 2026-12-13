// SPDX-License-Identifier: GPL-3.0-only
// The C++ trace interpreter of gate G3: a port, line by line, of host/tools/kc_g3/g3_trace.py. Where the Python raises ValueError, KeyError or
// IndexError while it runs, this one rejects the script before anything runs (TraceMalformed).
#include "trace_runner.h"
#include "script_poller.h"
#include <ph/kc/clock.h>
#include <ph/kc/reactor.h>
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <vector>

namespace ph::kc::trace {
namespace {

struct TraceRaise : std::runtime_error { using std::runtime_error::runtime_error; };     // the Python TraceError, raised by the body op "raise"

[[noreturn]] void bad(const std::string& why) { throw TraceMalformed(why); }

// ---- tokens and values ----

bool is_ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f'; }

std::vector<std::string> split_ws(const std::string& line) {
    std::vector<std::string> t;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && is_ws(line[i])) i++;
        size_t j = i;
        while (j < line.size() && !is_ws(line[j])) j++;
        if (j > i) t.push_back(line.substr(i, j - i));
        i = j;
    }
    return t;
}

// Python float(): the whole string must be a number. Hex floats and digit-group underscores, which Python spells differently, are rejected.
double parse_float(const std::string& s) {
    if (s.empty() || s.find_first_of("xX_") != std::string::npos) bad("bad number '" + s + "'");
    char* end = nullptr;
    double d = std::strtod(s.c_str(), &end);
    if (end != s.c_str() + s.size()) bad("bad number '" + s + "'");
    return d;
}

bool all_digits(const std::string& s, size_t from) {
    if (from >= s.size()) return false;
    for (size_t i = from; i < s.size(); i++)
        if (s[i] < '0' || s[i] > '9') return false;
    return true;
}

int64_t parse_i64(const std::string& s, size_t from, bool neg) {
    uint64_t v = 0;
    const uint64_t lim = neg ? (uint64_t(1) << 63) : (uint64_t(1) << 63) - 1;
    for (size_t i = from; i < s.size(); i++) {
        uint64_t d = uint64_t(s[i] - '0');
        if (v > (lim - d) / 10) bad("integer out of range '" + s + "'");
        v = v * 10 + d;
    }
    return neg ? static_cast<int64_t>(0 - v) : static_cast<int64_t>(v);
}

// Python int(s) for the tokens the setup lines take (an optional sign, then digits).
int parse_int(const std::string& s) {
    size_t from = (!s.empty() && (s[0] == '-' || s[0] == '+')) ? 1 : 0;
    if (!all_digits(s, from)) bad("bad integer '" + s + "'");
    int64_t v = parse_i64(s, from, s[0] == '-');
    if (v < INT32_MIN || v > INT32_MAX) bad("integer out of range '" + s + "'");
    return static_cast<int>(v);
}

// val() of the Python: int(s) when s without its leading '-' signs is all digits, else the string itself.
Value parse_val(const std::string& s) {
    size_t i = 0;
    while (i < s.size() && s[i] == '-') i++;
    if (!all_digits(s, i)) return s;
    if (i > 1) bad("bad integer '" + s + "'");                 // int('--5') raises ValueError
    return parse_i64(s, i, i == 1);
}

std::string show(const Value& v) {
    if (std::holds_alternative<std::monostate>(v)) return "None";
    if (auto p = std::get_if<int64_t>(&v)) return std::to_string(*p);
    return std::get<std::string>(v);
}

std::string bits(double x) {
    uint64_t u;
    std::memcpy(&u, &x, sizeof u);
    char b[17];
    std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(u));
    return b;
}

enum class TK { Now, Never, MPlus, Plus, At };
struct TimeTok {
    TK k = TK::Now;
    double x = 0.;
};

TimeTok parse_time(const std::string& s) {
    TimeTok t;
    if (s == "now") t.k = TK::Now;
    else if (s == "never") t.k = TK::Never;
    else if (s.compare(0, 2, "m+") == 0) { t.k = TK::MPlus; t.x = parse_float(s.substr(2)); }
    else if (s.compare(0, 1, "+") == 0) { t.k = TK::Plus; t.x = parse_float(s.substr(1)); }
    else if (s.compare(0, 1, "@") == 0) { t.k = TK::At; t.x = parse_float(s.substr(1)); }
    else bad("bad time '" + s + "'");
    return t;
}

// ---- the parsed script ----

enum class OpK { Log, Pause, Lock, Unlock, Wait, Complete, RegTimer, Unreg, Upd, RegCb, RegFd, UnregFd, Result, Return, End, Raise, TestLock, State, Order };

struct Op {
    OpK k = OpK::Log;
    std::string a, b, text;         // a: first name operand, b: body name; text: the log text, the raw value of complete, the raise message
    TimeTok tm;
    Value v;
    bool has_v = false;
};

enum class SK { MaxPoll, Timer, Cb, Mutex, Comp, SysPause, Fd, InjectCb, InjectReady, InjectComplete };

struct Setup {
    SK k = SK::MaxPoll;
    std::string a, b;
    TimeTok tm;
    int n = 0;
    bool locked = false;
    Value v;
};

struct Program {
    double t0 = 0.0;
    std::vector<Setup> setup;
    std::map<std::string, std::vector<Op>> bodies;
};

void need(const std::vector<std::string>& tok, size_t n) {
    if (tok.size() < n) bad("'" + tok[0] + "' needs " + std::to_string(n - 1) + " operands");
}

Op parse_op(const std::vector<std::string>& tok) {
    Op op;
    const std::string& k = tok[0];
    if (k == "log") {
        op.k = OpK::Log;
        for (size_t i = 1; i < tok.size(); i++) op.text += (i > 1 ? " " : "") + tok[i];
    } else if (k == "pause") { need(tok, 2); op.k = OpK::Pause; op.tm = parse_time(tok[1]);
    } else if (k == "lock") { need(tok, 2); op.k = OpK::Lock; op.a = tok[1];
    } else if (k == "unlock") { need(tok, 2); op.k = OpK::Unlock; op.a = tok[1];
    } else if (k == "wait") {
        need(tok, 3); op.k = OpK::Wait; op.a = tok[1]; op.tm = parse_time(tok[2]);
        if (tok.size() > 3) { op.has_v = true; op.v = parse_val(tok[3]); }
    } else if (k == "complete") { need(tok, 3); op.k = OpK::Complete; op.a = tok[1]; op.text = tok[2]; op.v = parse_val(tok[2]);
    } else if (k == "regtimer") { need(tok, 4); op.k = OpK::RegTimer; op.a = tok[1]; op.tm = parse_time(tok[2]); op.b = tok[3];
    } else if (k == "unreg") { need(tok, 2); op.k = OpK::Unreg; op.a = tok[1];
    } else if (k == "upd") { need(tok, 3); op.k = OpK::Upd; op.a = tok[1]; op.tm = parse_time(tok[2]);
    } else if (k == "regcb") { need(tok, 4); op.k = OpK::RegCb; op.a = tok[1]; op.tm = parse_time(tok[2]); op.b = tok[3];
    } else if (k == "regfd") { need(tok, 3); op.k = OpK::RegFd; op.a = tok[1]; op.b = tok[2];
    } else if (k == "unregfd") { need(tok, 2); op.k = OpK::UnregFd; op.a = tok[1];
    } else if (k == "result") { need(tok, 2); op.k = OpK::Result; op.v = parse_val(tok[1]);
    } else if (k == "return") { need(tok, 2); op.k = OpK::Return; op.tm = parse_time(tok[1]);
    } else if (k == "end") { op.k = OpK::End;
    } else if (k == "raise") { need(tok, 2); op.k = OpK::Raise; op.text = tok[1];
    } else if (k == "testlock") { need(tok, 2); op.k = OpK::TestLock; op.a = tok[1];
    } else if (k == "state") { op.k = OpK::State;
    } else if (k == "order") { op.k = OpK::Order;
    } else {
        bad("bad op '" + k + "'");
    }
    return op;
}

void parse_setup(Program& p, const std::vector<std::string>& tok) {
    const std::string& k = tok[0];
    Setup s;
    if (k == "clock") {
        need(tok, 2);
        p.t0 = parse_float(tok[1]);
        return;                                     // not a setup action: the clock is read before anything runs
    } else if (k == "maxpoll") { need(tok, 2); s.k = SK::MaxPoll; s.n = parse_int(tok[1]);
    } else if (k == "timer") { need(tok, 4); s.k = SK::Timer; s.a = tok[1]; s.tm = parse_time(tok[2]); s.b = tok[3];
    } else if (k == "cb") { need(tok, 4); s.k = SK::Cb; s.a = tok[1]; s.tm = parse_time(tok[2]); s.b = tok[3];
    } else if (k == "mutex") { need(tok, 2); s.k = SK::Mutex; s.a = tok[1]; s.locked = tok.size() > 2 && tok[2] == "locked";
    } else if (k == "comp") { need(tok, 2); s.k = SK::Comp; s.a = tok[1];
    } else if (k == "syspause") { need(tok, 2); s.k = SK::SysPause; s.tm = parse_time(tok[1]);
    } else if (k == "fd") { need(tok, 3); s.k = SK::Fd; s.a = tok[1]; s.b = tok[2];
    } else if (k == "inject") {
        need(tok, 3);
        s.n = parse_int(tok[1]);
        if (tok[2] == "cb") { need(tok, 6); s.k = SK::InjectCb; s.a = tok[3]; s.tm = parse_time(tok[4]); s.b = tok[5]; }
        else if (tok[2] == "ready") { need(tok, 4); s.k = SK::InjectReady; s.a = tok[3]; }
        else if (tok[2] == "complete") { need(tok, 5); s.k = SK::InjectComplete; s.a = tok[3]; s.v = parse_val(tok[4]); }
        else bad("bad inject kind '" + tok[2] + "'");
    } else {
        bad("bad setup '" + k + "'");
    }
    p.setup.push_back(std::move(s));
}

// Every body a timer, callback, fd or injection names must exist, every mutex an op names must be declared, every completion must be created
// by a setup line or a regcb op, every fd by a setup line or a regfd op (the Python raises KeyError when it gets there).
void check_names(const Program& p) {
    std::set<std::string> mutexes, comps, fds;
    auto body = [&](const std::string& b) { if (!p.bodies.count(b)) bad("no such body '" + b + "'"); };
    for (const Setup& s : p.setup) {
        if (s.k == SK::Mutex) mutexes.insert(s.a);
        if (s.k == SK::Comp || s.k == SK::Cb) comps.insert(s.a);
        if (s.k == SK::Fd) fds.insert(s.a);
        if (s.k == SK::Timer || s.k == SK::Cb || s.k == SK::Fd || s.k == SK::InjectCb) body(s.b);
    }
    for (const auto& kv : p.bodies)
        for (const Op& o : kv.second) {
            if (o.k == OpK::RegCb) comps.insert(o.a);
            if (o.k == OpK::RegFd) fds.insert(o.a);
            if (o.k == OpK::RegTimer || o.k == OpK::RegCb || o.k == OpK::RegFd) body(o.b);
        }
    for (const Setup& s : p.setup) {
        if (s.k == SK::InjectReady && !fds.count(s.a)) bad("no such fd '" + s.a + "'");
        if (s.k == SK::InjectComplete && !comps.count(s.a)) bad("no such completion '" + s.a + "'");
    }
    for (const auto& kv : p.bodies)
        for (const Op& o : kv.second) {
            if ((o.k == OpK::Lock || o.k == OpK::Unlock || o.k == OpK::TestLock) && !mutexes.count(o.a)) bad("no such mutex '" + o.a + "'");
            if ((o.k == OpK::Wait || o.k == OpK::Complete) && !comps.count(o.a)) bad("no such completion '" + o.a + "'");
            if (o.k == OpK::UnregFd && !fds.count(o.a)) bad("no such fd '" + o.a + "'");
        }
}

Program parse(const std::string& text) {
    Program p;
    std::vector<Op>* cur = nullptr;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::vector<std::string> tok = split_ws(text.substr(pos, nl - pos));
        pos = nl + 1;
        if (tok.empty() || tok[0][0] == '#') continue;
        if (tok[0] == "body") {
            need(tok, 2);
            cur = &p.bodies[tok[1]];
        } else if (tok[0] == "end_body") {
            cur = nullptr;
        } else if (cur) {
            cur->push_back(parse_op(tok));
        } else {
            parse_setup(p, tok);
        }
    }
    check_names(p);
    return p;
}

// ---- the run ----

enum class Kind { Timer, Cb, Fd };
struct BodyResult {
    double ret = kNever;
    Value result;
};

class Interp {
public:
    Interp(const Program& p, size_t fiber_cap)
        : P_(p), cap_(fiber_cap), clock_(p.t0), poller_(clock_, [this](const std::string& t) { emit(t); }), R_(clock_, poller_) {
        R_.set_fiber_cap(std::max<size_t>(64, fiber_cap + 1));
        poller_.bind(R_);
    }

    std::string run() {
        setup();
        int tries = 0;
        while (true) {
            emit("RUN");
            try {
                R_.run();
                emit("RUNRETURN");
                break;
            } catch (const TraceRaise& e) {
                emit(std::string("RUNRAISED ") + e.what());
                tries++;
                if (tries >= 3) {
                    emit("GIVEUP");
                    break;
                }
                R_.register_callback([this](double ev) { emit("RECOVERY ev=" + bits(ev)); return Value{}; }, kNow);   // klippy.py:182-184
            }
        }
        emit("FINAL ntimers=" + std::to_string(R_.timer_count()) + " nfree=" + std::to_string(R_.free_fiber_count()) + " nall=" + std::to_string(R_.fiber_count()));
        R_.finalize();
        emit("FINALIZED nall=" + std::to_string(R_.fiber_count()));
        return out_;
    }

private:
    const Program& P_;
    size_t cap_;
    VirtualClock clock_;
    std::string out_;
    int seq_ = 0;
    ScriptPoller poller_;
    std::map<std::string, TimerPtr> timers_;
    std::map<std::string, std::shared_ptr<Completion>> comps_;
    std::map<std::string, std::shared_ptr<Mutex>> mutexes_;
    std::set<std::string> unregd_;
    std::map<const Timer*, std::string> labels_;
    std::vector<TimerPtr> labelled_;                // keeps every labelled timer alive, so a freed timer's address is never reused for another one
    std::map<std::string, FdId> fdnums_;
    std::map<std::string, Reactor::FdHandlePtr> fdhandles_;
    Reactor R_;                                     // last: destroyed first, its finalize() unwinds fibers that may use the members above

    void emit(const std::string& text) {
        double now = clock_.monotonic();
        char head[512];
        std::snprintf(head, sizeof head, "%04d %s %.9f | ", ++seq_, bits(now).c_str(), now);
        out_ += head;
        out_ += text;
        out_ += '\n';
    }

    double tval(const TimeTok& t, double base) {
        switch (t.k) {
            case TK::Now: return kNow;
            case TK::Never: return kNever;
            case TK::MPlus: return R_.monotonic() + t.x;
            case TK::Plus: return base + t.x;
            case TK::At: return t.x;
        }
        return kNever;
    }

    template <class M>
    static auto& find_or_bad(M& m, const std::string& name, const char* what) {
        auto it = m.find(name);
        if (it == m.end()) bad(std::string("no such ") + what + " '" + name + "'");
        return it->second;
    }

    void label(const TimerPtr& t, const std::string& name) {
        labels_[t.get()] = name;
        labelled_.push_back(t);
    }

    Reactor::TimerFn make_timer(const std::string& name, const std::string& body) {
        return [this, name, body](double ev) { return run_body(name, body, ev, Kind::Timer).ret; };
    }
    Reactor::CallbackFn make_cb(const std::string& name, const std::string& body) {
        return [this, name, body](double ev) { return run_body(name, body, ev, Kind::Cb).result; };
    }

    void reg_fd(const std::string& name, const std::string& body) {
        auto it = fdnums_.find(name);
        if (it == fdnums_.end()) it = fdnums_.emplace(name, static_cast<FdId>(100 + fdnums_.size())).first;
        fdhandles_[name] = R_.register_fd(it->second, [this, name, body](double ev) { run_body(name, body, ev, Kind::Fd); });
    }

    BodyResult run_body(const std::string& who, const std::string& bname, double ev, Kind kind) {
        double t = ev;
        BodyResult res;
        emit("FIRE " + who + " body=" + bname + " ev=" + bits(ev));
        for (const Op& op : P_.bodies.at(bname)) {
            if ((op.k == OpK::Pause || op.k == OpK::Lock || op.k == OpK::Wait) && R_.fiber_count() >= cap_) {
                // a self-re-arming timer that blocks starts a new fiber every pass: stop the run (both sides do the same)
                emit("CAPPED " + who);
                R_.end();
                break;
            }
            switch (op.k) {
                case OpK::Log:
                    emit("LOG " + who + " " + op.text);
                    break;
                case OpK::Pause: {
                    double w = tval(op.tm, t);
                    emit("PAUSE " + who + " until=" + bits(w));
                    t = R_.pause(w);
                    emit("PAUSERET " + who + " ret=" + bits(t));
                    break;
                }
                case OpK::Lock: {
                    Mutex& m = *find_or_bad(mutexes_, op.a, "mutex");
                    emit("LOCK " + who + " " + op.a + " locked=" + std::to_string(m.test() ? 1 : 0));
                    m.lock();
                    emit("GOT " + who + " " + op.a);
                    break;
                }
                case OpK::Unlock: {
                    Mutex& m = *find_or_bad(mutexes_, op.a, "mutex");
                    m.unlock();
                    emit("UNLOCK " + who + " " + op.a + " locked=" + std::to_string(m.test() ? 1 : 0));
                    break;
                }
                case OpK::Wait: {
                    double w = tval(op.tm, t);
                    emit("WAIT " + who + " " + op.a + " until=" + bits(w));
                    Value r = find_or_bad(comps_, op.a, "completion")->wait(w, op.has_v ? op.v : Value{});
                    emit("WAITRET " + who + " " + op.a + " res=" + show(r));
                    break;
                }
                case OpK::Complete:
                    emit("COMPLETE " + who + " " + op.a + " val=" + op.text);
                    find_or_bad(comps_, op.a, "completion")->complete(op.v);
                    break;
                case OpK::RegTimer: {
                    double w = tval(op.tm, t);
                    timers_[op.a] = R_.register_timer(make_timer(op.a, op.b), w);
                    unregd_.erase(op.a);
                    label(timers_[op.a], op.a);
                    emit("REGTIMER " + who + " " + op.a + " at=" + bits(w));
                    break;
                }
                case OpK::Unreg:
                    if (!timers_.count(op.a)) {
                        emit("NOSUCH " + who + " unreg " + op.a);
                    } else if (unregd_.count(op.a)) {
                        emit("ALREADY " + who + " unreg " + op.a);
                    } else {
                        R_.unregister_timer(timers_[op.a]);
                        unregd_.insert(op.a);
                        emit("UNREG " + who + " " + op.a);
                    }
                    break;
                case OpK::Upd: {
                    double w = tval(op.tm, t);
                    if (!timers_.count(op.a)) {
                        emit("NOSUCH " + who + " upd " + op.a);
                    } else {
                        R_.update_timer(timers_[op.a], w);          // legal on an unregistered timer: only next_timer changes
                        emit("UPD " + who + " " + op.a + " to=" + bits(w));
                    }
                    break;
                }
                case OpK::RegCb: {
                    double w = tval(op.tm, t);
                    comps_[op.a] = R_.register_callback(make_cb(op.a, op.b), w);
                    emit("REGCB " + who + " " + op.a + " at=" + bits(w));
                    break;
                }
                case OpK::RegFd:
                    reg_fd(op.a, op.b);
                    emit("REGFD " + who + " " + op.a);
                    break;
                case OpK::UnregFd:
                    R_.unregister_fd(find_or_bad(fdhandles_, op.a, "fd"));
                    emit("UNREGFD " + who + " " + op.a);
                    break;
                case OpK::Result:
                    res.result = op.v;
                    break;
                case OpK::Return:
                    res.ret = tval(op.tm, t);
                    break;
                case OpK::End:
                    R_.end();
                    emit("END " + who);
                    break;
                case OpK::Raise:
                    emit("RAISE " + who + " " + op.text);
                    throw TraceRaise(op.text);
                case OpK::TestLock:
                    emit("TESTLOCK " + who + " " + op.a + " locked=" + std::to_string(find_or_bad(mutexes_, op.a, "mutex")->test() ? 1 : 0));
                    break;
                case OpK::State:
                    emit("STATE " + who + " ntimers=" + std::to_string(R_.timer_count()) + " next=" + bits(R_.next_timer()) +
                         " nfree=" + std::to_string(R_.free_fiber_count()) + " nall=" + std::to_string(R_.fiber_count()));
                    break;
                case OpK::Order: {          // timer vector order, by label ('?' = a timer the trace did not name)
                    std::string line = "ORDER " + who;
                    R_.for_each_timer([&](const TimerPtr& x, bool) {
                        auto it = labels_.find(x.get());
                        line += " " + (it == labels_.end() ? std::string("?") : it->second) + "@" + bits(x->waketime);
                    });
                    emit(line);
                    break;
                }
            }
        }
        if (kind == Kind::Timer) {
            emit("RETURN " + who + " wake=" + bits(res.ret));
        } else if (kind == Kind::Fd) {
            emit("FDDONE " + who);
        } else {
            emit("CBDONE " + who + " result=" + show(res.result));
        }
        return res;
    }

    void setup() {
        for (const Setup& s : P_.setup) {
            switch (s.k) {
                case SK::MaxPoll:
                    poller_.set_maxpoll(s.n);
                    break;
                case SK::Timer:
                    timers_[s.a] = R_.register_timer(make_timer(s.a, s.b), tval(s.tm, 0.));
                    label(timers_[s.a], s.a);
                    break;
                case SK::Cb:
                    comps_[s.a] = R_.register_callback(make_cb(s.a, s.b), tval(s.tm, 0.));
                    break;
                case SK::Mutex:
                    mutexes_[s.a] = R_.mutex(s.locked);
                    break;
                case SK::Comp:
                    comps_[s.a] = R_.completion();
                    break;
                case SK::SysPause: {
                    double w = tval(s.tm, 0.);
                    emit("SYSPAUSE until=" + bits(w));
                    double r = R_.pause(w);
                    emit("SYSPAUSERET ret=" + bits(r));
                    break;
                }
                case SK::Fd:
                    reg_fd(s.a, s.b);
                    break;
                case SK::InjectCb: {
                    std::string nm = s.a, bn = s.b;
                    double w = tval(s.tm, 0.);
                    poller_.inject(s.n, [this, nm, bn, w] {
                        emit("INJECT async_cb " + nm + " at=" + bits(w));
                        R_.register_async_callback(make_cb(nm, bn), w);
                    });
                    break;
                }
                case SK::InjectReady: {
                    std::string fn = s.a;
                    poller_.inject(s.n, [this, fn] {
                        emit("INJECT ready " + fn);
                        poller_.ready(find_or_bad(fdnums_, fn, "fd"));
                    });
                    break;
                }
                case SK::InjectComplete: {
                    std::string cn = s.a;
                    Value v = s.v;
                    poller_.inject(s.n, [this, cn, v] {
                        emit("INJECT async_complete " + cn + " val=" + show(v));
                        R_.async_complete(find_or_bad(comps_, cn, "completion"), v);
                    });
                    break;
                }
            }
        }
    }
};

}  // namespace

std::string run_trace_text(const std::string& trace, size_t fiber_cap) {
    Program p = parse(trace);
    Interp in(p, fiber_cap);
    return in.run();
}

}  // namespace ph::kc::trace
