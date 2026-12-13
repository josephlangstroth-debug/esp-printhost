// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <string>
#include <string_view>
#include <ph/kc/pyval.h>
#include <ph/kc/status.h>
namespace ph::kc::chan {
void json_str(std::string& out, std::string_view utf8);      // appends json.dumps(s, ensure_ascii=True): quotes; only \" \\ \n \r \t \b \f get short escapes; every other code point outside 0x20-0x7e, DEL (0x7f)
                                                             // included, is \u00xx or \uxxxx (lower-case hex, UTF-16 units, surrogate pairs above U+FFFF); space through '~' stay literal; valid UTF-8 in
void json_real(std::string& out, double v);                  // appends {"f":"<hexfloat(v)>"}: the hex text of chan_m.h hexfloat(v), as CPython writes a double in hex (0x1.8000000000000p+1, 0x0.0p+0, -0x0.0p+0, inf, -inf, nan)
void json_pyval(std::string& out, const PyVal& v);           // value encoding V of hooks._v: None -> null, Bool -> true/false, Int -> digits, Float -> json_real, Str -> json_str, Tuple -> array of json_pyval
// value encoding V of hooks._v for a status tree: None -> null, Bool, Int -> digits, Float -> {"f":"<hex>"} (json_real), Str -> json_str, List -> array, Dict -> object in INSERTION order
// (a key is json_str'd); with sort_keys true every Dict is written with its keys in code point order (the cfg preimage: json.dumps(sort_keys=True), separators (',', ':'), ensure_ascii)
void json_status(std::string& out, const StatusVal& v, bool sort_keys = false);
}  // namespace ph::kc::chan
