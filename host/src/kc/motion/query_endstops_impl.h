// SPDX-License-Identifier: GPL-3.0-only
// QueryEndstops (contract 4.17, N.4): extras/query_endstops.py:7-42. The constructor and register_endstop run in the config phase and are real, and so are
// get_status (contract 4.2) and the command body behind QUERY_ENDSTOPS and M119 (query_endstops.py:34-42); the endpoint callback runs after the cut
// and is empty (plan 4 widens it). Private to host/src/kc/motion; tests reach it through this header.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/chips.h>
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/step.h"

namespace ph::kc {

class QueryEndstops : public Module {
public:
    static constexpr const char* kLabel = "QueryEndstops";
    // the webhooks endpoint query_endstops/status, then QUERY_ENDSTOPS and M119 (query_endstops.py:9-18)
    explicit QueryEndstops(Printer& printer);
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    StatusVal get_status(double eventtime) override;                                            // query_endstops.py:22-23: {'last_query': {name: value}}
    void register_endstop(std::shared_ptr<PinObject> mcu_endstop, const std::string& name);   // query_endstops.py:21-22
    // query_endstops.py:34-42: queries every endstop at the toolhead's last move time, keeps the values in last_query and answers "<name>:open|TRIGGERED ..."
    ph::gc::Step cmd_QUERY_ENDSTOPS(ph::gc::GCodeCommand& gcmd);
    const std::vector<std::pair<std::shared_ptr<PinObject>, std::string>>& endstops() const { return endstops_; }

private:
    Printer& printer_;
    std::vector<std::pair<std::shared_ptr<PinObject>, std::string>> endstops_;
    std::vector<std::pair<std::string, int64_t>> last_state_;   // self.last_state (query_endstops.py:11): (name, query_endstop value), empty until the first query
};

// the table row's load_config (K/extras/query_endstops.py:44-45)
ModulePtr query_endstops_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
