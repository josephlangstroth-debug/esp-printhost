// SPDX-License-Identifier: GPL-3.0-only
// The tape T (contract 4.5, 5.2; wrt): the header line, then rows numbered from 0 (tapeproxy.py TapeWriter). TapeLog and its Arg factories are defined inline
// here (Changes 23: chelper.cpp lives in ph_kc_chfacade, which does not link ph_kc_core, so an out-of-line TapeLog would leave the facade unlinkable). The writer
// core is real: begin, the event rows, Mute, size, lines, write_jsonl; a log before begin ignores every call. The Arg factories and the call rows are still the
// T0.7 stubs (Changes 24): they write nothing and never throw until wrt gives them their bodies.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <initializer_list>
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
    struct Arg {
        static Arg i(int64_t) { return Arg(); }                                  // a signed C integer: a JSON integer
        static Arg u(uint64_t) { return Arg(); }                                 // an unsigned C integer (clocks, uint32_t): a JSON integer, exact to 2^64 - 1
        static Arg ch(char) { return Arg(); }                                    // a char: its ordinal
        static Arg d(double) { return Arg(); }                                   // a double: the text of chan_m.h's hexfloat(v), i.e. CPython's hex(): 0x1.8000000000000p+1, 0x0.0p+0, -0x0.0p+0, inf, -inf, nan
        static Arg h(const char*, const void*) { return Arg(); }                 // a pointer to one of the eight structs: "<kind>:<k>" (a pointer never seen is entered now), null when addr is null
        static Arg bytes(const uint8_t*, size_t) { return Arg(); }               // a uint8_t array: a JSON list of n integers (the length is its own C argument: pass i(n) next)
        static Arg u32s(const uint32_t*, size_t) { return Arg(); }               // a uint32_t array: a JSON list
        static Arg dbls(const double*, size_t) { return Arg(); }                 // a double array: a JSON list of hex texts
        static Arg handles(const char*, const void* const*, size_t) { return Arg(); }   // an array of struct pointers: a JSON list of handles
        static Arg buf(size_t) { return Arg(); }                                 // an output buffer (char* or struct pull_*): {"buf": capacity}
    };
    // worked call, TAPE/m01 row 53: tape.call("serialqueue_send", {Arg::h("serialqueue", sq), Arg::h("command_queue", cq), Arg::bytes(msg, 2), Arg::i(2), Arg::u(0), Arg::u(0), Arg::u(0)})
    // writes {"n":53,"t":"0x0.0p+0","fn":"serialqueue_send","a":["serialqueue:0","command_queue:0",[8,16],2,0,0,0]}
    void call(const char*, std::initializer_list<Arg>) {}                                  // void
    void call_i(const char*, std::initializer_list<Arg>, int64_t) {}                       // returns an integer
    void call_d(const char*, std::initializer_list<Arg>, double) {}                        // returns a real (the hex() text)
    void call_new(const char*, std::initializer_list<Arg>, const char*, const void*) {}    // returns a NEW handle: "<kind>:<k>", k = order of first appearance of this kind; a (kind, addr) pair already in the table is std::logic_error (tapeproxy's HarnessError: an address reused after a free would alias two handles)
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
        if (!enabled() || muted_ > 0) return;
        rows_.push_back("{\"n\":" + std::to_string(rows_.size()) + ",\"t\":\"" + ph::kc::hexfloat(now_()) + "\"," + fields + "}");
    }
    static void put_line(std::FILE* f, const std::string& s) {
        if (std::fwrite(s.data(), 1, s.size(), f) != s.size() || std::fputc('\n', f) == EOF) throw std::runtime_error("TapeLog::write_jsonl: write error");
    }
    std::vector<std::string> rows_;                  // the rendered rows, in write order (without the line end)
    std::string header_;                             // the header line; empty until begin
    int muted_ = 0;                                  // live Mute objects
    std::function<double()> now_;                    // the virtual clock of the t field
};
}  // namespace ph::kc::chan
