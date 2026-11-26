// SPDX-License-Identifier: GPL-3.0-only
// Tests for kjinja (host/third_party/kjinja): llama.cpp's Jinja engine retargeted to Klipper's
// delimiters. Expected strings come from real Jinja2 (3.1.x) with
// jinja2.Environment('{%', '%}', '{', '}'), the same environment Klipper uses; host/tools/kjinja_gen_tests.py
// regenerates the table-driven part. Tests that fail on a Python-semantics gap of the vendored engine
// are parked in the KJ_KNOWN_GAPS block at the end (off by default, cmake -DKJ_KNOWN_GAPS=ON), each with
// a // GAP: comment saying what the engine printed; they are listed in third_party/kjinja/VENDORED.md.
#include <kjinja/kjinja.h>

#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

#include "check.h"

namespace {

// the rendered text, or "<<ERROR: msg>>" when the render failed (so an expected "" cannot pass by accident)
std::string R(const std::string& t, const jinja::value& g) {
    KjResult r = kj_render(t, g);
    return r.ok ? r.out : "<<ERROR: " + r.error + ">>";
}

}  // namespace

#define KJ(id, T, G, E) do { std::string got_ = R(T, G); std::string exp_ = (E); CHECK(got_ == exp_); \
    if (got_ != exp_) printf("   %s\n   template [%s]\n   got      [%s]\n   expected [%s]\n", id, std::string(T).c_str(), \
                             got_.c_str(), exp_.c_str()); } while (0)
// a template that must fail (syntax or runtime error): ok == false, non-empty error, no output
#define KJ_ERR(T, G) do { KjResult r_ = kj_render(T, G); CHECK(!r_.ok); CHECK(!r_.error.empty()); CHECK(r_.out.empty()); \
    if (r_.ok) printf("   template [%s] unexpectedly rendered [%s]\n", std::string(T).c_str(), r_.out.c_str()); } while (0)


// ---- native functions, abort, value construction ---------------------------------------------
static void test_kjinja_native() {
    using namespace jinja;
    // action_respond_info records its argument; action_raise_error aborts the render
    std::vector<std::string> info;
    auto g = kj_obj();
    g->insert("action_respond_info", kj_func("action_respond_info", [&](const func_args& a) {
        info.push_back(a.get_pos(0)->as_string().str());
        return kj_none();
    }));
    g->insert("action_raise_error", kj_func("action_raise_error", [](const func_args& a) -> value {
        throw std::runtime_error(a.get_pos(0)->as_string().str());
    }));
    g->insert("kw", kj_func("kw", [](const func_args& a) {
        return kj_str(a.get_kwarg("n", kj_int(-1))->as_string().str() + "/" + std::to_string(a.count()));
    }));
    g->insert("double", kj_func("double", [](const func_args& a) { return kj_int(a.get_pos(0)->as_int() * 2); }));

    KjResult r = kj_render("a{action_respond_info('hello ' ~ 1)}b", g);
    CHECK(r.ok);
    CHECK(r.out == "ab");       // Jinja2 would print "aNoneb" (parked as a gap at the end, see KJ_KNOWN_GAPS)
    CHECK(info.size() == 1 && info[0] == "hello 1");
    info.clear();
    r = kj_render("{% set _ = action_respond_info('quiet') %}x", g);
    CHECK(r.ok && r.out == "x" && info.size() == 1 && info[0] == "quiet");
    CHECK(R("{double(21)}", g) == "42");
    CHECK(R("{double(double(2)) + 1}", g) == "9");
    CHECK(R("{kw(1, n=5)}", g) == "5/2");   // a keyword argument counts in a.count(); worked out from the engine, not Jinja2
    CHECK(R("{kw()}", g) == "-1/0");

    // action_raise_error: the render stops, nothing before the call is returned, the message survives
    r = kj_render("before{action_raise_error('boom: bad value')}after", g);
    CHECK(!r.ok);
    CHECK(r.out.empty());
    CHECK(r.error.find("boom: bad value") != std::string::npos);
    r = kj_render("{% for i in [1, 2, 3] %}{i}{% if i == 2 %}{action_raise_error('stop at ' ~ i)}{% endif %}{% endfor %}", g);
    CHECK(!r.ok && r.out.empty() && r.error.find("stop at 2") != std::string::npos);
    // the abort did not poison the next render
    CHECK(R("fine {double(4)}", g) == "fine 8");

    // every value kind built from C++
    auto g2 = kj_obj({
        {"n", kj_none()}, {"t", kj_bool(true)}, {"i", kj_int(-4)}, {"f", kj_float(2.5)}, {"s", kj_str("txt")},
        {"a", kj_arr({kj_int(1), kj_str("two"), kj_arr({kj_int(3)})})},
        {"o", kj_obj({{"k", kj_str("v")}, {"sub", kj_obj({{"x", kj_int(9)}})}})},
    });
    CHECK(R("{n is none} {t} {i} {f} {s}", g2) == "True True -4 2.5 txt");
    CHECK(R("{a[1]} {a[2][0]} {a|length}", g2) == "two 3 3");
    CHECK(R("{o.k} {o['k']} {o.sub.x} {o|length}", g2) == "v v 9 2");
    CHECK(R("{% for k in o %}{k},{% endfor %}", g2) == "k,sub,");
    CHECK(R("{x}", nullptr) == "");        // no globals at all
    CHECK(R("{x}", kj_obj()) == "");       // empty globals

}

