// SPDX-License-Identifier: GPL-3.0-only
// Channel S (contract 4.5, 5.1; wrt): the SLog writer and Printer::write_s_record, which lives here, never in printer.cpp (Changes 22). SLog renders each
// record into its line at once (key order i, cmd, status, pt, cpos, cfg) and keeps the lines in memory; write_s_record builds the record from the
// get_status providers of the registry and the cfg hash (W.5).
#include <ph/kc/chan_json.h>
#include <ph/kc/chan_s.h>
#include <ph/kc/chan_t.h>
#include <ph/kc/printer.h>
#include <ph/kc/registry.h>
#include <ph/kc/sha256.h>
#include <ph/kc/status.h>
#include <ph/kc/units/toolhead.h>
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

// contract 4.3, 5.1 (hooks.py _status and _write_s): nothing while recorders().s is off. One eventtime per record; every provider, and the toolhead's
// print_time and commanded_pos, run with the tape muted. The walk goes over a copy of the entries (list(printer.objects.items())); a None entry and an
// object without get_status are skipped; configfile and fastconfig go into the cfg hash only. A provider that throws propagates: no row is written and
// the Mute is released by its destructor.
void Printer::write_s_record(int64_t i, const std::string& cmd) {
    if (!rec_.s.enabled()) return;
    const double eventtime = reactor_.monotonic();
    chan::TapeLog::Mute mute(rec_.tape);
    StatusVal status = StatusVal::dict();
    StatusVal hashed_cf = StatusVal::none(), hashed_fc = StatusVal::none();
    const std::vector<ObjectEntry> objs = registry_.entries();
    for (const ObjectEntry& e : objs) {
        if (!e.obj || !e.obj->has_get_status()) continue;
        StatusVal st = e.obj->get_status(eventtime);
        if (e.name == "configfile") hashed_cf = std::move(st);
        else if (e.name == "fastconfig") hashed_fc = std::move(st);
        else status.set(e.name, std::move(st));
    }
    StatusVal pt = StatusVal::none(), cpos = StatusVal::none();
    if (registry_.contains("toolhead")) {
        if (std::shared_ptr<ToolHead> th = lookup_as<ToolHead>("toolhead")) {   // printer.objects.get('toolhead'): a None entry gives null, as an absent one does
            pt = StatusVal::real(th->get_print_time());
            cpos = StatusVal::list();
            for (double v : th->get_commanded_pos()) cpos.push(StatusVal::real(v));
        }
    }
    StatusVal pre = StatusVal::list();
    pre.push(std::move(hashed_cf));
    pre.push(std::move(hashed_fc));
    std::string text;
    chan::json_status(text, pre, true);
    rec_.s.record(i, cmd, status, pt, cpos, sha256_hex(text.data(), text.size()));
}

}  // namespace ph::kc
