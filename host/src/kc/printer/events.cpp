// SPDX-License-Identifier: GPL-3.0-only
// EventBus (contract 4.5): Klipper's event_handlers dict (klippy.py:220-223) with the E rows of D26. Every pass walks the LIVE list by index and
// re-reads its size, so a handler registered during the pass is called in it, as with a Python list. The handler and its owner are copied out of the
// vector before the call: a handler that registers on the same event may reallocate the vector and move the std::function that is running.
#include <ph/kc/chan_e.h>
#include <ph/kc/events.h>
#include <string_view>

namespace ph::kc {

EventBus::EventBus(chan::EventLog& log) : log_(log) {}

void EventBus::register_handler(const std::string& event, const char* owner, EventFn fn) {
    log_.event_handler(event, owner);
    handlers_[event].emplace_back(owner, std::move(fn));
}

void EventBus::call_handlers(const std::string& event, const EventArgs& args, const std::function<bool()>* keep_going) {
    auto it = handlers_.find(event);
    if (it == handlers_.end()) return;
    auto& list = it->second;                       // std::map nodes keep their address; the vector inside may reallocate
    const bool rec = records_invoke(event);
    for (size_t i = 0; i < list.size(); i++) {
        if (keep_going && !(*keep_going)()) return;
        const char* owner = list[i].first;
        EventFn fn = list[i].second;
        if (rec) log_.invoke(event, owner);
        fn(args);
    }
}

void EventBus::send(const std::string& event, const EventArgs& args) {
    log_.send_event(event, owners(event));
    call_handlers(event, args, nullptr);
}

void EventBus::run_loop(const std::string& event, const std::function<bool()>& keep_going) {
    call_handlers(event, EventArgs{}, &keep_going);
}

size_t EventBus::count(const std::string& event) const {
    auto it = handlers_.find(event);
    return it == handlers_.end() ? 0 : it->second.size();
}

std::vector<std::string> EventBus::owners(const std::string& event) const {
    std::vector<std::string> out;
    auto it = handlers_.find(event);
    if (it == handlers_.end()) return out;
    for (const auto& h : it->second) out.emplace_back(h.first);
    return out;
}

bool EventBus::records_invoke(const std::string& event) {   // D26
    const std::string_view e(event);
    return e == "klippy:mcu_identify" || e == "klippy:connect" || e == "klippy:ready";
}

}  // namespace ph::kc
