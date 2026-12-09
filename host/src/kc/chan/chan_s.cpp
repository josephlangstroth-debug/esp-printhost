// SPDX-License-Identifier: GPL-3.0-only
// Channel S (contract 4.5, 5.1; wrt): the SLog writer and Printer::write_s_record, which lives here, never in printer.cpp (Changes 22). The T0.7 bodies are
// stubs that write nothing and never throw (Changes 24), so that the tracks that write explicit rows can run before wrt merges: enabled() is false, record
// does nothing, size() is 0, write_s_record returns at once.
#include <ph/kc/chan_s.h>
#include <ph/kc/printer.h>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace ph::kc::chan {

void SLog::record(int64_t, std::string_view, const StatusVal&, const StatusVal&, const StatusVal&, std::string_view) {}

void SLog::enable(bool) {}

bool SLog::enabled() const { return false; }

size_t SLog::size() const { return 0; }

std::vector<std::string> SLog::lines() const { return {}; }

void SLog::write_jsonl(std::FILE*) const {}

}  // namespace ph::kc::chan

namespace ph::kc {

// contract 4.3: returns at once while recorders().s is off (always, until wrt)
void Printer::write_s_record(int64_t, const std::string&) {}

}  // namespace ph::kc
