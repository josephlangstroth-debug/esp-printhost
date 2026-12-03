// SPDX-License-Identifier: GPL-3.0-only
// Tape replay driver (contract sections 3.6 and 4.1). One lambda per replayable function of the function table, arguments decoded by the
// declared C types, objects held in per-CASE handle tables (struct name and ordinal, "<struct>:<k>").
#include <ph/kc/replay.h>

#include <ph/kc/chan_m.h>
#include <ph/kc/chelper.h>

#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

extern "C" {
#include "serialqueue.h"   // serialqueue_send, serialqueue_set_clock_est (the shim defines them)
}

namespace ph::kc {

namespace {

using json = nlohmann::json;
using namespace ph::kc::chelper;

// A replay failure: code 3 (row outside the replay set) or 4 (malformed tape); the row number is added by the row loop.
struct Fail {
    int code;
    std::string why;
};

// ---------------------------------------------------------------- the sink the vendored code sees

// Forwards every call to the RecordingSink; the members of a send_batch are digested (class S), per member and then end_batch. Messages that
// come through serialqueue_send (McuSink::send) are never digested.
class TeeSink : public McuSink {
public:
    TeeSink(RecordingSink& rec, Digest& dg) : rec_(rec), dg_(dg) {}
    uint32_t alloc_command_queue() override { return rec_.alloc_command_queue(); }
    void send(const McuMsg& m) override { rec_.send(m); }
    void send_batch(uint32_t cq, const McuMsg* msgs, size_t n) override {
        rec_.send_batch(cq, msgs, n);
        if (n == 0) return;
        // an exception must not unwind through the vendored C frames that called us: keep it and let the row loop raise it
        try {
            for (size_t i = 0; i < n; i++) dg_.add(msgs[i]);
            dg_.end_batch();
        } catch (const std::exception& e) {
            if (failure_.empty()) failure_ = std::string("digest: ") + e.what();
        }
    }
    void send_one(uint32_t cq, const McuMsg& m) override { rec_.send_one(cq, m); }
    void set_clock_est(double est_freq, double conv_time, uint64_t conv_clock, uint64_t last_clock) override {
        rec_.set_clock_est(est_freq, conv_time, conv_clock, last_clock);
    }
    bool is_fileoutput() const override { return rec_.is_fileoutput(); }
    const std::string& failure() const { return failure_; }

private:
    RecordingSink& rec_;
    Digest& dg_;
    std::string failure_;
};

// ---------------------------------------------------------------- the objects of one case

// Kinds of kinematics objects: what a later row may do to one depends on how it was made (a wrong call would be undefined behaviour)
enum class SkKind { Cartesian, Extruder, Shaper };
struct SkEntry {
    std::unique_ptr<StepperKinematics> sk;
    SkKind kind;
};

struct Handles {
    explicit Handles(McuSink& s) : sink(s) {}
    McuSink& sink;
    struct TdmEntry {
        TrDispatch* td;
        TrDispatch::Mcu m;
    };
    std::map<std::string, SkEntry> sks;
    std::map<std::string, std::unique_ptr<StepperSync>> sss;
    std::map<std::string, std::unique_ptr<StepCompress>> scs;
    std::map<std::string, std::unique_ptr<Trapq>> tqs;
    std::map<std::string, std::unique_ptr<TrDispatch>> tds;
    std::map<std::string, TdmEntry> tdms;                  // the mcu objects are owned by their TrDispatch
    std::map<std::string, ::command_queue*> cqs;
    std::map<std::string, std::unique_ptr<SinkQueue>> sqs;
    std::unique_ptr<SinkQueue> bootstrap;                  // owner of command queues allocated before the first serialqueue_alloc row
    SinkQueue* first_sq = nullptr;

    // The SinkQueue that allocates and frees the command queues. Every SinkQueue shares the process-global queue map, so any one does the same;
    // the first serialqueue of the case is used, and a queue made before any serialqueue exists (W1 does this, rows 0-2) goes through a private one.
    SinkQueue& cq_owner() {
        if (first_sq) return *first_sq;
        if (!sqs.empty()) return *sqs.begin()->second;
        if (!bootstrap) bootstrap = std::make_unique<SinkQueue>(sink);   // also when every serialqueue was freed while queues remain
        return *bootstrap;
    }

