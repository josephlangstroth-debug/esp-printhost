// SPDX-License-Identifier: GPL-3.0-only
// QueryEndstops (contract 4.17, N.4): extras/query_endstops.py:7-22. See query_endstops_impl.h.
#include "query_endstops_impl.h"
#include "motion_shell.h"
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/units/webhooks.h>
#include <memory>
#include <string>
#include <utility>

namespace ph::kc {

namespace {

constexpr const char* kQueryEndstopsHelp = "Report on the status of each endstop";   // K/extras/query_endstops.py:33

}  // namespace

// K/extras/query_endstops.py:8-18
QueryEndstops::QueryEndstops(Printer& printer) : printer_(printer) {
    std::shared_ptr<WebHooks> webhooks = printer_.lookup_as<WebHooks>("webhooks");
    webhooks->register_endpoint("query_endstops/status", motion_empty_endpoint());
    GCodeDispatch& gcode = printer_.gcode();
    gcode.register_command("QUERY_ENDSTOPS", lbl::QueryEndstopsCmdQUERYENDSTOPS, motion_shell_handler(lbl::QueryEndstopsCmdQUERYENDSTOPS, 3), false,
                           std::string(kQueryEndstopsHelp));
    gcode.register_command("M119", lbl::QueryEndstopsCmdQUERYENDSTOPS, motion_shell_handler(lbl::QueryEndstopsCmdQUERYENDSTOPS, 3));
}

void QueryEndstops::register_endstop(std::shared_ptr<PinObject> mcu_endstop, const std::string& name) {
    endstops_.emplace_back(std::move(mcu_endstop), name);
}

// K/extras/query_endstops.py:44-45
ModulePtr query_endstops_load_config(Printer& printer, Config&) { return std::make_shared<QueryEndstops>(printer); }

}  // namespace ph::kc
