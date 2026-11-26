#!/usr/bin/env python
# SPDX-License-Identifier: GPL-3.0-only
# Regenerates host/test/test_kjinja_py.cpp: kjinja checked against real Jinja2 on CPython, one case per
# template below. Every expected string (or "must fail") is computed here by running the template through
# jinja2.Environment('{%', '%}', '{', '}') of the oracle's own virtualenv, i.e. Jinja2 2.11.3, the version
# Klipper pins. Nothing is typed in by hand and nothing comes from what kjinja prints.
#
#   host/tools/ratos_oracle/.venv/bin/python host/tools/kjinja_gen_py_tests.py        # rewrites the test file
#
# Add cases at the END of the group you extend (ids are group + index inside the group). A case is
# (template, globals) with globals a dict of None/bool/int/float/str/list/dict; tuples are built in the
# template itself. A template that raises in Python becomes a KJ_ERR (kjinja must fail too).
import copy, os, sys
import jinja2
if not jinja2.__version__.startswith('2.11'):
    sys.exit('needs Jinja2 2.11.x (the oracle venv): got %s' % jinja2.__version__)
env = jinja2.Environment('{%', '%}', '{', '}')

def cpp(v):
    if v is None: return 'kj_none()'
    if isinstance(v, bool): return 'kj_bool(%s)' % ('true' if v else 'false')
    if isinstance(v, int): return 'kj_int(%dLL)' % v
    if isinstance(v, float):
        if v != v: return 'kj_float(NAN)'
        if v in (float('inf'), float('-inf')): return 'kj_float(%sINFINITY)' % ('-' if v < 0 else '')
        return 'kj_float(%r)' % v
    if isinstance(v, str): return 'kj_str(%s)' % esc(v)
    if isinstance(v, list): return 'kj_arr({%s})' % ', '.join(cpp(i) for i in v)
    if isinstance(v, dict): return 'kj_obj({%s})' % ', '.join('{%s, %s}' % (esc(k), cpp(x)) for k, x in v.items())
    raise TypeError(v)

def esc(s):
    assert ')KJ"' not in s
    return 'R"KJ(%s)KJ"' % s

GROUPS = []   # (group name, comment, [(template, globals)])
def group(name, comment, cases): GROUPS.append((name, comment, cases))

group('repr', 'str() and repr() of every kind of value, in { }, ~, |string, |join, format and inside containers', [
 ("{1.0} {0.1} {0.1+0.2} {1/3} {10/3} {2.5} {100.0} {123456789.123}", {}),
 ("{x}", dict(x=1e16)), ("{x}", dict(x=1e15)), ("{x}", dict(x=1e-4)), ("{x}", dict(x=1e-5)), ("{x}", dict(x=1.5e300)),
 ("{x}", dict(x=1.23e-7)), ("{x}", dict(x=5e-324)), ("{x}", dict(x=1.7976931348623157e308)), ("{x}", dict(x=-0.0)),
 ("{x}", dict(x=-2.5)), ("{x}", dict(x=123456789012345.6)), ("{x}", dict(x=0.5)), ("{x}", dict(x=2.0**70)),
 ("{x}", dict(x=float('inf'))), ("{x}", dict(x=float('-inf'))), ("{x}", dict(x=float('nan'))),
 ("{[x, y]}", dict(x=float('inf'), y=-0.0)),
 ("{x}", dict(x=0)), ("{x}", dict(x=-7)), ("{x}", dict(x=9007199254740993)), ("{x}", dict(x=-9223372036854775807)),
 ("{[0, 0]} {('a', 1)} {[]} { {} } { {'a': 1.0, 'b': 'x'} }", {}),
 ("{[true, none, false]} {none} {True} {False} {None}", {}),
 ("{['a', \"b\", 'it\\'s', \"say \\\"hi\\\"\", 'both \\' and \"']}", {}),
 ("{['a\\nb', 'tab\\t', 'back\\\\slash', 'é', 'x\\x01y', 'cr\\r', '\\x7f']}", {}),
 ("{['']} {[\"\"]} {''} {\"'\"} {['\\'']} {['\"']}", {}),
 ("{[1, [2, (3, 4)], {'k': [5]}]} {[[]]} {[{}]}", {}),
 ("{ {'a': 1, 'b': [1, 2], 'c': {'d': none}} }", {}),
 ("{ {1: 'a', 2.5: 'b', true: 'c', 'k': none} }", {}),
 ("{ {(1, 2): 'a'} }", {}),
 ("{x} {y}", dict(x=[1, 'a', None, 2.5, True], y={'k': 'v', 'n': [1.0]})),
 ("{x|string} {y|string} {z|string} {n|string} {b|string} {s|string} {i|string}", dict(x=[1, 'a'], y={'a': 1}, z=1.5, n=None, b=True, s='str', i=3)),
 ("{x|string|length}", dict(x=1.5)), ("{x|string|length}", dict(x=[1, 2])),
 ("{'a' ~ 1 ~ 2.0 ~ none ~ [1, 'x'] ~ true ~ {'k': 1}}", {}),
 ("{'a' ~ missing ~ 'b'}", {}), ("{1 ~ 2}", {}), ("{1.5 ~ 2.5}", {}), ("{none ~ none}", {}), ("{missing ~ missing}", {}),
 ("{'x' ~ x}", dict(x=0.1)), ("{x ~ 'x'}", dict(x=[0.1, None])),
 ("{[missing]} {[missing, 1]}", {}),
 ("{[1,2]|join(',')} {['a','b']|join('-')} {[1.5, 2]|join(',')} {[]|join(',')} {[1]|join}", {}),
 ("{[1.5, 2.5]|join(' ')}", {}),
 ("{% set l = [1.0, 2.5] %}{ 'rgb: ' ~ l }", {}),
 ("{'{}'.format(1.5)} {'{}'.format([1,'a'])} {'{}-{}'.format(none, true)}", {}),
 ("{[1,2,3][1:]} {'abc'[::-1]} {(1,2,3)[:2]} {[1.5,2][:1]}", {}),
 ("{'a' + none}", {}), ("{'a' + 1}", {}), ("{1 + 'a'}", {}), ("{'a' + missing}", {}), ("{none + 'a'}", {}),
 ("{[1,2] + [3]} {[1.5] + [2]}", {}),
 ("{% for i in [1.0, 2] %}{i} {% endfor %}", {}),
 ("{% set x = 3.0 %}{% if true %}{x}{% endif %}", {}),
 ("{% set d = {'a': 0.1} %}{% for k, v in d.items() %}{k}={v};{% endfor %}", {}),
 ("{(1, 2.0)|string}", {}), ("{[none]|string}", {}), ("{[1.5]|first} {[0.5]|last}", {}),
 ("{{'a': 1}.keys()|list} {{'a': 1.5}.values()|list} {{'a': 1}.items()|list}", {}),
])

BULKS = []   # (name, comment, [templates], keep) ; keep(template, python_result) -> bool drops cases the engine cannot hold
def bulk(name, comment, templates, keep=None): BULKS.append((name, comment, templates, keep))

def render(t, g):
    try:
        return True, env.from_string(t).render(**g)
    except Exception as e:
        return False, '%s: %s' % (type(e).__name__, e)


import itertools, random

group('percent', 'str % value: printf-style formatting, the single value, tuple and dict forms and their exact errors', [
 ("{'x%s' % 'y'}", {}), ("{'%d' % 3}", {}), ("{'%s-%s' % ('a', 1)}", {}), ("{'%.3f mm' % 0.12345}", {}),
 ("{'%s' % 1.5} {'%s' % 1.0} {'%s' % 0.1} {'%s' % none} {'%s' % true} {'%s' % [1, 'a']} {'%s' % (1,)}", {}),
 ("{'%s' % ((1, 2),)} {'%s' % { 'a': 1 }} {'%r' % 'a'} {'%r' % \"it's\"} {'%r' % 1.5}", {}),
 ("{'%s' % x}", dict(x=0.30000000000000004)), ("{'%s %s' % (x, y)}", dict(x=1e16, y=1e-5)),
 ("{'%5.1f|%-8.3f|%+d|% d|%05d|%x|%X|%o|%#x|%e|%g|%c|%%' % (3.14159, 2.5, 3, 4, -42, 255, 255, 8, 255, 12345.678, 0.0001, 65)}", {}),
 ("{'%(a)s-%(b)d-%(a)s' % {'a': 'x', 'b': 2}}", {}), ("{'%(a)s' % d}", dict(d={'a': 1.5})),
 ("{'%(a)s' % {'b': 1}}", {}), ("{'%(a)s' % 1}", {}), ("{'%(a)s' % (1,)}", {}), ("{'%(a)s %s' % {'a': 1}}", {}),
 ("{'%s %s' % (1,)}", {}), ("{'%s' % (1, 2)}", {}), ("{'%s' % ()}", {}), ("{'abc' % ()}", {}), ("{'abc' % 1}", {}),
 ("{'abc' % {'a': 1}}", {}), ("{'' % []}", {}), ("{'abc' % 'x'}", {}), ("{'%s %s' % [1, 2]}", {}),
 ("{'%y' % 1}", {}), ("{'%' % ()}", {}), ("{'50%' % ()}", {}), ("{'%5.2' % 1}", {}), ("{'%z' % ()}", {}),
 ("{'%d' % 'a'} ", {}), ("{'%f' % 'a'}", {}), ("{'%f' % none}", {}), ("{'%x' % 1.5}", {}), ("{'%d' % none}", {}),
 ("{'%c' % 'ab'}", {}), ("{'%c' % 1.5}", {}), ("{'%c' % -1}", {}), ("{'%*s' % ('a', 5)}", {}), ("{'%*s' % (3,)}", {}),
 ("{'%*d|%-*d|%.*f' % (5, 3, 4, 2, 2, 3.14159)}", {}), ("{'%.*s' % (2, 'abcdef')}", {}),
 ("{'%s' % missing}", {}), ("{'[%s]' % missing}", {}), ("{'%d' % missing}", {}), ("{'abc' % missing}", {}),
 ("{'%d%%' % 50} {'100%%' % ()} {'%%s' % ()} {'%s%%' % 5}", {}),
 ("{'%5s|%-5s|%.1s|%5.1s|' % ('ab', 'cd', 'xyz', 'xyz')}", {}),
 ("{'%5s|%-5s|' % ('é', 'ü')} {'%.1s' % 'éa'} {'%c' % 233} {'%c' % 128512} {'%a' % 'é'}", {}),
 ("{'%05s' % 'ab'} {'%+s' % 'a'} {'%#s' % 'a'}", {}),
 ("{'%s' % x}", dict(x='%s')), ("{x % y}", dict(x='%d items', y=3)), ("{x % (y, z)}", dict(x='%s/%s', y='a', z=2.5)),
 ("{'%.2f' % x}", dict(x=1)), ("{'%.2f' % x}", dict(x=True)), ("{'%d' % x}", dict(x=True)), ("{'%s' % x}", dict(x=False)),
 ("{'%d' % x}", dict(x=1e20)), ("{'%d' % x}", dict(x=-3.9)), ("{'%d' % x}", dict(x=-0.5)), ("{'%i' % x}", dict(x=1e15)),
 ("{'%.3f' % 2.0005} {'%.2f' % 2.675} {'%.0f' % 0.5} {'%.0f' % 1.5} {'%.0f' % 2.5} {'%.1f' % 0.25} {'%.1f' % 0.35}", {}),
 ("{'%.0f' % -0.4} {'%.3f' % -1e-10} {'%f' % -0.0} {'%+f' % 0.0} {'%5.1f%%' % 99.55}", {}),
 ("{'%f' % 1e22} {'%.2f' % 1e22} {'%.20f' % 0.1} {'%.0f' % 1e300}", {}),
 ("{'%g' % 1e-5} {'%g' % 100000.0} {'%g' % 1e6} {'%G' % 1e-10} {'%#g' % 1.0} {'%.3g' % 1234.5} {'%g' % 0.0001} {'%g' % 123456789.0}", {}),
 ("{'%e' % 0} {'%E' % 0.000123} {'%.0e' % 12345} {'%e' % 1e100}", {}),
 ("{'%f' % x} {'%F' % x} {'%e' % x} {'%G' % x} {'%+f' % x} {'% f' % x} {'%10f|' % x} {'%-10f|' % x} {'%010f' % x}", dict(x=float('inf'))),
 ("{'%f' % x} {'%F' % x} {'%e' % x} {'%+f' % x} {'%08.1f' % x}", dict(x=float('-inf'))),
 ("{'%f' % x} {'%F' % x} {'%e' % x} {'%+f' % x} {'%-8f|' % x}", dict(x=float('nan'))),
 ("{'%d' % x}", dict(x=float('inf'))), ("{'%d' % x}", dict(x=float('nan'))),
 ("{'%x' % -255} {'%#x' % 0} {'%#o' % 0} {'%#o' % 8} {'%#X' % 255} {'%.3d' % 5} {'%05.3d' % -5} {'%.0d' % 0} {'%+.0d|' % 0} {'%#010x' % 255}", {}),
 ("{'%-05d|' % 3} {'%0-5d|' % 3} {'%- 5d|' % 3} {'% 5d' % 3} {'%+05d' % 3} {'%08d' % 3.9}", {}),
 ("{'%hd %ld %Lf' % (5, 5, 1.5)}", {}),
 ("{'%s' % 9007199254740993} {'%d' % 9007199254740993} {'%x' % 9007199254740993} {'%s' % -9223372036854775807}", {}),
 ("{'%(a)s %(b)5.1f|' % {'a': none, 'b': 2.25}}", {}), ("{'%()s' % {'': 7}} {'%(a(b))s' % {'a(b)': 5}}", {}),
 ("{'%(a)' % {'a': 1}}", {}), ("{'%(a' % {'a': 1}}", {}),
 ("{'%s|%s' % ('a', 'b')|upper}", {}), ("{'%s' % 'a' ~ 'b'}", {}), ("{'%s' % 1 + 1}", {}),
 ("{'%s'|format(1.5)} {'%s-%s'|format('a', 2)} {'%d%%'|format(5)} {'%(a)s'|format(a=1)} {'abc'|format}", {}),
 ("{'%s %s'|format(1)}", {}), ("{'%s'|format(1, 2)}", {}), ("{'%s'|format(1, a=2)}", {}), ("{x|format(1)}", dict(x=5)),
 ("{'%.3f'|format(x)}", dict(x=2.0)), ("{'%s'|format(none)} {'%s'|format([1, 2])} {'%s'|format((1, 2))}", {}),
])