    // kinematics, steppersync, stepcompress, trapq, trdispatch, command queues, serialqueue
    void clear() {
        sks.clear();
        sss.clear();
        scs.clear();
        tqs.clear();
        tdms.clear();
        tds.clear();
        if (!cqs.empty()) {
            SinkQueue& o = cq_owner();
            for (auto& kv : cqs) o.free_command_queue(kv.second);
            cqs.clear();
        }
        sqs.clear();
        first_sq = nullptr;
        bootstrap.reset();
    }
    ~Handles() { clear(); }
};

// ---------------------------------------------------------------- argument decoding

class Args {
public:
    Args(const json& a, const std::string& fn, size_t want) : a_(a), fn_(fn) {
        if (!a.is_array()) throw Fail{4, fn + ": \"a\" is not an array"};
        if (a.size() != want) throw Fail{4, fn + ": " + std::to_string(a.size()) + " arguments, expected " + std::to_string(want)};
    }
    uint64_t u64(size_t i) const {
        const json& v = a_[i];
        if (!v.is_number_unsigned()) bad(i, "an unsigned integer");
        return v.get<uint64_t>();
    }
    uint32_t u32(size_t i) const {
        uint64_t v = u64(i);
        if (v > std::numeric_limits<uint32_t>::max()) bad(i, "a 32-bit unsigned integer");
        return static_cast<uint32_t>(v);
    }
    int64_t i64(size_t i) const {
        const json& v = a_[i];
        if (v.is_number_unsigned()) {
            if (v.get<uint64_t>() > static_cast<uint64_t>(std::numeric_limits<int64_t>::max())) bad(i, "a 64-bit signed integer");
            return static_cast<int64_t>(v.get<uint64_t>());
        }
        if (!v.is_number_integer()) bad(i, "a 64-bit signed integer");
        return v.get<int64_t>();
    }
    int32_t i32(size_t i) const {
        int64_t v = i64(i);
        if (v < std::numeric_limits<int32_t>::min() || v > std::numeric_limits<int32_t>::max()) bad(i, "a 32-bit signed integer");
        return static_cast<int32_t>(v);
    }
    char ch(size_t i) const {   // a char is its ord
        uint64_t v = u64(i);
        if (v > 255) bad(i, "a char (0..255)");
        return static_cast<char>(static_cast<unsigned char>(v));
    }
    double dbl(size_t i) const {
        const json& v = a_[i];
        double d = 0;
        if (!v.is_string() || !parse_hexfloat(v.get_ref<const std::string&>(), d)) bad(i, "a hex-float string");
        return d;
    }
    // "<kind>:<k>" for a handle of struct `kind`; the empty string for null when allowed
    std::string handle(size_t i, const char* kind, bool allow_null = false) const { return handle_of(a_[i], i, kind, allow_null); }
    std::vector<std::string> handle_array(size_t i, const char* kind) const {
        const json& v = a_[i];
        if (!v.is_array()) bad(i, "an array of handles");
        std::vector<std::string> out;
        for (const json& e : v) out.push_back(handle_of(e, i, kind, false));
        return out;
    }
    std::vector<uint8_t> u8_array(size_t i) const {
        const json& v = a_[i];
        if (!v.is_array()) bad(i, "an array of bytes");
        std::vector<uint8_t> out;
        for (const json& e : v) {
            if (!e.is_number_unsigned() || e.get<uint64_t>() > 255) bad(i, "an array of bytes");
            out.push_back(static_cast<uint8_t>(e.get<uint64_t>()));
        }
        return out;
    }
    std::vector<uint32_t> u32_array(size_t i) const {
        const json& v = a_[i];
        if (!v.is_array()) bad(i, "an array of 32-bit unsigned integers");
        std::vector<uint32_t> out;
        for (const json& e : v) {
            if (!e.is_number_unsigned() || e.get<uint64_t>() > std::numeric_limits<uint32_t>::max())
                bad(i, "an array of 32-bit unsigned integers");
            out.push_back(static_cast<uint32_t>(e.get<uint64_t>()));
        }
        return out;
    }
    std::vector<double> dbl_array(size_t i) const {
        const json& v = a_[i];
        if (!v.is_array()) bad(i, "an array of hex-float strings");
        std::vector<double> out;
        for (const json& e : v) {
            double d = 0;
            if (!e.is_string() || !parse_hexfloat(e.get_ref<const std::string&>(), d)) bad(i, "an array of hex-float strings");
            out.push_back(d);
        }
        return out;
    }
    // a length argument must agree with the array it counts (the chip pack stores the array length only, contract 4.9)
    void check_len(size_t len_index, size_t array_len) const {
        if (u64(len_index) != array_len) throw Fail{4, fn_ + ": argument " + std::to_string(len_index) + " (length) is " + std::to_string(u64(len_index)) +
                                                        " but the array has " + std::to_string(array_len) + " elements"};
    }

private:
    [[noreturn]] void bad(size_t i, const char* want) const { throw Fail{4, fn_ + ": argument " + std::to_string(i) + " is not " + want}; }
    std::string handle_of(const json& v, size_t i, const char* kind, bool allow_null) const {
        if (v.is_null()) {
            if (allow_null) return std::string();
            throw Fail{4, fn_ + ": argument " + std::to_string(i) + " is null, expected a " + kind};
        }
        if (!v.is_string()) bad(i, "a handle string");
        const std::string& s = v.get_ref<const std::string&>();
        const size_t colon = s.rfind(':');
        bool ok = colon != std::string::npos && s.compare(0, colon, kind) == 0 && colon + 1 < s.size();
        for (size_t k = colon + 1; ok && k < s.size(); k++) ok = s[k] >= '0' && s[k] <= '9';
        if (!ok) throw Fail{4, fn_ + ": argument " + std::to_string(i) + " (\"" + s + "\") is not a " + kind + " handle"};
        return s;
    }

