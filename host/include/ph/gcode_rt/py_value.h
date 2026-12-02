// SPDX-License-Identifier: GPL-3.0-only
// Template values that contain themselves. A macro can put a list into itself (`l.append(l)` on a macro variable);
// CPython copes (repr prints `[...]`, copy.deepcopy keeps the cycle through its memo, the garbage collector frees it).
// The engine's repr and deepcopy do not, so the runtime keeps its own, which agree with the engine's for every value
// without a cycle (see py_value.cpp).
#pragma once
#include <string>

#include <kjinja/kjinja_rt.h>

namespace ph::gc {

// Nesting depth of containers the three helpers below walk; the engine's own limit (JINJA_RECURSIVE_LIMIT).
constexpr int kPyValueMaxDepth = 128;

// Python repr(): the engine's text; a container that contains itself is `[...]`, `{...}` or `(...)` at the point where it
// recurs. Never throws; containers nested deeper than kPyValueMaxDepth print as `...`.
std::string py_repr(const jinja::value& v);

// copy.deepcopy(): kj_deepcopy, with a memo so that a cycle is copied as a cycle. Throws std::runtime_error
// ("value is nested more than 128 levels deep") beyond kPyValueMaxDepth, like the engine.
jinja::value py_deepcopy(const jinja::value& v);

// Frees what reference counting cannot: if `v` reaches a cycle through lists, tuples and plain dicts, every such
// container reachable from it is emptied. Call it only on a value nobody else will read again.
void py_break_cycles(const jinja::value& v);

}  // namespace ph::gc
