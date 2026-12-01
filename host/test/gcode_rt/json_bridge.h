// SPDX-License-Identifier: GPL-3.0-only
// JSON <-> engine values for tests and PC tools (never part of ph_gcode_rt). The shape is the oracle's
// (tools/ratos_oracle/README.md, "Lossy mappings"): integers stay ints, anything with a fraction or exponent stays
// a float (21.0 is not 21), key order is kept, and a Python tuple is the tagged object {"__tuple__": [...]},
// and a non-finite float is {"__nonfinite__": "nan" | "inf" | "-inf"}.
#pragma once
#include <kjinja/kjinja.h>
#include <kjinja/kjinja_rt.h>

#include <nlohmann/json.hpp>

#include <cmath>
#include <limits>
#include <string>
#include <utility>
#include <vector>

inline jinja::value json_to_value(const nlohmann::ordered_json& j) {
    using J = nlohmann::ordered_json;
    switch (j.type()) {
        case J::value_t::null: return kj_none();
        case J::value_t::boolean: return kj_bool(j.get<bool>());
        case J::value_t::number_integer: return kj_int(j.get<long long>());
        case J::value_t::number_unsigned: return kj_int(static_cast<long long>(j.get<unsigned long long>()));
        case J::value_t::number_float: return kj_float(j.get<double>());
        case J::value_t::string: return kj_str(j.get_ref<const std::string&>());
        case J::value_t::array: {
            auto a = jinja::mk_val<jinja::value_array>();
            for (const auto& e : j) a->push_back(json_to_value(e));
            return a;
        }
        case J::value_t::object: {
            if (j.size() == 1 && j.begin().key() == "__nonfinite__" && j.begin().value().is_string()) {
                const std::string& w = j.begin().value().get_ref<const std::string&>();
                return kj_float(w == "nan" ? std::numeric_limits<double>::quiet_NaN()
                                : w == "-inf" ? -std::numeric_limits<double>::infinity()
                                              : std::numeric_limits<double>::infinity());
            }
            if (j.size() == 1 && j.begin().key() == "__tuple__" && j.begin().value().is_array()) {
                std::vector<jinja::value> items;
                for (const auto& e : j.begin().value()) items.push_back(json_to_value(e));
                return jinja::mk_val<jinja::value_tuple>(std::move(items));
            }
            auto o = jinja::mk_val<jinja::value_object>();
            for (auto it = j.begin(); it != j.end(); ++it) o->insert(it.key(), json_to_value(it.value()));
            return o;
        }
        default: return kj_none();
    }
}

// The key json.dumps writes for a dict key (Python's encoder: a str as it is, None "null", True "true", False
// "false", an int in decimal, a float by repr, with Infinity, -Infinity and NaN for the three non-finite ones). A key of
// another kind (a tuple, say) is a TypeError in Python; the runtime refuses such a call before it reaches a host, and
// here it falls back to its repr.
inline std::string json_dict_key(const jinja::value& k) {
    using jinja::value_kind;
    if (!k) return "null";
    switch (k->kind) {
        case value_kind::STRING: return k->as_string().str();
        case value_kind::NONE: return "null";
        case value_kind::BOOLEAN: return k->as_bool() ? "true" : "false";
        case value_kind::INTEGER: return std::to_string(static_cast<long long>(k->as_int()));
        case value_kind::REAL: {
            const double d = k->as_float();
            if (d != d) return "NaN";
            if (d > 1.7976931348623157e308) return "Infinity";
            if (d < -1.7976931348623157e308) return "-Infinity";
            return kj_repr(k);
        }
        default: return kj_repr(k);
    }
}

// CALL IT AS ::value_to_json(v): the engine has a jinja::value_to_json too (value.h), and an unqualified call with a
// jinja::value argument is ambiguous through argument-dependent lookup.
// A tuple becomes the tagged object, exactly as contexts.py writes it. A dict key that is not a string becomes
// the text json.dumps writes for it (json_dict_key). None and Undefined become null; a function becomes its text.
inline nlohmann::ordered_json value_to_json(const jinja::value& v) {
    using J = nlohmann::ordered_json;
    using jinja::value_kind;
    if (!v) return nullptr;
    switch (v->kind) {
        case value_kind::INTEGER: return static_cast<long long>(v->as_int());
        case value_kind::REAL: {
            const double d = v->as_float();
            if (std::isfinite(d)) return d;
            // JSON has no token for them: the tagged object that contexts.py writes (NONFINITE_TAG)
            return J{{"__nonfinite__", d != d ? "nan" : d > 0 ? "inf" : "-inf"}};
        }
        case value_kind::STRING: return v->as_string().str();
        case value_kind::BOOLEAN: return v->as_bool();
        case value_kind::ARRAY:
        case value_kind::TUPLE: {
            J a = J::array();
            for (const auto& e : v->as_array()) a.push_back(::value_to_json(e));
            if (v->kind == value_kind::TUPLE) {
                J t = J::object();
                t["__tuple__"] = std::move(a);
                return t;
            }
            return a;
        }
        case value_kind::OBJECT: {
            J o = J::object();
            for (const auto& kv : v->as_ordered_object()) {
                o[json_dict_key(kv.first)] = ::value_to_json(kv.second);
            }
            return o;
        }
        case value_kind::NONE:
        case value_kind::UNDEFINED: return nullptr;
        default: return v->as_string().str();
    }
}