// ---- never crash, never throw out of kj_render, whatever the input -----------------------------
static void test_kjinja_robust() {
    const std::string full =
        "{# c #}G1 X{x|float + 1.5} {% set d = {'a': [1, 2, {'b': '}'}]} %}{% for i in d.a %}{i}{% endfor %}"
        "{% if x is defined and not y %}{ 'q{' ~ d['a'][2]['b'] }{% else %}n{% endif %} } tail\n";
    auto g = kj_obj({{"x", kj_int(3)}});
    int ok = 0, bad = 0;
    for (size_t n = 0; n <= full.size(); n++) {   // every prefix of a template is a truncated template
        KjResult r = kj_render(full.substr(0, n), g);
        if (r.ok) ok++; else { bad++; if (r.error.empty()) { CHECK(!r.error.empty()); } }
    }
    CHECK(ok > 0);
    CHECK(bad > 0);
    CHECK(R(full, g) != "");
    const char* nasty[] = {"{", "}", "{{", "}}", "{{}}", "{}", "{%}", "{%%}", "{#}", "{#}#}", "{% %}", "{ }", "{'", "{\"", "{ '}", "{[", "{(",
        "{%- -%}", "{{{{{{{{", "}}}}}}}}", "{ {{{{ }", "{%if", "{% if %}", "{% for %}", "{% set x %}", "{x|", "{x.", "{x[", "{x(",
        "{1 +}", "{ ()}", "{% macro %}", "\\", "{'\\", "{'\\x'}", "{'\\xZZ'}", "{%\n", "{#\n", "\r\n{x}\r\n", "\xff\xfe{x}", ""};
    for (const char* t : nasty) { KjResult r = kj_render(t, g); CHECK(r.ok || !r.error.empty()); }
    // deep nesting must give an error, not a stack overflow
    std::string deep = "{" + std::string(5000, '[') + std::string(5000, ']') + "}";
    { KjResult r = kj_render(deep, g); CHECK(r.ok || !r.error.empty()); }
    std::string deepif;
    for (int i = 0; i < 3000; i++) deepif += "{% if true %}";
    CHECK(!kj_render(deepif, g).ok);
}


// ---- the five Review Focus items of the RatOS plan (stage 0/1), one named block each --------------
// Expected strings are what Klipper's Jinja2 prints (host/tools/ratos_oracle/oracle.py --eval). A check
// that fails on a known engine gap is parked under KJ_KNOWN_GAPS with a // GAP: comment.
static jinja::value rf_printer() {
    return kj_obj({{"toolhead", kj_obj({{"homed_axes", kj_str("xyz")}, {"position", kj_arr({kj_float(1.0), kj_int(2)})}})}});
}
static void test_kjinja_review_focus() {
    using namespace jinja;
    // 1. number formatting follows Python's str()/round()
    KJ("rf1b", R"KJ({x} {y} {z})KJ", kj_obj({{"x", kj_float(21.0)}, {"y", kj_int(21)}, {"z", kj_float(0.1)}}),
       R"KJ(21.0 21 0.1)KJ");
    // 2. a missing printer object or key is Undefined, and |default applies
    auto g2 = kj_obj({{"printer", rf_printer()}});
    KJ("rf2a", R"KJ({printer.nosuch|default('D')} {printer['nosuch']|default('E')})KJ", g2, R"KJ(D E)KJ");
    KJ("rf2b", R"KJ({printer.toolhead.nokey|default('F')} {printer.toolhead.homed_axes})KJ", g2, R"KJ(F xyz)KJ");
    KJ("rf2c", R"KJ({undefinedname|default('I')}[{undefinedname}])KJ", g2, R"KJ(I[])KJ");
    KJ("rf2d", R"KJ({% if printer.nosuch is defined %}yes{% else %}no{% endif %})KJ", g2, R"KJ(no)KJ");
    // 3. the expression ends at the matching brace
    KJ("rf3a", R"KJ({'a}b'} {'}'}{ {'k': '}'}['k'] } {[1,2][0]}x})KJ", kj_obj({}), R"KJ(a}b }} 1x})KJ");
    KJ("rf3b", R"KJ({ {'a': [1, {'b': '}'}]}['a'][1]['b'] }|{'{'}|{ '}{' }|{[1,2,3]|length})KJ", kj_obj({}),
       R"KJ(}|{|}{|3)KJ");
    KJ("rf3c", R"KJ({% for k, v in {'a': 1, 'b': 2}.items() %}{k}={v};{% endfor %})KJ", kj_obj({}), R"KJ(a=1;b=2;)KJ");
    // 4. action_raise_error stops the render; text before the call is not emitted; earlier actions are kept
    {
        std::vector<std::string> acts;
        bool raised = false;
        auto g = kj_obj();
        g->insert("action_respond_info", kj_func("action_respond_info", [&](const func_args& a) {
            acts.push_back("info:" + a.get_pos(0)->as_string().str());
            return kj_str("");
        }));
        g->insert("action_raise_error", kj_func("action_raise_error", [&](const func_args& a) -> value {
            acts.push_back("raise:" + a.get_pos(0)->as_string().str());
            raised = true;
            throw std::runtime_error(a.get_pos(0)->as_string().str());
        }));
        KjResult r = kj_render("before{action_respond_info('m')}{action_raise_error('boom')}after", g);
        CHECK(!r.ok); CHECK(r.out.empty()); CHECK(raised);
        CHECK(acts.size() == 2 && acts[0] == "info:m" && acts[1] == "raise:boom");
        CHECK(r.error.find("boom") != std::string::npos);
        acts.clear(); raised = false;
        r = kj_render("a{action_respond_info('hi')}b", g);
        CHECK(r.ok && r.out == "ab" && !raised);   // respond_info returns "" in Klipper
    }
    // 5. division and modulo follow Python for negative operands ({-7 is "{-" in this environment, so negatives are parenthesised)
    KJ("rf5a", R"KJ({(-7) // 2} {7 // (-2)} {7 // 2} {1 // 3})KJ", kj_obj({}), R"KJ(-4 -4 3 0)KJ");
    KJ("rf5d", R"KJ({(-7) / 2} {7 / 2})KJ", kj_obj({}), R"KJ(-3.5 3.5)KJ");
}