group('numops', 'the operators on numbers follow Python: sign of %, floor division, true division, **, 64-bit exactness, zero division', [
 ("{(-7) % 3} {7 % (-3)} {(-7) % (-3)} {7 % 3} {0 % 5} {(-6) % 3} {6 % (-3)}", {}),
 ("{7.5 % 2} {(-7.5) % 2} {7.5 % (-2)} {(-7.5) % (-2)} {5 % 2.5} {(-0.0) % 5} {5 % 0.3} {1e300 % 7}", {}),
 ("{(-7) // 2} {7 // (-2)} {(-7) // (-2)} {7 // 2} {(-7) // 2.0} {7.5 // 2} {(-7.5) // 2} {0 // 3} {(-0.0) // 3}", {}),
 ("{7 / 2} {(-7) / 2} {6 / 3} {0 / 5} {1 / 3} {1e300 / 1e-300} {7 / 2.0} {2 ** 62 / 2}", {}),
 ("{1 % 0}", {}), ("{1 // 0}", {}), ("{1 / 0}", {}), ("{1.5 % 0}", {}), ("{1.5 // 0}", {}), ("{1.5 / 0}", {}), ("{1 % 0.0}", {}),
 ("{0.0 / 0}", {}), ("{x % y}", dict(x=5, y=0)), ("{x // y}", dict(x=5, y=0)), ("{x / y}", dict(x=5, y=0)),
 ("{x % y} {x // y} {x / y}", dict(x=7, y=-2)), ("{x % y} {x // y} {x / y}", dict(x=-7.5, y=2)),
 ("{true + true} {true * 5} {false - 1} {true / 2} {true % 2} {true // 1} {5 - true}", {}),
 ("{2 ** 3} {2 ** 0} {0 ** 0} {2 ** -1} {(-2) ** 3} {(-2) ** 2} {2 ** 0.5} {2.0 ** 2} {10 ** 15} {1 ** 100} {(-1) ** 101} {2 ** 62}", {}),
 ("{-2 ** 2} {2 ** 3 ** 2} {2 ** -2} {-2 ** -2} {2 * 3 ** 2} {2 ** 3 * 2} {-2 ** 2 ** 2}", {}),
 ("{0 ** -1}", {}), ("{0.0 ** -1}", {}), ("{10.0 ** 400}", {}), ("{2 ** 3 | string}", {}),
 ("{2 ** 3 is odd} {3 ** 2 is odd} {4 ** 0.5 == 2}", {}), ("{x ** y}", dict(x=3, y=4)), ("{x ** y}", dict(x=2.5, y=2)),
 ("{9223372036854775807 + 0} {9223372036854775807 - 1} {9223372036854775806 + 1} {-9223372036854775807 - 0}", {}),
 ("{9007199254740993 + 0} {9007199254740993 - 1} {9007199254740993 * 1} {9007199254740993 // 1} {9007199254740993 % 1000}", {}),
 ("{9007199254740993 > 9007199254740992} {9007199254740993 < 9007199254740992} {9007199254740993 == 9007199254740992}", {}),
 ("{1.5 + 1} {1 + 1.5} {1.5 * 2} {1.5 - 0.5} {0.1 * 3} {1e308 * 10} {-1e308 * 10}", {}),
 ("{1 < 2} {1 < 1.5} {2.5 >= 2} {1 <= 1.0} {true > false} {1 > true}", {}),
 ("{1_000 + 1} {1_0.5_0} {1_0e1_0}", {}),
 ("{'a' * 3} {3 * 'a'} {'a' * 0} {'a' * -1}", {}),
])

group('syntax', 'literals and trailing commas', [
 ("{1e-3} {1e3} {1E3} {1.5e-3} {1e+3} {2.5e2} {1e0} {0e0} {1e308} {1e-320} {1e999} {1e-999} {123e-7}", {}),
 ("{1e3 + 1} {1e3|int} {[1e1, 2e0]} {1e3 is float}", {}),
 ("{1 else 2}", {}),
 ("{('a', 'b',)|length} {(1,)} {(1,)|length} {(1, 2,)} {()} {()|length} {(1)} {((1,),)} {[()]} {(1,)[0]}", {}),
 ("{('a', 'b',)} {(1, 2,)|list}", {}),
 ("{[1, 2,]} {[1,]|length} { {'a': 1,} } { {'a': 1, 'b': 2,}|length } {'x'.upper(),}", {}),
 ("{[(1,), ()]} {((),)} {(((1,),),)} {(1,) + (2,)} {(1,) ~ 'a'}", {}),
 ("{% set t = (1,) %}{t} {t|length} {% set u = () %}{u} {u|length}", {}),
 ("{% set a, b = 1, 2 %}{a} {b}", {}), ("{% for x in (1, 2,) %}{x}{% endfor %}", {}), ("{% for x in () %}x{% else %}none{% endfor %}", {}),
 ("{('a' ~ 'b',)}", {}), ("{(1, 2,,)}", {}), ("{(,)}", {}), ("{[,]}", {}),
 ("{'a' ~ 1 + 2}", {}), ("{1 + 2 ~ 3}", {}), ("{'a' ~ 2 * 3} {'a' ~ 'b' ~ 'c'} {'a' + 'b' ~ 'c'} {'a' ~ 'b' + 'c'}", {}),
 ("{1 - 1 ~ 2}", {}), ("{'x' ~ 1 - 1}", {}),
])



group('filters', 'the int, float and round filters of Jinja2 2.11 (not Python round(): the filter passes a precision, a float stays a float)', [
 ("{2.5|round} {3.5|round} {1.5|round} {0.5|round} {-0.5|round} {-1.5|round} {(-2.5)|round} {0.49999999999999994|round}", {}),
 ("{1.25|round(1)} {2.675|round(2)} {0.125|round(2)} {0.375|round(2)} {1.005|round(2)} {5.055|round(2)} {2.5|round(0)}", {}),
 ("{123.456|round(-1)} {155.0|round(-1)} {145.0|round(-1)} {5.0|round(-1)} {4.9|round(-1)} {15.0|round(-1)} {25.0|round(-1)} {1234.5|round(-2)} {0.4|round(-1)} {-5.0|round(-1)} {-15.0|round(-1)}", {}),
 ("{5|round} {5|round(2)} {true|round} {false|round(1)} {15|round(-1)} {25|round(-1)} {35|round(-1)} {(-15)|round(-1)} {(-25)|round(-1)} {4|round(-1)} {5|round(-1)} {7|round(-5)}", {}),
 ("{x|round} {x|round(3)} {x|round(1)}", dict(x=1e16)), ("{x|round(2)}", dict(x=float('inf'))), ("{x|round(2)}", dict(x=float('nan'))),
 ("{x|round(2)} {x|round(400)} {x|round(-400)}", dict(x=-1.5e-5)), ("{x|round(2)} {x|round(-1)}", dict(x=-0.0)),
 ("{x|round(-1)} {x|round(-3)} {x|round(-2)}", dict(x=123456789.0)),
 ("{1.2|round(0, 'ceil')} {1.2|round(0, 'floor')} {-1.2|round(0, 'ceil')} {-1.2|round(0, 'floor')} {1.234|round(2, 'ceil')} {1.236|round(2, 'floor')} {5|round(1, 'ceil')} {5|round(0, 'floor')}", {}),
 ("{12.34|round(-1, 'ceil')} {12.34|round(-1, 'floor')} {1.5|round(method='ceil')} {1.5|round(precision=1, method='floor')} {true|round(0, 'ceil')}", {}),
 ("{1.5|round(1, 'nearest')}", {}), ("{1.5|round(1, none)}", {}), ("{1.5|round('a')}", {}), ("{'1.5'|round}", {}), ("{none|round}", {}), ("{missing|round}", {}), ("{[1]|round}", {}),
 ("{1.5|round(1.5)}", {}), ("{x|round(0, 'ceil')}", dict(x=float('inf'))), ("{x|round(0, 'floor')}", dict(x=float('nan'))),
 ("{'12'|int} {' 12 '|int} {'-12'|int} {'+7'|int} {'007'|int} {'1_000'|int} {'abc'|int} {''|int} {'1.5'|int} {'-1.5'|int} {'1e3'|int} {' 2.9 '|int}", {}),
 ("{'12'|int(7)} {'abc'|int(7)} {'abc'|int(default=7)} {'abc'|int(none)} {'abc'|int('x')} {''|int(-1)} {none|int(5)} {[1]|int(5)} {{'a': 1}|int(5)}", {}),
 ("{'ff'|int(0, 16)} {'0xff'|int(0, 16)} {'0xff'|int(0, 0)} {'0o17'|int(0, 0)} {'0b101'|int(0, 0)} {'101'|int(0, 2)} {'z'|int(0, 36)} {'12'|int(0, 8)} {'9'|int(0, 8)} {'010'|int(0, 0)} {'010'|int(0, 10)} {'00'|int(0, 0)} {'0x_ff'|int(0, 16)}", {}),
 ("{'12'|int(base=3)} {'12'|int(0, 1)} {'12'|int(0, 37)} {'12'|int(0, 0)}", {}),
 ("{1.9|int} {-1.9|int} {0.5|int} {-0.5|int} {true|int} {false|int} {5|int} {1e15|int} {x|int}", dict(x=-0.0)),
 ("{x|int}", dict(x=float('nan'))), ("{x|int}", dict(x=float('inf'))), ("{'inf'|int}", {}), ("{'nan'|int(9)}", {}), ("{'-inf'|int(9)}", {}),
 ("{missing|int}", {}), ("{missing|int(3)}", {}),
 ("{'1.5'|float} {'-1.5'|float} {' 2 '|float} {'1e3'|float} {'1E-3'|float} {'.5'|float} {'5.'|float} {'+1.5'|float} {'1_0.5_0'|float} {'0.1'|float}", {}),
 ("{'inf'|float} {'-inf'|float} {'Infinity'|float} {'nan'|float} {'-NaN'|float} {'1e999'|float} {'-1e999'|float}", {}),
 ("{'abc'|float} {''|float} {'1.5.2'|float} {'1__0'|float} {'_1'|float} {'1_'|float} {'0x10'|float} {'1e'|float} {'e5'|float} {'- 5'|float} {'1,5'|float} {'.'|float} {'+'|float}", {}),
 ("{'abc'|float(7)} {'abc'|float(default=1.5)} {none|float(2)} {[1]|float('d')} {''|float(none)} {5|float} {true|float} {false|float} {-0.0|float} {1.5|float}", {}),
 ("{none|float} {[1, 2]|float} {{'a': 1}|float}", {}), ("{missing|float}", {}), ("{missing|float(1.5)}", {}),
 ("{'12'|int + 1} {'3.7'|float * 2} {('5'|int) % 3} {'%.2f' % ('2.675'|float)} {'%d' % ('7'|int)}", {}),
])