    const json& a_;
    std::string fn_;
};

template <class V>
V& lookup(std::map<std::string, V>& m, const std::string& key) {
    auto it = m.find(key);
    if (it == m.end()) throw Fail{4, "handle " + key + " used before its creation"};
    return it->second;
}

// ---------------------------------------------------------------- the replay

class Replayer {
public:
    Replayer(RecordingSink& sink, Digest& dg) : dg_(dg), tee_(sink, dg), h_(tee_) { build_table(); }

    TeeSink& tee() { return tee_; }
    Handles& handles() { return h_; }

    // execute one call row; throws Fail
    void call(const json& row) {
        const std::string& fn = row.at("fn").get_ref<const std::string&>();
        auto it = table_.find(fn);
        if (it == table_.end()) {
            if (fn == "serialqueue_get_stats" || fn == "stepcompress_extract_old" || fn == "trapq_extract_old")
                throw Fail{3, fn + " is not in the replay set"};
            throw Fail{3, "unknown function " + fn};
        }
        const auto a = row.find("a");
        if (a != row.end() && a->is_array())
            for (const json& v : *a)
                if (v.is_object() && v.contains("buf")) throw Fail{3, fn + " has an output buffer argument"};
        if (a == row.end()) throw Fail{4, fn + ": row has no \"a\""};
        it->second(*a, row);
        if (!tee_.failure().empty()) throw Fail{4, tee_.failure()};
    }

private:
    using Fn = std::function<void(const json& a, const json& row)>;

    // the handle named by "r" for a creating call, which must not exist yet
    std::string new_handle(const json& row, const std::string& fn, const char* kind) {
        const auto r = row.find("r");
        if (r == row.end() || !r->is_string()) throw Fail{4, fn + ": row has no handle in \"r\""};
        const std::string& s = r->get_ref<const std::string&>();
        const size_t colon = s.rfind(':');
        bool ok = colon != std::string::npos && s.compare(0, colon, kind) == 0 && colon + 1 < s.size();
        for (size_t k = colon + 1; ok && k < s.size(); k++) ok = s[k] >= '0' && s[k] <= '9';
        if (!ok) throw Fail{4, fn + ": return value \"" + s + "\" is not a " + kind + " handle"};
        return s;
    }
    template <class V>
    void must_be_new(const std::map<std::string, V>& m, const std::string& key) {
        if (m.count(key)) throw Fail{4, "handle " + key + " created twice"};
    }

    StepperKinematics& sk_of(const std::string& key) { return *lookup(h_.sks, key).sk; }
    StepperKinematics& sk_kind(const std::string& key, SkKind want, const char* fn, const char* what) {
        SkEntry& e = lookup(h_.sks, key);
        if (e.kind != want) throw Fail{4, std::string(fn) + ": " + key + " is not " + what};
        return *e.sk;
    }
    ::command_queue* cq_of(const std::string& key) { return lookup(h_.cqs, key); }

