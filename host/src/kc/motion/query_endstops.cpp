// SPDX-License-Identifier: GPL-3.0-only
// QueryEndstops (contract 4.17, N.4): extras/query_endstops.py:7-42. See query_endstops_impl.h.
#include "query_endstops_impl.h"
#include "motion_shell.h"
#include <ph/kc/endstop.h>
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/units/toolhead.h>
#include <ph/kc/units/webhooks.h>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

namespace {

constexpr const char* kQueryEndstopsHelp = "Report on the status of each endstop";   // K/extras/query_endstops.py:33

}  // namespace

// K/extras/query_endstops.py:8-18: both names run the one bound method, help only on QUERY_ENDSTOPS
QueryEndstops::QueryEndstops(Printer& printer) : printer_(printer) {
    std::shared_ptr<WebHooks> webhooks = printer_.lookup_as<WebHooks>("webhooks");
    webhooks->register_endpoint("query_endstops/status", motion_empty_endpoint());
    GCodeDispatch& gcode = printer_.gcode();
    auto handler = [this](ph::gc::GCodeCommand& gcmd) { return cmd_QUERY_ENDSTOPS(gcmd); };
    gcode.register_command("QUERY_ENDSTOPS", lbl::QueryEndstopsCmdQUERYENDSTOPS, handler, false, std::string(kQueryEndstopsHelp));
    gcode.register_command("M119", lbl::QueryEndstopsCmdQUERYENDSTOPS, handler);
}

void QueryEndstops::register_endstop(std::shared_ptr<PinObject> mcu_endstop, const std::string& name) {
    endstops_.emplace_back(std::move(mcu_endstop), name);
}

// K/extras/query_endstops.py:22-23: a dict comprehension over last_state (a repeated name keeps its first place and takes the later value, as StatusVal::set does)
StatusVal QueryEndstops::get_status(double) {
    StatusVal last_query = StatusVal::dict();
    for (const auto& [name, value] : last_state_) last_query.set(name, StatusVal::integer(value));
    StatusVal status = StatusVal::dict();
    status.set("last_query", std::move(last_query));
    return status;
}

// K/extras/query_endstops.py:34-42: one print time for every endstop, queried in registration order; last_state is replaced only after the last query (the list
// comprehension), then the row "<name>:<open|TRIGGERED>" joined by single spaces goes out through respond_raw (no "// " prefix)
ph::gc::Step QueryEndstops::cmd_QUERY_ENDSTOPS(ph::gc::GCodeCommand& gcmd) {
    const double print_time = printer_.lookup_as<ToolHead>("toolhead")->get_last_move_time();
    std::vector<std::pair<std::string, int64_t>> state;
    for (const auto& [pin, name] : endstops_) {
        EndstopObject* endstop = pin ? pin->as_endstop() : nullptr;
        if (endstop == nullptr) throw KcError("QueryEndstops: '" + name + "' is not an endstop");
        state.emplace_back(name, endstop->query_endstop(print_time));
    }
    last_state_ = std::move(state);
    std::string msg;
    for (size_t i = 0; i < last_state_.size(); i++) {
        if (i > 0) msg += ' ';
        msg += last_state_[i].first + ":" + (last_state_[i].second != 0 ? "TRIGGERED" : "open");   // ["open", "TRIGGERED"][not not t]
    }
    gcmd.respond_raw(msg);
    return ph::gc::Step::done();
}

// K/extras/query_endstops.py:44-45
ModulePtr query_endstops_load_config(Printer& printer, Config&) { return std::make_shared<QueryEndstops>(printer); }

}  // namespace ph::kc