group('undefined', "Jinja2's default Undefined, None and numbers as subscript targets, |default, and code-point indexing of str", [
 ("{missing}|{missing.x}", {}), ("{missing.x}", {}), ("{missing['x']}", {}), ("{missing[0]}", {}), ("{missing.x|default(1)}", {}),
 ("{missing.x.y}", {}), ("{missing()}", {}), ("{missing.x()}", {}), ("{params.X|default('2.5')}", {}), ("{(params.X|default('2.5'))|float|round(1)}", {}),
 ("{% set d = {'a': {}} %}{d.a.b}|{d['a']['b']}|{d.x|default('dflt')}|{d.a.b|default('dflt')}", {}),
 ("{% set d = {'a': {}} %}{d.a.b.c}", {}), ("{% set d = {'a': {}} %}{d.x.y|default(1)}", {}), ("{% set d = {'a': {}} %}{d.x.y is defined}", {}),
 ("{% set d = {'a': {}} %}{d.a.b is defined} {d.x is defined} {d.a is defined} {d.a is not defined}", {}),
 ("{d.x}|{d['x']}|{d.x|default('z')}", dict(d={'k': 1})), ("{d.k.x}", dict(d={'k': 1})), ("{d.k[0]}|{d.k['x']}", dict(d={'k': 1})),
 ("{none[0]}|{none['x']}|{none.x}|{5[0]}|{5.5.x}|{true[0]}|{(1,2)['a']}|{[1][none]}|{none.x|default('d')}", {}),
 ("{% set x = none %}{x[0]} {x.y} {x['y']|default('d')} {x is none}", {}), ("{% set x = none %}{x.y.z}", {}), ("{% set x = none %}{x[0][1]}", {}),
 ("{% set l = [1] %}{l.x}|{l['x']}|{l.0}|{l.1}|{l[1]}|{l[-1]}|{l[-2]}|{l[5]|default('d')}", {}),
 ("{% set s = 'ab' %}{s.x}|{s.0}|{s.1}|{s[5]}|{s[-1]}|{s[-3]}", {}),
 ("{'héllo'[1]} {'héllo'[-1]} {'héllo'[1:3]} {'héllo'[::-1]} {'日本語'[1]} {'日本語'[1:]} {'日本語'|length} {'日本語'[-1]} {'日本語'[:2]}", {}),
 ("{'abc'[5]}|{'abc'[-5]}|{'abc'[1:]}|{'abc'[:-1]}|{'abc'[::2]}|{'abc'[-2:]}|{'abc'[10:]}|{'abc'[::-1]}|{'abc'[-1:-4:-1]}", {}),
 ("{[1,2,3][::-1]} {[1,2,3][5]}|{[1,2,3][-1]} {[1,2,3][-4]}| {(1,2,3)[1:]} {[1,2,3][:2]} {[1,2,3][::2]} {[1,2,3][-2:]}", {}),
 ("{% for i in missing %}x{% endfor %}ok", {}), ("{% for i in none %}x{% endfor %}ok", {}), ("{missing|length} {missing|list} {missing|string|length} {missing|upper}x", {}),
 ("{missing + 1}", {}), ("{1 + missing}", {}), ("{missing < 1}", {}), ("{missing * 2}", {}), ("{-missing}", {}), ("{missing % 2}", {}), ("{missing ~ 1}", {}),
 ("{missing == missing} {missing == none} {missing != 1} {1 == missing} {missing is none} {none is none} {missing is defined} {missing is undefined}", {}),
 ("{missing and 1}|{missing or 'o'}|{not missing}|{1 and missing}|{0 or missing}x", {}),
 ("{% if missing %}y{% else %}n{% endif %} {% if not missing %}y{% else %}n{% endif %} {'a' if missing else 'b'}", {}),
 ("{[1,2][missing]}|{ {'a': 1}[missing] }", {}),
 ("{missing|default('d')} {none|default('d')} {''|default('d')} {''|default('d', true)} {0|default('d', true)} {false|default('d', true)} {none|default('d', true)} {[]|default('d', true)} {0|default('d')} {false|default('d')}", {}),
 ("{missing|default} {missing|default|length} {none|default} {missing|default(none)} {missing|default(boolean=true)}|{''|default(boolean=true)}|{missing|default(default_value='k')}|{0|default(default_value='k', boolean=true)}", {}),
 ("{missing|d('x')} {none|d('x')} {x|default('q')}", dict(x=0)), ("{missing|default('a', 'b', 'c')}", {}), ("{missing|default(foo='a')}", {}),
 ("{'a' in missing} {'a' not in missing} {missing in [1]} {missing not in [1]} {missing in {'a': 1}} {missing in [missing]} {1 in [1, missing]}", {}),
 ("{missing in 'abc'}", {}), ("{[missing, 1]|length} {[missing]|first}x {[missing]}", {}),
 ("{% for i in [1] %}{loop.previtem}|{loop.nextitem}|{loop.first}{% endfor %}", {}), ("{% for i in [1] %}{loop.previtem.x}{% endfor %}", {}),
 ("{loop.index}", {}), ("{loop.index|default('none')}", {}), ("{caller}", {}),
])


group('methods', 'methods of dict, list, tuple, str, float: what they RETURN (append gives None) and what they do to the shared value', [
 ("{% set d = {'k': 1} %}{% set _ = d.__setitem__('k', 2) %}{d} {d.__getitem__('k')} {d.__contains__('k')} {d.__contains__('z')} {d.__len__()}", {}),
 ("{% set d = {'k': 1} %}{d.__setitem__('n', [1])} {d} {d.__getitem__('z')}", {}),
 ("{% set d = {'a': 1, 'b': 2} %}{d.get('a')} {d.get('z')} {d.get('z', 5)} {d.get('z', none)} {d.get(1)} {d.get(1.5, 'x')} {d.get('a', 9)}", {}),
 ("{% set d = {1: 'i', 2.5: 'f', true: 'b'} %}{d.get(1)} {d.get(1.0)} {d.get(2.5)} {d.get(true)} {d}", {}),
 ("{% set d = {'a': 1, 'b': 2} %}{d.keys()|list} {d.values()|list} {d.items()|list} {d.keys()|length} {d.items()|first}", {}),
 ("{% set d = {'a': 1, 'b': 2} %}{% for k, v in d.items() %}{k}={v};{% endfor %}{% for k in d.keys() %}{k}{% endfor %}{% for v in d.values() %}{v}{% endfor %}", {}),
 ("{% set d = {'a': 1, 'b': 2, 'c': 3} %}{d.pop('b')} {d} {d.pop('z', 'dflt')} {d.pop('z', none)} {d.pop('a')} {d}", {}),
 ("{% set d = {'a': 1} %}{d.pop('z')}", {}), ("{% set d = {} %}{d.popitem()}", {}),
 ("{% set d = {'a': 1, 'b': 2} %}{d.popitem()} {d} {d.popitem()} {d}", {}),
 ("{% set d = {'a': 1} %}{d.update({'b': 2, 'a': 3})} {d} {d.update([('c', 4), ['d', 5]])} {d} {d.update(e=6)} {d} {d.update({'f': 7}, g=8)} {d}", {}),
 ("{% set d = {'a': 1} %}{d.update(5)}", {}), ("{% set d = {'a': 1} %}{d.update([1])}", {}), ("{% set d = {'a': 1} %}{d.update(d)} {d}", {}),
 ("{% set d = {'a': 1} %}{d.setdefault('a', 9)} {d.setdefault('b', 9)} {d.setdefault('c')} {d}", {}),
 ("{% set d = {'a': 1} %}{d.clear()} {d} {d|length}", {}), ("{% set d = {'a': [1]} %}{% set e = d.copy() %}{% set _ = e.__setitem__('b', 2) %}{d} {e}", {}),
 ("{% set d = {'a': 1, 'b': 2, 'c': 3} %}{% set _ = d.pop('a') %}{% set _ = d.__setitem__('a', 9) %}{d} {d.keys()|list} {d['c']} {d.get('a')}", {}),
 ("{% set d = {'a': 1} %}{% set _ = d.__delitem__('a') %}{d} {d.__delitem__('a')}", {}),
 ("{% set d = {'a': 1} %}{d.get([1])}", {}), ("{% set d = {'a': 1} %}{d.__setitem__([1], 2)}", {}), ("{% set d = {'a': 1} %}{d.get()}", {}), ("{% set d = {'a': 1} %}{d.get('a', 1, 2)}", {}),
 ("{% set d = {'items': 5, 'get': 6, 'x': 7} %}{d['items']} {d['get']} {d.x} {d['x']} {d.items|length}", {}),
 ("{% set d = {'min': 1, 'max': 2, 'first': 3, 'length': 4, 'list': 5, 'default': 6, 'string': 7, 'sum': 8} %}{d.min} {d.max} {d.first} {d.length} {d.list} {d.default} {d.string} {d.sum}", {}),
 ("{% set l = [3, 1, 2] %}{l.append(4)} {l} {l.extend([5, 6])} {l} {l.insert(0, 9)} {l} {l.insert(-1, 8)} {l} {l.insert(100, 7)} {l} {l.insert(-100, 0)} {l}", {}),
 ("{% set l = [3, 1, 2, 1] %}{l.pop()} {l} {l.pop(0)} {l} {l.pop(-1)} {l} {l.remove(1)} {l}", {}),
 ("{% set l = [] %}{l.pop()}", {}), ("{% set l = [1] %}{l.pop(5)}", {}), ("{% set l = [1] %}{l.remove(2)}", {}), ("{% set l = [1] %}{l.append()}", {}), ("{% set l = [1] %}{l.append(1, 2)}", {}),
 ("{% set l = [3, 1, 2, 1] %}{l.index(1)} {l.index(2)} {l.count(1)} {l.count(9)} {l.index(1, 2)} {l.index(1, -1)} {l.index(3, 0, 1)}", {}),
 ("{% set l = [1, 2] %}{l.index(9)}", {}), ("{% set l = [1, 2] %}{l.index(2, 0, 1)}", {}),
 ("{% set l = [3, 1, 2] %}{l.sort()} {l} {l.sort(reverse=true)} {l} {l.reverse()} {l}", {}),
 ("{% set l = ['b', 'a', 'C', 'ab'] %}{l.sort()} {l}", {}), ("{% set l = [2.5, 1, true, 0] %}{l.sort()} {l}", {}), ("{% set l = [[2, 1], [1, 5], [1, 2], [1]] %}{l.sort()} {l}", {}),
 ("{% set l = [(2, 1), (1, 5), (1, 2)] %}{l.sort(reverse=true)} {l}", {}), ("{% set l = [1, 'a'] %}{l.sort()}", {}), ("{% set l = [none, none] %}{l.sort()}", {}), ("{% set l = [1, 2] %}{l.sort(1)}", {}),
 ("{% set l = [3, 1, 2] %}{% set m = l.copy() %}{% set _ = m.append(0) %}{l} {m} {l.clear()} {l}", {}),
 ("{% set l = [1, 2, 3] %}{l.__getitem__(0)} {l.__getitem__(-1)} {l.__setitem__(1, 'x')} {l} {l.__contains__('x')} {l.__len__()} {l.__delitem__(0)} {l}", {}),
 ("{% set l = [1] %}{l.__getitem__(5)}", {}), ("{% set l = [1] %}{l.__setitem__(5, 1)}", {}),
 ("{% set l = [1, 2] %}{l.extend(l)} {l} {l.extend('ab')} {l} {l.extend({'k': 1})} {l}", {}), ("{% set l = [1] %}{l.extend(5)}", {}),
 ("{% set t = (1, 2, 1) %}{t.count(1)} {t.index(2)} {t.__getitem__(-1)} {t.__contains__(2)} {t.__len__()}", {}),
 ("{% set t = (1, 2) %}{t.append(3)}", {}), ("{% set t = (1, 2) %}{t.sort()}", {}), ("{% set t = (1, 2) %}{t.pop()}", {}), ("{% set t = (1, 2) %}{t.__setitem__(0, 1)}", {}),
 ("{% set l = [1] %}{l.first} {l.last} {l.length} {l.x}", {}), ("{% set l = [1, 2] %}{l.copy|length}", {}),
 ("{% set l = [] %}{% for i in range(3) %}{% set _ = l.append(i * 2) %}{% endfor %}{l} {l|sum}", {}),
 ("{% set ns = namespace(l=[]) %}{% set _ = ns.l.append(1) %}{% set _ = ns.l.append(2) %}{ns.l}", {}),
 ("{x.append(5)} {x}", dict(x=[1, 2])), ("{d.__setitem__('k', 2)} {d}", dict(d={'k': 1})), ("{d.pop('k')} {d}", dict(d={'k': 1, 'j': 2})),
 ("{(1.0).is_integer()} {(1.5).is_integer()} {x.is_integer()} {y.is_integer()} {(5).bit_length()} {(-256).bit_length()} {(0).bit_length()}", dict(x=float('inf'), y=-3.0)),
 ("{x.real} {x.imag} {y.real} {y.imag} {y.numerator} {y.denominator} {true.real}", dict(x=1.5, y=7)),
 ("{x.nosuch} {y.nosuch} {none.x} {true.x}|{x.append}", dict(x=1.5, y=7)),
])

