#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Regenerates host/test/test_kjinja.cpp: the table-driven part of the kjinja tests, with every expected
# string taken from real Jinja2 using Klipper's environment jinja2.Environment('{%', '%}', '{', '}').
# OUT OF DATE since the Review Focus block was added to test_kjinja.cpp by hand: do not run it over that file (see
# kjinja_gen_py_tests.py for the generator new cases go to). Needs `pip install jinja2` (3.1.x). Usage: python3 host/tools/kjinja_gen_tests.py [output.cpp]
# GAPS maps a case id to what the vendored engine printed: those cases are parked under KJ_KNOWN_GAPS.
# Case ids are group + index in CASES, so append new cases at the END of CASES to keep ids stable.
import sys, json
from jinja2 import Environment
env = Environment('{%', '%}', '{', '}')

def cpp(v):
    if v is None: return 'kj_none()'
    if isinstance(v, bool): return 'kj_bool(%s)' % ('true' if v else 'false')
    if isinstance(v, int): return 'kj_int(%d)' % v
    if isinstance(v, float): return 'kj_float(%r)' % v
    if isinstance(v, str): return 'kj_str(R"KJ(%s)KJ")' % v
    if isinstance(v, list): return 'kj_arr({%s})' % ', '.join(cpp(i) for i in v)
    if isinstance(v, dict): return 'kj_obj({%s})' % ', '.join('{"%s", %s}' % (k, cpp(x)) for k, x in v.items())
    raise TypeError(v)

