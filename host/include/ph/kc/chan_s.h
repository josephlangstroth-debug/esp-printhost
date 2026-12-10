// SPDX-License-Identifier: GPL-3.0-only
// Channel S, the status record of every counted line (contract 4.5, 5.1; wrt). T0.7 lands the declarations; the stubs of host/src/kc/chan/chan_s.cpp write
// nothing and never throw (Changes 24): enabled() is false, record does nothing, size() is 0.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>
#include <ph/kc/status.h>
namespace ph::kc::chan {
class SLog {   // channel S; rows kept in memory and written at the end like E and K
public:
    // one record, key order i, cmd, status, pt, cpos, cfg (hooks.py _write_s). `status` is a Dict of the objects in registry order; pt and cpos are null when there is no toolhead
    void record(int64_t i, std::string_view cmd, const StatusVal& status, const StatusVal& pt, const StatusVal& cpos, std::string_view cfg_hex);
    void enable(bool on);                            // run_scenario enables it only when channel `s` is listed (4.3); off by default, and `Printer::write_s_record` never reaches `record` while it is off
    bool enabled() const;
    size_t size() const;
    std::vector<std::string> lines() const;
    void write_jsonl(std::FILE* f) const;
private:
    std::vector<std::string> rows_;                  // the rendered lines, in record order (without the line end)
    bool on_ = false;
};
}  // namespace ph::kc::chan