group('strmethods', 'str methods: the results Python gives (split without a separator, find, ljust, ...)', [
 ("{'a,b,,c'.split(',')} {'a b  c'.split()} {'  a b  '.split()} {'a b c'.split(' ', 1)} {'a,b,c'.split(',', 0)} {''.split()} {''.split(',')} {'abc'.split('x')} {'a,b'.split(sep=',')} {'a,b,c'.split(',', maxsplit=1)}", {}),
 ("{' a  b c '.split(None, 1)} {'a b c'.split(None, 0)} {'a  b'.split(' ')} {'a--b'.split('--')} {'--a--'.split('--')} {'a\\tb\\nc'.split()} {'a\\u00a0b'.split()}", {}),
 ("{'a b c'.rsplit()} {'a b c'.rsplit(' ', 1)} {'a,b,c'.rsplit(',', 1)} {'a  b c '.rsplit(None, 1)} {'a--b--c'.rsplit('--', 1)} {''.rsplit(',')} {'abc'.rsplit('x', 5)}", {}),
 ("{''.split('')}", {}), ("{'a'.rsplit('')}", {}), ("{'a'.split(1)}", {}), ("{'a b'.split(none)} {'a b'.split(none, 1)}", {}),
 ("{'a\\nb\\r\\nc\\rd'.splitlines()} {'a\\nb\\n'.splitlines()} {'a\\nb\\n'.splitlines(true)} {''.splitlines()} {'a'.splitlines(keepends=true)}", {}),
 ("{'-'.join(['a', 'b', 'c'])} {''.join(['a', 'b'])} {','.join([])} {','.join(('x',))} {','.join('abc')} {','.join({'k': 1, 'j': 2})}", {}),
 ("{','.join([1, 2])}", {}), ("{','.join(5)}", {}), ("{','.join(['a', none])}", {}),
 ("{'  x  '.strip()} {'  x  '.lstrip()} {'  x  '.rstrip()} {'xxaxx'.strip('x')} {'xxaxx'.lstrip('x')} {'xxaxx'.rstrip('x')} {'abcba'.strip('ab')} {'x'.strip('')} {' x '.strip(none)} {'\\t\\nx\\r'.strip()}", {}),
 ("{'Hello'.upper()} {'Hello'.lower()} {'hello world'.title()} {'hELLO'.capitalize()} {'Hello'.swapcase()} {\"they're\".title()} {'3rd place'.title()} {'ab-cd ef_gh'.title()} {''.title()} {''.capitalize()}", {}),
 ("{'é'.upper()} {'É'.lower()} {'ß'.upper()} {'ÿ'.upper()} {'Привет'.upper()} {'ПРИВЕТ'.lower()} {'αβγ'.upper()} {'ΑΒΓΣ'.lower()} {'日本'.upper()} {'éa'.title()} {'éa'.capitalize()}", {}),
 ("{'aXbX'.replace('X', '-')} {'aaa'.replace('a', 'b', 2)} {'aaa'.replace('a', 'b', 0)} {'aaa'.replace('a', 'b', -1)} {'abc'.replace('', '-')} {'abc'.replace('', '-', 2)} {'abc'.replace('b', '')} {'abc'.replace('x', 'y')} {''.replace('', 'x')} {'aaa'.replace('aa', 'b')}", {}),
 ("{'abc'.replace('a')} {'abc'.replace(1, 2)}", {}),
 ("{'abc'.startswith('a')} {'abc'.startswith('bc')} {'abc'.startswith('')} {'abc'.startswith(('x', 'a'))} {'abc'.startswith('b', 1)} {'abc'.startswith('b', 2)} {'abc'.endswith('c')} {'abc'.endswith('b', 0, 2)} {'abc'.endswith(('x', 'bc'))} {'abc'.endswith('')} {'abc'.startswith('abcd')} {''.startswith('')}", {}),
 ("{'abc'.startswith(1)}", {}), ("{'abc'.startswith(['a'])}", {}),
 ("{'hello'.find('l')} {'hello'.rfind('l')} {'hello'.find('z')} {'hello'.find('')} {'hello'.rfind('')} {'hello'.find('l', 3)} {'hello'.find('l', -2)} {'hello'.find('h', 1)} {'hello'.find('lo', 0, 4)} {'hello'.find('e', 0, 2)} {'héllo'.find('l')} {'日本語'.find('語')} {'日本語'.rfind('本')}", {}),
 ("{'hello'.index('l')} {'hello'.rindex('l')} {'hello'.index('lo')} {'hello'.count('l')} {'hello'.count('ll')} {'hello'.count('')} {'hello'.count('z')} {'aaaa'.count('aa')} {'hello'.count('l', 3)} {'hello'.count('l', 0, 3)} {'日本語日'.count('日')}", {}),
 ("{'hello'.index('z')}", {}), ("{'hello'.rindex('z')}", {}), ("{'hello'.find(1)}", {}),
 ("{'5'.zfill(3)} {'-5'.zfill(4)} {'+5'.zfill(4)} {'abc'.zfill(2)} {''.zfill(2)} {'5'.zfill(0)} {'-'.zfill(3)} {'3.14'.zfill(6)}", {}),
 ("{'ab'.center(6)} {'ab'.center(7)} {'abc'.center(6)} {'ab'.center(6, '*')} {'ab'.center(1)} {'ab'.ljust(5)}| {'ab'.rjust(5)}| {'ab'.ljust(5, '.')} {'ab'.rjust(5, '0')} {'é'.center(5, '-')} {'ab'.center(7, 'x')}", {}),
 ("{'ab'.center(5, 'xy')}", {}), ("{'ab'.ljust('x')}", {}),
 ("{'a=b=c'.partition('=')} {'a=b=c'.rpartition('=')} {'abc'.partition('x')} {'abc'.rpartition('x')} {'a--b'.partition('--')} {''.partition('x')}", {}), ("{'a'.partition('')}", {}),
 ("{'123'.isdigit()} {'12a'.isdigit()} {''.isdigit()} {'abc'.isalpha()} {'ab1'.isalpha()} {'ab1'.isalnum()} {'ab_'.isalnum()} {' \\t'.isspace()} {''.isspace()} {'a b'.isspace()} {'ABC'.isupper()} {'AbC'.isupper()} {'123'.isupper()} {'abc'.islower()} {'aBc'.islower()} {'a1'.islower()} {''.islower()}", {}),
 ("{'abc'.isascii()} {'é'.isascii()} {''.isascii()} {'abc'.isidentifier()} {'1a'.isidentifier()} {'a_1'.isidentifier()} {''.isidentifier()} {'12'.isdecimal()} {'12'.isnumeric()} {'é'.isalpha()} {'日本'.isalpha()} {'Ωmega'.isupper()} {'ÉCOLE'.isupper()}", {}),
 ("{'abc'.nosuch} {'abc'.length} {'abc'.__len__()} {'abc'.__contains__('b')} {'abc'.__getitem__(1)} {'abc'.__getitem__(-1)}", {}), ("{'abc'.__getitem__(5)}", {}),
 ("{'abc'.upper(1)}", {}), ("{'abc'.strip(1)}", {}), ("{'abc'.zfill()}", {}),
 ("{% set s = 'a,b' %}{s.split(',')|length} {s.split(',')[0]} {s.split(',')|first} {s.split(',')|join('+')} {s.upper()|lower} {s.replace(',', ';')|upper}", {}),
 ("{% for p in 'k1=v1 k2=v2'.split() %}{p.split('=')[0]}:{p.split('=')[1]};{% endfor %}", {}),
 ("{x.split(',')} {x.strip()|length}", dict(x=' a,b ')),
 ("{'%s'.upper()} {'a'.upper() ~ 'b'.lower()} {'x'.join('abc')|upper}", {}),
])

group('format', "str.format and the format-string mini language ({}, {0}, {name}, !r, spec fill align sign # 0 width , _ .precision type)", [
 ("{'{}'.format(1)} {'{} {}'.format('a', 2.5)} {'{1} {0}'.format('a', 'b')} {'{0}{0}'.format('x')} {'{name}'.format(name='n')} {'{a}-{b}'.format(a=1, b=2)} {'{0}-{n}'.format('p', n='q')}", {}),
 ("{'{{}} {{{}}}'.format(5)} {'{{'.format()} {'}}'.format()} {'a{{b}}c'.format()} {''.format()} {'abc'.format(1, 2)} {'{}'.format(none)} {'{}'.format(true)} {'{}'.format([1, 'a'])} {'{}'.format({'k': 1.5})} {'{}'.format((1,))}", {}),
 ("{'{!r}'.format('a')} {'{!s}'.format('a')} {'{!a}'.format('é')} {'{!r:>6}'.format('a')} {'{!s:<4}|'.format(1)} {'{!r}'.format(1.5)} {'{!r}'.format(none)}", {}),
 ("{'{:5}|{:<5}|{:>5}|{:^5}|{:*^7}|{:->6}'.format('ab', 'ab', 'ab', 'ab', 'ab', 'ab')}", {}),
 ("{'{:5}|{:<5}|{:>5}|{:^5}|{:*^7}|{:0=6}'.format(12, 12, 12, 12, 12, 12)}", {}),
 ("{'{:.3}|{:.0}|{:.10}|{:5.2}|{:>8.3}'.format('abcdef', 'abc', 'abc', 'abcdef', 'abcdef')}", {}),
 ("{'{:d}|{:5d}|{:<5d}|{:^5d}|{:05d}|{:+d}|{: d}|{:+05d}|{:x}|{:X}|{:o}|{:b}|{:#x}|{:#X}|{:#o}|{:#b}|{:c}'.format(42, 42, 42, 42, 42, 42, 42, 42, 255, 255, 8, 5, 255, 255, 8, 5, 65)}", {}),
 ("{'{:d}|{:5d}|{:05d}|{:+d}|{:x}|{:#x}|{:b}|{:08b}|{:#010x}'.format(-42, -42, -42, -42, -255, -255, -5, -5, -255)}", {}),
 ("{'{:,}|{:,d}|{:_}|{:_d}|{:_x}|{:_b}|{:,}'.format(1234567, 1234567, 1234567, 1234567, 255, 5, -1234)}", {}),
 ("{'{:f}|{:.2f}|{:8.3f}|{:<8.3f}|{:^8.3f}|{:08.3f}|{:+.2f}|{: .2f}|{:.0f}|{:#.0f}|{:e}|{:.2e}|{:E}|{:g}|{:.3g}|{:G}|{:%}|{:.1%}|{:.0%}'.format(3.14159, 3.14159, 3.14159, 3.14159, 3.14159, 3.14159, 3.14159, 3.14159, 2.5, 3.0, 12345.678, 12345.678, 12345.678, 0.0001234, 1234.5, 1e-10, 0.256, 0.256, 0.256)}", {}),
 ("{'{:f}|{:.2f}|{:8.3f}|{:08.3f}|{:+.2f}|{:e}|{:g}|{:%}'.format(-3.14159, -3.14159, -3.14159, -3.14159, -3.14159, -3.14159, -3.14159, -0.5)}", {}),
 ("{'{}|{:}|{:5}|{:<5}|{:.3}|{:.1}|{:.10}|{:+}|{: }|{:010}'.format(1.5, 1.5, 1.5, 1.5, 3.14159, 3.14159, 3.14159, 1.5, 1.5, 1.5)}", {}),
 ("{'{}|{}|{}|{}|{}|{}|{}'.format(1e16, 1e-5, 0.1, 100.0, 1.0, -0.0, 123456789.123)}", {}),
 ("{'{:.3}|{:.3}|{:.3}|{:.3}|{:.3}|{:.5}'.format(1.0, 100.0, 1e16, 1234567.0, 0.0001234, 10.0)}", {}),
 ("{'{:f}|{:e}|{:g}|{:5}|{:010}|{:+f}|{:<8}|'.format(x, x, x, x, x, x, x)}", dict(x=float('inf'))),
 ("{'{:f}|{:e}|{:g}|{:5}|{:010}|{:+f}|{:%}'.format(x, x, x, x, x, x, x)}", dict(x=float('nan'))),
 ("{'{:d}|{:5}|{:05}|{:f}|{:.1f}|{:e}|{:x}|{}|{:s}'.format(true, true, true, true, true, true, true, true, 'x')}", {}),
 ("{'{:f}|{:.2f}|{:e}|{:g}|{:%}|{:8.2f}'.format(3, 3, 3, 3, 3, 3)}", {}),
 ("{'{:z}|{:z.1f}'.format(-0.0, -0.0)} {'{:5}|{:<5}|{:5}'.format(none, none, true)}", {}),
 ("{'{:5}'.format(none)}", {}), ("{'{:>5}'.format([1])}", {}), ("{'{:d}'.format('a')}", {}), ("{'{:d}'.format(1.5)}", {}), ("{'{:f}'.format('a')}", {}), ("{'{:s}'.format(1)}", {}),
 ("{'{:x}'.format(1.5)}", {}), ("{'{:.2d}'.format(5)}", {}), ("{'{:+}'.format('a')}", {}), ("{'{:#}'.format('a')}", {}), ("{'{:=5}'.format('a')}", {}), ("{'{:,}'.format('a')}", {}), ("{'{:,x}'.format(255)}", {}),
 ("{'{:q}'.format(1)}", {}), ("{'{:5.2.1}'.format(1)}", {}), ("{'{:.}'.format(1.5)}", {}), ("{'{:c}'.format(-1)}", {}), ("{'{:c}'.format(65.5)}", {}),
 ("{'{}'.format()}", {}), ("{'{0} {}'.format(1, 2)}", {}), ("{'{} {0}'.format(1, 2)}", {}), ("{'{x}'.format(y=1)}", {}), ("{'{1}'.format(1)}", {}), ("{'{'.format(1)}", {}), ("{'}'.format(1)}", {}), ("{'{!x}'.format(1)}", {}), ("{'{!r'.format(1)}", {}), ("{'{:'.format(1)}", {}),
 ("{'{0[0]}|{0[1]}|{1[k]}|{1[j]}'.format([1, 'a'], {'k': 1.5, 'j': 'z'})} {'{[0]}'.format('abc')} {'{0[1][0]}'.format([1, [7, 8]])} {'{d[k]}'.format(d={'k': 'v'})} {'{0[5]}'.format([1])}", {}),
 ("{'{0[x]}'.format([1])}", {}), ("{'{0[x]}'.format({'a': 1})}", {}), ("{'{0[1]}'.format({1: 'one'})}", {}), ("{'{0.real}|{0.imag}'.format(5)}", {}), ("{'{0.nosuch}'.format(5)}", {}),
 ("{'{:{}}|{:{}.{}f}|{:{w}}|{:{w}.{p}f}'.format('ab', 5, 3.14159, 8, 2, 'x', w=4, p=1)}", {}), ("{'{:{}{}}'.format('a', '>', 3)}", {}),
 ("{'{:>{}}'.format('ab', 5)} {'{:{}}'.format(1, '05')}", {}),
 ("{'%s=%d'|format('a', 5)} {'{}'.format('%s')} {'{}'.format('%')} {'100%'.format()}", {}),
 ("{'{} items, {:.2f} mm, {:>4}|'.format(3, 0.5, 'ab')} {'X{:.3f} Y{:.3f}'.format(1.0, 2.5)} {'T{}'.format(215)} {'{}C'.format(21.5)}", {}),
 ("{x.format(1)} {y.format(a=2)}", dict(x='n={}', y='{a}!')), ("{'{}'.format(x)} {'{}{}'.format(x, y)}", dict(x=0.30000000000000004, y=None)),
])