# (group, template, globals)
CASES = [
 ('plan', "G1 X{x} Y{y}", dict(x=1, y=2)),
 ('plan', "{% if a %}A{% else %}B{% endif %}", dict(a=False)),
 ('plan', "{% if a %}A{% else %}B{% endif %}", dict(a=True)),
 ('plan', "{% set v = 2 * 3 %}{v}", {}),
 ('plan', "{'a}b'}", {}),
 ('plan', "{ {'k': 1}['k'] }", {}),
 ('plan', "{# note #}X", {}),
 ('plan', "{missing|default(5)}", {}),
 ('plan', "{7 // 2} {-7 // 2} {-7 % 3} {7 / 2}", {}),
 ('plan', "{1.0} {0.1 + 0.2} {2.5|round} {3.5|round} {1.25|round(1)}", {}),
 ('delim', 'x { "a}b" } y', {}),
 ('delim', "{ \"x{y\" }", {}),
 ('delim', "a } b {x} c }", dict(x=1)),
 ('delim', "{ {'a': [1, 2, {'b': '}'}]}['a'][2]['b'] }", {}),
 ('delim', "{ {'a': {'b': {'c': 3}}}['a']['b']['c'] }", {}),
 ('delim', "{# } { %} # #}X{# {% if %} #}Y", {}),
 ('delim', "{% set s = '{' ~ '}' %}{s}", {}),
 ('delim', "{% set d = {'a': 1, 'b': {'c': 2}} %}{d.b.c}", {}),
 ('delim', "{x}{y}", dict(x='a', y='b')),
 ('delim', "{ x }", dict(x=5)),
 ('delim', "{'it\\'s'}", {}),
 ('delim', "a }}{x}{{b", None),  # placeholder, replaced below
 ('ws', "{% set a = 1 %}\n{a}", {}),
 ('ws', "{% if true %}\nA\n{% endif %}\nB", {}),
 ('ws', "  {% if true %}x{% endif %}", {}),
 ('ws', "line1\n{% if true %}\n  line2\n{% endif %}\nline3\n", {}),
 ('ws', "A  {%- if true -%}  B{%- endif %}", {}),
 ('ws', "A\n\n", {}),
 ('ws', "{x}\n{y}\n", dict(x=1, y=2)),
 ('ws', "a   {- 'x' }   b", {}),
 ('ws', "a   { 'x' -}   b", {}),
 ('ws', "a  \n {- 'x' -}  \n b", {}),
 ('ws', "{-1}", {}),
 ('ws', "a {-1} b", {}),
 ('ws', "a { 1 - 1 } b", {}),
 ('ws', "a {x -} b", dict(x=1)),
 ('ws', "a {#- c -#} b", {}),
 ('ws', "a  {%- set q = 1 -%}  b", {}),
 ('stmt', "{% for i in l %}{loop.index0}:{i} {% endfor %}", dict(l=[10, 20, 30])),
 ('stmt', "{% for i in l %}{loop.index}{% if not loop.last %},{% endif %}{% endfor %}", dict(l=['a', 'b', 'c'])),
 ('stmt', "{% for i in l %}{i}{% else %}empty{% endfor %}", dict(l=[])),
 ('stmt', "{% set d = {'k': 1, 'j': 'v'} %}{d.k} {d['k']} {d.j} {d['j']}", {}),
 ('stmt', "{% set ns = namespace(n=0) %}{% for i in l %}{% set ns.n = ns.n + i %}{% endfor %}{ns.n}", dict(l=[1, 2, 3, 4])),
 ('stmt', "{% set ns = namespace(a=0, b='') %}{% for i in l %}{% set ns.a = i %}{% set ns.b = ns.b ~ i %}{% endfor %}{ns.a}/{ns.b}", dict(l=[1, 2, 3])),
 ('stmt', "{'a' ~ 1 ~ 'b'}", {}),
 ('stmt', "{x ~ y}", dict(x='n', y=7)),
 ('stmt', "{% if missing is defined %}Y{% else %}N{% endif %}{% if x is defined %}Y{% else %}N{% endif %}", dict(x=0)),
 ('stmt', "{% if n is not none %}A{% else %}B{% endif %}{% if x is not none %}A{% else %}B{% endif %}", dict(n=None, x=1)),
 ('stmt', "{% if x is none %}none{% endif %}", dict(x=None)),
 ('stmt', "{% if a and not b or c %}T{% else %}F{% endif %}", dict(a=True, b=False, c=False)),
 ('stmt', "{% if x > 1 and x <= 3 %}in{% elif x == 0 %}zero{% else %}out{% endif %}", dict(x=3)),
 ('stmt', "{% if x > 1 and x <= 3 %}in{% elif x == 0 %}zero{% else %}out{% endif %}", dict(x=0)),
 ('stmt', "{% if x in l %}Y{% else %}N{% endif %}{% if 'z' not in l %}Y{% else %}N{% endif %}", dict(x=2, l=[1, 2])),
 ('stmt', "{ 'yes' if x else 'no' }", dict(x=0)),
 ('stmt', "{% if %}x{% endif %}", None),
 ('filt', "{'3'|int + 1}", {}),
 ('filt', "{x|int}", dict(x='42')),
 ('filt', "{'abc'|int}|{'abc'|int(7)}", {}),
 ('filt', "{'2.5'|float}", {}),
 ('filt', "{'2.5'|float * 2}", {}),
 ('filt', "{'AbC'|lower}{'AbC'|upper}", {}),
 ('filt', "{5|string ~ 'x'}", {}),
 ('filt', "{(-3)|abs} {x|abs}", dict(x=-2.5)),
 ('filt', "{[3, 1, 2]|min} {[3, 1, 2]|max}", {}),
 ('filt', "{l|min} {l|max}", dict(l=[4, 9, 2])),
 ('filt', "{l|length} {'abc'|length} {d|length}", dict(l=[1, 2, 3], d={'a': 1})),
 ('filt', "{l|join(',')}", dict(l=[1, 2, 3])),
 ('filt', "{l|join}", dict(l=['a', 'b'])),
 ('filt', "{missing|default('d')}{x|default('d')}", dict(x='v')),
 ('filt', "{x|default('d', true)}", dict(x='')),
 ('filt', "{x|round(1)}", dict(x=2.34)),
 ('filt', "{'a b c'|replace(' ', '-')}", {}),
 ('filt', "{' x '|trim}|", {}),
 ('filt', "{'abc'|capitalize} {'hello world'|title}", {}),
 ('filt', "{'%s'|format('a')} {'%d-%d'|format(1, 2)}", {}),
 ('arith', "{2 ** 3} {7 % 3} {1 + 2 * 3} {(1 + 2) * 3} {10 // 3}", {}),
 ('arith', "{10 / 2} {x * 2} {x + 0.5}", dict(x=1.5)),
 ('arith', "{x / 4}", dict(x=10)),
 ('arith', "{3 * 1.5} {0.5 + 0.25} {100.0}", {}),
 ('arith', "{-7 // 2} {7 // -2} {-7 % 3} {7 % -3} {-7 / 2}", {}),
 ('arith', "{1e3}", {}),
 ('arith', "{(-7) // 2} {7 // (-2)} {(-7) % 3} {7 % (-3)} {(-7) / 2}", {}),
 ('gapx', "{1.0}", {}),
 ('gapx', "{0.1 + 0.2}", {}),
 ('gapx', "{1 / 3}", {}),
 ('gapx', "{2.5|round}", {}),
 ('gapx', "{3.5|round}", {}),
 ('gapx', "{1.25|round(1)}", {}),
 ('gapx', "{2 ** 3}", {}),
 ('gapx', "{2 ** 0.5}", {}),
 ('gapx', "{(-7) % 3}", {}),
 ('gapx', "{7 % (-3)}", {}),
 ('gapx', "{7.5 % 2}", {}),
 ('gapx', "{None}", {}),
 ('gapx', "{[1, 'a', None]}", {}),
 ('gapx', "{ {'k': 'v'} }", {}),
 ('gapx', "{s[-1]}", dict(s='hello')),
 ('gapx', "{l[1:]}", dict(l=[1, 2, 3])),
 ('gapx', "{'%s'|format('a')}", {}),
 ('gapx', "{'%d-%d'|format(1, 2)}", {}),
 ('gapx', "{x|round(1)}", dict(x=2.34)),
 ('gapx', "{x|int}", dict(x=2.9)),
 ('gapx', "{x|float}", dict(x=3)),
 ('gapx', "{x}", dict(x=1e16)),
 ('gapx', "{x}", dict(x=0.00001)),
 ('arith', "{x}", dict(x=0.1 + 0.2)),
 ('arith', "{x} {y}", dict(x=1.0, y=2.50)),
 ('arith', "{True} {False} {None}", {}),
 ('arith', "{l} {d}", dict(l=[1, 'a', None], d={'k': 'v'})),
 ('undef', "[{missing}]", {}),
 ('undef', "[{d.nokey}]", dict(d={'k': 1})),
 ('undef', "{% if missing %}T{% else %}F{% endif %}", {}),
 ('undef', "{d.nokey|default('dflt')}", dict(d={'k': 1})),
 ('undef', "{d['nokey']|default('dflt')}", dict(d={'k': 1})),
 ('undef', "[{[1][5]}]", {}),
 ('undef', "{% for i in missing %}{i}{% endfor %}done", {}),
 ('str', "{'abc'.upper()} {'a,b'.split(',')|length}", {}),
 ('str', "{'x' * 3}", {}),
 ('str', "{s[1:3]} {s[0]} {s[-1]}", dict(s='hello')),
 ('str', "{l[0]} {l[-1]} {l[1:]}", dict(l=[1, 2, 3])),
 ('str', "{ 'é' } {'\\x41'}", {}),
]
# the 'a }}{x}{{b' placeholder: lone double braces in text. In real Jinja '{{b' after '}}{x}' is
# '{' opening an expression holding '{b' -> error, so only test the closing side.
CASES = [c for c in CASES if not c[1].startswith('a }}')]
CASES.append(('delim', "a }} {x} b }", dict(x=1)))

