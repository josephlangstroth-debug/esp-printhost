// SPDX-License-Identifier: GPL-3.0-only
// The shells of the motion track (contract D2, Changes 16 (a) and 56): a method that runs after the cut is registered with a callable that throws
// NotPortedError(site, plan). site is "<Class.method>" of the Python method it stands for, plan is 3, 4 or 5. Private to host/src/kc/motion.
#pragma once
#include <string>
#include "ph/gcode_rt/step.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/reactor.h>
#include <ph/kc/units/webhooks.h>

namespace ph::kc {

// a G-code command body
inline ph::gc::Handler motion_shell_handler(const char* site, int plan) {
    return [site, plan](ph::gc::GCodeCommand&) -> ph::gc::Step { throw NotPortedError(site, plan); };
}

// an event handler
inline EventFn motion_shell_event(const char* site, int plan) {
    return [site, plan](const EventArgs&) { throw NotPortedError(site, plan); };
}

// a reactor timer callback
inline Reactor::TimerFn motion_shell_timer(const char* site, int plan) {
    return [site, plan](double) -> double { throw NotPortedError(site, plan); };
}

// a webhooks endpoint callback: empty, plan 4 widens every endpoint registration (WebHooks::EndpointFn, contract 4.17)
inline WebHooks::EndpointFn motion_empty_endpoint() {
    return [] {};
}

}  // namespace ph::kc