group('pprint', 'the pprint filter: pformat with width 80, wrapped dicts, lists and tuples, sorted keys', [
 ("{x|pprint}", dict(x={'b': 2, 'a': 1})), ("{x|pprint}", dict(x={})), ("{x|pprint}", dict(x=[])), ("{x|pprint}", dict(x=[1, 2.5, 'a', None, True])),
 ("{x|pprint}", dict(x='abc')), ("{x|pprint}", dict(x=5)), ("{x|pprint}", dict(x=None)), ("{x|pprint}", dict(x=1.5)),
 ("{(1,)|pprint} {(1, 2)|pprint} {()|pprint} {[(1,), {}]|pprint}", {}),
 ("{x|pprint}", dict(x={'name': 'a long value string number one', 'other': 'another quite long value string', 'third': 'the third string value', 'n': 1})),
 ("{x|pprint}", dict(x={'k%d' % i: i * 1.5 for i in range(30)})),
 ("{x|pprint}", dict(x=list(range(60)))), ("{x|pprint}", dict(x=[[i, i * 2] for i in range(25)])),
 ("{x|pprint}", dict(x={'a': list(range(40)), 'b': {'c': list(range(30)), 'd': 'x' * 50}, 'e': None})),
 ("{x|pprint}", dict(x='word ' * 40)), ("{x|pprint}", dict(x={'k': 'word ' * 30, 'j': 1})), ("{x|pprint}", dict(x=['word ' * 20, 'tail ' * 20])),
 ("{x|pprint}", dict(x='a\nb\n' * 20)), ("{x|pprint}", dict(x='x' * 100)), ("{x|pprint}", dict(x={'z': 1, 'y': {'b': 1, 'a': 2}, 'x': [3, 2, 1]})),
 ("{ {1: 'a', 2.5: 'b', 'c': 'd'}|pprint }", {}), ("{x|pprint|replace('\\n', '')|replace('  ', ' ')}", dict(x={'k%d' % i: i for i in range(40)})),
 ("{x|pprint}", dict(x={'travel_speed': 150.0, 'accel': 10000.0, 'extruder_temp': None, 'retract': 0.8, 'speed_factor': 1.0, 'extrude_factor': 1.0, 'absolute_extrude': False, 'absolute_coord': True, 'fan_speed': 0.0})),
 ("{missing|pprint} {[missing]|pprint}", {}), ("{x|pprint}", dict(x='it\'s "q"')), ("{x|pprint}", dict(x=['é', '日本', 'tab\t'])),
])

# ---- bulk tables: many templates each, run in a loop by the generated test ----
def _printf_templates():
    rnd = random.Random(20261126)
    flags = ['', '-', '+', ' ', '#', '0', '-0', '+0', ' 0', '#0', '+ ', '-+', '#-', '+#0']
    widths = ['', '1', '3', '8', '15']
    precs = ['', '.', '.0', '.1', '.3', '.8']
    ints = ['0', '5', '-5', '255', '-255', '1234567890123', 'true', 'false', '3.7', '-3.7', '1e20', '0.0', '-0.0', '2.5', '-0.5']
    reals = ['0.0', '-0.0', '1.5', '-1.5', '2.5', '0.5', '3.14159', '1e-10', '123456789.123', '1e22', '1e100', '5e-324',
             '1e999', '-1e999', '(1e999 - 1e999)', '0', '7', '-7', 'true', '0.1', '100000.0', '1e6', '0.0001', '0.00001234']
    texts = ['1', '1.5', "'abc'", "''", "'é'", "\"it's\"", "'a\\nb'", 'none', 'true', "[1, 'a']", '(1,)', "{'k': 1.5}", '1e16', '-0.0', "'%s'"]
    chars = ['65', "'x'", '128512', "'ab'", '1.5', "''", '0', '233', "'é'", '-1', '1114112', 'true']
    keyed = ["{'a': 1, 'b': 2.5, 'c': 'x'}", "{'a': 'q'}"]
    out = []
    def add(fmt, arg):
        out.append("{'%s' %% %s}" % (fmt, arg))
    for conv, vals in [('d', ints), ('i', ints), ('u', ints), ('x', ints), ('X', ints), ('o', ints),
                       ('e', reals), ('E', reals), ('f', reals), ('F', reals), ('g', reals), ('G', reals),
                       ('s', texts), ('r', texts), ('a', texts), ('c', chars)]:
        combos = [(f, w, pr) for f in flags for w in widths for pr in precs]
        rnd.shuffle(combos)
        for f, w, pr in combos[:60]:
            add('%' + f + w + pr + conv, rnd.choice(vals))
        for v in vals:                       # every value once with a plain and a decorated spec
            add('%' + conv, v)
            add('[%+10.3' + conv + ']', v)
            add('%-#8' + conv, v)
    for a in range(60):                      # tuples, widths from arguments, mixed conversions
        n = rnd.randint(0, 3)
        specs = [rnd.choice(['%d', '%5.1f', '%s', '%r', '%-4s|', '%x', '%c', '%*d', '%.*f', '%03d', '%+.2e', '%g']) for _ in range(n)]
        args = [rnd.choice(ints + texts[:6] + ['65', '3', '(2, 5)']) for _ in range(rnd.randint(0, 4))]
        out.append("{'%s' %% (%s)}" % (' '.join(specs), ', '.join(args) + (',' if len(args) == 1 else '')))
    for k in keyed:                          # dict forms
        for f in ['%(a)s', '%(a)d', '%(b)5.1f', '%(c)s', '%(a)s-%(a)s', '%(zz)s', '%(a)s %s', '%(a)*d', '%(a)', '%(a']:
            out.append("{'%s' %% %s}" % (f, k))
    return out

bulk('printf', "printf-style % formatting, specs sampled from flags x width x precision x conversion x value (seeded)", _printf_templates(),
     lambda t, ok, r: '\x00' not in r)   # a NUL (%c of 0) cannot be written in a C string literal

def _numop_templates():
    vals = ['0', '1', '-1', '7', '-7', '3', '-3', '2147483648', '4611686018427387904', '-4611686018427387904', '9007199254740992',
            '9223372036854775807', '(-9223372036854775807 - 1)', 'true', 'false',
            '0.0', '-0.0', '0.5', '-0.5', '2.5', '-2.5', '7.5', '1e-300', '1e300', '1e999', '(1e999 - 1e999)', '3.0']
    out = []
    for a in vals:
        for b in vals:
            for op in ['+', '-', '*', '/', '//', '%', '**', '<', '>=', '==']:
                if op == '**' and not ('.' in a or 'e' in a or '.' in b or 'e' in b) and abs(eval(b.replace('true', 'True').replace('false', 'False'))) > 200 and abs(eval(a.replace('true', 'True').replace('false', 'False'))) > 1:
                    continue                                     # Python would compute a number with billions of digits
                out.append('{(%s) %s (%s)}' % (a, op, b))
    return out

def _numop_keep(t, ok, r):
    if not ok: return True
    if 'j)' in r: return False                                   # complex result: the engine has no complex numbers
    try:
        if r.lstrip('-').isdigit() and not (-2**63 <= int(r) < 2**63): return False   # Python integers have no limit, the engine's are int64
    except ValueError:
        pass
    return True

bulk('numops', 'binary operators on numbers: every pair of 27 values with + - * / // % ** < >= ==', _numop_templates(), _numop_keep)


def _filter_templates():
    vals = ['0', '1', '-1', '7', '-7', '255', '12345', '2147483648', 'true', 'false', '0.0', '-0.0', '0.5', '-0.5', '1.5', '2.5', '-2.5', '3.5',
            '0.125', '2.675', '1.005', '123.456', '1e-5', '1e15', '1e16', '5e-324', '1.7976931348623157e308', '1e999', '-1e999', '(1e999 - 1e999)',
            "'0'", "'12'", "' 12 '", "'-12'", "'1_000'", "'0x1f'", "'1e3'", "'inf'", "'nan'", "'-inf'", "'abc'", "''", "'1.5'", "'+5'", "'1__0'", "'_1'", "'1_'", "'.5'", "'5.'", "'0b11'", "'1e'", "'e5'", "'- 5'", "'12abc'", "'2.5e-3'",
            'none', '[1]', "{'a': 1}", '(1, 2)', 'missing']
    forms = ['|int', '|int(7)', '|int(default=7)', '|int(0, 16)', '|int(0, 0)', '|int(0, 2)', '|float', '|float(7)', '|float(default=1.5)',
             '|round', '|round(1)', '|round(2)', '|round(3)', '|round(-1)', '|round(-2)', "|round(0, 'ceil')", "|round(1, 'floor')", "|round(2, 'ceil')", "|round(-1, 'floor')",
             "|round(method='ceil')", "|round(1, 'x')"]
    return ['{(%s)%s}' % (v, f) for v in vals for f in forms]

def _filter_keep(t, ok, r):
    if not ok: return True
    try:
        if r.lstrip('-').isdigit() and not (-2**63 <= int(r) < 2**63): return False
    except ValueError:
        pass
    return True