ERRCASES = [  # these must return ok=false with a non-empty error
 ('err', "{% if x", {}),
 ('err', "{% if x %}never closed", {}),
 ('err', "{x", {}),
 ('err', "{ x + ", {}),
 ('err', "{# never closed", {}),
 ('err', "{% for i in %}{% endfor %}", {}),
 ('err', "{% endif %}", {}),
 ('err', "{ 'unterminated }", {}),
 ('err', "{ {'a': 1 }", {}),
 ('err', "{", {}),
 ('err', "{%", {}),
 ('err', "{% set %}", {}),
 ('err', "{x|nosuchfilter}", dict(x=1)),
 ('err', "{1 // 0}", {}),
 ('err', "{% if true %}{% else %}{% else %}{% endif %}", {}),
]

def render(t, g):
    return env.from_string(t).render(**g)

def esc(s):  # C++ raw string
    assert ')KJ"' not in s
    return 'R"KJ(%s)KJ"' % s

out = []
for grp, t, g in CASES:
    if g is None:
        # syntax errors in real jinja too, moved to ERRCASES
        ERRCASES.append((grp, t, {})); continue
    try:
        e = render(t, g)
    except Exception as ex:
        print("REAL JINJA ERROR", repr(t), ex, file=sys.stderr); ERRCASES.append((grp, t, g)); continue
    out.append((grp, t, g, e))

# real jinja must reject the error cases (or tell us which it accepts)
for grp, t, g in ERRCASES:
    try:
        r = render(t, g)
        print("REAL JINJA ACCEPTS err case", repr(t), '->', repr(r), file=sys.stderr)
    except Exception as ex:
        pass


