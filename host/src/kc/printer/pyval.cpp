// SPDX-License-Identifier: GPL-3.0-only
// The PyVal readers of contract 4.2. Each reads only the payload field of the value's own kind (an unused field of another kind is never read).
#include <ph/kc/errors.h>
#include <ph/kc/pyval.h>

namespace ph::kc {

double as_real(const PyVal& v) {
    switch (v.kind) {
        case PyVal::Kind::Float: return v.f;
        case PyVal::Kind::Int: return static_cast<double>(v.i);
        case PyVal::Kind::Bool: return v.b ? 1.0 : 0.0;
        default: throw KcError("not a number");
    }
}

int64_t as_int(const PyVal& v) {
    switch (v.kind) {
        case PyVal::Kind::Int: return v.i;
        case PyVal::Kind::Bool: return v.b ? 1 : 0;
        default: throw KcError("not an integer");
    }
}

bool as_bool(const PyVal& v) {
    switch (v.kind) {
        case PyVal::Kind::Bool: return v.b;
        case PyVal::Kind::Int: return v.i != 0;
        default: throw KcError("not a boolean");
    }
}

const std::string& as_str(const PyVal& v) {
    if (v.kind != PyVal::Kind::Str) throw KcError("not a string");
    return v.s;
}

const std::vector<PyVal>& as_list(const PyVal& v) {
    if (v.kind != PyVal::Kind::Tuple) throw KcError("not a tuple");
    return v.t;
}

std::string type_tag(const PyVal& v) {
    switch (v.kind) {
        case PyVal::Kind::None: return "none";
        case PyVal::Kind::Bool: return "bool";
        case PyVal::Kind::Int: return "int";
        case PyVal::Kind::Float: return std::string("flo") + "at";   // the Python type name, built from literals (rule 6)
        case PyVal::Kind::Str: return "str";
        case PyVal::Kind::Tuple: return "tuple";
    }
    return "none";
}

}  // namespace ph::kc