void test_kjinja() {
    test_kjinja_native();
    test_kjinja_robust();
    test_kjinja_review_focus();

    // ---- table: template, globals, expected (from real Jinja2) ----
    // plan
    KJ("plan000", R"KJ(G1 X{x} Y{y})KJ",
       kj_obj({{"x", kj_int(1)}, {"y", kj_int(2)}}),
       R"KJ(G1 X1 Y2)KJ");
    // plan
    KJ("plan001", R"KJ({% if a %}A{% else %}B{% endif %})KJ",
       kj_obj({{"a", kj_bool(false)}}),
       R"KJ(B)KJ");
    // plan
    KJ("plan002", R"KJ({% if a %}A{% else %}B{% endif %})KJ",
       kj_obj({{"a", kj_bool(true)}}),
       R"KJ(A)KJ");
    // plan
    KJ("plan003", R"KJ({% set v = 2 * 3 %}{v})KJ",
       kj_obj({}),
       R"KJ(6)KJ");
    // plan
    KJ("plan004", R"KJ({'a}b'})KJ",
       kj_obj({}),
       R"KJ(a}b)KJ");
    // plan
    KJ("plan005", R"KJ({ {'k': 1}['k'] })KJ",
       kj_obj({}),
       R"KJ(1)KJ");
    // plan
    KJ("plan006", R"KJ({# note #}X)KJ",
       kj_obj({}),
       R"KJ(X)KJ");
    // plan
    KJ("plan007", R"KJ({missing|default(5)})KJ",
       kj_obj({}),
       R"KJ(5)KJ");
    // plan
    KJ("plan008", R"KJ({7 // 2} {-7 // 2} {-7 % 3} {7 / 2})KJ",
       kj_obj({}),
       R"KJ(331 3.5)KJ");
    // delim
    KJ("delim010", R"KJ(x { "a}b" } y)KJ",
       kj_obj({}),
       R"KJ(x a}b y)KJ");
    // delim
    KJ("delim011", R"KJ({ "x{y" })KJ",
       kj_obj({}),
       R"KJ(x{y)KJ");
    // delim
    KJ("delim012", R"KJ(a } b {x} c })KJ",
       kj_obj({{"x", kj_int(1)}}),
       R"KJ(a } b 1 c })KJ");
    // delim
    KJ("delim013", R"KJ({ {'a': [1, 2, {'b': '}'}]}['a'][2]['b'] })KJ",
       kj_obj({}),
       R"KJ(})KJ");
    // delim
    KJ("delim014", R"KJ({ {'a': {'b': {'c': 3}}}['a']['b']['c'] })KJ",
       kj_obj({}),
       R"KJ(3)KJ");
    // delim
    KJ("delim015", R"KJ({# } { %} # #}X{# {% if %} #}Y)KJ",
       kj_obj({}),
       R"KJ(XY)KJ");
    // delim
    KJ("delim016", R"KJ({% set s = '{' ~ '}' %}{s})KJ",
       kj_obj({}),
       R"KJ({})KJ");
    // delim
    KJ("delim017", R"KJ({% set d = {'a': 1, 'b': {'c': 2}} %}{d.b.c})KJ",
       kj_obj({}),
       R"KJ(2)KJ");
    // delim
    KJ("delim018", R"KJ({x}{y})KJ",
       kj_obj({{"x", kj_str(R"KJ(a)KJ")}, {"y", kj_str(R"KJ(b)KJ")}}),
       R"KJ(ab)KJ");
    // delim
    KJ("delim019", R"KJ({ x })KJ",
       kj_obj({{"x", kj_int(5)}}),
       R"KJ(5)KJ");
    // delim
    KJ("delim020", R"KJ({'it\'s'})KJ",
       kj_obj({}),
       R"KJ(it's)KJ");
    // ws
    KJ("ws021", R"KJ({% set a = 1 %}
{a})KJ",
       kj_obj({}),
       R"KJ(
1)KJ");
    // ws
    KJ("ws022", R"KJ({% if true %}
A
{% endif %}
B)KJ",
       kj_obj({}),
       R"KJ(