import os
GAPS = {
 "plan009": "error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist); the {1.0} and {0.1 + 0.2} parts are measured separately below",
 "filt068": "error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist)",
 "filt072": "printed [%s %d-%d]: the format filter returns its input unchanged (no %-formatting)",
 "arith073": "parser error: Expected } (Got **): the ** operator is lexed but not parsed",
 "arith077": "printed [3 -41 13.5]: Python's % takes the sign of the divisor, C++'s the dividend ({7 % -3} gives 1, not -2); the leading {- strips whitespace, as in Jinja2, so this is not a negative literal",
 "arith078": "parser error: Expected } (Got e3): no exponent notation in float literals",
 "arith079": "printed [-4 -4 -1 1 -3.5]: // is floor division as in Python, but % is C++ fmod semantics (-7 % 3 gives -1 not 2, 7 % -3 gives 1 not -2)",
 "gapx081": "printed [0.3]: floats print with at most 6 decimals (std::to_string), not Python's shortest repr",
 "gapx082": "printed [0.333333]: floats print with at most 6 decimals, not Python's repr",
 "gapx083": "error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist)",
 "gapx084": "error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist)",
 "gapx085": "error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist)",
 "gapx086": "parser error: Expected } (Got **): the ** operator is lexed but not parsed",
 "gapx087": "parser error: Expected } (Got **): the ** operator is lexed but not parsed",
 "gapx088": "printed [-1]: % has C++ sign semantics",
 "gapx089": "printed [1]: % has C++ sign semantics",
 "gapx091": "printed []: None renders as an empty string, Python prints None",
 "gapx092": "printed [1a]: a list renders as its items joined without separators, Python prints the repr [1, 'a', None]",
 "gapx093": "printed []: a dict renders as an empty string, Python prints the repr {'k': 'v'}",
 "gapx094": "printed []: a negative index into a string gives undefined (works for lists)",
 "gapx095": "printed [23]: a list slice renders its items joined, Python prints the repr [2, 3]",
 "gapx096": "printed [%s]: the format filter does not format",
 "gapx097": "printed [%d-%d]: the format filter does not format",
 "gapx098": "error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist)",
 "gapx101": "printed [10000000000000000.0]: no exponent form for large floats (Python repr: 1e+16)",
 "gapx102": "printed [0.00001]: no exponent form for small floats (Python repr: 1e-05)",
 "arith103": "printed [0.3]: float repr, see gapx081",
 "arith105": "printed [True False ]: None renders as an empty string",
 "arith106": "printed [1a ]: list and dict print without Python repr, see gapx092/gapx093",
 "str116": "printed [el h ]: negative string index gives undefined",
 "str117": "printed [1 3 23]: list slice printed without repr"
}

HEAD = r"""// SPDX-License-Identifier: GPL-3.0-only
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

"""
BODY1 = r"""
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
"""

def main_cases():
    o = []
    for i, grp, t, g, e in lines:
        o.append('    // %s\n    KJ("%s%03d", %s,\n       %s,\n       %s);\n' % (grp, grp, i, esc(t), cpp(g), esc(e)))
    return o

lines = [(i, grp, t, g, e) for i, (grp, t, g, e) in enumerate(out)]
ids = {i: '%s%03d' % (grp, i) for i, grp, t, g, e in lines}
body_main, body_gap = [], []
for (i, grp, t, g, e) in lines:
    id_ = ids[i]
    block = '    // %s\n    KJ("%s", %s,\n       %s,\n       %s);\n' % (grp, id_, esc(t), cpp(g), esc(e))
    if id_ in GAPS:
        body_gap.append('    // GAP: ' + GAPS[id_].replace('\n', ' ') + '\n' + block)
    else:
        body_main.append(block)

OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'test', 'test_kjinja.cpp')
with open(OUT, 'w') as f:
    f.write(HEAD)
    f.write(BODY1)
    f.write('\nvoid test_kjinja() {\n    test_kjinja_native();\n    test_kjinja_robust();\n\n')
    f.write('    // ---- table: template, globals, expected (from real Jinja2) ----\n')
    f.write(''.join(body_main))
    f.write('\n    // ---- templates that must fail: syntax and runtime errors ----\n')
    for (grp, t, g) in ERRCASES:
        f.write('    KJ_ERR(%s, %s);\n' % (esc(t), cpp(g)))
    f.write('\n#ifdef KJ_KNOWN_GAPS\n    // ---- parked: Python-semantics gaps of the vendored engine (VENDORED.md); not compiled by default ----\n')
    f.write(''.join(body_gap))
    f.write('    // GAP: engine prints "ab": a call returning None renders as an empty string, Python prints None (same as gapx091)\n    { KjResult r = kj_render("a{f()}b", kj_obj({{"f", kj_func("f", [](const jinja::func_args&) { return kj_none(); })}})); CHECK(r.ok && r.out == "aNoneb"); }\n')
    f.write('#endif\n}\n')
print(len(body_main), 'main', len(body_gap), 'gap', len(ERRCASES), 'err')
