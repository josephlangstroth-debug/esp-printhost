// SPDX-License-Identifier: GPL-3.0-only
// Test kit: a RuntimeHost + Observer that collects the event stream of runtime_oracle.py (README, "Event
// stream") and answers waits and tick budgets from a ChaosConfig.
#pragma once
#include "json_bridge.h"
#include "ph/gcode_rt/host.h"
#include "scenario.h"

#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace ph::gc::testkit {

// xorshift32 stream selected by (seed, stream, n): deterministic, independent per use
inline uint32_t chaos_draw(uint32_t seed, uint32_t stream, uint32_t n) {
    uint32_t x = seed * 2654435761u ^ stream * 40503u ^ n * 2246822519u ^ 0x9e3779b9u;
    if (x == 0) x = 1;
    for (int i = 0; i < 3; i++) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
    }
    return x;
}

class RecordingHost : public RuntimeHost, public Observer {
public:
    RecordingHost(json constants, ChaosConfig chaos) : constants_(std::move(constants)), chaos_(chaos) {}

    std::vector<json> events;
    double clock = 1000.0;
    int macro_depth = 0;
    int max_macro_depth = 0;  // high-water mark of macro_depth
    bool mutex_held = false;
    bool hold_waits = false;  // every wait stays Pending while set (tests that abort a parked wait)
    int cancel_count = 0;     // cancel_wait calls
    // The next wait that begins fails with this message after its pending polls (a command failure delivered as a
    // failing wait, ChaosConfig.wait_fail_injections; also used by tests)
    void arm_wait_failure(std::string msg) { armed_fail_ = std::move(msg); }

    void emit(json ev) { events.push_back(std::move(ev)); }

    // --- RuntimeHost
    WaitState wait_done(const Wait&, double, std::string* err) override {
        if (!active_) {
            active_ = true;
            wait_seq_++;
            fail_ = std::move(armed_fail_);
            armed_fail_.reset();
            left_ = chaos_.max_wait_ticks > 0
                        ? int(chaos_draw(chaos_.seed, 1, wait_seq_) % uint32_t(chaos_.max_wait_ticks + 1))
                        : 0;
        }
        if (hold_waits) return WaitState::Pending;
        if (left_ > 0) {
            left_--;
            return WaitState::Pending;
        }
        active_ = false;
        if (fail_) {
            if (err) *err = *fail_;
            fail_.reset();
            return WaitState::Failed;
        }
        return WaitState::Done;
    }
    void cancel_wait(const Wait&) override {
        active_ = false;
        fail_.reset();
        cancel_count++;
    }
    void respond_raw(const std::string& text) override { emit(json{{"e", "say"}, {"text", text}}); }
    double now() override { return clock; }
    std::string state_message(bool shutdown, const std::string& reason) override {
        if (shutdown) return reason + constants_.value("shutdown_suffix", std::string());
        return constants_.at("not_ready_message").get<std::string>();
    }
    void request_restart(const std::string& kind) override { emit(json{{"e", "restart"}, {"kind", kind}}); }
    void remote_method(const jinja::value& method,
                       const std::vector<std::pair<std::string, jinja::value>>& kwargs) override {
        json kw = json::object();
        for (const auto& kv : kwargs) kw[kv.first] = ::value_to_json(kv.second);
        emit(json{{"e", "remote"}, {"method", ::value_to_json(method)}, {"kwargs", kw}});
    }
    std::string software_version() override { return constants_.value("software_version", std::string()); }

    // --- Observer
    void send_event(const std::string& name) override { emit(json{{"e", "event"}, {"name", name}}); }
    void shutdown(const std::string& msg) override {
        emit(json{{"e", "shutdown"}, {"msg", msg}});
        emit(json{{"e", "event"}, {"name", "klippy:shutdown"}});
    }
    void mutex(bool acquire) override {
        mutex_held = acquire;
        emit(json{{"e", "mutex"}, {"op", acquire ? "acquire" : "release"}});
    }
    void macro(const std::string& alias, bool enter) override {
        if (!enter) macro_depth--;
        emit(json{{"e", "macro"}, {"phase", enter ? "enter" : "exit"}, {"name", alias}});
        if (enter && ++macro_depth > max_macro_depth) max_macro_depth = macro_depth;
    }
    void vars_changed(const std::string& section,
                      const std::vector<std::pair<std::string, std::string>>& changed) override {
        json ch = json::object();
        for (const auto& kv : changed) ch[kv.first] = kv.second;
        emit(json{{"e", "vars"}, {"macro", section}, {"changed", ch}});
    }
    void timer(const std::string& op, const std::string& section, double at_or_never,
               const std::optional<std::string>& error) override {
        emit(json{{"e", "timer"},
                  {"op", op},
                  {"timer", section},
                  {"at", std::isnan(at_or_never) ? json{{"__nonfinite__", "nan"}}  // see RtReactor._at in runtime_oracle.py
                         : at_or_never >= kNever ? json(nullptr)
                                                 : json(at_or_never)},
                  {"error", error ? json(*error) : json(nullptr)}});
    }

    void job(const std::string& kind, bool ok, const std::string& error) override {
        emit(json{{"e", "job"}, {"kind", kind}, {"ok", ok}, {"error", ok ? json(nullptr) : json(error)}});
    }

    // --- chaos
    int draw_budget() {
        if (chaos_.budget_max <= chaos_.budget_min) return chaos_.budget_min;
        return chaos_.budget_min +
               int(chaos_draw(chaos_.seed, 2, ++budget_seq_) % uint32_t(chaos_.budget_max - chaos_.budget_min + 1));
    }
    int draw_submit_delay() {
        if (chaos_.max_submit_delay <= 0) return 0;
        return int(chaos_draw(chaos_.seed, 3, ++delay_seq_) % uint32_t(chaos_.max_submit_delay + 1));
    }
    const ChaosConfig& chaos() const { return chaos_; }

private:
    json constants_;
    ChaosConfig chaos_;
    bool active_ = false;
    std::optional<std::string> armed_fail_, fail_;
    int left_ = 0;
    uint32_t wait_seq_ = 0, budget_seq_ = 0, delay_seq_ = 0;
};

}  // namespace ph::gc::testkit