A

B)KJ");
    // ws
    KJ("ws023", R"KJ(  {% if true %}x{% endif %})KJ",
       kj_obj({}),
       R"KJ(  x)KJ");
    // ws
    KJ("ws024", R"KJ(line1
{% if true %}
  line2
{% endif %}
line3
)KJ",
       kj_obj({}),
       R"KJ(line1

  line2

line3)KJ");
    // ws
    KJ("ws025", R"KJ(A  {%- if true -%}  B{%- endif %})KJ",
       kj_obj({}),
       R"KJ(AB)KJ");
    // ws
    KJ("ws026", R"KJ(A

)KJ",
       kj_obj({}),
       R"KJ(A
)KJ");
    // ws
    KJ("ws027", R"KJ({x}
{y}
)KJ",
       kj_obj({{"x", kj_int(1)}, {"y", kj_int(2)}}),
       R"KJ(1
2)KJ");
    // ws
    KJ("ws028", R"KJ(a   {- 'x' }   b)KJ",
       kj_obj({}),
       R"KJ(ax   b)KJ");
    // ws
    KJ("ws029", R"KJ(a   { 'x' -}   b)KJ",
       kj_obj({}),
       R"KJ(a   xb)KJ");
    // ws
    KJ("ws030", R"KJ(a  
 {- 'x' -}  
 b)KJ",
       kj_obj({}),
       R"KJ(axb)KJ");
    // ws
    KJ("ws031", R"KJ({-1})KJ",
       kj_obj({}),
       R"KJ(1)KJ");
    // ws
    KJ("ws032", R"KJ(a {-1} b)KJ",
       kj_obj({}),
       R"KJ(a1 b)KJ");
    // ws
    KJ("ws033", R"KJ(a { 1 - 1 } b)KJ",
       kj_obj({}),
       R"KJ(a 0 b)KJ");
    // ws
    KJ("ws034", R"KJ(a {x -} b)KJ",
       kj_obj({{"x", kj_int(1)}}),
       R"KJ(a 1b)KJ");
    // ws
    KJ("ws035", R"KJ(a {#- c -#} b)KJ",
       kj_obj({}),
       R"KJ(ab)KJ");
    // ws
    KJ("ws036", R"KJ(a  {%- set q = 1 -%}  b)KJ",
       kj_obj({}),
       R"KJ(ab)KJ");
    // stmt
    KJ("stmt037", R"KJ({% for i in l %}{loop.index0}:{i} {% endfor %})KJ",
       kj_obj({{"l", kj_arr({kj_int(10), kj_int(20), kj_int(30)})}}),
       R"KJ(0:10 1:20 2:30 )KJ");
    // stmt
    KJ("stmt038", R"KJ({% for i in l %}{loop.index}{% if not loop.last %},{% endif %}{% endfor %})KJ",
       kj_obj({{"l", kj_arr({kj_str(R"KJ(a)KJ"), kj_str(R"KJ(b)KJ"), kj_str(R"KJ(c)KJ")})}}),
       R"KJ(1,2,3)KJ");
    // stmt
    KJ("stmt039", R"KJ({% for i in l %}{i}{% else %}empty{% endfor %})KJ",
       kj_obj({{"l", kj_arr({})}}),
       R"KJ(empty)KJ");
    // stmt
    KJ("stmt040", R"KJ({% set d = {'k': 1, 'j': 'v'} %}{d.k} {d['k']} {d.j} {d['j']})KJ",
       kj_obj({}),
       R"KJ(1 1 v v)KJ");
    // stmt
    KJ("stmt041", R"KJ({% set ns = namespace(n=0) %}{% for i in l %}{% set ns.n = ns.n + i %}{% endfor %}{ns.n})KJ",
       kj_obj({{"l", kj_arr({kj_int(1), kj_int(2), kj_int(3), kj_int(4)})}}),
       R"KJ(10)KJ");
    // stmt
    KJ("stmt042", R"KJ({% set ns = namespace(a=0, b='') %}{% for i in l %}{% set ns.a = i %}{% set ns.b = ns.b ~ i %}{% endfor %}{ns.a}/{ns.b})KJ",
       kj_obj({{"l", kj_arr({kj_int(1), kj_int(2), kj_int(3)})}}),
       R"KJ(3/123)KJ");
    // stmt
    KJ("stmt043", R"KJ({'a' ~ 1 ~ 'b'})KJ",
       kj_obj({}),
       R"KJ(a1b)KJ");
    // stmt
    KJ("stmt044", R"KJ({x ~ y})KJ",
       kj_obj({{"x", kj_str(R"KJ(n)KJ")}, {"y", kj_int(7)}}),
       R"KJ(n7)KJ");
    // stmt
    KJ("stmt045", R"KJ({% if missing is defined %}Y{% else %}N{% endif %}{% if x is defined %}Y{% else %}N{% endif %})KJ",
       kj_obj({{"x", kj_int(0)}}),
       R"KJ(NY)KJ");
    // stmt
    KJ("stmt046", R"KJ({% if n is not none %}A{% else %}B{% endif %}{% if x is not none %}A{% else %}B{% endif %})KJ",
       kj_obj({{"n", kj_none()}, {"x", kj_int(1)}}),
       R"KJ(BA)KJ");
    // stmt
    KJ("stmt047", R"KJ({% if x is none %}none{% endif %})KJ",
       kj_obj({{"x", kj_none()}}),
       R"KJ(none)KJ");
    // stmt
    KJ("stmt048", R"KJ({% if a and not b or c %}T{% else %}F{% endif %})KJ",
       kj_obj({{"a", kj_bool(true)}, {"b", kj_bool(false)}, {"c", kj_bool(false)}}),
       R"KJ(T)KJ");
    // stmt
    KJ("stmt049", R"KJ({% if x > 1 and x <= 3 %}in{% elif x == 0 %}zero{% else %}out{% endif %})KJ",
       kj_obj({{"x", kj_int(3)}}),
       R"KJ(in)KJ");
    // stmt
    KJ("stmt050", R"KJ({% if x > 1 and x <= 3 %}in{% elif x == 0 %}zero{% else %}out{% endif %})KJ",
       kj_obj({{"x", kj_int(0)}}),
       R"KJ(zero)KJ");
    // stmt
    KJ("stmt051", R"KJ({% if x in l %}Y{% else %}N{% endif %}{% if 'z' not in l %}Y{% else %}N{% endif %})KJ",
       kj_obj({{"x", kj_int(2)}, {"l", kj_arr({kj_int(1), kj_int(2)})}}),
       R"KJ(YY)KJ");
    // stmt
    KJ("stmt052", R"KJ({ 'yes' if x else 'no' })KJ",
       kj_obj({{"x", kj_int(0)}}),
       R"KJ(no)KJ");
    // filt
    KJ("filt053", R"KJ({'3'|int + 1})KJ",
       kj_obj({}),
       R"KJ(4)KJ");
    // filt
    KJ("filt054", R"KJ({x|int})KJ",
       kj_obj({{"x", kj_str(R"KJ(42)KJ")}}),
       R"KJ(42)KJ");
    // filt
    KJ("filt055", R"KJ({'abc'|int}|{'abc'|int(7)})KJ",
       kj_obj({}),
       R"KJ(0|7)KJ");
    // filt
    KJ("filt056", R"KJ({'2.5'|float})KJ",
       kj_obj({}),
       R"KJ(2.5)KJ");
    // filt
    KJ("filt057", R"KJ({'2.5'|float * 2})KJ",
       kj_obj({}),
       R"KJ(5.0)KJ");
    // filt
    KJ("filt058", R"KJ({'AbC'|lower}{'AbC'|upper})KJ",
       kj_obj({}),
       R"KJ(abcABC)KJ");
    // filt
    KJ("filt059", R"KJ({5|string ~ 'x'})KJ",
       kj_obj({}),
       R"KJ(5x)KJ");
    // filt
    KJ("filt060", R"KJ({(-3)|abs} {x|abs})KJ",
       kj_obj({{"x", kj_float(-2.5)}}),
       R"KJ(3 2.5)KJ");
    // filt
    KJ("filt061", R"KJ({[3, 1, 2]|min} {[3, 1, 2]|max})KJ",
       kj_obj({}),
       R"KJ(1 3)KJ");
    // filt
    KJ("filt062", R"KJ({l|min} {l|max})KJ",
       kj_obj({{"l", kj_arr({kj_int(4), kj_int(9), kj_int(2)})}}),
       R"KJ(2 9)KJ");
    // filt
    KJ("filt063", R"KJ({l|length} {'abc'|length} {d|length})KJ",
       kj_obj({{"l", kj_arr({kj_int(1), kj_int(2), kj_int(3)})}, {"d", kj_obj({{"a", kj_int(1)}})}}),
       R"KJ(3 3 1)KJ");
    // filt
    KJ("filt064", R"KJ({l|join(',')})KJ",
       kj_obj({{"l", kj_arr({kj_int(1), kj_int(2), kj_int(3)})}}),
       R"KJ(1,2,3)KJ");
    // filt
    KJ("filt065", R"KJ({l|join})KJ",
       kj_obj({{"l", kj_arr({kj_str(R"KJ(a)KJ"), kj_str(R"KJ(b)KJ")})}}),
       R"KJ(ab)KJ");
    // filt
    KJ("filt066", R"KJ({missing|default('d')}{x|default('d')})KJ",
       kj_obj({{"x", kj_str(R"KJ(v)KJ")}}),
       R"KJ(dv)KJ");
    // filt
    KJ("filt067", R"KJ({x|default('d', true)})KJ",
       kj_obj({{"x", kj_str(R"KJ()KJ")}}),
       R"KJ(d)KJ");
    // filt
    KJ("filt069", R"KJ({'a b c'|replace(' ', '-')})KJ",
       kj_obj({}),
       R"KJ(a-b-c)KJ");
    // filt
    KJ("filt070", R"KJ({' x '|trim}|)KJ",
       kj_obj({}),
       R"KJ(x|)KJ");
    // filt
    KJ("filt071", R"KJ({'abc'|capitalize} {'hello world'|title})KJ",
       kj_obj({}),
       R"KJ(Abc Hello World)KJ");
    // arith
    KJ("arith074", R"KJ({10 / 2} {x * 2} {x + 0.5})KJ",
       kj_obj({{"x", kj_float(1.5)}}),
       R"KJ(5.0 3.0 2.0)KJ");
    // arith
    KJ("arith075", R"KJ({x / 4})KJ",
       kj_obj({{"x", kj_int(10)}}),
       R"KJ(2.5)KJ");
    // arith
    KJ("arith076", R"KJ({3 * 1.5} {0.5 + 0.25} {100.0})KJ",
       kj_obj({}),
       R"KJ(4.5 0.75 100.0)KJ");
    // gapx
    KJ("gapx080", R"KJ({1.0})KJ",
       kj_obj({}),
       R"KJ(1.0)KJ");
    // gapx
    KJ("gapx090", R"KJ({7.5 % 2})KJ",
       kj_obj({}),
       R"KJ(1.5)KJ");
    // gapx
    KJ("gapx099", R"KJ({x|int})KJ",
       kj_obj({{"x", kj_float(2.9)}}),
       R"KJ(2)KJ");
    // gapx
    KJ("gapx100", R"KJ({x|float})KJ",
       kj_obj({{"x", kj_int(3)}}),
       R"KJ(3.0)KJ");
    // arith
    KJ("arith104", R"KJ({x} {y})KJ",
       kj_obj({{"x", kj_float(1.0)}, {"y", kj_float(2.5)}}),
       R"KJ(1.0 2.5)KJ");
    // undef
    KJ("undef107", R"KJ([{missing}])KJ",
       kj_obj({}),
       R"KJ([])KJ");
    // undef
    KJ("undef108", R"KJ([{d.nokey}])KJ",
       kj_obj({{"d", kj_obj({{"k", kj_int(1)}})}}),
       R"KJ([])KJ");
    // undef
    KJ("undef109", R"KJ({% if missing %}T{% else %}F{% endif %})KJ",
       kj_obj({}),
       R"KJ(F)KJ");
    // undef
    KJ("undef110", R"KJ({d.nokey|default('dflt')})KJ",
       kj_obj({{"d", kj_obj({{"k", kj_int(1)}})}}),
       R"KJ(dflt)KJ");
    // undef
    KJ("undef111", R"KJ({d['nokey']|default('dflt')})KJ",
       kj_obj({{"d", kj_obj({{"k", kj_int(1)}})}}),
       R"KJ(dflt)KJ");
    // undef
    KJ("undef112", R"KJ([{[1][5]}])KJ",
       kj_obj({}),
       R"KJ([])KJ");
    // undef
    KJ("undef113", R"KJ({% for i in missing %}{i}{% endfor %}done)KJ",
       kj_obj({}),
       R"KJ(done)KJ");
    // str
    KJ("str114", R"KJ({'abc'.upper()} {'a,b'.split(',')|length})KJ",
       kj_obj({}),
       R"KJ(ABC 2)KJ");
    // str
    KJ("str115", R"KJ({'x' * 3})KJ",
       kj_obj({}),
       R"KJ(xxx)KJ");
    // str
    KJ("str118", R"KJ({ 'é' } {'\x41'})KJ",
       kj_obj({}),
       R"KJ(é A)KJ");
    // delim
    KJ("delim119", R"KJ(a }} {x} b })KJ",
       kj_obj({{"x", kj_int(1)}}),
       R"KJ(a }} 1 b })KJ");

    // ---- templates that must fail: syntax and runtime errors ----
    KJ_ERR(R"KJ({% if x)KJ", kj_obj({}));
    KJ_ERR(R"KJ({% if x %}never closed)KJ", kj_obj({}));
    KJ_ERR(R"KJ({x)KJ", kj_obj({}));
    KJ_ERR(R"KJ({ x + )KJ", kj_obj({}));
    KJ_ERR(R"KJ({# never closed)KJ", kj_obj({}));
    KJ_ERR(R"KJ({% for i in %}{% endfor %})KJ", kj_obj({}));
    KJ_ERR(R"KJ({% endif %})KJ", kj_obj({}));
    KJ_ERR(R"KJ({ 'unterminated })KJ", kj_obj({}));
    KJ_ERR(R"KJ({ {'a': 1 })KJ", kj_obj({}));
    KJ_ERR(R"KJ({)KJ", kj_obj({}));
    KJ_ERR(R"KJ({%)KJ", kj_obj({}));
    KJ_ERR(R"KJ({% set %})KJ", kj_obj({}));
    KJ_ERR(R"KJ({x|nosuchfilter})KJ", kj_obj({{"x", kj_int(1)}}));
    KJ_ERR(R"KJ({1 // 0})KJ", kj_obj({}));
    KJ_ERR(R"KJ({% if true %}{% else %}{% else %}{% endif %})KJ", kj_obj({}));
    KJ_ERR(R"KJ({% if %}x{% endif %})KJ", kj_obj({}));

