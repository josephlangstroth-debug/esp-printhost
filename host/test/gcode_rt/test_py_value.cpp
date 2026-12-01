// SPDX-License-Identifier: GPL-3.0-only
// py_repr, py_deepcopy and py_break_cycles on values that contain themselves. Expected texts are CPython's
// (repr of the same structures, built with the same appends; checked with python3 3.12).
#include "ph/gcode_rt/py_value.h"
#include "tests.h"
#include <kjinja/kjinja.h>

#include <stdexcept>

namespace gcrt {

using namespace ph::gc;

namespace {
jinja::value kj_tuple(const std::vector<jinja::value>& items) { return jinja::mk_val<jinja::value_tuple>(items); }
jinja::value arr(const std::vector<jinja::value>& items) { return jinja::mk_val<jinja::value_array>(items); }
jinja::value dict_set(const jinja::value& d, const char* k, const jinja::value& v) {
    d->insert(jinja::mk_val<jinja::value_string>(std::string(k)), v);
    return d;
}
void append(const jinja::value& list, const jinja::value& item) {
    static_cast<jinja::value_array_t&>(*list).val_arr.push_back(item);
}
}  // namespace

void test_py_value_repr_of_cycles_is_pythons() {
    jinja::value l = arr({kj_int(3), kj_int(1), kj_int(2)});
    append(l, l);
    CHECK(py_repr(l) == "[3, 1, 2, [...]]");
    jinja::value d = kj_obj({{"a", kj_int(1)}});
    dict_set(d, "s", d);
    CHECK(py_repr(d) == "{'a': 1, 's': {...}}");
    jinja::value x = arr({});
    jinja::value t = kj_tuple({kj_int(1), x});
    append(x, t);
    CHECK(py_repr(x) == "[(1, [...])]");
    CHECK(py_repr(t) == "(1, [(...)])");
    jinja::value a = arr({});
    jinja::value b = arr({a});
    append(a, b);
    CHECK(py_repr(a) == "[[[...]]]");
    jinja::value y = arr({});
    append(y, y);
    append(y, y);
    CHECK(py_repr(y) == "[[...], [...]]");
    for (const jinja::value* c : {&l, &d, &x, &a, &y}) py_break_cycles(*c);
    py_break_cycles(t);
}

void test_py_value_repr_without_cycle_is_the_engines() {
    jinja::value sh = arr({kj_int(1)});
    jinja::value v = arr({sh, sh, kj_tuple({kj_int(1)}), kj_obj({{"k", arr({kj_str("it's"), kj_float(1.0), kj_none()})}})});
    CHECK(py_repr(v) == kj_repr(v));
    CHECK(py_repr(v) == "[[1], [1], (1,), {'k': [\"it's\", 1.0, None]}]");
    CHECK(py_repr(kj_str("a")) == "'a'");
    // deeper than the engine allows: no throw, the depth limit shows as `...`
    jinja::value deep = arr({});
    jinja::value cur = deep;
    for (int i = 0; i < 200; i++) {
        jinja::value n = arr({});
        append(cur, n);
        cur = n;
    }
    std::string s = py_repr(deep);
    CHECK(s.find("...") != std::string::npos);
}

void test_py_value_deepcopy_keeps_the_cycle() {
    jinja::value l = arr({kj_int(3), kj_int(1), kj_int(2)});
    append(l, l);
    jinja::value c = py_deepcopy(l);
    CHECK(c.get() != l.get());
    CHECK(c->as_array().size() == 4);
    CHECK(c->as_array()[3].get() == c.get());  // the copy contains the copy, not the original
    CHECK(py_repr(c) == "[3, 1, 2, [...]]");
    jinja::value d = kj_obj({{"a", kj_int(1)}});
    dict_set(d, "s", d);
    jinja::value dc = py_deepcopy(d);
    CHECK(dc.get() != d.get() && dc->find(jinja::mk_val<jinja::value_string>(std::string("s"))).get() == dc.get());
    // a copy is independent
    append(l, kj_int(9));
    CHECK(c->as_array().size() == 4);
    for (const jinja::value* v : {&l, &c, &d, &dc}) py_break_cycles(*v);
}

void test_py_value_deepcopy_too_deep_throws() {
    jinja::value deep = arr({});
    jinja::value cur = deep;
    for (int i = 0; i < 200; i++) {
        jinja::value n = arr({});
        append(cur, n);
        cur = n;
    }
    bool threw = false;
    try {
        py_deepcopy(deep);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
}

void test_py_value_break_cycles_leaves_a_tree_alone() {
    jinja::value l = arr({kj_int(1), arr({kj_int(2)})});
    py_break_cycles(l);
    CHECK(py_repr(l) == "[1, [2]]");
    jinja::value c = arr({kj_int(1)});
    append(c, c);
    py_break_cycles(c);
    CHECK(c->as_array().empty());
}

}  // namespace gcrt
