// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/reactor.h>          // Value
namespace ph::kc {
namespace chan { class EventLog; }
struct EventArgs {                   // the *params of send_event: numbers and strings in `values`, an object by address in `object` (non-owning)
    std::vector<Value> values;       // e.g. toolhead:sync_print_time -> {curtime, est_print_time, print_time} as doubles
    void* object = nullptr;          // stepper:sync_mcu_position(stepper) and the like (per-event table in each plan that sends one)
    void* object2 = nullptr;         // plan 3 (contract 4.10): homing:home_rails_begin and _end send two objects (homing_state, rails)
};
using EventFn = std::function<void(const EventArgs&)>;
class EventBus {
public:
    explicit EventBus(chan::EventLog& log);
    // E row `event_handler {event, owner}`, then append (setdefault(event, []).append, klippy.py:220)
    void register_handler(const std::string& event, const char* owner, EventFn fn);
    // klippy.py:221-223: E row `send_event {event, handlers}` (the owners at call time, registration order), then every handler in order.
    // The list is the LIVE list: iterate by index and re-read the size, so a handler appended during the pass is called in it; an exception
    // from a handler propagates and the rest do not run. For the three events of records_invoke an `invoke` row precedes each call.
    void send(const std::string& event, const EventArgs& args = {});
    // the loops of klippy.py:132-135 (connect) and :161-164 (ready): live list; before each handler `keep_going()` is asked and false ends the
    // loop (the Python's `if self.state_message is not message_startup: return`); an `invoke` row precedes each call (no send_event row).
    void run_loop(const std::string& event, const std::function<bool()>& keep_going);
    size_t count(const std::string& event) const;
    std::vector<std::string> owners(const std::string& event) const;
    static bool records_invoke(const std::string& event);   // true for klippy:mcu_identify, klippy:connect, klippy:ready only (D26)
private:
    chan::EventLog& log_;
    std::map<std::string, std::vector<std::pair<const char*, EventFn>>> handlers_;   // node-based: a vector keeps its address while other events are added
    void call_handlers(const std::string& event, const EventArgs& args, const std::function<bool()>* keep_going);
};
}