bulk('filters', 'int, float and round of 60 values with 21 argument forms', _filter_templates(), _filter_keep)

group('ordering', 'the sort, unique, min and max filters: case-insensitive by default, stable, Python ordering of tuples and lists, TypeError on mixed types', [
 ("{['b', 'B', 'a', 'A']|sort}", {}), ("{['b', 'B', 'a', 'A']|sort(reverse=true)}", {}), ("{['b', 'B', 'a', 'A']|sort(case_sensitive=true)}", {}),
 ("{['b', 'B', 'a', 'A']|sort(true)}", {}), ("{['b', 'B', 'a', 'A']|sort(true, true)}", {}),
 ("{['Zeta', 'alpha', 'Beta', 'gamma']|sort}", {}), ("{['x10', 'x9', 'X1', 'x2']|sort}", {}), ("{[]|sort} {['a']|sort} {['']|sort}", {}),
 ("{[3, 1, 2]|sort} {[3, 1, 2]|sort(reverse=true)} {[2.5, -1, 0, 10, -0.5]|sort} {[1e300, 1e-300, -1e300]|sort}", {}),
 ("{[true, false, true, 0, 1]|sort} {[1, 1.0, true]|sort}", {}),
 ("{(3, 1, 2)|sort} {(3, 1, 2)|sort|list}", {}),
 ("{[(2, 'a'), (1, 'b'), (1, 'a')]|sort}", {}), ("{[[2, 1], [1, 5], [1], []]|sort}", {}), ("{[[2, 1], [1, 5], [1], []]|sort(reverse=true)}", {}),
 ("{[['b', 'A'], ['a', 'z'], ['B']]|sort}", {}),
 ("{ {'b': 1, 'a': 2}.items()|sort }", {}), ("{ {'b': 1, 'a': 2}|sort }", {}), ("{'hello'|sort}", {}), ("{'cBa'|sort}", {}),
 ("{[1, 'a']|sort}", {}), ("{[none, 1]|sort}", {}), ("{[none, none]|sort}", {}), ("{[none]|sort}", {}), ("{[1]|sort} {['a']|sort}", {}),
 ("{[{'a': 1}, {'a': 2}]|sort}", {}), ("{[[1], (1,)]|sort}", {}), ("{[(1, 'a'), (1, 2)]|sort}", {}),
 ("{missing|sort}", {}), ("{[missing, missing]|sort}", {}),
 ("{x|sort(attribute='k')|map(attribute='v')|join}", dict(x=[{'k': i % 3, 'v': 'abcdefghijklmnopqrst'[i]} for i in range(20)])),
 ("{x|sort(attribute='k', reverse=true)|map(attribute='v')|join}", dict(x=[{'k': i % 3, 'v': 'abcdefghijklmnopqrst'[i]} for i in range(20)])),
 ("{x|sort(attribute='k')|map(attribute='v')|join}", dict(x=[{'k': i % 2, 'v': chr(97 + i % 26)} for i in range(200)])),
 ("{x|sort(attribute='k', reverse=true)|map(attribute='v')|join}", dict(x=[{'k': i % 2, 'v': chr(97 + i % 26)} for i in range(200)])),
 ("{x|sort(attribute='n')|map(attribute='n')|join(',')}", dict(x=[{'n': 'b'}, {'n': 'B'}, {'n': 'a'}, {'n': 'A'}])),
 ("{x|sort(attribute='n', case_sensitive=true)|map(attribute='n')|join(',')}", dict(x=[{'n': 'b'}, {'n': 'B'}, {'n': 'a'}, {'n': 'A'}])),
 ("{x|sort(attribute='a.b')|map(attribute='a.b')|join(',')}", dict(x=[{'a': {'b': 3}}, {'a': {'b': 1}}, {'a': {'b': 2}}])),
 ("{x|sort(attribute='1')|join(' ')}", dict(x=[[1, 'z'], [2, 'a'], [3, 'm']])),
 ("{x|sort(attribute=0)|join(' ')}", dict(x=[[3, 'z'], [2, 'a'], [1, 'm']])),
 ("{x|sort(attribute='k')|length}", dict(x=[{'k': 1}, {'j': 2}])), ("{x|sort(attribute='k')|length}", dict(x=[{'k': 1}])),
 ("{x|sort(attribute='k')|length}", dict(x=[{'j': 1}, {'j': 2}])),
 ("{x|sort(wrong=1)}", dict(x=[1])),
 ("{['b', 'B', 'a', 'A']|unique|list}", {}), ("{['b', 'B', 'a', 'A']|unique(case_sensitive=true)|list}", {}), ("{['b', 'B', 'a', 'A']|unique(true)|list}", {}),
 ("{[1, 1.0, true, 2, 2.0]|unique|list}", {}), ("{[3, 1, 3, 2, 1]|unique|list}", {}), ("{[]|unique|list} {['x']|unique|list}", {}),
 ("{[none, none, 1]|unique|list}", {}), ("{[(1, 2), (1, 2), (2, 1)]|unique|list}", {}), ("{[(1, 'A'), (1, 'a')]|unique|list}", {}),
 ("{[[1], [1]]|unique|list}", {}), ("{[{'a': 1}]|unique|list}", {}), ("{[(1, [2])]|unique|list}", {}), ("{'abAB'|unique|list}", {}),
 ("{[missing, missing]|unique|list|length}", {}),
 ("{x|unique(attribute='k')|map(attribute='v')|join}", dict(x=[{'k': 'a', 'v': '1'}, {'k': 'A', 'v': '2'}, {'k': 'b', 'v': '3'}, {'k': 'a', 'v': '4'}])),
 ("{x|unique(attribute='k', case_sensitive=true)|map(attribute='v')|join}", dict(x=[{'k': 'a', 'v': '1'}, {'k': 'A', 'v': '2'}, {'k': 'b', 'v': '3'}, {'k': 'a', 'v': '4'}])),
 ("{['b', 'A']|max} {['a', 'B']|max} {['a', 'B']|min} {['b', 'A']|min}", {}), ("{['a', 'B']|max(case_sensitive=true)} {['a', 'B']|min(true)}", {}),
 ("{[[1], [2]]|max} {[[1], [2]]|min} {[(1, 'b'), (1, 'a')]|min} {[[1, 2], [1, 2, 0]]|max}", {}),
 ("{[1, 5, 3]|max} {[1, 5, 3]|min} {[-1.5, -2, 0]|min} {[1, 1.0]|max} {[1.0, 1]|max} {[1, 1.0]|min} {[true, 1]|max}", {}),
 ("{[]|max} [{[]|min}] {[7]|max} {[none]|max} {[none]|min}", {}), ("{[1, 'a']|max}", {}), ("{[none, 1]|min}", {}), ("{[{'a': 1}, {'a': 2}]|max}", {}),
 ("{'hello'|max} {'hello'|min} { {'b': 1, 'a': 2}|min } { {'b': 1, 'a': 2}|max } {(4, 9, 2)|max}", {}),
 ("{x|max(attribute='k')|string} {x|min(attribute='k')|string}", dict(x=[{'k': 2, 'n': 'a'}, {'k': 2, 'n': 'b'}, {'k': 1, 'n': 'c'}, {'k': 1, 'n': 'd'}])),
 ("{x|max(attribute='k')} {x|min(attribute='k')}", dict(x=[{'k': 'a'}, {'k': 'B'}])),
 ("{x|max(attribute='k', case_sensitive=true)} {x|min(attribute='k', case_sensitive=true)}", dict(x=[{'k': 'a'}, {'k': 'B'}])),
 ("{x|max(attribute='n')|string}", dict(x=[{'n': 1.5}, {'n': 2}, {'n': -3}])),
 ("{x|max(attribute='k')}", dict(x=[{'j': 1}, {'j': 2}])),
 ("{x|max(attribute='k')}", dict(x=[{'j': 1}])),
 ("{x|max(wrong=1)}", dict(x=[1])),
 ("{x|sort(attribute='a,b')|map(attribute='n')|join}", dict(x=[{'a': 2, 'b': 'x', 'n': '1'}, {'a': 1, 'b': 'y', 'n': '2'}, {'a': 1, 'b': 'X', 'n': '3'}, {'a': 2, 'b': 'a', 'n': '4'}])),
 ("{x|sort(attribute='a,b', reverse=true)|map(attribute='n')|join}", dict(x=[{'a': 2, 'b': 'x', 'n': '1'}, {'a': 1, 'b': 'y', 'n': '2'}, {'a': 1, 'b': 'X', 'n': '3'}, {'a': 2, 'b': 'a', 'n': '4'}])),
 ("{x|max(attribute='a,b')|string}", dict(x=[{'a': 1, 'a,b': 5}, {'a': 2, 'a,b': 3}])),
 ("{x|sort(attribute='p.0')|map(attribute='n')|join}", dict(x=[{'p': [3], 'n': 'a'}, {'p': [1], 'n': 'b'}, {'p': [2], 'n': 'c'}])),
])

group('itemfilters', 'join, map, selectattr and sum over any item: str() of each item, dotted attribute paths, any iterable', [
 ("{[1, none, 'a', 2.5, true, [1], (2, 3), {'k': 1}]|join(',')}", {}), ("{[]|join(',')} [{['x']|join(',')}] {[1, 2]|join}", {}),
 ("{'abc'|join('-')} { {'b': 1, 'a': 2}|join(',') } {(1, 2, 3)|join(1)}", {}), ("{[1, 2]|join(none)} {missing|join(',')|length} {[missing, 1]|join('|')}", {}),
 ("{x|join(', ', attribute='a.b')}", dict(x=[{'a': {'b': 1}}, {'a': {'b': 'z'}}])), ("{x|join(',', 'k')}", dict(x=[{'k': 1}, {'k': 2}])),
 ("{x|join(',', 'k')}", dict(x=[{'k': 1}, {'j': 2}])), ("{x|join(',', 0)}", dict(x=[[7, 8], [9]])), ("{x|join(',', '1')}", dict(x=[[7, 8], [9, 5]])),
 ("{x|map(attribute='a.b')|list}", dict(x=[{'a': {'b': 1}}, {'a': {'b': 2}}])), ("{x|map(attribute='a.b', default=0)|list}", dict(x=[{'a': {'b': 1}}, {'a': {}}, {}])),
 ("{x|map(attribute='a.b', default='d')|list}", dict(x=[{'a': {'b': 1}}, {'a': {}}, {}])),
 ("{x|map(attribute='p.1')|list}", dict(x=[{'p': [1, 2]}, {'p': [3, 4]}])),
 ("{x|selectattr('a.b')|list} {x|rejectattr('a.b')|list}", dict(x=[{'a': {'b': 1}}, {'a': {'b': 0}}])),
 ("{x|selectattr('a.b', 'equalto', 2)|list}", dict(x=[{'a': {'b': 2}}, {'a': {'b': 0}}])),
 ("{x|sum(attribute='a.b')} {x|sum(attribute='a.b', start=10)}", dict(x=[{'a': {'b': 1}}, {'a': {'b': 2.5}}])),
])

