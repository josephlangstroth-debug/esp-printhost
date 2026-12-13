// SPDX-License-Identifier: GPL-3.0-only
// M-channel records (contract sections 3.6 and 4.2): the JSON-lines writer for a RecordingSink, the reader that kc_digest and kc_cmp's C++
// peers use, and the hexfloat text of CPython's hex() for doubles.
#pragma once
#include <ph/kc/dictionary.h>
#include <ph/kc/mcu_msg.h>
#include <cstdint>
#include <cstdio>
#include <istream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ph::kc {

// CPython's hex() text of a double: zero is "0x0.0p+0" or "-0x0.0p+0"; every other finite value has 13 hex digits after the point
// ("0x1.0000000000000p+1", "-0x1.999999999999ap-4"); a subnormal is "0x0.<13 digits>p-1022"; "inf", "-inf", "nan" (a NaN has no sign or payload).
std::string hexfloat(double v);

// The inverse: accepts the forms above (and any other hexadecimal literal with a binary exponent) with an optional leading '-', and nothing
// else (no spaces, no '+', no "infinity", no "-nan"). Returns false, leaving `out` unchanged, for anything it does not accept and for a literal
// whose value overflows to infinity.
bool parse_hexfloat(std::string_view s, double& out);

// One M-channel record as the reader sees it (contract 4.2).
struct MRec {
    int64_t i; int64_t case_id = 0; int64_t q; bool q_null; char phase; bool py; std::string name; std::string bytes_hex;
    std::vector<std::pair<std::string, std::string>> args_json;   // argument name and its JSON value text, verbatim (an integer's digits, or a string with its quotes)
    bool has_min = false, has_req = false; uint64_t min_clock = 0, req_clock = 0; uint64_t notify_id = 0;
};

// One JSON line per record of the sink, in arrival order (no class, no reordering across queues), keys in the order
//   i, [case,] q, phase, py, name, bytes, args, min_clock, req_clock, notify_id
// with no spaces and ensure_ascii. "i" is the index in the sink's list; "case" follows it when the record's case_id is >= 0; "q" is the record's
// cq; "py" is from_python; the clocks and notify_id are written as integers (uint64, exact); "args" holds [name, value] pairs decoded from the
// bytes with the dictionary (integers masked to 32 bits for unsigned types as Klipper's parse does, enumerations as their key, a buffer as
// lowercase hex), except that an integer argument of a from_python record that carries McuMsg::py_ints (a CommandWrapper::send) is written as
// given there: the 64-bit value that the reference records for a py:true message (contract 4.2). Throws std::runtime_error("unknown msgid <id>")
// for a payload whose msgid the dictionary does not know, and std::runtime_error for any other undecodable payload or a write error; lines
// written before the failing record stay written.
void write_m_jsonl(std::FILE* f, const RecordingSink& sink, const Dictionary& d);

// Reads JSON lines (blank lines skipped) and appends one MRec per line to `out`. Unknown keys (cls, fo, text, ...) are skipped; "q":null sets
// q_null; a null or missing clock sets has_min / has_req false (and a null notify_id is 0); a missing "case" is 0. Integers are parsed from their
// digits, never through a double. Required keys: i, q, phase ("C" or "R"), py, name, bytes, args. On a malformed line returns false with
// *err (which may be null) set to "line <n>: <why>"; the records read before it stay in `out`.
bool read_m_jsonl(std::istream& in, std::vector<MRec>& out, std::string* err);

}  // namespace ph::kc
