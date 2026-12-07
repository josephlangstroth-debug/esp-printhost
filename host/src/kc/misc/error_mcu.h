// SPDX-License-Identifier: GPL-3.0-only
// The error_mcu and statistics units (contract 6.4 rows error_mcu and statistics; K/extras/error_mcu.py:61-68, K/extras/statistics.py:9-74; F2c 3.13, 3.14).
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>
#include <ph/kc/module.h>

namespace ph::kc {

// error_mcu.load_config: PrinterMCUError registers its two MCU-error handlers (both bodies are shells, plan 4)
class PrinterMcuError : public Module {
public:
    static constexpr const char* kLabel = "PrinterMCUError";
    explicit PrinterMcuError(Printer& printer);
    const char* class_label() const override { return kLabel; }
private:
    // No consumer in the cut (contract Changes 17(c)): the callbacks are kept as Klipper keeps them, nothing observable
    void add_clarify(const std::string& msg, std::function<void()> callback);
    std::map<std::string, std::vector<std::function<void()>>> clarify_callbacks_;
};

ModulePtr make_error_mcu(Printer& printer, Config& config);
// statistics.load_config (statistics.cpp): adds system_stats, then returns PrinterStats
ModulePtr make_statistics(Printer& printer, Config& config);

}  // namespace ph::kc