group('pyops', 'operators and tests on any value: list and tuple ordering and equality, repetition, unary signs, in, the comparison tests, even/odd on floats', [
 ("{[1, 2] < [1, 3]} {(1, 2) < (1, 3)} {(1, 2) <= (1, 2)} {[1, 2] > [1]} {[1, 2] >= [1, 3]} {[] < [1]} {[[1]] < [[2]]} {[1.5] < [2]}", {}),
 ("{[1] < (1,)}", {}), ("{[1, 'a'] < [1, 2]}", {}), ("{[1, 'a'] < [2, 2]}", {}), ("{1 < 'a'}", {}), ("{'a' < 1}", {}), ("{none < 1}", {}), ("{missing < 1}", {}),
 ("{[none] < [none]} {[none] <= [none]}", {}), ("{[none] < [1]}", {}), ("{[{'a': 1}] < [{'a': 1}]} {[{'a': 1}] <= [{'a': 1}]}", {}),
 ("{[1, {'a': 1}] == [1, {'a': 1}]} {[1.0] == [1]} {(1, 2) == [1, 2]} { {'a': 1} == {'a': 1.0} } {none == none} {'a' == 1} {[1, 2] != [1, 2]} {(1, [2]) == (1, [2])}", {}),
 ("{true == 1} {1.0 == 1} {[true] == [1]} {'a' != 'b'} { {'a': 1} == {'b': 1} } { {} == {} } {[] == ()} {none == false}", {}),
 ("{[1] * 3} {3 * [1, 2]} {'ab' * 2} {2 * 'ab'} {true * 'ab'} {[1] * 0} {[1] * -1} {(1, 2) * 2} {'a' * 0} {[] * 5} {[[1]] * 2}", {}),
 ("{1.5 * 'a'}", {}), ("{[1] * 1.0}", {}), ("{[1] * [2]}", {}), ("{missing + 1}", {}), ("{1 + missing}", {}), ("{none + 1}", {}), ("{none < none}", {}),
 ("{(-true)} {(-false)} {(+true)} {(+1.5)} {(-0.0)} {(-(-5))} {(-2.5)} {(+3)} {(-(1 > 0))}", {}), ("{(-'a')}", {}), ("{(-none)}", {}), ("{(+none)}", {}), ("{(+[1])}", {}),
 ("{(-missing)}", {}), ("{(+missing)}", {}),
 ("{[1, 2] in [[1, 2]]} {[1, 2] not in [[1, 2]]} {(1, 2) in [(1, 2)]} {[1] in [[2]]} {1 in [1.0]} {true in [1]} {'a' in {'a': 1}} {(1, 2) in {(1, 2): 1}} {[1, 2] in [(1, 2)]}", {}),
 ("{[1] in {'a': 1}}", {}), ("{[1] in 'a'}", {}), ("{1 in 'a'}", {}),
 ("{true is number} {false is number} {1 is number} {1.5 is number} {'a' is number} {none is number} {[] is number}", {}),
 ("{3 is eq(3)} {3 is ne(3)} {3 is lt(4)} {3 is gt(4)} {3 is le(3)} {3 is ge(4)} {3 is lessthan(4)} {3 is greaterthan(4)} {3 is equalto(3)} {3 is eq 3} {3 is le 2} {3 is ge 3}", {}),
 ("{'a' is lt('b')} {[1] is lt([2])} {(1, 2) is ge((1, 2))} {1.5 is le(1.5)} {[1] is eq([1.0])} {none is eq(none)} {'a' is ne(1)}", {}),
 ("{'a' is lt(1)}", {}), ("{none is le(1)}", {}), ("{missing is lt(1)}", {}),
 ("{4 is even} {3 is even} {4.0 is even} {1.5 is even} {3 is odd} {3.0 is odd} {true is odd} {true is even} {0 is even} {(-3) is odd} {(-4) is even} {2.5 is odd}", {}),
 ("{9 is divisibleby 3} {9 is divisibleby 2} {9.0 is divisibleby 3} {7.5 is divisibleby 2.5} {0 is divisibleby 5} {(-9) is divisibleby 3} {true is divisibleby 1}", {}),
 ("{'a' is even}", {}), ("{3 is divisibleby 0}", {}), ("{none is odd}", {}),
 ("{'abc' is lower} {'aBc' is lower} {'ABC' is upper} {'Abc' is upper} {'a1' is lower} {'1' is lower} {'1' is upper} {'' is lower} {'' is upper} {1 is lower} {none is lower} {'ä' is lower} {'a b' is lower}", {}),
 ("{-0.0|abs} {(-0.0)|abs} {(-5)|abs} {(-2.5)|abs} {5|abs} {0|abs} {true|abs} {false|abs} {x|abs} {y|abs} {z|abs}", dict(x=-1e300, y=1e-300, z=-0.0)),
 ("{'a'|abs}", {}), ("{none|abs}", {}), ("{missing|abs}", {}), ("{[1]|abs}", {}),
 ("{'hello-world'|title} {'ab1cd'|title} {'  x  y'|title} {'a(b)c[d]e{f}g<h'|title} {''|title} {'x_y z'|title} {1|title} {none|title} {'HELLO wORLD'|title} {'it\\'s a dog'|title}", {}),
 ("{'ÀB-cd'|title} {'élan vital'|title} {'a\tb\nc'|title} {'x--y'|title} {'1st 2nd'|title} {'a.b c.d'|title} {[1, 'a']|title}", {}),
 ("{'a/b'|title} {'don`t'|title} {'o\'neil mc-donald'|title}", {}),
])

group('macros', 'macro calls: a missing argument is Undefined, defaults, keyword arguments, TypeError for a surplus or unknown argument', [
 ("{% macro m(a, b=2) %}{a}-{b}{% endmacro %}{m()}", {}), ("{% macro m(a, b=2) %}{a}-{b}{% endmacro %}{m(1)} {m(b=5)} {m(1, 3)} {m(a=1, b=3)} {m(b=1, a=2)}", {}),
 ("{% macro m(a, b=2) %}{a}-{b}{% endmacro %}{m(1, 2, 3)}", {}), ("{% macro m(a, b=2) %}{a}-{b}{% endmacro %}{m(c=1)}", {}),
 ("{% macro m(a, b=2) %}{a}-{b}{% endmacro %}{m(1, a=2)}", {}), ("{% macro m() %}x{% endmacro %}{m()}", {}), ("{% macro m() %}x{% endmacro %}{m(1)}", {}),
 ("{% macro m(a) %}{a is defined}{% endmacro %}{m()} {m(none)} {m(0)}", {}), ("{% macro m(a, b=[a]) %}{b}{% endmacro %}{m(1)} {m(1, 2)}", {}),
 ("{% macro m(a) %}{caller(a)}{% endmacro %}{% call(v) m(3) %}[{v}]{% endcall %}", {}),
 ("{% macro m(a, b, c) %}{a}{b}{c}{% endmacro %}{m(1, c=3)}", {}), ("{% macro m(a, b, c=3) %}[{a}][{b}][{c}]{% endmacro %}{m(1)} {m(c=0, a=1, b=2)}", {}),
 ("{% macro m(a=1, b=a + 1) %}{a} {b}{% endmacro %}{m()} {m(5)} {m(b=0)}", {}),
 ("{% macro m(a) %}{a|default('d')}{% endmacro %}{m()} {m('x')}", {}),
])

group('strings', 'a str as an iterable (for, list, first, last, reverse, map), the replace filter with a count, expandtabs, removeprefix, removesuffix, casefold, istitle', [
 ("{'abc'|list}", {}),
 ("{ {'b': 1, 'a': 2}|list }", {}),
 ('{(1, 2)|list}', {}),
 ('{missing|list}', {}),
 ('{5|list}', {}),
 ('{none|list}', {}),
 ("{'abc'|first}", {}),
 ("{'abc'|last}", {}),
 ("{ {'b': 1, 'a': 2}|first }", {}),
 ("{ {'b': 1, 'a': 2}|last }", {}),
 ("{''|first}", {}),
 ("{''|last}", {}),
 ('{(1, 2)|first}', {}),
 ('{(1, 2)|last}', {}),
 ('{[]|last}', {}),
 ('{5|first}', {}),
 ("{'abc'|reverse}", {}),
 ("{'abc'|reverse|list}", {}),
 ('{[1, 2]|reverse|list}', {}),
 ('{(1, 2)|reverse|list}', {}),
 ("{ {'a': 1, 'b': 2}|reverse|list }", {}),
 ('{5|reverse}', {}),
 ("{'abc'|length}", {}),
 ("{ {'a': 1}|length }", {}),
 ('{(1, 2)|length}', {}),
 ('{5|length}', {}),
 ('{missing|length}', {}),
 ('{none|length}', {}),
 ("{'abc'|map('upper')|list}", {}),
 ("{'ab'|select('lower')|list}", {}),
 ("{'ab'|sum}", {}),
 ('{[1, 2]|sum}', {}),
 ("{ {'a': 1}|map('upper')|list }", {}),
 ("{ {'a': 1, 'b': 2}|select|list }", {}),
 ("{% for c in 'abc' %}{c}.{% endfor %} {% for c in 'abc' %}{loop.index}{% endfor %} {% for c in '' %}x{% else %}empty{% endfor %} {% for k in {'a': 1} %}{k}{% endfor %} {% for c in 5 %}x{% endfor %} {% for c in none %}x{% endfor %}", {}),
 ("{'a-b'|replace('-', '+', 1)}", {}),
 ("{'a-b-c'|replace('-', '+', 1)}", {}),
 ("{'a-b-c'|replace('-', '+')}", {}),
 ("{'a-b-c'|replace('-', '+', 0)}", {}),
 ("{'a-b-c'|replace('-', '+', 5)}", {}),
 ("{'aaa'|replace('a', 'b', -1)}", {}),
 ("{'abc'|replace('', '-')}", {}),
 ("{'abc'|replace('', '-', 2)}", {}),
 ("{'abc'|replace('b', '')}", {}),
 ("{'a-b-c'.replace('-', '+', 1)}", {}),
 ("{'a-b-c'.replace('-', '+', -1)}", {}),
 ("{'a-b-c'.replace('-', '+')}", {}),
 ("{'a\\tb'.expandtabs(4)}", {}),
 ("{'a\\tb\\tc'.expandtabs()}", {}),
 ("{'ab\\tc\\n\\td'.expandtabs(2)}", {}),
 ("{'x\\ty'.expandtabs(0)}", {}),
 ("{'abc'.removeprefix('a')}", {}),
 ("{'abc'.removeprefix('x')}", {}),
 ("{'abc'.removesuffix('c')}", {}),
 ("{'abc'.removesuffix('')}", {}),
 ("{'ABC'.casefold()}", {}),
 ("{'ẞ'.casefold()}", {}),
 ("{'Ab Cd'.istitle()}", {}),
 ("{'ab cd'.istitle()}", {}),
 ("{'Ab cD'.istitle()}", {}),
 ("{''.istitle()}", {}),
 ("{'A1B'.istitle()}", {}),
 ("{'Ab-Cd'.istitle()}", {}),
])

group('filters2', 'the center, truncate, escape, urlencode, batch, slice, groupby, attr and dictsort filters as Jinja2 2.11 defines them', [
 ("{'ab'|center(6)}", {}),
 ("{'ab'|center}", {}),
 ("{'ab'|center(width=5)}", {}),
 ('{5|center(4)}', {}),
 ("{'abc'|center(2)}", {}),
 ("{'abcdef'|truncate(4)}", {}),
 ("{'abcdefghij'|truncate(8)}", {}),
 ("{'abc def ghi jkl mno pqr stu vwx yz'|truncate(10)}", {}),
 ("{'abc def ghi jkl mno pqr stu vwx yz'|truncate(10, true)}", {}),
 ("{'abc def ghi jkl mno pqr stu vwx yz'|truncate(10, false, '!!')}", {}),
 ("{'abc def ghi jkl mno pqr stu vwx yz'|truncate(10, leeway=0)}", {}),
 ("{'abcdefghijklmnopqrstuvwxyz'|truncate(10, leeway=0)}", {}),
 ("{''|truncate(0)}", {}),
 ("{'short'|truncate(3)}", {}),
 ("{'abc def'|truncate(1)}", {}),
 ("{'x'|truncate(255)}", {}),
 ('{5|truncate(3)}', {}),
 ("{'abcdefghijkl'|truncate(2, leeway=0)}", {}),
 ('{\'<a href="x">&\\\'</a>\'|escape}', {}),
 ("{'<a>'|e}", {}),
 ('{5|e}', {}),
 ('{none|e}', {}),
 ('{missing|e}', {}),
 ("{[1, '<']|e}", {}),
 ("{''|e}", {}),
 ("{'x'|urlencode}", {}),
 ("{'a b'|urlencode}", {}),
 ("{'a/b?c=d&e'|urlencode}", {}),
 ("{'é~_.-'|urlencode}", {}),
 ('{5|urlencode}', {}),
 ("{ {'a b': 'c d', 'e': 1}|urlencode }", {}),
 ("{[('a', 1), ('b c', 'd')]|urlencode}", {}),
 ('{[1, 2]|urlencode}', {}),
 ('{none|urlencode}', {}),
 ("{''|urlencode}", {}),
 ("{'100%'|urlencode}", {}),
 ('{[1,2,3,4]|batch(2)|list}', {}),
 ('{[1,2,3,4,5]|batch(2)|list}', {}),
 ("{[1,2,3,4,5]|batch(2, 'x')|list}", {}),
 ("{[1,2,3,4]|batch(2, 'x')|list}", {}),
 ('{[]|batch(2)|list}', {}),
 ('{[1]|batch(3, 0)|list}', {}),
 ("{'abcde'|batch(2)|list}", {}),
 ('{[1,2,3]|batch(linecount=2)|list}', {}),
 ('{[1,2,3]|batch(1)|list}', {}),
 ('{[1,2,3,4]|slice(2)|list}', {}),
 ('{[1,2,3,4,5]|slice(2)|list}', {}),
 ("{[1,2,3,4,5]|slice(3, 'x')|list}", {}),
 ('{[1,2,3,4]|slice(3)|list}', {}),
 ('{[]|slice(2)|list}', {}),
 ('{[1]|slice(3)|list}', {}),
 ('{[1,2,3]|slice(1)|list}', {}),
 ('{[1,2,3]|slice(5)|list}', {}),
 ('{[1,2,3,4,5,6,7]|slice(3, 0)|list}', {}),
 ("{[{'a':1},{'a':2},{'a':1}]|groupby('a')|list}", {}),
 ("{[{'a':'x'},{'a':'y'},{'a':'x'}]|groupby('a')|list}", {}),
 ("{[{'a':{'b':2}},{'a':{'b':1}}]|groupby('a.b')|list}", {}),
 ("{[]|groupby('a')|list}", {}),
 ("{[{'a':'B'},{'a':'a'}]|groupby('a')|list}", {}),
 ("{[{'a':1.0},{'a':1},{'a':true}]|groupby('a')|list}", {}),
 ("{% for k, items in [{'a':1,'n':'p'},{'a':2,'n':'q'},{'a':1,'n':'r'}]|groupby('a') %}{k}:{items|map(attribute='n')|join(',')};{% endfor %}", {}),
 ("{[{'a':1},{'b':2}]|groupby('a')|list}", {}),
 ("{[{'a':None},{'a':1}]|groupby('a')|list}", {}),
 ("{[1,2,3]|attr('0')}", {}),
 ("{ {'a': 1}|attr('a') }", {}),
 ("{ {'a': 1}|attr('b') is defined }", {}),
 ("{5|attr('real')}", {}),
 ("{[1]|attr('append') is defined}", {}),
 ('{5|attr(1)}', {}),
 ("{ {'b': 1, 'a': 2}|dictsort }", {}),
 ("{ {'b': 1, 'a': 2}|dictsort(by='value') }", {}),
 ("{ {'b': 2, 'a': 2, 'c': 1}|dictsort(by='value') }", {}),
 ("{ {'b': 1, 'A': 2, 'a': 3}|dictsort }", {}),
 ("{ {'b': 1, 'A': 2, 'a': 3}|dictsort(true) }", {}),
 ("{ {'b': 1, 'a': 2}|dictsort(reverse=true) }", {}),
 ("{ {'b': 1, 'a': 2}|dictsort(false, 'value', true) }", {}),
 ('{ {}|dictsort }', {}),
 ("{ {'b': 1, 'a': 2}|dictsort(by='x') }", {}),
 ('{[1]|dictsort}', {}),
 ('{5|dictsort}', {}),
 ("{% for k, v in {'b': 1, 'a': 2}|dictsort %}{k}={v},{% endfor %}", {}),
 ("{ {'b': 'X', 'a': 'y'}|dictsort(by='value') }", {}),
 ("{ {'b': 'X', 'a': 'y'}|dictsort(true, 'value') }", {}),
 ("{ {1: 'a', 2: 'b'}|dictsort }", {}),
 ("{ {'a': 1, 2: 'b'}|dictsort }", {}),
])

