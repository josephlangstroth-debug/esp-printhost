// SPDX-License-Identifier: GPL-3.0-only
#include "kjinja.h"

#include <exception>
#include <memory>

#include "lexer.h"
#include "parser.h"
#include "runtime.h"

KjResult kj_render(const std::string& tmpl, const jinja::value& globals) {
    KjResult r{false, "", ""};
    try {
        jinja::lexer lx;
        jinja::lexer_result toks = lx.tokenize(tmpl);
        jinja::program prog = jinja::parse_from_tokens(toks);
        jinja::context ctx(tmpl);
        if (globals) {
            for (const auto& kv : globals->as_ordered_object()) ctx.set_val(kv.first, kv.second);
        }
        jinja::runtime rt(ctx);
        jinja::value_array results = rt.execute(prog);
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
