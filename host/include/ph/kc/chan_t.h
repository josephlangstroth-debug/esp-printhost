// SPDX-License-Identifier: GPL-3.0-only
// The tape T (contract 4.5, 5.2; wrt): the header line, then rows numbered from 0 (tapeproxy.py TapeWriter). TapeLog and its Arg factories are defined inline
// here (Changes 23: chelper.cpp lives in ph_kc_chfacade, which does not link ph_kc_core, so an out-of-line TapeLog would leave the facade unlinkable). The writer
// core is real: begin, the event rows, Mute, size, lines, write_jsonl, the Arg factories, the handle table and the call rows; a log before begin ignores every call.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <initializer_list>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/chan_m.h>
namespace ph::kc::chan {
inline constexpr const char* kTapeKlipper = "2817b348e23c779b68ae5f27f2b9b9af8cfcf0da";
inline constexpr const char* kTapePython = "3.12.3";
class TapeLog {   // tape T: the header line, then rows numbered from 0 (tapeproxy.py TapeWriter)
public:
    // enables the log and writes the header {"tape":1,"klipper":kTapeKlipper,"scenario":<id>,"python":kTapePython,"dict_sha256":<hex>}; `now` gives the virtual clock for the t field
    // a second begin is std::logic_error; a scenario id outside [A-Za-z0-9_.-]+ is std::invalid_argument, so the header needs no JSON escaping (Changes 25)
    void begin(const std::string& scenario, const std::string& dict_sha256_hex, std::function<double()> now) {
        if (enabled()) throw std::logic_error("TapeLog::begin: already begun");
        bool id_ok = !scenario.empty();
        for (char c : scenario)
            if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-')) id_ok = false;
        if (!id_ok) throw std::invalid_argument("TapeLog::begin: scenario id");
        now_ = std::move(now);
        header_ = std::string("{\"tape\":1,\"klipper\":\"") + kTapeKlipper + "\",\"scenario\":\"" + scenario + "\",\"python\":\"" + kTapePython
                  + "\",\"dict_sha256\":\"" + dict_sha256_hex + "\"}";
    }
    bool enabled() const { return !header_.empty(); }
    void event(const char* ev) { put(std::string("\"ev\":\"") + ev + "\""); }   // {"n","t","ev"}: READY, DRAIN
    void gline(int64_t i) { put("\"ev\":\"GLINE\",\"i\":" + std::to_string(i)); }   // {"n","t","ev":"GLINE","i":i}
    // while alive no row is written (status queries: motion_report.get_status calls trapq_extract_old), hooks.py writer.suspended(); nests, and n counts only written rows
    class Mute {
    public:
        explicit Mute(TapeLog& t) : t_(t) { ++t_.muted_; }
        ~Mute() { --t_.muted_; }
        Mute(const Mute&) = delete;
        Mute& operator=(const Mute&) = delete;
    private:
        TapeLog& t_;
    };
    // call rows: {"n","t","fn","a":[...],"r":...}; the argument encoding by C type is 5.2. A void call has no "r".
    // One Arg per C argument of the call, in the C order (replay.cpp:303-585 is the binding list of every function's arguments); built only by these factories.
    // The handle table lives in the TapeLog (keyed by kind and raw address, as tapeproxy.py's HandleTable): k counts per kind, in order of first appearance.
    // Every factory renders its JSON text at once, except h and handles: they keep the kind and the address(es), which the row resolves when it is written
    // (in argument order, before the returned handle of call_new, as tapeproxy.py's LibProxy encodes the arguments before the call).
    struct Arg {
        static Arg i(int64_t v) { return Arg(std::to_string(v)); }                // a signed C integer: a JSON integer
        static Arg u(uint64_t v) { return Arg(std::to_string(v)); }               // an unsigned C integer (clocks, uint32_t): a JSON integer, exact to 2^64 - 1
        static Arg ch(char c) { return Arg(std::to_string(static_cast<unsigned>(static_cast<unsigned char>(c)))); }   // a char: its (unsigned) ordinal
        static Arg d(double v) { return Arg(quoted(v)); }                        // a double: the text of chan_m.h's hexfloat(v), i.e. CPython's hex(): 0x1.8000000000000p+1, 0x0.0p+0, -0x0.0p+0, inf, -inf, nan
        static Arg h(const char* kind, const void* addr) { return Arg(kind, &addr, 1, false); }   // a pointer to one of the eight structs: "<kind>:<k>" (a pointer never seen is entered now), null when addr is null
        static Arg bytes(const uint8_t* p, size_t n) {                           // a uint8_t array: a JSON list of n integers (the length is its own C argument: pass i(n) next)
            std::string s = "[";
            for (size_t k = 0; k < n; k++) s += (k ? "," : "") + std::to_string(static_cast<unsigned>(p[k]));
            return Arg(s + "]");
        }
        static Arg u32s(const uint32_t* p, size_t n) {                           // a uint32_t array: a JSON list
            std::string s = "[";
            for (size_t k = 0; k < n; k++) s += (k ? "," : "") + std::to_string(p[k]);
            return Arg(s + "]");
        }
        static Arg dbls(const double* p, size_t n) {                             // a double array: a JSON list of hex texts
            std::string s = "[";
            for (size_t k = 0; k < n; k++) s += (k ? "," : "") + quoted(p[k]);
            return Arg(s + "]");
        }
        static Arg handles(const char* kind, const void* const* addrs, size_t n) { return Arg(kind, addrs, n, true); }   // an array of struct pointers: a JSON list of handles
        static Arg buf(size_t capacity) { return Arg("{\"buf\":" + std::to_string(capacity) + "}"); }   // an output buffer (char* or struct pull_*): {"buf": capacity}
    private:
        friend class TapeLog;
        enum class Form { kText, kHandle, kHandles };
        explicit Arg(std::string text) : form_(Form::kText), text_(std::move(text)) {}
        Arg(const char* kind, const void* const* addrs, size_t n, bool list)
            : form_(list ? Form::kHandles : Form::kHandle), kind_(kind), addrs_(addrs, addrs + n) {}
        static std::string quoted(double v) { return "\"" + ph::kc::hexfloat(v) + "\""; }
        Form form_;
        std::string text_;                           // kText: the rendered JSON value
        std::string kind_;                           // kHandle, kHandles: the struct name
        std::vector<const void*> addrs_;             // kHandle: one address; kHandles: the array
    };
    // worked call, TAPE/m01 row 53: tape.call("serialqueue_send", {Arg::h("serialqueue", sq), Arg::h("command_queue", cq), Arg::bytes(msg, 2), Arg::i(2), Arg::u(0), Arg::u(0), Arg::u(0)})
    // writes {"n":53,"t":"0x0.0p+0","fn":"serialqueue_send","a":["serialqueue:0","command_queue:0",[8,16],2,0,0,0]}
    // Every call* returns at once while the log is disabled or muted, before any handle is resolved (a muted call touches no table and uses no n).
    void call(const char* fn, std::initializer_list<Arg> args) {                 // void
        if (!live()) return;
        put(call_fields(fn, args));
    }
    void call_i(const char* fn, std::initializer_list<Arg> args, int64_t ret) {  // returns an integer
        if (!live()) return;
        put(call_fields(fn, args) + ",\"r\":" + std::to_string(ret));
    }
    void call_d(const char* fn, std::initializer_list<Arg> args, double ret) {   // returns a real (the hex() text)
        if (!live()) return;
        put(call_fields(fn, args) + ",\"r\":" + Arg::quoted(ret));
    }
    // returns a NEW handle: "<kind>:<k>", k = order of first appearance of this kind; a null addr gives "r":null and enters nothing; a (kind, addr) pair already
    // in the table is std::logic_error before the row is written (tapeproxy's HarnessError: an address reused after a free would alias two handles)
    void call_new(const char* fn, std::initializer_list<Arg> args, const char* kind, const void* addr) {
        if (!live()) return;
        std::string fields = call_fields(fn, args);
        if (addr == nullptr) { put(fields + ",\"r\":null"); return; }
        if (labels_.count(key(kind, addr)) != 0)
            throw std::logic_error(std::string("TapeLog::call_new: ") + kind + " returned twice (an address reused after a free aliases two handles)");
        put(fields + ",\"r\":\"" + enter(kind, addr) + "\"");
    }
    size_t size() const { return rows_.size(); }    // rows written (the header is not a row)
    std::vector<std::string> lines() const {         // header first; empty before begin
        std::vector<std::string> v;
        if (!enabled()) return v;
        v.reserve(rows_.size() + 1);
        v.push_back(header_);
        v.insert(v.end(), rows_.begin(), rows_.end());
        return v;
    }
    void write_jsonl(std::FILE* f) const {           // each line, then a newline; std::runtime_error on a short write
        if (!enabled()) return;
        put_line(f, header_);
        for (const std::string& r : rows_) put_line(f, r);
    }
private:
    // one row {"n":<rows written>,"t":"<hexfloat of the clock>",<fields>}; nothing while disabled or muted
    void put(const std::string& fields) {
        if (!live()) return;
        rows_.push_back("{\"n\":" + std::to_string(rows_.size()) + ",\"t\":\"" + ph::kc::hexfloat(now_()) + "\"," + fields + "}");
    }
    bool live() const { return enabled() && muted_ == 0; }
    // "fn":"<fn>","a":[<args>]: the handles resolved in argument order (a null address is null, an unseen (kind, address) pair is entered now)
    std::string call_fields(const char* fn, std::initializer_list<Arg> args) {
        std::string s = std::string("\"fn\":\"") + fn + "\",\"a\":[";
        bool first = true;
        for (const Arg& a : args) {
            if (!first) s += ',';
            first = false;
            if (a.form_ == Arg::Form::kText) {
                s += a.text_;
            } else if (a.form_ == Arg::Form::kHandle) {
                s += ref(a.kind_, a.addrs_[0]);
            } else {
                s += '[';
                for (size_t k = 0; k < a.addrs_.size(); k++) s += (k ? "," : "") + ref(a.kind_, a.addrs_[k]);
                s += ']';
            }
        }
        return s + "]";
    }
    using Key = std::pair<std::string, std::uintptr_t>;
    static Key key(const std::string& kind, const void* addr) { return Key(kind, reinterpret_cast<std::uintptr_t>(addr)); }
    // a new label "<kind>:<k>", k = the count of this kind so far (HandleTable._make)
    std::string enter(const std::string& kind, const void* addr) {
        int& k = counts_[kind];
        std::string label = kind + ":" + std::to_string(k++);
        labels_[key(kind, addr)] = label;
        return label;
    }
    // a handle passed as an argument, as JSON: null for a null address, else the quoted label (entered now when unseen; HandleTable.ref)
    std::string ref(const std::string& kind, const void* addr) {
        if (addr == nullptr) return "null";
        auto it = labels_.find(key(kind, addr));
        return "\"" + (it != labels_.end() ? it->second : enter(kind, addr)) + "\"";
    }
    static void put_line(std::FILE* f, const std::string& s) {
        if (std::fwrite(s.data(), 1, s.size(), f) != s.size() || std::fputc('\n', f) == EOF) throw std::runtime_error("TapeLog::write_jsonl: write error");
    }
    std::vector<std::string> rows_;                  // the rendered rows, in write order (without the line end)
    std::string header_;                             // the header line; empty until begin
    int muted_ = 0;                                  // live Mute objects
    std::function<double()> now_;                    // the virtual clock of the t field
    std::map<Key, std::string> labels_;              // the handle table: (kind, address) -> "<kind>:<k>"
    std::map<std::string, int> counts_;              // handles entered so far, per kind
};
}  // namespace ph::kc::chan