    void build_table() {
        auto& t = table_;
        // ---- serialqueue and command queues (rows 0-6)
        t["serialqueue_alloc"] = [this](const json& a, const json& row) {
            Args x(a, "serialqueue_alloc", 3);
            x.i32(0); x.ch(1); x.i32(2);   // fd, type, client: validated, unused (every queue feeds the one sink)
            const std::string key = new_handle(row, "serialqueue_alloc", "serialqueue");
            must_be_new(h_.sqs, key);
            auto q = std::make_unique<SinkQueue>(tee_);
            if (!h_.first_sq) h_.first_sq = q.get();
            h_.sqs[key] = std::move(q);
        };
        t["serialqueue_exit"] = [this](const json& a, const json&) {
            Args x(a, "serialqueue_exit", 1);
            lookup(h_.sqs, x.handle(0, "serialqueue"));
        };
        t["serialqueue_free"] = [this](const json& a, const json&) {
            Args x(a, "serialqueue_free", 1);
            const std::string key = x.handle(0, "serialqueue");
            auto& q = lookup(h_.sqs, key);
            if (h_.first_sq == q.get()) h_.first_sq = nullptr;
            h_.sqs.erase(key);
        };
        t["serialqueue_alloc_commandqueue"] = [this](const json& a, const json& row) {
            Args x(a, "serialqueue_alloc_commandqueue", 0);
            const std::string key = new_handle(row, "serialqueue_alloc_commandqueue", "command_queue");
            must_be_new(h_.cqs, key);
            h_.cqs[key] = h_.cq_owner().alloc_command_queue();   // McuSink::alloc_command_queue exactly once, in tape order
        };
        t["serialqueue_free_commandqueue"] = [this](const json& a, const json&) {
            Args x(a, "serialqueue_free_commandqueue", 1);
            const std::string key = x.handle(0, "command_queue");
            ::command_queue* cq = cq_of(key);
            h_.cq_owner().free_command_queue(cq);
            h_.cqs.erase(key);
        };
        t["serialqueue_send"] = [this](const json& a, const json&) {
            Args x(a, "serialqueue_send", 7);
            auto& q = lookup(h_.sqs, x.handle(0, "serialqueue"));
            ::command_queue* cq = cq_of(x.handle(1, "command_queue"));
            std::vector<uint8_t> msg = x.u8_array(2);
            x.check_len(3, msg.size());
            if (msg.size() > MESSAGE_MAX) throw Fail{4, "serialqueue_send: message longer than MESSAGE_MAX"};
            // the shim copies the message (message_fill) and hands the sink the clocks as given: no clamp, not a batch member
            serialqueue_send(q->raw(), cq, msg.data(), static_cast<int>(msg.size()), x.u64(4), x.u64(5), x.u64(6));
        };
        // The shim keeps the estimate for trdispatch_mcu_setup/start (serialqueue_get_clock_est), as Python's call does; SinkQueue does not
        // forward it to the sink, so the row also goes to the tee sink (RecordingSink keeps the latest in clock_est(); no M record shows it).
        t["serialqueue_set_clock_est"] = [this](const json& a, const json&) {
            Args x(a, "serialqueue_set_clock_est", 5);
            auto& q = lookup(h_.sqs, x.handle(0, "serialqueue"));
            const double est_freq = x.dbl(1), conv_time = x.dbl(2);
            const uint64_t conv_clock = x.u64(3), last_clock = x.u64(4);
            serialqueue_set_clock_est(q->raw(), est_freq, conv_time, conv_clock, last_clock);
            tee_.set_clock_est(est_freq, conv_time, conv_clock, last_clock);
        };

        // ---- steppersync (8-11)
        t["steppersync_alloc"] = [this](const json& a, const json& row) {
            Args x(a, "steppersync_alloc", 4);
            auto& q = lookup(h_.sqs, x.handle(0, "serialqueue"));
            std::vector<std::string> keys = x.handle_array(1, "stepcompress");
            x.check_len(2, keys.size());
            std::vector<StepCompress*> scs;
            for (const std::string& k : keys) scs.push_back(lookup(h_.scs, k).get());
            const int32_t move_num = x.i32(3);
            const std::string key = new_handle(row, "steppersync_alloc", "steppersync");
            must_be_new(h_.sss, key);
            h_.sss[key] = std::make_unique<StepperSync>(q->raw(), scs, move_num);
        };
        t["steppersync_free"] = [this](const json& a, const json&) {
            Args x(a, "steppersync_free", 1);
            const std::string key = x.handle(0, "steppersync");
            lookup(h_.sss, key);
            h_.sss.erase(key);
        };
        t["steppersync_set_time"] = [this](const json& a, const json&) {
            Args x(a, "steppersync_set_time", 3);
            lookup(h_.sss, x.handle(0, "steppersync"))->set_time(x.dbl(1), x.dbl(2));
        };
        t["steppersync_flush"] = [this](const json& a, const json&) {
            Args x(a, "steppersync_flush", 3);
            lookup(h_.sss, x.handle(0, "steppersync"))->flush(x.u64(1), x.u64(2));
        };

        // ---- stepcompress (12-20)
        t["stepcompress_alloc"] = [this](const json& a, const json& row) {
            Args x(a, "stepcompress_alloc", 1);
            const uint32_t oid = x.u32(0);
            const std::string key = new_handle(row, "stepcompress_alloc", "stepcompress");
            must_be_new(h_.scs, key);
            h_.scs[key] = std::make_unique<StepCompress>(oid);
        };
        t["stepcompress_fill"] = [this](const json& a, const json&) {
            Args x(a, "stepcompress_fill", 4);
            StepCompress& sc = *lookup(h_.scs, x.handle(0, "stepcompress"));
            const uint32_t max_error = x.u32(1);
            const int32_t qs = x.i32(2), sd = x.i32(3);
            dg_.set_tags(qs, sd);   // the digest counts queue_step and set_next_step_dir by these message ids
            sc.fill(max_error, qs, sd);
        };
        t["stepcompress_set_invert_sdir"] = [this](const json& a, const json&) {
            Args x(a, "stepcompress_set_invert_sdir", 2);
            lookup(h_.scs, x.handle(0, "stepcompress"))->set_invert_sdir(x.u32(1));
        };
        t["stepcompress_free"] = [this](const json& a, const json&) {
            Args x(a, "stepcompress_free", 1);
            const std::string key = x.handle(0, "stepcompress");
            lookup(h_.scs, key);
            h_.scs.erase(key);
        };
        t["stepcompress_reset"] = [this](const json& a, const json&) {
            Args x(a, "stepcompress_reset", 2);
            lookup(h_.scs, x.handle(0, "stepcompress"))->reset(x.u64(1));
        };
        t["stepcompress_set_last_position"] = [this](const json& a, const json&) {
            Args x(a, "stepcompress_set_last_position", 3);
            lookup(h_.scs, x.handle(0, "stepcompress"))->set_last_position(x.u64(1), x.i64(2));
        };
        t["stepcompress_find_past_position"] = [this](const json& a, const json&) {
            Args x(a, "stepcompress_find_past_position", 2);
            lookup(h_.scs, x.handle(0, "stepcompress"))->find_past_position(x.u64(1));
        };
        t["stepcompress_queue_msg"] = [this](const json& a, const json&) {
            Args x(a, "stepcompress_queue_msg", 3);
            StepCompress& sc = *lookup(h_.scs, x.handle(0, "stepcompress"));
            std::vector<uint32_t> data = x.u32_array(1);
            x.check_len(2, data.size());
            sc.queue_msg(data.data(), static_cast<int>(data.size()));
        };
        t["stepcompress_queue_mq_msg"] = [this](const json& a, const json&) {
            Args x(a, "stepcompress_queue_mq_msg", 4);
            StepCompress& sc = *lookup(h_.scs, x.handle(0, "stepcompress"));
            const uint64_t req_clock = x.u64(1);
            std::vector<uint32_t> data = x.u32_array(2);
            x.check_len(3, data.size());
            sc.queue_mq_msg(req_clock, data.data(), static_cast<int>(data.size()));
        };

        // ---- itersolve (22-29)
        t["itersolve_generate_steps"] = [this](const json& a, const json&) {
            Args x(a, "itersolve_generate_steps", 2);
            sk_of(x.handle(0, "stepper_kinematics")).generate_steps(x.dbl(1));
        };
        t["itersolve_check_active"] = [this](const json& a, const json&) {
            Args x(a, "itersolve_check_active", 2);
            sk_of(x.handle(0, "stepper_kinematics")).check_active(x.dbl(1));
        };
        t["itersolve_is_active_axis"] = [this](const json& a, const json&) {
            Args x(a, "itersolve_is_active_axis", 2);
            sk_of(x.handle(0, "stepper_kinematics")).is_active_axis(x.ch(1));
        };
        t["itersolve_set_trapq"] = [this](const json& a, const json&) {
            Args x(a, "itersolve_set_trapq", 2);
            StepperKinematics& sk = sk_of(x.handle(0, "stepper_kinematics"));
            const std::string tq = x.handle(1, "trapq", true);
            sk.set_trapq(tq.empty() ? nullptr : lookup(h_.tqs, tq).get());
        };
        t["itersolve_set_stepcompress"] = [this](const json& a, const json&) {
            Args x(a, "itersolve_set_stepcompress", 3);
            StepperKinematics& sk = sk_of(x.handle(0, "stepper_kinematics"));
            const std::string sc = x.handle(1, "stepcompress", true);
            sk.set_stepcompress(sc.empty() ? nullptr : lookup(h_.scs, sc).get(), x.dbl(2));
        };
        t["itersolve_calc_position_from_coord"] = [this](const json& a, const json&) {
            Args x(a, "itersolve_calc_position_from_coord", 4);
            sk_of(x.handle(0, "stepper_kinematics")).calc_position_from_coord(x.dbl(1), x.dbl(2), x.dbl(3));
        };
        t["itersolve_set_position"] = [this](const json& a, const json&) {
            Args x(a, "itersolve_set_position", 4);
            sk_of(x.handle(0, "stepper_kinematics")).set_position(x.dbl(1), x.dbl(2), x.dbl(3));
        };
        t["itersolve_get_commanded_pos"] = [this](const json& a, const json&) {
            Args x(a, "itersolve_get_commanded_pos", 1);
            sk_of(x.handle(0, "stepper_kinematics")).commanded_pos();
        };

        // ---- trapq (30-34); every trapq is the zero-padded chelper::Trapq (amendment 85), never the raw vendored trapq_alloc
        t["trapq_alloc"] = [this](const json& a, const json& row) {
            Args x(a, "trapq_alloc", 0);
            const std::string key = new_handle(row, "trapq_alloc", "trapq");
            must_be_new(h_.tqs, key);
            h_.tqs[key] = std::make_unique<Trapq>();
        };
        t["trapq_free"] = [this](const json& a, const json&) {
            Args x(a, "trapq_free", 1);
            const std::string key = x.handle(0, "trapq");
            lookup(h_.tqs, key);
            h_.tqs.erase(key);
        };
        t["trapq_append"] = [this](const json& a, const json&) {
            Args x(a, "trapq_append", 14);
            Trapq& tq = *lookup(h_.tqs, x.handle(0, "trapq"));
            double d[13];
            for (size_t i = 0; i < 13; i++) d[i] = x.dbl(i + 1);
            tq.append(d[0], d[1], d[2], d[3], d[4], d[5], d[6], d[7], d[8], d[9], d[10], d[11], d[12]);
        };
        t["trapq_finalize_moves"] = [this](const json& a, const json&) {
            Args x(a, "trapq_finalize_moves", 3);
            lookup(h_.tqs, x.handle(0, "trapq"))->finalize_moves(x.dbl(1), x.dbl(2));
        };
        t["trapq_set_position"] = [this](const json& a, const json&) {
            Args x(a, "trapq_set_position", 5);
            lookup(h_.tqs, x.handle(0, "trapq"))->set_position(x.dbl(1), x.dbl(2), x.dbl(3), x.dbl(4));
        };

        // ---- kinematics (36-43)
        auto add_sk = [this](const json& row, const std::string& fn, StepperKinematics sk, SkKind kind) {
            const std::string key = new_handle(row, fn, "stepper_kinematics");
            must_be_new(h_.sks, key);
            h_.sks[key] = SkEntry{std::make_unique<StepperKinematics>(std::move(sk)), kind};
        };
        t["cartesian_stepper_alloc"] = [this, add_sk](const json& a, const json& row) {
            Args x(a, "cartesian_stepper_alloc", 1);
            add_sk(row, "cartesian_stepper_alloc", StepperKinematics::cartesian(x.ch(0)), SkKind::Cartesian);
        };
        t["extruder_stepper_alloc"] = [this, add_sk](const json& a, const json& row) {
            Args x(a, "extruder_stepper_alloc", 0);
            add_sk(row, "extruder_stepper_alloc", StepperKinematics::extruder(), SkKind::Extruder);
        };
        t["extruder_stepper_free"] = [this](const json& a, const json&) {
            Args x(a, "extruder_stepper_free", 1);
            const std::string key = x.handle(0, "stepper_kinematics");
            sk_kind(key, SkKind::Extruder, "extruder_stepper_free", "an extruder stepper");
            h_.sks.erase(key);
        };
        t["extruder_set_pressure_advance"] = [this](const json& a, const json&) {
            Args x(a, "extruder_set_pressure_advance", 4);
            sk_kind(x.handle(0, "stepper_kinematics"), SkKind::Extruder, "extruder_set_pressure_advance", "an extruder stepper")
                .set_pressure_advance(x.dbl(1), x.dbl(2), x.dbl(3));
        };
        t["input_shaper_alloc"] = [this, add_sk](const json& a, const json& row) {
            Args x(a, "input_shaper_alloc", 0);
            add_sk(row, "input_shaper_alloc", StepperKinematics::input_shaper(), SkKind::Shaper);
        };
        t["input_shaper_set_sk"] = [this](const json& a, const json&) {
            Args x(a, "input_shaper_set_sk", 2);
            StepperKinematics& sk = sk_kind(x.handle(0, "stepper_kinematics"), SkKind::Shaper, "input_shaper_set_sk", "an input shaper");
            sk.set_sk(sk_of(x.handle(1, "stepper_kinematics")));
        };
        t["input_shaper_set_shaper_params"] = [this](const json& a, const json&) {
            Args x(a, "input_shaper_set_shaper_params", 5);
            StepperKinematics& sk = sk_kind(x.handle(0, "stepper_kinematics"), SkKind::Shaper, "input_shaper_set_shaper_params", "an input shaper");
            const char axis = x.ch(1);
            std::vector<double> av = x.dbl_array(3), tv = x.dbl_array(4);
            if (av.size() != tv.size()) throw Fail{4, "input_shaper_set_shaper_params: the two arrays differ in length"};
            x.check_len(2, av.size());
            sk.set_shaper_params(axis, static_cast<int>(av.size()), av.data(), tv.data());
        };
        t["input_shaper_get_step_generation_window"] = [this](const json& a, const json&) {
            Args x(a, "input_shaper_get_step_generation_window", 1);
            sk_kind(x.handle(0, "stepper_kinematics"), SkKind::Shaper, "input_shaper_get_step_generation_window", "an input shaper")
                .step_generation_window();
        };

        // ---- trdispatch (44-48)
        t["trdispatch_alloc"] = [this](const json& a, const json& row) {
            Args x(a, "trdispatch_alloc", 0);
            const std::string key = new_handle(row, "trdispatch_alloc", "trdispatch");
            must_be_new(h_.tds, key);
            h_.tds[key] = std::make_unique<TrDispatch>();
        };
        t["trdispatch_mcu_alloc"] = [this](const json& a, const json& row) {
            Args x(a, "trdispatch_mcu_alloc", 7);
            TrDispatch& td = *lookup(h_.tds, x.handle(0, "trdispatch"));
            auto& q = lookup(h_.sqs, x.handle(1, "serialqueue"));
            ::command_queue* cq = cq_of(x.handle(2, "command_queue"));
            const uint32_t oid = x.u32(3), set_timeout = x.u32(4), trigger = x.u32(5), state = x.u32(6);
            const std::string key = new_handle(row, "trdispatch_mcu_alloc", "trdispatch_mcu");
            must_be_new(h_.tdms, key);
            h_.tdms[key] = Handles::TdmEntry{&td, td.mcu_alloc(q->raw(), cq, oid, set_timeout, trigger, state)};
        };
        t["trdispatch_mcu_setup"] = [this](const json& a, const json&) {
            Args x(a, "trdispatch_mcu_setup", 5);
            Handles::TdmEntry& e = lookup(h_.tdms, x.handle(0, "trdispatch_mcu"));
            e.td->mcu_setup(e.m, x.u64(1), x.u64(2), x.u64(3), x.u64(4));
        };
        t["trdispatch_start"] = [this](const json& a, const json&) {
            Args x(a, "trdispatch_start", 2);
            lookup(h_.tds, x.handle(0, "trdispatch"))->start(x.u32(1));
        };
        t["trdispatch_stop"] = [this](const json& a, const json&) {
            Args x(a, "trdispatch_stop", 1);
            lookup(h_.tds, x.handle(0, "trdispatch"))->stop();
        };
    }

