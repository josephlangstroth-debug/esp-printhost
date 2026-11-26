// SPDX-License-Identifier: GPL-3.0-only
#include "kjinja_rt.h"

#include <exception>
#include <stdexcept>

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