group('raw', '{% raw %} is literal text, with the whitespace control of Jinja2', [
 ("{% raw %}{x} {% if %}{% endraw %}", {}), ("a {% raw %}{x}{% endraw %} b", {}), ("{% raw %}{% endraw %}x", {}),
 ("a  {%- raw %}  {x}  {% endraw -%}  b", {}), ("a {% raw -%}  {x}  {%- endraw %} b", {}), ("{% raw %}x{%endraw%}{% raw %}y{% endraw %}", {}),
 ("{% raw %}a {% endraw x %} b{% endraw %}", {}), ("{% raw %}no end", {}), ("{% endraw %}", {}),
 ("x {% raw %}{{ '{' }}{% endraw %}{1+1}", {}), ("{% set a = 1 %}{% raw %}{a}{% endraw %}{a}", {}),
 ("line1\n{% raw %}\n{x}\n{% endraw %}\nline2", {}), ("{% for i in [1, 2] %}{% raw %}{i}{% endraw %}{i}{% endfor %}", {}),
 ("a\n  {%- raw %}\n  {x}\n{%- endraw %}\nb", {}), ("{% raw %}{#{% endraw %}", {}), ("{%raw%}{%endraw%}", {}),
 ("{% if true %}{% raw %}{x}{% endraw %}{% endif %}", {}), ("{% raw %}  {% endraw %}|", {}),
 ("a {%+ if true %} b {% endif %}", {}), ("x  {%+ raw %}y{% endraw %}", {}), ("x\n  {%+ if true %}y{% endif %}", {}), ("{%+ set a = 1 %}{a}", {}),
])

group('filters3','wordcount, striptags, filesizeformat, safe, forceescape, tojson as Jinja2 writes it (sorted keys, ASCII, html-safe), upper/lower/capitalize beyond ASCII, loop.cycle', [
 ("{'élan'|capitalize}", {}),
 ("{'ÄB'|lower}", {}),
 ("{'äb'|upper}", {}),
 ('{5|capitalize}', {}),
 ('{none|upper}', {}),
 ('{missing|lower}', {}),
 ("{''|capitalize}", {}),
 ("{'ßa'|upper}", {}),
 ("{'hELLO wORLD'|capitalize}", {}),
 ("{'<b>a</b> <i>x</i>'|striptags}", {}),
 ("{'a  b\\n c'|wordcount}", {}),
 ("{''|wordcount}", {}),
 ("{'a-b c'|wordcount}", {}),
 ("{'_x1 y_z'|wordcount}", {}),
 ("{'é è'|wordcount}", {}),
 ('{5|wordcount}', {}),
 ('{none|wordcount}', {}),
 ("{'<p>a &amp; b</p><!-- c --> d'|striptags}", {}),
 ("{'a &lt; b &#39;x&#x27;'|striptags}", {}),
 ("{'<a'|striptags}", {}),
 ("{' '|striptags}", {}),
 ('{5|striptags}', {}),
 ('{1|filesizeformat}', {}),
 ('{1000|filesizeformat}', {}),
 ('{1024|filesizeformat(true)}', {}),
 ('{1500000|filesizeformat}', {}),
 ('{0|filesizeformat}', {}),
 ('{123456789|filesizeformat(true)}', {}),
 ("{'a'|filesizeformat}", {}),
 ('{999|filesizeformat}', {}),
 ('{1001|filesizeformat}', {}),
 ("{'2000'|filesizeformat}", {}),
 ('{1.5|filesizeformat}', {}),
 ('{1e30|filesizeformat}', {}),
 ('{1e27|filesizeformat}', {}),
 ('{(-5)|filesizeformat}', {}),
 ('{true|filesizeformat}', {}),
 ('{1023|filesizeformat(true)}', {}),
 ('{10240|filesizeformat(binary=true)}', {}),
 ('{1536|filesizeformat(true)}', {}),
 ("{'<'|forceescape}", {}),
 ('{[1]|safe}', {}),
 ('{5|safe}', {}),
 ('{none|safe}', {}),
 ("{'a'|safe}", {}),
 ("{'é'|tojson}", {}),
 ("{'<'|tojson}", {}),
 ("{'a&b\\'c>'|tojson}", {}),
 ('{none|tojson}', {}),
 ('{1.0|tojson}', {}),
 ('{\'a"b\'|tojson}', {}),
 ("{ {'b':1,'a':2}|tojson }", {}),
 ("{ {'b':[1,{'z':1,'y':2}],'a':2}|tojson }", {}),
 ('{[1,2]|tojson(2)}', {}),
 ("{ {'a':1}|tojson(indent=2) }", {}),
 ('{[]|tojson(2)}', {}),
 ('{ {}|tojson(2)}', {}),
 ('{[1,[2]]|tojson(4)}', {}),
 ('{[1,[2]]|tojson(none)}', {}),
 ('{true|tojson}', {}),
 ("{'\\n\\t\\\\'|tojson}", {}),
 ('{1e100|tojson}', {}),
 ('{(1,2)|tojson}', {}),
 ("{'😀'|tojson}", {}),
 ('{x|tojson}', {}),
 ('{1.5e-7|tojson}', {}),
 ("{% for i in [1,2,3,4] %}{loop.cycle('a','b','c')}{% endfor %} {% for i in [1,2] %}{loop.cycle(1)}{% endfor %} {% for i in [1,2] %}{loop.cycle()}{% endfor %} {% for i in [3,4] %}{loop.previtem}{loop.nextitem}{% endfor %}", {}),
 ('{% for i in [1,2,3] %}{loop.previtem is defined}{loop.nextitem is defined}{% endfor %}', {}),
 ('{missing|tojson}', {}),
 ('{[1, missing]|tojson}', {}),
 ("{ {'a': missing}|tojson }", {}),
 ("{[1, {'a': [missing]}]|tojson}", {}),
])

HEAD = r'''// SPDX-License-Identifier: GPL-3.0-only
// GENERATED by host/tools/kjinja_gen_py_tests.py, do not edit. Every expected string is what real Jinja2 2.11.3 on CPython
// prints for the template with jinja2.Environment('{%', '%}', '{', '}') (Klipper's environment); a KJ_ERR is a template
// that raises in Python. Regenerate: host/tools/ratos_oracle/.venv/bin/python host/tools/kjinja_gen_py_tests.py
#include <kjinja/kjinja.h>

#include <cmath>
#include <string>

#include "check.h"

namespace {
std::string RP(const std::string& t, const jinja::value& g) {
    KjResult r = kj_render(t, g);
    return r.ok ? r.out : "<<ERROR: " + r.error + ">>";
}
}  // namespace

#define KJP(id, T, G, E) do { std::string got_ = RP(T, G); std::string exp_ = (E); CHECK(got_ == exp_); \
    if (got_ != exp_) printf("   %s\n   template [%s]\n   got      [%s]\n   expected [%s]\n", id, std::string(T).c_str(), \
                             got_.c_str(), exp_.c_str()); } while (0)
#define KJP_ERR(id, T, G) do { KjResult r_ = kj_render(T, G); CHECK(!r_.ok); \
    if (r_.ok) printf("   %s\n   template [%s] must fail in Python, kjinja rendered [%s]\n", id, std::string(T).c_str(), r_.out.c_str()); } while (0)

void test_kjinja_py_bulk();

void test_kjinja_py() {
    test_kjinja_py_bulk();
'''

def main():
    only = os.environ.get('KJ_ONLY')   # e.g. KJ_ONLY=repr,syntax: generate just those groups (for bisecting a history)
    out = [HEAD]
    n_ok = n_err = 0
    for name, comment, cases in GROUPS:
        if only and name not in only.split(','): continue
        out.append('    // ---- %s: %s\n' % (name, comment))
        for i, (t, g) in enumerate(cases):
            ok, r = render(t, copy.deepcopy(g))   # a template may change its globals: the C++ side gets the original
            cid = '%s%03d' % (name, i)
            if ok:
                out.append('    KJP("%s", %s, %s, %s);\n' % (cid, esc(t), cpp(g) if g else 'kj_obj({})', esc(r)))
                n_ok += 1
            else:
                out.append('    // python: %s\n    KJP_ERR("%s", %s, %s);\n' % (r.replace('\n', ' ')[:150], cid, esc(t), cpp(g) if g else 'kj_obj({})'))
                n_err += 1
    out.append('}\n')
    nb = 0
    for name, comment, templates, keep in BULKS:
        if only and name not in only.split(','): continue
        rows = []
        for t in templates:
            ok, r = render(t, {})
            if keep and not keep(t, ok, r): continue
            rows.append('    {%s, %s, %s},\n' % (esc(t), esc(r) if ok else 'R"KJ()KJ"', 'true' if ok else 'false'))
        nb += len(rows)
        out.append('\n// %s: %s\nstatic const struct { const char* t; const char* e; bool ok; } BULK_%s[] = {\n%s};\n' % (name, comment, name, ''.join(rows)))
        out.append('static void run_bulk_%s() {\n    for (const auto& c : BULK_%s) {\n        KjResult r = kj_render(c.t, kj_obj({}));\n        const bool good = c.ok ? (r.ok && r.out == c.e) : !r.ok;\n        CHECK(good);\n        if (!good) printf("   bulk %s\\n   template [%%s]\\n   expected [%%s%%s]\\n   got      [%%s]\\n", c.t, c.ok ? "" : "<error> ", c.e, r.ok ? r.out.c_str() : ("<<ERROR: " + r.error + ">>").c_str());\n    }\n}\n' % (name, name, name))
    out.append('\nvoid test_kjinja_py_bulk() {\n' + ''.join('    run_bulk_%s();\n' % b[0] for b in BULKS if not only or b[0] in only.split(',')) + '}\n')
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'test', 'test_kjinja_py.cpp')
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(''.join(out))
    print('%d value cases, %d must-fail cases, %d bulk rows' % (n_ok, n_err, nb))

main()