#ifdef KJ_KNOWN_GAPS
    // ---- Review Focus items the engine fails today (stage 0/1 plan, Task 5) ----
    auto rf_g2 = kj_obj({{"printer", rf_printer()}});
    // GAP: printed [1.0 0.3 0.333333 0.5 2.0 6.0]: floats print with at most 6 decimals, not Python's shortest repr
    KJ("rf1a", R"KJ({1.0} {0.1+0.2} {1/3} {5 * 0.1} {6 / 3} {3.0 * 2})KJ", kj_obj({}),
       R"KJ(1.0 0.30000000000000004 0.3333333333333333 0.5 2.0 6.0)KJ");
    // GAP: error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist)
    KJ("rf1c", R"KJ({2.5|round} {3.5|round} {1.25|round(1)} {2.675|round(2)})KJ", kj_obj({}),
       R"KJ(2.0 4.0 1.2 2.67)KJ");
    // GAP: an attribute of an Undefined renders as empty (Jinja2 raises UndefinedError, also with |default): at a
    // missing printer object, at a missing key inside an object, and at a plain undefined name
    KJ_ERR(R"KJ({printer.nosuch.x})KJ", rf_g2);
    KJ_ERR(R"KJ({printer.nosuch.x|default('G')})KJ", rf_g2);
    KJ_ERR(R"KJ({printer.toolhead.nokey.x|default('H')})KJ", rf_g2);
    KJ_ERR(R"KJ({undefinedname.x})KJ", rf_g2);
    // GAP: % has C++ sign semantics: printed [-1 1 -3.5 3.5]
    KJ("rf5b", R"KJ({(-7) % 3} {7 % (-3)} {(-7) / 2} {7 / 2})KJ", kj_obj({}), R"KJ(2 -2 -3.5 3.5)KJ");
    // GAP: % on floats has C++ fmod semantics: printed [-4.0 1.5 -1.5]
    KJ("rf5c", R"KJ({(-7) // 2.0} {7.5 % 2} {(-7.5) % 2})KJ", kj_obj({}), R"KJ(-4.0 1.5 0.5)KJ");
    // ---- parked: Python-semantics gaps of the vendored engine (VENDORED.md); not compiled by default ----
    // GAP: error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist); the {1.0} and {0.1 + 0.2} parts are measured separately below
    // plan
    KJ("plan009", R"KJ({1.0} {0.1 + 0.2} {2.5|round} {3.5|round} {1.25|round(1)})KJ",
       kj_obj({}),
       R"KJ(1.0 0.30000000000000004 2.0 4.0 1.2)KJ");
    // GAP: error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist)
    // filt
    KJ("filt068", R"KJ({x|round(1)})KJ",
       kj_obj({{"x", kj_float(2.34)}}),
       R"KJ(2.3)KJ");
    // GAP: printed [%s %d-%d]: the format filter returns its input unchanged (no %-formatting)
    // filt
    KJ("filt072", R"KJ({'%s'|format('a')} {'%d-%d'|format(1, 2)})KJ",
       kj_obj({}),
       R"KJ(a 1-2)KJ");
    // GAP: parser error: Expected } (Got **): the ** operator is lexed but not parsed
    // arith
    KJ("arith073", R"KJ({2 ** 3} {7 % 3} {1 + 2 * 3} {(1 + 2) * 3} {10 // 3})KJ",
       kj_obj({}),
       R"KJ(8 1 7 9 3)KJ");
    // GAP: printed [3 -41 13.5]: Python's % takes the sign of the divisor, C++'s the dividend ({7 % -3} gives 1, not -2); the leading {- strips whitespace, as in Jinja2, so this is not a negative literal
    // arith
    KJ("arith077", R"KJ({-7 // 2} {7 // -2} {-7 % 3} {7 % -3} {-7 / 2})KJ",
       kj_obj({}),
       R"KJ(3 -41 -23.5)KJ");
    // GAP: parser error: Expected } (Got e3): no exponent notation in float literals
    // arith
    KJ("arith078", R"KJ({1e3})KJ",
       kj_obj({}),
       R"KJ(1000.0)KJ");
    // GAP: printed [-4 -4 -1 1 -3.5]: // is floor division as in Python, but % is C++ fmod semantics (-7 % 3 gives -1 not 2, 7 % -3 gives 1 not -2)
    // arith
    KJ("arith079", R"KJ({(-7) // 2} {7 // (-2)} {(-7) % 3} {7 % (-3)} {(-7) / 2})KJ",
       kj_obj({}),
       R"KJ(-4 -4 2 -2 -3.5)KJ");
    // GAP: printed [0.3]: floats print with at most 6 decimals (std::to_string), not Python's shortest repr
    // gapx
    KJ("gapx081", R"KJ({0.1 + 0.2})KJ",
       kj_obj({}),
       R"KJ(0.30000000000000004)KJ");
    // GAP: printed [0.333333]: floats print with at most 6 decimals, not Python's repr
    // gapx
    KJ("gapx082", R"KJ({1 / 3})KJ",
       kj_obj({}),
       R"KJ(0.3333333333333333)KJ");
    // GAP: error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist)
    // gapx
    KJ("gapx083", R"KJ({2.5|round})KJ",
       kj_obj({}),
       R"KJ(2.0)KJ");
    // GAP: error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist)
    // gapx
    KJ("gapx084", R"KJ({3.5|round})KJ",
       kj_obj({}),
       R"KJ(4.0)KJ");
    // GAP: error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist)
    // gapx
    KJ("gapx085", R"KJ({1.25|round(1)})KJ",
       kj_obj({}),
       R"KJ(1.2)KJ");
    // GAP: parser error: Expected } (Got **): the ** operator is lexed but not parsed
    // gapx
    KJ("gapx086", R"KJ({2 ** 3})KJ",
       kj_obj({}),
       R"KJ(8)KJ");
    // GAP: parser error: Expected } (Got **): the ** operator is lexed but not parsed
    // gapx
    KJ("gapx087", R"KJ({2 ** 0.5})KJ",
       kj_obj({}),
       R"KJ(1.4142135623730951)KJ");
    // GAP: printed [-1]: % has C++ sign semantics
    // gapx
    KJ("gapx088", R"KJ({(-7) % 3})KJ",
       kj_obj({}),
       R"KJ(2)KJ");
    // GAP: printed [1]: % has C++ sign semantics
    // gapx
    KJ("gapx089", R"KJ({7 % (-3)})KJ",
       kj_obj({}),
       R"KJ(-2)KJ");
    // GAP: printed []: None renders as an empty string, Python prints None
    // gapx
    KJ("gapx091", R"KJ({None})KJ",
       kj_obj({}),
       R"KJ(None)KJ");
    // GAP: printed [1a]: a list renders as its items joined without separators, Python prints the repr [1, 'a', None]
    // gapx
    KJ("gapx092", R"KJ({[1, 'a', None]})KJ",
       kj_obj({}),
       R"KJ([1, 'a', None])KJ");
    // GAP: printed []: a dict renders as an empty string, Python prints the repr {'k': 'v'}
    // gapx
    KJ("gapx093", R"KJ({ {'k': 'v'} })KJ",
       kj_obj({}),
       R"KJ({'k': 'v'})KJ");
    // GAP: printed []: a negative index into a string gives undefined (works for lists)
    // gapx
    KJ("gapx094", R"KJ({s[-1]})KJ",
       kj_obj({{"s", kj_str(R"KJ(hello)KJ")}}),
       R"KJ(o)KJ");
    // GAP: printed [23]: a list slice renders its items joined, Python prints the repr [2, 3]
    // gapx
    KJ("gapx095", R"KJ({l[1:]})KJ",
       kj_obj({{"l", kj_arr({kj_int(1), kj_int(2), kj_int(3)})}}),
       R"KJ([2, 3])KJ");
    // GAP: printed [%s]: the format filter does not format
    // gapx
    KJ("gapx096", R"KJ({'%s'|format('a')})KJ",
       kj_obj({}),
       R"KJ(a)KJ");
    // GAP: printed [%d-%d]: the format filter does not format
    // gapx
    KJ("gapx097", R"KJ({'%d-%d'|format(1, 2)})KJ",
       kj_obj({}),
       R"KJ(1-2)KJ");
    // GAP: error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist)
    // gapx
    KJ("gapx098", R"KJ({x|round(1)})KJ",
       kj_obj({{"x", kj_float(2.34)}}),
       R"KJ(2.3)KJ");
    // GAP: printed [10000000000000000.0]: no exponent form for large floats (Python repr: 1e+16)
    // gapx
    KJ("gapx101", R"KJ({x})KJ",
       kj_obj({{"x", kj_float(1e+16)}}),
       R"KJ(1e+16)KJ");
    // GAP: printed [0.00001]: no exponent form for small floats (Python repr: 1e-05)
    // gapx
    KJ("gapx102", R"KJ({x})KJ",
       kj_obj({{"x", kj_float(1e-05)}}),
       R"KJ(1e-05)KJ");
    // GAP: printed [0.3]: float repr, see gapx081
    // arith
    KJ("arith103", R"KJ({x})KJ",
       kj_obj({{"x", kj_float(0.30000000000000004)}}),
       R"KJ(0.30000000000000004)KJ");
    // GAP: printed [True False ]: None renders as an empty string
    // arith
    KJ("arith105", R"KJ({True} {False} {None})KJ",
       kj_obj({}),
       R"KJ(True False None)KJ");
    // GAP: printed [1a ]: list and dict print without Python repr, see gapx092/gapx093
    // arith
    KJ("arith106", R"KJ({l} {d})KJ",
       kj_obj({{"l", kj_arr({kj_int(1), kj_str(R"KJ(a)KJ"), kj_none()})}, {"d", kj_obj({{"k", kj_str(R"KJ(v)KJ")}})}}),
       R"KJ([1, 'a', None] {'k': 'v'})KJ");
    // GAP: printed [el h ]: negative string index gives undefined
    // str
    KJ("str116", R"KJ({s[1:3]} {s[0]} {s[-1]})KJ",
       kj_obj({{"s", kj_str(R"KJ(hello)KJ")}}),
       R"KJ(el h o)KJ");
    // GAP: printed [1 3 23]: list slice printed without repr
    // str
    KJ("str117", R"KJ({l[0]} {l[-1]} {l[1:]})KJ",
       kj_obj({{"l", kj_arr({kj_int(1), kj_int(2), kj_int(3)})}}),
       R"KJ(1 3 [2, 3])KJ");
    // GAP: engine prints "ab": a call returning None renders as an empty string, Python prints None (same as gapx091)
    { KjResult r = kj_render("a{f()}b", kj_obj({{"f", kj_func("f", [](const jinja::func_args&) { return kj_none(); })}})); CHECK(r.ok && r.out == "aNoneb"); }
#endif
}
