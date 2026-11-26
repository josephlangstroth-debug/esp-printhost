// SPDX-License-Identifier: GPL-3.0-only
#include "kjinja_rt.h"

#include <exception>
#include <stdexcept>
#include <typeinfo>
#include <utility>
#include <vector>

#include "lexer.h"
#include "parser.h"
#include "runtime.h"

KjTemplate KjTemplate::compile(const std::string& name, const std::string& source) {
    KjTemplate t;
    t.name_ = name;
    t.source_ = source;
    try {
        jinja::lexer lx;
        jinja::lexer_result toks = lx.tokenize(source);
        t.prog_ = std::make_shared<const jinja::program>(jinja::parse_from_tokens(toks));
    } catch (const std::exception& e) {
        std::string m = e.what();
        throw std::runtime_error(m.empty() ? "kjinja: unknown compile error" : m);
    } catch (...) {
        throw std::runtime_error("kjinja: unknown non-standard exception");
    }
    return t;
}

KjResult kj_render(const KjTemplate& t, const jinja::value& globals, KjLimits* limits) {
    KjResult r{false, "", ""};
    try {
        jinja::context ctx(t.source_);
        ctx.limits = limits;
        if (globals) {
            for (const auto& kv : globals->as_ordered_object()) ctx.set_val(kv.first, kv.second);
        }
        jinja::runtime rt(ctx);
        jinja::value_array results = rt.execute(*t.prog_);
        r.out = jinja::runtime::gather_string_parts(results)->as_string().str();
        r.ok = true;
    } catch (const std::exception& e) {
        r.out.clear();
        r.error = e.what();
        if (r.error.empty()) r.error = "kjinja: unknown error";
    } catch (...) {
        r.out.clear();
        r.error = "kjinja: unknown non-standard exception";
    }
    return r;
}

jinja::value kj_deepcopy(const jinja::value& v) {
    if (!v) return v;
    switch (v->kind) {
        case jinja::value_kind::ARRAY:
        case jinja::value_kind::TUPLE: {
            std::vector<jinja::value> items;
            items.reserve(v->as_array().size());
            for (const auto& e : v->as_array()) items.push_back(kj_deepcopy(e));
            if (v->kind == jinja::value_kind::TUPLE) return jinja::mk_val<jinja::value_tuple>(std::move(items));
            return jinja::mk_val<jinja::value_array>(std::move(items));
        }
        case jinja::value_kind::OBJECT: {
            const jinja::value_t& ref = *v;
            if (typeid(ref) != typeid(jinja::value_object_t)) return v;
            auto o = jinja::mk_val<jinja::value_object>();
            o->has_builtins = static_cast<const jinja::value_object_t&>(ref).has_builtins;
            for (const auto& kv : v->as_ordered_object()) o->insert(kj_deepcopy(kv.first), kj_deepcopy(kv.second));
            return o;
        }
        default:
            return v;
    }
}

std::string kj_repr(const jinja::value& v) { return jinja::value_to_string_repr(v); }
