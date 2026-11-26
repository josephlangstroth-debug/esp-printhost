// SPDX-License-Identifier: GPL-3.0-only
// JSON <-> engine values for tests and PC tools (never part of ph_gcode_rt). The shape is the oracle's
// (tools/ratos_oracle/README.md, "Lossy mappings"): integers stay ints, anything with a fraction or exponent stays
// a float (21.0 is not 21), key order is kept, and a Python tuple is the tagged object {"__tuple__": [...]}.
#pragma once
#include <kjinja/kjinja.h>
#include <kjinja/kjinja_rt.h>

#include <nlohmann/json.hpp>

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

// CALL IT AS ::value_to_json(v): the engine has a jinja::value_to_json too (value.h), and an unqualified call with a
// jinja::value argument is ambiguous through argument-dependent lookup.
// A tuple becomes the tagged object, exactly as contexts.py writes it. A dict key that is not a string becomes
// its Python repr (JSON object keys are strings). None and Undefined become null; a function becomes its text.
inline nlohmann::ordered_json value_to_json(const jinja::value& v) {
    using J = nlohmann::ordered_json;
    using jinja::value_kind;
    if (!v) return nullptr;
    switch (v->kind) {
        case value_kind::INTEGER: return static_cast<long long>(v->as_int());
        case value_kind::REAL: return v->as_float();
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
                std::string key = kv.first->kind == value_kind::STRING ? kv.first->as_string().str() : kj_repr(kv.first);
                o[key] = ::value_to_json(kv.second);
            }
            return o;
        }
        case value_kind::NONE:
        case value_kind::UNDEFINED: return nullptr;
        default: return v->as_string().str();
    }
}
