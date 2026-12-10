// SPDX-License-Identifier: GPL-3.0-only
// CPython-exact JSON (contract 4.18, K4; msh; private to host/src/kc/motion): json.loads and json.dumps over StatusVal, for EXCLUDE_OBJECT_DEFINE, the status
// exclude_object.objects and the K text of BED_MESH_MAP. T0.7 landed the declarations; py_json_loads is ported (B.1), py_json_dumps is the
// NotPortedError stub of T0.7 until B.2.
#pragma once
#include <string>
#include <string_view>
#include <ph/kc/status.h>

namespace ph::kc {

StatusVal py_json_loads(std::string_view text);   // json.loads: the tree is a StatusVal (None, Bool, Int, Float, Str, List, Dict in text order)
std::string py_json_dumps(const StatusVal& v);    // json.dumps(obj) with the defaults: separators ", " and ": ", ensure_ascii, Dict in insertion order, a real through `py_float_repr` ("Infinity", "-Infinity", "NaN" for the non-finite ones), an Int in decimal

}  // namespace ph::kc
