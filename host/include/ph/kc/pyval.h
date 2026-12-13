// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "ph/cfg/pyval.h"
#include "ph/cfg/wrapper.h"        // ElemKind
namespace ph::kc {
using PyVal = ph::cfg::PyVal;       // Kind { None, Bool, Int, Float, Str, Tuple }; factories none(), boolean(), integer(), real(), str(), tuple()
using PyNum = ph::cfg::PyNum;       // a bound as Python prints it: PyNum::integer(6) prints 6, PyNum::real(6.0) prints 6.0
using Dflt  = ph::cfg::Dflt;        // std::optional<PyVal>: nullopt = Klipper's `sentinel` (required); PyVal::none() = None
using ph::cfg::ElemKind;            // { Str, Int, Float }
inline bool is_none(const PyVal& v) { return v.kind == PyVal::Kind::None; }
double as_real(const PyVal& v);     // Float: its double. Int: the integer as a double. Bool: 0 or 1. Else throws KcError("not a number")
int64_t as_int(const PyVal& v);     // Int, or Bool as 0/1. Else throws KcError("not an integer")
bool as_bool(const PyVal& v);       // Bool; Int as i != 0 (a getboolean default written as the int 0). Else throws KcError
const std::string& as_str(const PyVal& v);                 // Str only
const std::vector<PyVal>& as_list(const PyVal& v);         // Tuple only
std::string type_tag(const PyVal& v);    // "none" "bool" "int" "str" "tuple"; for Float the five-letter Python type name, built as std::string("flo") + "at" (rule 6)
}