    Digest& dg_;
    TeeSink tee_;
    Handles h_;   // after tee_: destroyed first (the SinkQueues hold the tee)
    std::unordered_map<std::string, Fn> table_;
};

// "row <n> (line <l>): <why>"
std::string at_row(uint64_t n, uint64_t line, const std::string& why) {
    return "row " + std::to_string(n) + " (line " + std::to_string(line) + "): " + why;
}

}  // namespace

ReplayResult replay_tape(std::istream& tape, RecordingSink& sink, Digest* digest, const ReplayOptions& opt) {
    const uint32_t errf0 = error_count();
    ReplayResult res{true, 0, std::string(), 0, 0};
    Digest local;
    Digest& dg = digest ? *digest : local;
    Replayer rp(sink, dg);

    int64_t case_id = 0;
    bool case_started = false;   // a CASE row opened the current case
    uint64_t case_rows = 0;      // rows run in the current case
    auto finish_case = [&]() {
        if (opt.on_case_done) opt.on_case_done(case_id, dg);
        dg.reset();
    };

    uint64_t row_no = 0, line_no = 1;
    try {
        std::string line;
        if (!std::getline(tape, line)) throw Fail{4, "empty tape: no header line"};
        {
            json hdr = json::parse(line, nullptr, false);
            if (!hdr.is_object() || !hdr.contains("tape") || !hdr["tape"].is_number_integer() || hdr["tape"].get<int64_t>() != 1 ||
                !hdr.contains("scenario") || !hdr["scenario"].is_string() || !hdr.contains("dict_sha256") || !hdr["dict_sha256"].is_string())
                throw Fail{4, "line 1: bad tape header"};
            if (!opt.dict_sha256_hex.empty() && hdr["dict_sha256"].get_ref<const std::string&>() != opt.dict_sha256_hex)
                throw Fail{4, "dict_sha256 differs"};
        }

        while (std::getline(tape, line)) {
            line_no++;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.find_first_not_of(" \t") == std::string::npos) continue;
            try {
                json row = json::parse(line, nullptr, false);
                if (row.is_discarded()) throw Fail{4, "bad JSON"};
                if (!row.is_object()) throw Fail{4, "row is not a JSON object"};
                const bool is_ev = row.contains("ev"), is_fn = row.contains("fn");
                if (is_ev == is_fn) throw Fail{4, "row has " + std::string(is_ev ? "both" : "neither") + " \"ev\" and \"fn\""};
                if (is_fn) {
                    if (!row["fn"].is_string()) throw Fail{4, "\"fn\" is not a string"};
                    rp.call(row);
                    case_rows++;
                } else {
                    if (!row["ev"].is_string()) throw Fail{4, "\"ev\" is not a string"};
                    const std::string& ev = row["ev"].get_ref<const std::string&>();
                    if (ev == "READY") {
                        sink.mark_ready();
                        case_rows++;
                    } else if (ev == "GLINE" || ev == "DRAIN") {
                        case_rows++;   // no replay meaning
                    } else if (ev == "CASE") {
                        // id: a non-negative integer that fits int64_t
                        if (!row.contains("id") || !row["id"].is_number_unsigned() ||
                            row["id"].get<uint64_t>() > static_cast<uint64_t>(std::numeric_limits<int64_t>::max()))
                            throw Fail{4, "CASE row without a valid \"id\""};
                        const int64_t id = static_cast<int64_t>(row["id"].get<uint64_t>());
                        if (case_rows > 0 || case_started) finish_case();   // the implicit case 0 of a tape that opens with CASE is empty and not reported
                        rp.handles().clear();
                        sink.set_case(id);
                        case_id = id;
                        case_started = true;
                        case_rows = 0;
                    } else {
                        throw Fail{3, "unknown event " + ev};
                    }
                }
                res.rows++;
                row_no++;
            } catch (const Fail& f) {
                throw Fail{f.code, at_row(row_no, line_no, f.why)};
            } catch (const std::exception& e) {
                throw Fail{4, at_row(row_no, line_no, e.what())};
            }
        }
        finish_case();
    } catch (const Fail& f) {
        res.ok = false;
        res.exit_code = f.code;
        res.error = f.why;
    }
    rp.handles().clear();

    res.errorf_count = error_count() - errf0;
    if (res.ok && res.errorf_count > 0 && !opt.allow_errorf) {
        res.ok = false;
        res.exit_code = 1;
        res.error = "the vendored code called errorf " + std::to_string(res.errorf_count) + " time(s)";
    }
    return res;
}

}  // namespace ph::kc
