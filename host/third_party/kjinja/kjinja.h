// SPDX-License-Identifier: GPL-3.0-only
// kjinja: llama.cpp's Jinja engine (common/jinja, MIT, see VENDORED.md) retargeted to Klipper's
// delimiters, i.e. jinja2.Environment('{%', '%}', '{', '}'):
//     {% statement %}    {# comment #}    { expression }
// An expression ends at the MATCHING "}": braces inside string literals and nested dict literals
// do not end it. Text outside tags is copied through unchanged, including a lone "}".
// trim_blocks and lstrip_blocks are off (as in Klipper); one trailing newline of the template is
// dropped (as in Jinja2's default). An undefined variable renders as an empty string and
// |default(x) supplies a value, as in Klipper (no StrictUndefined).
//
// Building the globals (all of this is the engine's own API, jinja::mk_val<T>):
//
//     using namespace jinja;
//     auto g = mk_val<value_object>();                          // the globals: an object value
//     g->insert("x", mk_val<value_int>(1));                     // int          (int64_t)
//     g->insert("f", mk_val<value_float>(1.5));                 // float        (double)
//     g->insert("s", mk_val<value_string>("hi"));               // string       (std::string)
//     g->insert("b", mk_val<value_bool>(true));                 // bool
//     g->insert("n", mk_val<value_none>());                     // none
//     auto arr = mk_val<value_array>();                         // array (a list)
//     arr->push_back(mk_val<value_int>(7));
//     g->insert("a", arr);
//     auto obj = mk_val<value_object>();                        // object (a dict, insertion order kept)
//     obj->insert("k", mk_val<value_string>("v"));              //   string keys: insert(std::string, value)
//     g->insert("d", obj);                                      //   any hashable value key: insert(value, value)
//
// There are shorter helpers below (kj_int(1), kj_str("hi"), kj_arr({...}), kj_obj({{"k", v}})).
// Values are shared_ptr: an array or object handed to a render is shared, not copied, so a
// native function that mutates one changes the caller's copy too.
//
// A native function callable from a template (action_respond_info('hello', n=1)):
//
//     std::vector<std::string> log;
//     g->insert("action_respond_info", kj_func("action_respond_info", [&](const jinja::func_args& a) {
//         log.push_back(a.get_pos(0)->as_string().str());       // positional args; a.count() is the number
//         return jinja::mk_val<jinja::value_none>();             // what the template sees (printed as None, as in Jinja2)
//     }));
//     // a keyword argument arrives as a value_kwarg among the args: a.get_kwarg("n", default_value)
//
// To abort the render with a message (action_raise_error), throw std::runtime_error from the
// native function: kj_render returns ok=false and the error text contains your message (inside the
// engine's "While executing Call at line L, column C ..." wrapper); nothing rendered before the
// call is returned. The engine wraps every exception it catches into one type, so the original
// exception type does not survive, only its what() text. To tell your own abort from an engine
// error, keep a flag in the closure.
#pragma once
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

// The vendored headers define a few `static` helpers that a given file may not use; first-party
// code is built with -Werror, so keep that warning (and only that) out of the engine's headers.
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "runtime.h"
#include "value.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

struct KjResult {
    bool ok;
    std::string out;     // the rendered text; empty when !ok
    std::string error;   // empty when ok; the syntax or runtime error message otherwise
};

// Render `tmpl` with the members of the object value `globals` (may be null) as template
// globals. Never throws and never crashes on bad input: a lexer, parser or runtime error comes
// back as ok=false with a non-empty error.
KjResult kj_render(const std::string& tmpl, const jinja::value& globals);

// ---- helpers to build values --------------------------------------------------------------
inline jinja::value kj_none()                       { return jinja::mk_val<jinja::value_none>(); }
inline jinja::value kj_bool(bool v)                 { return jinja::mk_val<jinja::value_bool>(v); }
inline jinja::value kj_int(long long v)             { return jinja::mk_val<jinja::value_int>(static_cast<int64_t>(v)); }
inline jinja::value kj_float(double v)              { return jinja::mk_val<jinja::value_float>(v); }
inline jinja::value kj_str(const std::string& v)    { return jinja::mk_val<jinja::value_string>(v); }
inline jinja::value_array kj_arr(const std::vector<jinja::value>& items) {
    auto a = jinja::mk_val<jinja::value_array>();
    for (const auto& i : items) a->push_back(i);
    return a;
}
inline jinja::value_object kj_obj(std::initializer_list<std::pair<std::string, jinja::value>> members = {}) {
    auto o = jinja::mk_val<jinja::value_object>();
    for (const auto& m : members) o->insert(m.first, m.second);
    return o;
}
// Klipper's `printer` is a GetStatusWrapper, not a dict: item access (printer["toolhead"], with the key stripped), `in` and iteration work,
// and everything else a dict has (.get, .keys, |length, |tojson, mutation) fails as it does in Klipper. Wrap the object holding the status
// objects with this before handing it over as the `printer` global.
inline jinja::value kj_status_wrapper(const jinja::value_object& status) {
    status->is_status = true;
    return status;
}
inline jinja::value kj_func(const std::string& name, const jinja::func_handler& fn) {
    return jinja::mk_val<jinja::value_func>(name, fn);
}
