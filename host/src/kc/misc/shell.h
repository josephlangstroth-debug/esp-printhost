// SPDX-License-Identifier: GPL-3.0-only
// The four shell helpers of the misc track (contract D2, Changes 57): each returns a callable of the registration it fills that throws
// NotPortedError(site, plan) when it is called; site is "<Class.method>" of the Python method it stands for, plan is 3, 4 or 5.
#pragma once
#include <string>
#include <utility>
#include <ph/gcode_rt/command.h>
#include <ph/gcode_rt/step.h>
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/reactor.h>
#include <ph/kc/units/webhooks.h>

namespace ph::kc {

// a G-code command body (register_command)
inline ph::gc::Handler shell_handler(const char* site, int plan) {
    return [s = std::string(site), plan](ph::gc::GCodeCommand&) -> ph::gc::Step { throw NotPortedError(s, plan); };
}

// a timer callback (register_timer)
inline Reactor::TimerFn shell_timer(const char* site, int plan) {
    return [s = std::string(site), plan](double) -> double { throw NotPortedError(s, plan); };
}

// an event handler (register_event_handler, contract 4.5)
inline EventFn shell_event(const char* site, int plan) {
    return [s = std::string(site), plan](const EventArgs&) { throw NotPortedError(s, plan); };
}

// a webhooks endpoint callback (register_endpoint, contract 4.17)
inline WebHooks::EndpointFn shell_endpoint(const char* site, int plan) {
    return [s = std::string(site), plan]() { throw NotPortedError(s, plan); };
}

}  // namespace ph::kc
