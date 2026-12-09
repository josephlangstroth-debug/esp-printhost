// SPDX-License-Identifier: GPL-3.0-only
// Channel S (contract 4.5, 5.1; wrt): the SLog writer and Printer::write_s_record, which lives here, never in printer.cpp (Changes 22). SLog renders each
// record into its line at once (key order i, cmd, status, pt, cpos, cfg) and keeps the lines in memory; the caller tests enabled() (4.3). The
// write_s_record body is still the T0.7 stub that returns at once (Changes 24) until W.5.
#include <ph/kc/chan_json.h>
#include <ph/kc/chan_s.h>
#include <ph/kc/printer.h>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ph::kc::chan {

// hooks.py _write_s writes cmd.upper(); the commands are ASCII, so only the ASCII letters change (Changes 25)
void SLog::record(int64_t i, std::string_view cmd, const StatusVal& status, const StatusVal& pt, const StatusVal& cpos, std::string_view cfg_hex) {
    std::string up(cmd);
    for (char& c : up)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    std::string r = "{\"i\":" + std::to_string(i) + ",\"cmd\":";
    json_str(r, up);
    r += ",\"status\":";
    json_status(r, status);
    r += ",\"pt\":";
    json_status(r, pt);
    r += ",\"cpos\":";
    json_status(r, cpos);
    r += ",\"cfg\":\"";
    r.append(cfg_hex);
    r += "\"}";
    rows_.push_back(std::move(r));
}

void SLog::enable(bool on) { on_ = on; }

bool SLog::enabled() const { return on_; }

size_t SLog::size() const { return rows_.size(); }

std::vector<std::string> SLog::lines() const { return rows_; }

void SLog::write_jsonl(std::FILE* f) const {
    for (const std::string& row : rows_) {
        const std::string line = row + "\n";
        if (std::fwrite(line.data(), 1, line.size(), f) != line.size()) throw std::runtime_error("SLog::write_jsonl: write error");
    }
}

}  // namespace ph::kc::chan

namespace ph::kc {

// contract 4.3: returns at once while recorders().s is off (always, until wrt)
void Printer::write_s_record(int64_t, const std::string&) {}

}  // namespace ph::kc
