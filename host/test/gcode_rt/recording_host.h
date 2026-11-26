// SPDX-License-Identifier: GPL-3.0-only
// Test kit: a RuntimeHost + Observer that collects the event stream of runtime_oracle.py (README, "Event
// stream") and answers waits and tick budgets from a ChaosConfig.
#pragma once
#include "ph/gcode_rt/host.h"
#include "scenario.h"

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
    bool mutex_held = false;

    void emit(json ev) { events.push_back(std::move(ev)); }

    // --- RuntimeHost
    WaitState wait_done(const Wait&, double, std::string*) override {
        if (!active_) {
            active_ = true;
            wait_seq_++;
            left_ = chaos_.max_wait_ticks > 0
                        ? int(chaos_draw(chaos_.seed, 1, wait_seq_) % uint32_t(chaos_.max_wait_ticks + 1))
                        : 0;
        }
        if (left_ > 0) {
            left_--;
            return WaitState::Pending;
        }
        active_ = false;
        return WaitState::Done;
    }
    void cancel_wait(const Wait&) override { active_ = false; }
    void respond_raw(const std::string& text) override { emit(json{{"e", "say"}, {"text", text}}); }
    double now() override { return clock; }
    std::string state_message(bool shutdown, const std::string& reason) override {
        if (shutdown) return reason + constants_.value("shutdown_suffix", std::string());
        return constants_.at("not_ready_message").get<std::string>();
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
        if (enter) macro_depth++;
    }
    void vars_changed(const std::string& section,
                      const std::vector<std::pair<std::string, std::string>>& changed) override {
        json ch = json::object();
        for (const auto& kv : changed) ch[kv.first] = kv.second;
        emit(json{{"e", "vars"}, {"macro", section}, {"changed", ch}});
    }
    void timer(const std::string& op, const std::string& section, double at_or_never,
               const std::string& error) override {
        emit(json{{"e", "timer"},
                  {"op", op},
                  {"timer", section},
                  {"at", at_or_never >= kNever ? json(nullptr) : json(at_or_never)},
                  {"error", error.empty() ? json(nullptr) : json(error)}});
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
    int left_ = 0;
    uint32_t wait_seq_ = 0, budget_seq_ = 0, delay_seq_ = 0;
};

}  // namespace ph::gc::testkit
