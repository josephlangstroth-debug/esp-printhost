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
    # control characters (\r, \f, ...) and the Unicode line separators do not survive a raw string literal in every compiler:
    # (and the bidirectional controls, which GCC rejects under -Werror) go out as a normal literal with fixed-width octal escapes
    if any((ord(c) < 32 and c not in '\n\t') or ord(c) == 127 or c in '\x85\u2028\u2029\u061c\u200e\u200f\u202a\u202b\u202c\u202d\u202e\u2066\u2067\u2068\u2069' for c in s):
        out = []
        for b in s.encode('utf-8'):
            ch = chr(b)
            if 32 <= b < 127 and ch not in '"\\?': out.append(ch)
            else: out.append('\\%03o' % b)
        return '"%s"' % ''.join(out)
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

# ---- probe round 2 (independent testers' findings, each with its neighbours) ----------------------------------------
_nb = dict(n=2)
group('powfold', "a literal base that Jinja2 folds to a negative number is written without parentheses: (-b) ** n with a run-time exponent is -(b ** n)", [
 (r"{% for i in range(4) %}{(-1) ** i} {% endfor %}", {}),
 (r"{% for i in range(6) %}{(-2) ** i} {% endfor %}", {}),
 (r"{% macro p(n) %}{(-2) ** n}{% endmacro %}{p(2)} {p(3)} {p(0)} {p(-1)}", {}),
 (r"{% set n = 2 %}{(-3) ** n < 0} {(-3) ** n}", {}),
 ("{(-1) ** (params|length)}", dict(params={'N': 4})),
 ("{(-2) ** n}", dict(n=2)), ("{(-2) ** n}", dict(n=3)), ("{(-2) ** n}", dict(n=0)), ("{(-2) ** n}", dict(n=-1)), ("{(-2) ** n}", dict(n=-2)),
 ("{(-2) ** n}", dict(n=2.5)), ("{(-2) ** n}", dict(n=0.5)), ("{(-2) ** n}", dict(n=2.0)), ("{(-2) ** n}", dict(n=True)), ("{(-2) ** n}", dict(n=False)),
 ("{(-0.5) ** n}", dict(n=-2)), ("{(-0.5) ** n}", dict(n=3)), ("{(-2.5) ** n}", dict(n=2)), ("{(-1.5e3) ** n}", dict(n=2)),
 ("{(-0.0) ** n}", dict(n=2)), ("{(-0.0) ** n}", dict(n=0)), ("{(-0.0) ** n}", dict(n=-1)), ("{(-0) ** n}", dict(n=2)), ("{(0.0) ** n}", dict(n=2)),
 ("{(- 2) ** n}", dict(n=2)), ("{(0-2) ** n}", dict(n=2)), ("{(1-3) ** n}", dict(n=2)), ("{(-2+0) ** n}", dict(n=2)), ("{(-true) ** n}", dict(n=2)),
 ("{('-2'|int) ** n}", dict(n=2)), ("{(-2 ** n)}", dict(n=2)), ("{(-2) * 1 ** n}", dict(n=2)), ("{(2 - 4) ** n}", dict(n=3)), ("{(-6 // 3) ** n}", dict(n=2)),
 ("{(-(2)) ** n}", dict(n=2)), ("{(-(-2)) ** n}", dict(n=2)), ("{(-2|abs) ** n}", dict(n=2)), ("{((-2)|abs) ** n}", dict(n=2)),
 ("{(-2 if true else 3) ** n}", dict(n=2)), ("{(3 if false else -2) ** n}", dict(n=2)), ("{(-2 if m else 3) ** n}", dict(n=2, m=True)),
 ("{(-2 if true else m) ** n}", dict(n=2)), ("{(m if true else -2) ** n}", dict(n=2, m=-2)),
 ("{(-2 and -3) ** n}", dict(n=2)), ("{(0 or -3) ** n}", dict(n=2)), ("{(-2 and m) ** n}", dict(n=2, m=-3)), ("{(0 and m) ** n}", dict(n=2, m=-3)),
 ("{(-5 % 3) ** n}", dict(n=2)), ("{((-2, 3)|first) ** n}", dict(n=2)), ("{([-2, 3]|first) ** n}", dict(n=2)), ("{([-2, 3][0]) ** n}", dict(n=2)),
 ("{(-2|string|int) ** n}", dict(n=2)), ("{(-2|float) ** n}", dict(n=2)), ("{(-2.5|round) ** n}", dict(n=2)), ("{(-7|int) ** n}", dict(n=2)),
 ("{(-2) ** n ** 2}", dict(n=2)), ("{(-2) ** n ** m}", dict(n=2, m=2)), ("{n ** (-2) ** m}", dict(n=2, m=2)), ("{(-2) ** n * 3} {3 * (-2) ** n} {1 + (-2) ** n}", dict(n=2)),
 ("{(-2) ** (1 + 1)} {(-2) ** (-2)} {(-2) ** 2} {(-2) ** 0} {(-1.5) ** 2} {(-8) ** (0 - 1)}", {}),
 ("{(-2) ** (n - n + 2)}", dict(n=2)), ("{(-2) ** (n|int)}", dict(n='3')), ("{(-2) ** (n|float)}", dict(n='3')),
 ("{(-2) ** n}", dict(n=None)), ("{(-2) ** n}", dict(n='2')), ("{(-2) ** missing}", {}),
 ("{(-2) ** n}", dict(n=62)), ("{(-2) ** n}", dict(n=1000.0)),
 ("{b ** n}", dict(b=-2, n=2)), ("{(-b) ** n}", dict(b=2, n=2)), ("{(b - 4) ** n}", dict(b=2, n=2)), ("{(-b * 1) ** n}", dict(b=2, n=2)),
 ("{% set b = -2 %}{b ** n}", dict(n=2)), ("{% set b = (-2) %}{(b) ** n}", dict(n=2)),
 ("{(-2) ** n}", dict(n=1e308)), ("{(-1) ** n}", dict(n=1e308)), ("{(-1) ** n}", dict(n=float('inf'))), ("{(-1) ** n}", dict(n=float('nan'))),
 ("{(-2) ** n}", dict(n=float('inf'))), ("{(-2) ** n}", dict(n=float('-inf'))), ("{(-0.5) ** n}", dict(n=float('inf'))),
 ("{(-1) ** (i % 2)}", dict(i=7)), ("{[1, 2, 3]|map('abs')|list} {(-1) ** i * 5}", dict(i=3)),
 ("{% for i in range(3) %}{% set s = (-1) ** i %}{s * 10} {% endfor %}", {}),
 ("{% for d in [-1, 1] %}{(-1) ** d} {% endfor %}", {}),
])

group('floatspecial', "pow with infinities and nan as CPython's float_pow does, and the comparison tests le/ge with nan", [
 ("{x ** y}", dict(x=0.0, y=float('-inf'))), ("{x ** y}", dict(x=0.0, y=float('inf'))), ("{x ** y}", dict(x=float('-inf'), y=2.5)), ("{x ** y}", dict(x=float('-inf'), y=3)),
 ("{x ** y}", dict(x=float('-inf'), y=-3)), ("{x ** y}", dict(x=float('inf'), y=-2)), ("{x ** y}", dict(x=float('inf'), y=0.5)), ("{x ** y}", dict(x=-1.0, y=float('nan'))),
 ("{x ** y}", dict(x=1.0, y=float('nan'))), ("{x ** y}", dict(x=float('nan'), y=0)), ("{x ** y}", dict(x=float('nan'), y=2)), ("{x ** y}", dict(x=-1.0, y=float('inf'))),
 ("{x ** y}", dict(x=0.5, y=float('inf'))), ("{x ** y}", dict(x=2.0, y=float('-inf'))), ("{x ** y}", dict(x=0.0, y=-1)), ("{x ** y}", dict(x=-0.0, y=3)), ("{x ** y}", dict(x=-0.0, y=2)),
 ("{x ** y}", dict(x=-2.0, y=3)), ("{x ** y}", dict(x=-1e308, y=3.0)), ("{x ** y}", dict(x=10.0, y=400)),
 ("{x is le 1} {x is ge 1} {x is lt 1} {x is gt 1} {x is eq x} {x is ne x}", dict(x=float('nan'))),
 ("{1 is le x} {1 is ge x} {x is ge x} {x is le x}", dict(x=float('nan'))),
 ("{x <= 1} {x >= 1} {x < 1} {x > 1} {x == x} {x != x}", dict(x=float('nan'))),
 ("{1 is le 1} {1 is le 2} {2 is le 1} {1 is ge 1.0} {1.5 is le 2} {true is le 1}", {}),
 ("{(x is le 1)|string}", dict(x=float('-inf'))), ("{'a' is le 'b'} {[1] is ge [1]} {[1, 2] is le [1, 3]}", {}),
 ("{[1, 2, 3]|sum / 0 if false else 1}", {}),
])

_big = 9007199254740993
group('bigint', "an int above 2**53 is converted to the nearest double, and ints and floats compare exactly", [
 ("{9007199254740993 + 0.0}", {}), ("{9007199254740993|float}", {}), ("{10000000000000001 * 1.5}", {}), ("{123456789012345678 / 7}", {}), ("{'%f' % 9007199254740993}", {}),
 ("{[9007199254740993, 1.5]|sum}", {}), ("{10000000000000001|float}", {}), ("{9223372036854775806|float}", {}), ("{9223372036854775807 + 0.0}", {}),
 ("{-9223372036854775807 - 1.0}", {}), ("{x + 0.0}", dict(x=1700000000123456789)), ("{x * 1.0}", dict(x=123456789012345678)), ("{x / 2}", dict(x=123456789012345678)),
 ("{x // 2.0} {x % 7.0}", dict(x=123456789012345678)), ("{'%.0f' % x} {'%e' % x} {'%g' % x}", dict(x=123456789012345678)), ("{'{:.0f}'.format(x)} {'{:e}'.format(x)} {'{:.3}'.format(x + 0.0)}", dict(x=123456789012345678)),
 ("{x|float} {x|float|int} {x|round(2)} {(x + 0.5)|int}", dict(x=1700000000123456789)), ("{x|round(-3)}", dict(x=1700000000123456789)),
 ("{9007199254740993 == 9007199254740993.0} {9007199254740993 == 9007199254740992.0} {9007199254740992 == 9007199254740992.0} {9223372036854775807 == 9223372036854775807.0}", {}),
 ("{9223372036854775807 < 9223372036854775808.0} {9223372036854775807 > 9223372036854775808.0} {9223372036854775807 <= 9223372036854775808.0} {9007199254740993 < 9007199254740994.0}", {}),
 ("{9007199254740993 > 9007199254740992.0} {9007199254740993 >= 9007199254740992.0} {9007199254740992.0 < 9007199254740993} {9007199254740992.0 >= 9007199254740993}", {}),
 ("{[9007199254740993, 9007199254740994.0]|max} {[9007199254740993, 9007199254740992.0]|min} {[9007199254740993, 9007199254740992.0]|sort}", {}),
 ("{9223372036854775807 in [9223372036854775807.0]} {9007199254740993 in [9007199254740992.0, 9007199254740993]}", {}),
 ("{'9223372036854775807'|float == '9223372036854775807'|int} {'9007199254740993'|float == 9007199254740993}", {}),
 ("{9007199254740993 is eq 9007199254740993.0} {9007199254740993 is ne 9007199254740992.0} {9007199254740993 is gt 9007199254740992.0}", {}),
 ("{ {9007199254740993: 'a'}[9007199254740992.0] }", {}), ("{ {9007199254740992.0: 'a'}[9007199254740992] }", {}),
 ("{[9007199254740993, 9007199254740992.0, 9007199254740992]|unique|list}", {}),
 ("{x == y} {x < y} {x > y}", dict(x=9007199254740993, y=9007199254740992.0)), ("{x == y} {x < y} {x > y}", dict(x=-9223372036854775807, y=-9.223372036854776e18)),
 ("{x == y} {x < y} {x > y} {x == x}", dict(x=9007199254740993, y=float('nan'))), ("{1 == 1.0} {2 < 2.5} {-1 > -1.5} {0 == -0.0} {1 == true} {1.0 == true}", {}),
 ("{[9007199254740992, 1]|sum}", {}), ("{[9007199254740992, 9007199254740993]|sum}", {}), ("{[4611686018427387904, 4611686018427387903]|sum}", {}), ("{[(-4611686018427387904), (-4611686018427387904)]|sum}", {}),
 ("{[1, 2, 3]|sum} {[1.5, 2]|sum} {[]|sum} {[1, 2]|sum(start=10)} {[0.5]|sum(start=1)} {[2**40, 2**40]|sum}", {}),
 ("{[9007199254740992, 1, 1]|sum}", {}), ("{[9223372036854775806, 1]|sum}", {}),
 ("{x|round(2, 'floor')} {x|round(0, 'ceil')} {x|round(19, 'floor')} {x|round(22, 'ceil')} {x|round(-3, 'floor')} {x|round(-3, 'ceil')}", dict(x=123456789012345678)),
 ("{x|round(2, 'floor')} {x|round(0, 'ceil')} {x|round(5, 'floor')}", dict(x=9007199254740993)), ("{x|round(1, 'floor')} {x|round(3, 'ceil')} {x|round(19, 'floor')} {x|round(22, 'ceil')}", dict(x=5)),
 ("{x|round(19, 'floor')} {x|round(20, 'ceil')} {x|round(22, 'floor')} {x|round(-5, 'ceil')}", dict(x=3.14159)),
 ("{x|round(2, 'floor')} {x|round(2, 'ceil')} {x|round(1, 'floor')} {x|round(-1, 'ceil')}", dict(x=1e300)), ("{x|round(0, 'floor')} {x|round(0, 'ceil')}", dict(x=1.7976931348623157e308)),
 ("{x|round(2)} {x|round(0)} {x|round(-2)}", dict(x=123456789012345678)), ("{x|round(2, 'floor')}", dict(x=True)),
])

group('sumfilter', "Python's sum(): bool is int, any start, attribute, errors", [
 ("{[1, true]|sum}", {}), ("{[3 > 2, 1 > 2]|sum}", {}), ("{[true, true, false]|sum}", {}), ("{[true]|sum}", {}), ("{[false]|sum}", {}), ("{[true, 1.5]|sum}", {}), ("{[1.5, true]|sum}", {}),
 ("{[true, true]|sum(start=true)}", {}), ("{[]|sum(start=true)}", {}), ("{[true]|sum(start=0.5)}", {}),
 ("{% set c = [true, false, true] %}{c|sum} {c|sum(start=2)}", {}), ("{[1, 2]|map('int')|sum}", {}), ("{[true, false]|map('int')|sum}", {}),
 ("{[]|sum(start=none)}", {}), ("{[[1, 2], [3, 4]]|sum(start=[])}", {}), ("{[[1], [2]]|sum([])}", {}), ("{[(1, 2), (3,)]|sum(start=())}", {}), ("{[[1, 2], [3, 4]]|sum}", {}),
 ("{[1, none]|sum}", {}), ("{[1, 'a']|sum}", {}), ("{['a', 'b']|sum}", {}), ("{['a', 'b']|sum(start='')}", {}), ("{['a']|sum(start='x')}", {}), ("{[]|sum(start='a')}", {}),
 ("{[1]|sum(start=none)}", {}), ("{[none]|sum(start=none)}", {}), ("{[1, 2]|sum(0.5)}", {}), ("{[1, 2]|sum(none, 7)}", {}), ("{[1, 2]|sum(start=[])}", {}), ("{[1.5, 2.5]|sum(start=[])}", {}),
 ("{[{'v': 1}, {'v': 2}]|sum(attribute='v')}", {}), ("{[{'v': 1}, {'v': 2}]|sum('v', 10)}", {}), ("{[{'v': true}, {'v': true}]|sum(attribute='v')}", {}),
 ("{[{'v': 1}, {'w': 2}]|sum(attribute='v')}", {}), ("{[{'v': 1}]|sum(attribute='w')}", {}), ("{[[1, 2], [3, 4]]|sum(attribute=1)}", {}), ("{[{'a': {'b': 2}}, {'a': {'b': 3}}]|sum(attribute='a.b')}", {}),
 ("{x|sum}", dict(x=[1, 2, 3])), ("{x|sum}", {}), ("{[x]|sum}", {}), ("{[1, x]|sum}", {}), ("{x|sum}", dict(x=5)), ("{x|sum}", dict(x=None)), ("{x|sum}", dict(x={'a': 1})), ("{x|sum}", dict(x='123')),
 ("{(1, 2, 3)|sum} {(1.5, 2)|sum} {()|sum}", {}), ("{[0.1, 0.2]|sum} {[1e308, 1e308]|sum} {[1, 2.5, 3]|sum}", {}),
 ("{[x, y]|sum}", dict(x=float('inf'), y=float('-inf'))), ("{[x, 1]|sum}", dict(x=float('inf'))),
])

group('slicing', "obj[a:b:c] as Python slices a str, list or tuple: None bounds, negative steps, bool bounds; a bound that is not an int or None is an error", [
 ("{'abcde'[1:(-1):(-1)]}|{'abcde'[2:-1:-1]}|{'abcde'[4:-1:-1]}|{'abcde'[4:-6:-1]}|{'abcde'[::-1]}|{'abcde'[:0:-1]}|{'abcde'[:-6:-1]}", {}),
 ("{[1,2,3,4,5][1:(-1):(-1)]}|{[1,2,3,4,5][2:-1:-1]}|{(1,2,3,4,5)[2:-1:-1]}|{(1,2,3,4,5)[::-2]}|{[1,2,3,4,5][-1:-3:-1]}|{[1,2,3,4,5][-1:-9:-1]}|{[1,2,3,4,5][9:1:-1]}", {}),
 ("{s[(s|length)-1:-1:-1]}|{s[(s|length)-1::-1]}|{s[(s|length)-1:0:-1]}|{s[len-1:-1:-1]}", dict(s='hello', len=5)),
 ("{'abcde'[3:1:-1]}|{'abcde'[3:0:-1]}|{'abcde'[1:3:-1]}|{'abcde'[-2:-4:-1]}|{'abcde'[-1:-2:-1]}|{'abcde'[100:-100:-1]}|{'abcde'[-100:100:-1]}|{'abcde'[:2:-1]}|{'abcde'[::-3]}", {}),
 ("{'abcde'[1:4]}|{'abcde'[-3:]}|{'abcde'[:-3]}|{'abcde'[::2]}|{'abcde'[1::2]}|{'abcde'[-100:100]}|{'abcde'[4:1]}|{'abcde'[-1:-3]}|{'abcde'[100:]}|{'abcde'[:100]}|{'abcde'[::]}", {}),
 ("{'héllo'[1:3]}|{'héllo'[::-1]}|{'héllo'[-2:]}", {}), ("{''[::-1]}|{[][::-1]|length}|{''[1:2]}|{[][:1]|length}", {}),
 ("{[1,2,3][none:none]}|{[1,2,3][none:2]}|{[1,2,3][0:none]}|{[1,2,3][none:none:none]}|{'abc'[none:none:none]}", {}),
 ("{'abc'[true:]}|{'abc'[false:true]}|{'abc'[:true]}|{'abc'[::true]}|{[1,2,3][true:false:true]}|{'abc'[0:1:true]}", {}),
 ("{x[0:4/2]}", dict(x=[1, 2, 3, 4])), ("{x[0:2.0]}", dict(x=[1, 2, 3, 4])), ("{x[1:3.0]}", dict(x=[1, 2, 3, 4])), ("{x[::2.0]}", dict(x=[1, 2, 3, 4])), ("{x[0:4/2]}", dict(x='abcd')), ("{% set t = (1, 2, 3, 4) %}{t[0:4/2]|length}", {}),
 ("{x[1.0:]}", dict(x=[1, 2, 3, 4])), ("{x[::0.0]}", dict(x=[1, 2, 3])), ("{x[0:'1']}", dict(x=[1, 2, 3])), ("{x['a':]}", dict(x='abc')), ("{x[1.0:2]}", dict(x='abc')),
 ("{% set n = none %}{x[n:n]}{x[n:3]}", dict(x='abcdef')), ("{x[:n]}|{x[n:]}|{y[:n]}", dict(x='abcdef', n=None, y=[1, 2, 3])), ("{x[:n]}", dict(x='abcdef')), ("{x[:n]|length}", dict(x='abcdef')),
 ("{x[0:0]}", dict(x={'a': 1})), ("{x[0:1]}", dict(x=None)), ("{x[0:1]}", dict(x=5)), ("{x[0:1]}", dict(x=1.5)), ("{x[0:1]}", dict(x=True)), ("{x[0:1]}", {}), ("{x[0:1]|length}", {}), ("{x[:1]}", dict(x=None)), ("{x[1:]}", dict(x={'a': 1})),
 ("{x[::0]}", dict(x='abc')), ("{x[::0]}", dict(x=[1, 2, 3])), ("{% set t = (1, 2) %}{t[1:2:0]}", {}), ("{x[1.0:2:0]}", dict(x='abc')), ("{x[::0.0]}", dict(x='abc')), ("{x[0:1:true]}", dict(x='abc')), ("{x[0::false]}", dict(x='abc')),
 ("{x[::0]}", dict(x=[])), ("{x[a:b]}", dict(x='abc', a=0, b=None)),
 ("{[1,2,3,4,5,6][1:5:2]}|{[1,2,3,4,5,6][-5:-1:3]}|{(1,2,3)[1:]} {(1,2,3)[:1]} {(1,)[0:]}", {}),
 ("{x[a:b]}", dict(x=[1, 2, 3, 4], a=1, b=3)), ("{x[a:b]}", dict(x=[1, 2, 3, 4], a=1.5, b=3)), ("{x[a:b]}", dict(x='abcd', a=1, b=3.0)), ("{x[a:b:c]}", dict(x='abcd', a=-1, b=None, c=-1)),
 ("{x[a:b]}", dict(x='abcd', a='1', b=3)), ("{x[a:b]}", dict(x=[1, 2], a=[1], b=3)), ("{x[a:b]}", dict(x=[1, 2], a=True, b=2)), ("{x[a:b]}", dict(x='abcd', a=1)), ("{x[a:b]}", dict(x='abcd', b=1)), ("{x[a:b:c]}", dict(x='abcd', a=1, b=2)),
 ("{x[:n|int]}", dict(x='abcdef', n='3')), ("{x[(n/2)|int:]}", dict(x='abcdef', n=4)), ("{x[:n//2]}", dict(x='abcdef', n=4)), ("{x[n-1:-1:-1]}", dict(x='abcdef', n=3)),
 ("{range(0, 4/2)|list}", {}), ("{range(0, 2.0)|list}", {}), ("{range(true)|list}", {}), ("{range(true, 0)|list}", {}), ("{range(false, true)|list}", {}), ("{range(0, 3, true)|list}", {}),
 ("{range(true, 3, true)|list}", {}), ("{range(2, 0, -true)|list}", {}), ("{range(none)|list}", {}), ("{range('a')|list}", {}), ("{range(0, 3, 0)|list}", {}), ("{range(3)|list} {range(1, 3)|list} {range(5, 0, -2)|list}", {}),
 ("{range(x)|list}", dict(x=True)), ("{range(x, 3)|list}", dict(x=True)), ("{range(0, x)|list}", dict(x=2.0)), ("{range(x)|list}", {}), ("{range(0, 3, x)|list}", dict(x=False)),
])

group('numfilters2', "round(none), int with a base that is not an int, batch with a size that is not an int", [
 ("{1.5|round(none)}", {}), ("{2.5|round(none)}", {}), ("{0|round(none)}", {}), ("{-0.5|round(none)}", {}), ("{3|round(none)}", {}), ("{1.5|round(precision=none)}", {}), ("{x|round(none)}", dict(x=1e15 + 0.5)),
 ("{1.5|round(none, 'floor')}", {}), ("{1.5|round(none, 'ceil')}", {}), ("{x|round(none)}", dict(x=float('inf'))), ("{x|round(none)}", dict(x=float('nan'))), ("{x|round(none)}", dict(x=1e15)),
 ("{x|round(none)}", dict(x=-7.5)), ("{x|round(none)}", dict(x=7.5)), ("{x|round(none)}", dict(x=True)), ("{'1.5'|round(none)}", {}), ("{none|round(none)}", {}),
 ("{0|int(0, none)}", {}), ("{1|int(1, \"1\")}", {}), ("{5|int(base=none)}", {}), ("{'12'|int(0, none)}", {}), ("{'12'|int(base=none)}", {}), ("{'12.7'|int(5, none)}", {}), ("{'12'|int(0, '10')}", {}), ("{'12'|int(0, 2.0)}", {}),
 ("{1.9|int(0, none)}", {}), ("{'ff'|int(0, 16)} {'ff'|int(base=16)} {'0x1f'|int(0, 0)}", {}), ("{x|int(0, y)}", dict(x='7', y=None)),
 ("{[1,2,3]|batch(2.0)|list}", {}), ("{[1,2,3]|batch(none)|list}", {}), ("{[1,2,3]|batch('1')|list}", {}), ("{[1,2,3]|batch(true)|list}", {}), ("{[1,2,3]|batch(2)|list}", {}), ("{[1,2,3]|batch(1.5)|list}", {}),
 ("{[1,2,3]|batch(2.0, 0)|list}", {}), ("{[1,2,3]|batch(none, 0)|list}", {}), ("{[1,2,3]|batch(2, 0)|list}", {}), ("{[1,2,3]|batch(4, 0)|list}", {}), ("{[1,2,3]|batch(4.0, 0)|list}", {}), ("{[]|batch(2)|list}", {}),
 ("{[1,2,3]|batch(0)|list}", {}), ("{[1,2,3]|batch(-1)|list}", {}), ("{[1,2,3]|batch(linecount=2)|list}", {}), ("{'abcde'|batch(2)|list}", {}), ("{x|batch(n)|list}", dict(x=[1, 2, 3, 4], n=2.0)),
 ("{[1,2,3]|truncate(10)}", {}), ("{(1,2)|truncate}", {}), ("{{'a':1}|truncate}", {}), ("{x|truncate(5)}", {}), ("{[1,2]|truncate(5)}", {}), ("{[1,2,3,4,5,6,7,8,9,10,11,12]|truncate(3)}", {}),
 ("{{'a':1}|truncate(0, true, '', 0)}", {}), ("{5|truncate(5)}", {}), ("{none|truncate}", {}), ("{'abc'|truncate(5)} {'abcdefghijkl'|truncate(5, true)} {'abcdefghijkl'|truncate(5, true, '..')}", {}),
 ("{'a'|truncate(5,true,none)}", {}), ("{'a'|truncate(5,true,1)}", {}), ("{'abcdefghijklmnop'|truncate(5,true,none)}", {}), ("{'abcdefghijklmnop'|truncate(8,true,'')}", {}), ("{'abcdefghijklmnop'|truncate(8,true,[1])}", {}),
 ("{{'a':1, 'b': 2}|default('D')} {{'a':1}|default('D', true)} {{}|default('D')} {{}|default('D', true)} { {'a': 1}|d('x') }", {}), ("{x|default('D')}", dict(x={'a': 1})), ("{x.y|default({'k': 1})}", dict(x={})),
 ("{x|default({'k': 1})}", {}), ("{ {'a': 1}|default }", {}), ("{x|default('D')|length}", dict(x={'a': 1, 'b': 2})),
])

group('trimspace', "the whitespace set of |trim, str.strip, int() and float() (Unicode spaces; \\x1c-\\x1f only for strip), wordcount, and |indent as str.splitlines", [
 (r"{'\xa0hi\xa0'|trim}|{'　a'|trim}|{'\x85a'|trim}|{'\x1ca'|trim}|{' a '|trim}|{'​a'|trim}|{'﻿a'|trim}|{'᠎a'|trim}", {}),
 (r"{'\xa0hi\xa0'.strip()}|{'\x1ca\x1f'.strip()}|{'\xa0 a'.lstrip()}|{'a \xa0'.rstrip()}", {}),
 ("{x|trim}|{x|trim|length}", dict(x='\xa0x')), ("{x|trim|length}", dict(x=' ')), ("{x|trim|length}", dict(x='\x1c')), ("{x|trim|length}", dict(x='​')),
 ("{x|trim('x')}|{x|trim(' x')}", dict(x='xx hi xx')), ("{x|trim(none)}", dict(x='  hi  ')), ("{'  hi  '|trim(none)}", {}), ("{'hello world'|trim(1)}", {}), ("{'xxhixx'|trim(['x'])}", {}), ("{'  hi  '|trim('')}|", {}),
 ("{5|trim}|{none|trim}|{x|trim}|{[1]|trim}|{1.5|trim}", {}), ("{'ÉCOLE élan'|trim(none)}", {}), ("{true|trim(none)}", {}), ("{'éxé'|trim('é')}|{'日本日'|trim('日')}", {}),
 (r"{'\xa012'|int}|{'\xa012\xa0'|int}|{'\x1c12\x1c'|int}|{'\x1f12'|int}|{'\x8512'|int}|{' 12'|int}|{' 12'|int}|{'​12'|int}|{' 12'|int}|{'　12'|int}|{' 12'|int}|{' 12'|int}", {}),
 (r"{'\xa01.5'|float}|{'\x1c1.5'|float}|{'\x851.5 '|float}|{'​1.5'|float}|{'\xa0inf'|float}|{'\xa0nan\xa0'|float}|{'\x1fa'|float(9)}", {}),
 (r"{'\xa012'|int(7)}|{'\xa012'|int(base=16)}|{'\xa0 12 \xa0'|int}|{'1\xa02'|int}|{'\xa0-12'|int}|{'-\xa012'|int}|{'\xa012.5'|int}|{'\x1c12.5'|int}", {}),
 (r"{'\xa01500'|filesizeformat}|{x|filesizeformat}|{y|filesizeformat}", dict(x='1_000', y=' 2048 ')),
 ("{x|filesizeformat}", dict(x='0x10')), ("{x|filesizeformat}", dict(x='1__0')), ("{x|filesizeformat}", {}), ("{x|filesizeformat}", dict(x=None)), ("{x|filesizeformat(true)}", dict(x='1_048_576')),
 (r"{'a b﻿c d'|wordcount}|{'a﻿b'|wordcount}|{'a᠎b'|wordcount}|{'a​b\x1cc d'|wordcount}|{'x²y'|wordcount}|{'½ ¼'|wordcount}|{'áb'|wordcount}", {}),
 (r"{'\nG1 X1\nG1 X2'|indent(4)}", {}), (r"{'a\r\nb'|indent(2)}|{'a\rb'|indent(2)}|{'\n\n'|indent}|{'a\x0bb'|indent(1)}|{'a\x0cb'|indent(1)}|{'a\x1cb\x1db\x1eb'|indent(1)}|{'a\x85b'|indent(1)}|{'a b c'|indent(1)}", {}),
 (r"{'a\n\nb\n'|indent(2)}|{'a\n\nb\n'|indent(2, true)}|{'a\n\nb\n'|indent(2, false, true)}|{'a\nb'|indent(2, true, true)}|{'a\n'|indent(3)}|{'\n'|indent(3)}|{'\na'|indent(3)}", {}),
 (r"{''|indent(2, true)}|{''|indent(2)}|{''|indent(2, false, true)}|{'a\nb'|indent(true)}|{'a\nb'|indent(false)}|{'a\nb'|indent(0)}|{'a\nb'|indent(width=3)}|{'a\nb'|indent(first=true)}|{'a\nb'|indent(blank=true, width=1)}", {}),
 (r"{'a\nb'|indent(2, indentfirst=true)}|{'a\nb'|indent(2, true, true, true)}|{'a\nb'|indent(2, false, false, true)}|{'a\nb'|indent(2, true, false, none)}", {}),
 (r"{'a\nb'|indent(-1)}|{'abc'|indent(-1)}|{'a\nb'|indent(-5, true)}|{'abc'|indent(2.0)}|{'abc'|indent(none)}|{'abc'|indent('2')}|{'abc'|indent(1.5)}", {}),
 ("{[1,2]|indent}|{x|indent}|{5|indent}|{none|indent}", {}), ("{x|indent(2)}", dict(x=[1, 2])), ("{x|indent(2)}", dict(x=5)), ("{x|indent(2)}", dict(x=None)), ("{x|indent(2)}", {}), ("{x|indent(2)}", dict(x={'a': 1})),
 ("{x|indent(2)}", dict(x='G1 X1\nG1 X2\n\nG1 X3')), ("{x|indent(4, true)}", dict(x='  a\n b')), ("{x|indent}", dict(x='multi\nline\ntext')), ("{x|indent(width=2, first=true, blank=true)}", dict(x='a\n\nb')),
 ("{x|string|indent(2)}", dict(x=[1, 2])), ("{(x ~ '\\nb')|indent(2)}", dict(x='a')), ("{'x'|indent(1)|indent(1)}", {}), ("{'a\\nb'|indent(2)|replace('\\n', '|')}", {}),
])

_fmt_cases = []
for _spec in ['<08.3f', '>05d', '<06d', '^05d', '=05d', '^010.3f', '>08.3f', '06c', '6c', '<06', '>06', '^06', '<06s', '=+06d', '^06.1f', '<08X', '<08x', '>#010x', '<#010x', '^#010b', '=#010o', '010.3e', '<010.3e', '^010.3g',
              '0>8d', '*^08d', '0=8d', ' <08d', '<-08d', '+<08d', ' >+08.2f', '>08', '<0', '0', '00', '008', '8', '<8', '^0', '<08%', '>08.1%', '^09.2%']:
    _fmt_cases += [("{'{:%s}|'.format(5)}" % _spec, {}), ("{'{:%s}|'.format(-42)}" % _spec, {}), ("{'{:%s}|'.format(2.5)}" % _spec, {}), ("{'{:%s}|'.format('ab')}" % _spec, {})]
_fmt_cases += [("{'{:%s}|'.format(x)}" % sp, dict(x=v)) for sp in ['>06', '<08.2f', '^010', '=08', '010'] for v in (True, float('inf'), float('-inf'), float('nan'), None, [1], 1e22)]
group('formatzero', "the 0 flag together with an explicit alignment keeps the alignment and fills with '0'; a fill character beats the flag", _fmt_cases + [
 ("{'{:<08.3f}|'.format(5)}", {}), ("{'{:>05d}'.format(42)} {'{:^05d}'.format(42)} {'{:=05d}'.format(-42)} {'{:^010.3f}'.format(5)} {'{:06c}'.format(65)} {'{:>08.3f}'.format(5)}", {}),
 ("{'{:06d}'.format(5)} {'{:06.2f}'.format(2.5)} {'{:+06d}'.format(5)} {'{:06}'.format('ab')} {'{:08.3f}'.format(-1.5)} {'{:#06x}'.format(255)}", {}),
 ("{'{:{a}{w}}'.format(5, a='<0', w=6)}", {}), ("{'%08.3f|%-8d|%+05d' % (5, 3, 4)}", {}),
])

_fmtspecs2 = ['.0', '.1', '.2', '.3', '.5', '#', '#.0', '#.1', '#.3', '#.4', '#.10', '+#.2', '>+#1_.10', '010', '#010', '.0e', '.0f', '#.0f', '#g', '#.3g', 'e', '#e', '#x', 'n', '.3n', ',n', '_n', ',.3n', '.3_', '_', ',', '.2,', ',_', '_,']
_fvals = [0.0, -0.0, 1.0, 5.0, 0.5, 2.5, 1e16, 1e-5, 1e22, 1e-7, 123456.789, 0.0001, 1234567.0, 0.1, 1e100, 12345678901234567.0, 9.5, 99999.0, 100000.0, 1e15, float('inf'), float('nan'), -1.5, -1e-5, 3.14159]
_fmt2 = []
for _sp in _fmtspecs2:
    for _v in _fvals:
        _fmt2.append(("{x}|{'{:%s}'.format(x)}" % _sp, dict(x=_v)))
    for _v in (0, 1, -1, 255, 1234567, True):
        _fmt2.append(("{'{:%s}'.format(x)}" % _sp, dict(x=_v)))
    for _v in ('ab', ''):
        _fmt2.append(("{'{:%s}'.format(x)}" % _sp, dict(x=_v)))
group('floatformat', "format() of a float with no type letter (repr, or g with at least one digit after the point, the # alternate form) and of the odd specs", _fmt2)

_g = []
for _sp in ['_x', '_X', '_b', '_o', '#_x', '+_x', ' _x', '_d', ',d', '_', ',', '08,', '08_', '012,', '012_', '012_x', '012_b', '#012_x', '010,d', '0=14,', '0=14,.4e', '0=14_.4e', '014,.4e', '=14,.4e', '<014,.4e', '0>014,.4e', '*=14,.2f',
            ' 012,g', '01_.1%', '08_', '+01_.0e', '<-012,f', '^08_g', 'é<-01_.10E', '0>08,G', '012,f', '09,.2f', '010,', '020,', '+010,', ' 010,', '-010,', '#010,x', '010,n', '08,s', ',s', '_s', ',c', '_c', ',.3', '012,.3', '0=12,', 'x=12,']:
    for _v in (1234567, 255, -1234567, 0, 12, 1234.5, -1234.5, 1.5, 1e22, 1234567.891, 'abc', True):
        _g.append(("{'{:%s}'.format(x)}" % _sp, dict(x=_v)))
group('formatgroup', "grouping separators: _ on x X b o groups every 4 digits, zero padding is applied through the separators, and the combinations Python refuses", _g + [
 ("{'{:_x}'.format(1234567)}", {}), ("{'{:08,}'.format(1234)} {'{:012,.2f}'.format(1234.5)} {'{:010,.2f}'.format(1234.5)}", {}), ("{'{:0=14,.4e}'.format(1.5)}", {}),
])

_inv = []
for _sp in ['z', 'z.1f', 'zf', 'z.0f', 'z>5', 'z5d', '-', '+', ' ', '-c', '+c', 'zc', '#c', ',c', 'zs', '-s', '+s', 'z%', 'ze', 'zg', 'zd', '#s', '#d', '=s', '.2s', '.2d', '.2c', '5.2d', '.f', '.', '0,_', '_,d', 'ld', 'lld', '5.2.3f', '10 ', ' 10', 'q', '>>5', '<<', '<5s5', '%%']:
    for _v in (1, -1.5, -0.0, 'a', True, None):
        _inv.append(("{'{:%s}'.format(x)}" % _sp, dict(x=_v)))
_inv += [("{'%lld' % 5}", {}), ("{'%ld' % 5} {'%hd' % 5} {'%Ld' % 5} {'%lf' % 1.5} {'%hs' % 'a'} {'%lx' % 255}", {}), ("{'%lld' % none}", {}), ("{'%lld' % (1, 2)}", {}), ("{'%llx' % 5}", {}), ("{'%hhd' % 5}", {}), ("{'%lhd' % 5}", {}), ("{'%lls' % 'a'}", {})]
group('formatinvalid', "format specs and printf length modifiers that Python rejects must be rejected", _inv)

group('strfmtmore', "a few more format calls: undefined arguments are UndefinedError, NaN/inf with the 0 flag", [
 ("{'%d' % x}", {}), ("{'%5.1f' % x}", {}), ("{'%5.1f' % params.X}", dict(params={})), ("{[x]|sum}", {}), ("{x|filesizeformat}", {}), ("{'%s' % x}", {}), ("{'{:d}'.format(x)}", {}), ("{'%x' % x}", {}), ("{'%c' % x}", {}),
 ("{x.y}", dict(x='abc')), ("{'abc'.nonexistent()}", {}), ("{'abc'.nonexistent}", {}), ("{x()}", {}), ("{x()}", dict(x=5)), ("{x.y()}", dict(x='abc')), ("{none in 'abc'}", {}), ("{1 in 'abc'}", {}), ("{'a' in none}", {}),
])

group('isdivisible', "a filter after the argument of a test: a is divisibleby n|int is (a is divisibleby n)|int", [
 ("{10 is divisibleby 5|int}", {}), ("{10 is divisibleby 5|string}", {}), ("{10 is divisibleby 5|string|length}", {}), ("{x is divisibleby y|int}", dict(x=10, y=5)), ("{x is divisibleby y|int}", dict(x=10, y=3)),
 ("{x|float is divisibleby y|int}", dict(x='10', y='5')), ("{(x|float) is divisibleby (y|int)}", dict(x='10', y='5')), ("{x|int is divisibleby y|int}", dict(x='10', y='5')), ("{x|int is divisibleby 5}", dict(x='10')),
 ("{x is odd|string}", dict(x=3)), ("{x is odd|int + 1}", dict(x=3)), ("{x|length is odd}", dict(x=[1, 2, 3])), ("{x|length is odd|int}", dict(x=[1, 2, 3])), ("{x is not odd|int}", dict(x=3)),
 ("{x is divisibleby(3)|int}", dict(x=9)), ("{x is divisibleby(3)|string}", dict(x=9)), ("{x is defined|string}", dict(x=1)), ("{y is defined|int}", {}), ("{x is none|int}", dict(x=None)),
 ("{5 is even|int is odd}", {}), ("{x is string|int}", dict(x='a')), ("{x is number|string|length}", dict(x=1)), ("{x is sameas none|int}", dict(x=None)), ("{3 is in [1, 3]|int}", {}), ("{x is in y|int}", dict(x=3, y=[1, 3])),
 ("{x is eq 3|int}", dict(x=3)), ("{x is gt 2|int}", dict(x=3)), ("{x is divisibleby 3 and y is divisibleby 2|int}", dict(x=9, y=4)), ("{x is divisibleby 3 if true else 5}", dict(x=9)),
 ("{x is divisibleby 3|int if true else 5}", dict(x=9)), ("{[1, 2, 3]|select('odd')|list} {x is divisibleby 3|int * 2}", dict(x=9)), ("{x is divisibleby y|int|float}", dict(x=10, y=5)),
 ("{x is divisibleby y|default(1)}", dict(x=10)), ("{x is divisibleby y}", dict(x=10, y='5')), ("{x is divisibleby y|int}", dict(x=10, y='5')),
])

group('plusopen', "{+ is Jinja2's no-strip form of the expression opener: the plus is not an operator", [
 ("{+true}", {}), ("{+false}", {}), ("{+1}", {}), ("{+ 1}", {}), ("{+x}", dict(x=5)), ("{ +x}", dict(x=5)), ("{+true}{+false}", {}), ("a {+1} b", {}), ("{+(1)}", {}), ("{ +true}", {}), ("{+-1}", {}), ("{+ -1}", {}),
 ("{+'a'}", {}), ("{+x|string}", dict(x=1)), ("{(+true)}", {}), ("{[+true]}", {}), ("{+true + 1}", {}), ("{% if +true %}y{% endif %}", {}), ("a\n  {+ 1}\n b", {}), ("{%+ if true %}y{% endif %}", {}),
 ("{+1+1}", {}), ("{ +1 }", {}), ("{x +1}", dict(x=1)), ("{+x+1}", dict(x=1)),
])

group('lexescape', "\\N{name} and out-of-range \\U escapes in string literals", [
 (r"{'\N'}", {}), (r"{'\N{}'}", {}), (r"{'\N{NOPE}'}", {}), (r"{'\U00110000'}", {}), (r"{'\U0010ffff'|length}", {}), (r"{'\U0001F600'|length}", {}),
 (r"{'\x41é\U000000e9'}", {}), (r"{'a\qb'}", {}), (r"{'\\N{DEGREE SIGN}'}", {}), (r"{'\\N'}", {}),
])

group('jsonctl', "|tojson escapes DEL; isprintable", [
 (r"{'\x7f'|tojson}", {}), (r"{'a\x7fb\x1f'|tojson}", {}), (r"{['\x7f']|tojson}", {}), ("{ {'k\x7f': 1}|tojson }", {}), (r"{'é\x7f'|tojson}", {}),
 (r"{'abc'.isprintable()}|{''.isprintable()}|{'a\nb'.isprintable()}|{'a\x7f'.isprintable()}|{'a b'.isprintable()}|{'\xa0'.isprintable()}|{'é'.isprintable()}|{'a\xad'.isprintable()}|{'\x85'.isprintable()}|{'\t'.isprintable()}", {}),
 (r"{' '.isprintable()}|{'　'.isprintable()}|{'日本'.isprintable()}|{'​'.isprintable()}|{'~'.isprintable()}|{'\x1f'.isprintable()}|{'ÿ'.isprintable()}", {}),
 ("{'abc'.isprintable(1)}", {}), ("{x.isprintable()}", dict(x='ok')), ("{5.isprintable()}", {}),
])

group('escapedtest', "the escaped test: only a Markup is escaped, so every non-str is not", [
 ("{1 is escaped}", {}), ("{none is escaped}", {}), ("{1.5 is escaped}", {}), ("{true is escaped}", {}), ("{[1] is escaped}", {}), ("{{'a':1} is escaped}", {}), ("{x is escaped}", {}), ("{(1, 2) is escaped}", {}),
 ("{x is not escaped}", dict(x=3)), ("{x is escaped}", dict(x=3)), ("{x is escaped|string}", dict(x=3)),
])

group('latin1', "case mapping and character classes of Latin-1 and Latin Extended-A", [
 ("{'²'.isdigit()}|{'½'.isnumeric()}|{'½'.isalnum()}|{'ª'.islower()}|{'µ'.upper()}|{'ß'.title()}|{'ß'.swapcase()}|{'Ā'.isupper()}|{'Ā'.lower()}|{'á'.isalpha()}", {}),
 ("{'²'.isdigit()}|{'²'.isdecimal()}|{'²'.isnumeric()}|{'²'.isalnum()}|{'²'.isalpha()}|{'³'.isdigit()}|{'¹'.isdigit()}|{'¼'.isdigit()}|{'¼'.isnumeric()}|{'¾'.isalnum()}|{'¾'.isdecimal()}|{'12²'.isdigit()}|{'1½'.isdigit()}|{'1½'.isnumeric()}", {}),
 ("{'ª'.islower()}|{'º'.islower()}|{'ª'.isupper()}|{'ª'.isalpha()}|{'ªº'.islower()}|{'ªA'.islower()}|{'µ'.islower()}|{'µ'.isupper()}|{'µ'.isalpha()}|{'µ'.upper()}|{'µ'.title()}|{'µ'.swapcase()}|{'µ'.capitalize()}|{'µ'|upper}|{'µ'|capitalize}", {}),
 ("{'ß'.title()}|{'ß'.capitalize()}|{'ß'.swapcase()}|{'ß'.upper()}|{'ß'.lower()}|{'ßa'.title()}|{'aß'.title()}|{'straße'.title()}|{'straße'.capitalize()}|{'straße'.swapcase()}|{'ß'.isalpha()}|{'ß'.islower()}|{'ß'.isupper()}|{'ß'|capitalize}|{'ß'|title}|{'ß'|upper}|{'ß1ß'.swapcase()}", {}),
 ("{'Ā'.isupper()}|{'ā'.isupper()}|{'Ā'.islower()}|{'ā'.islower()}|{'Ā'.lower()}|{'ā'.upper()}|{'Āā'.title()}|{'Āā'.swapcase()}|{'ā'.title()}|{'Ā'.istitle()}|{'Āā'.istitle()}|{'ĀB'.istitle()}|{'ā'.capitalize()}|{'Āa'.capitalize()}", {}),
 ("{'ŀ'.upper()}|{'Ŀ'.lower()}|{'ł'.upper()}|{'Ł'.lower()}|{'ĳ'.upper()}|{'Ĳ'.lower()}|{'ĸ'.upper()}|{'ĸ'.islower()}|{'ĸ'.isalpha()}|{'ĸ'.title()}|{'ŉ'.upper()}|{'ŉ'.title()}|{'ŉ'.islower()}|{'ŉ'.swapcase()}", {}),
 ("{'ı'.upper()}|{'ı'.islower()}|{'İ'.lower()}|{'İ'.lower()|length}|{'İ'.isupper()}|{'İ'.swapcase()}|{'ſ'.upper()}|{'ſ'.islower()}|{'ſ'.title()}|{'Ÿ'.lower()}|{'ÿ'.upper()}|{'Ž'.lower()}|{'ž'.upper()}|{'Ź'.lower()}|{'ź'.upper()}|{'Ÿ'.isupper()}", {}),
 ("{'ĀāĂăĄąĆćĈĉĊċČčĎď'.upper()}|{'ĀāĂăĄąĆćĈĉĊċČčĎď'.lower()}|{'ĀāĂăĄąĆćĈĉĊċČčĎď'.swapcase()}|{'ĐđĒēĔĕĖėĘęĚěĜĝĞğ'.upper()}|{'ĠġĢģĤĥĦħĨĩĪīĬĭĮį'.upper()}|{'ĠġĢģĤĥĦħĨĩĪīĬĭĮį'.lower()}", {}),
 ("{'ĴĵĶķĹĺĻļĽľĿŀŁłŃńŅņŇň'.upper()}|{'ĴĵĶķĹĺĻļĽľĿŀŁłŃńŅņŇň'.lower()}|{'ŊŋŌōŎŏŐőŒœŔŕŖŗŘřŚśŜŝŞşŠš'.upper()}|{'ŊŋŌōŎŏŐőŒœŔŕŖŗŘřŚśŜŝŞşŠš'.lower()}|{'ŢţŤťŦŧŨũŪūŬŭŮůŰűŲųŴŵŶŷ'.upper()}|{'ŢţŤťŦŧŨũŪūŬŭŮůŰűŲųŴŵŶŷ'.lower()}|{'ŹźŻżŽž'.upper()}|{'ŹźŻżŽž'.lower()}", {}),
 ("{'ĀĂĄ'.isupper()}|{'āăą'.islower()}|{'Āā'.isupper()}|{'Āā'.islower()}|{'ǅ'.islower() if false else 1}|{'Āb'.isupper()}|{'ĀB'.isupper()}|{'āb'.islower()}|{'ā1'.islower()}|{'Ā1'.isupper()}|{'1'.isupper()}", {}),
 ("{'Àé'|upper}|{'ÀÉ'|lower}|{'Āē'|upper}|{'ĀĒ'|lower}|{'āē'|capitalize}|{'ĀĒ'|capitalize}|{'āe ĒĒ'|title}|{'ǆ'|upper if false else 1}", {}),
 ("{'ÿ'.upper()}|{'Ÿ'.lower()}|{'ÿ'.title()}|{'ÿ'.islower()}|{'ÿ'.isalpha()}|{'×'.isalpha()}|{'÷'.isalpha()}|{'×'.upper()}|{'Þ'.lower()}|{'þ'.upper()}|{'Ð'.lower()}|{'ð'.upper()}", {}),
 ("{'á'.isalpha()}|{'́'.isalpha()}|{'˂'.isalpha()}|{'ˆ'.isalpha()}|{'ͅ'.isalpha() if false else 1}|{'﻿'.isalpha()}|{'᠎'.isalpha()}|{'҃'.isalpha()}|{'á'.isalnum()}|{'é'.isalpha()}|{'é'.isalpha()}", {}),
])

group('truncatemisc', "pprint-free odds: indent/truncate keep their results through the new code paths", [
 ("{'ab\\ncd'|indent(2)|upper}", {}), ("{x|indent(2)|length}", dict(x='a\nb')), ("{'  a'|trim|indent(1)}", {}),
])



def _bigdiv_templates():
    rnd = random.Random(7)
    out = []
    for _ in range(600):
        a = rnd.randint(2**53, 2**63 - 1) * rnd.choice([1, -1])
        b = rnd.choice([rnd.randint(1, 100), rnd.randint(1, 2**62), rnd.randint(2**53, 2**63 - 1)]) * rnd.choice([1, 1, -1])
        out.append('{(%d) / (%d)}' % (a, b))
    for _ in range(100):
        a = rnd.randint(1, 2**53)
        b = rnd.randint(2**53, 2**63 - 1)
        out.append('{(%d) / (%d)} {(%d) / (%d)}' % (a, b, b, a))
    for _ in range(150):
        a = rnd.randint(2**53, 2**63 - 1) * rnd.choice([1, -1])
        out.append('{(%d) * 1.5} {(%d) + 0.5} {(%d) - 0.25} {(%%d)|float}'.replace('%%d', '%d') % (a, a, a, a))
        out.append("{'%%f' %% (%d)} {'%%e' %% (%d)} {'{:.3f}'.format(%d)} {(%d) < (%d + 0.0)} {(%d) == (%d + 0.0)}" % (a, a, a, a, a, a, a))
    return out
bulk('bigdiv', 'ints above 2**53: true division is correctly rounded, conversion to double rounds to nearest, comparisons with floats are exact', _bigdiv_templates())

def _powfold_templates():
    rnd = random.Random(11)
    out = []
    for _ in range(300):
        base = rnd.choice(['-1', '-2', '-3', '(-2)', '-0.5', '-1.5', '-2.0', '-0.0', '2', '3', '0', '1.5', '0.5', '-1e-3'])
        e = rnd.choice(['0', '1', '2', '3', '4', '5', '-1', '-2', '2.0', '3.0', '0.5', '-0.5', '2.5', 'true', 'false'])
        out.append('{%% set n = %s %%}{(%s) ** n} {(%s) ** n * 2} {1 + (%s) ** n}' % (e, base, base, base))
    return out
bulk('powfold', 'a negative constant base with a run-time exponent: -(b ** n)', _powfold_templates())

def _slice_templates():
    rnd = random.Random(13)
    out = []
    vals = ['none', '0', '1', '2', '3', '4', '5', '6', '9', '-1', '-2', '-3', '-5', '-6', '-9', 'true', 'false']
    for _ in range(500):
        a, b = rnd.choice(vals), rnd.choice(vals)
        st = rnd.choice(['none', '1', '2', '3', '-1', '-2', '-3', '-9', 'true', '9'])
        for obj in ("'abcde'", '[1, 2, 3, 4, 5]', "'héllo'"):
            out.append('{%% set a = %s %%}{%% set b = %s %%}{%% set c = %s %%}{{%s}[a:b:c]}|{{%s}[a:b]}' % (a, b, st, obj, obj) if False else
                       '{%% set a = %s %%}{%% set b = %s %%}{%% set c = %s %%}{%s[a:b:c]}|{%s[a:b]}' % (a, b, st, obj, obj))
    return out
bulk('slices', 'obj[a:b:c] for every mix of None, positive, negative and out of range bounds and steps (str, list, non-ASCII)', _slice_templates())


def _fmtspec_templates():
    rnd = random.Random(17)
    out = []
    values = ['5', '-42', '255', '0', '1234567', '2.5', '-0.0', '0.0', '1234.5678', '-1e-5', '1e22', '12345678901234567.0', 'true', "'ab'", "'é'", 'none']
    for _ in range(5000):
        spec = ''
        if rnd.random() < 0.3: spec += rnd.choice(['*', '0', ' ', 'é', '-']) + rnd.choice('<>^=')
        elif rnd.random() < 0.3: spec += rnd.choice('<>^=')
        if rnd.random() < 0.3: spec += rnd.choice(['+', '-', ' '])
        if rnd.random() < 0.15: spec += 'z'
        if rnd.random() < 0.25: spec += '#'
        if rnd.random() < 0.4: spec += '0'
        if rnd.random() < 0.6: spec += str(rnd.choice([1, 2, 5, 8, 10, 14, 20]))
        if rnd.random() < 0.3: spec += rnd.choice([',', '_'])
        if rnd.random() < 0.4: spec += '.' + str(rnd.choice([0, 1, 2, 3, 6, 10]))
        spec += rnd.choice(['', '', 'd', 'x', 'X', 'o', 'b', 'c', 'n', 'e', 'E', 'f', 'F', 'g', 'G', '%', 's'])
        out.append("{'{:%s}|'.format(%s)}" % (spec, rnd.choice(values)))
    return out
bulk('fmtspec', 'str.format with random format specs: every combination of fill, align, sign, z, #, 0, width, grouping, precision and type, on ints, floats, a bool, strings and None; Python decides what is valid', _fmtspec_templates(), lambda t, ok, r: '\x00' not in r)  # a NUL cannot sit in the C string of a bulk row


_nan = float('nan')
group('nanorder', "a nan in sort, min, max, unique, in and == (CPython's algorithms: every comparison with nan is false)", [
 ("{[1, x, 0]|sort}", dict(x=_nan)), ("{[1, x, 0]|max}", dict(x=_nan)), ("{[1, x, 0]|min}", dict(x=_nan)), ("{[x, 1, 0]|sort}", dict(x=_nan)), ("{[x, 1, 0]|max}", dict(x=_nan)), ("{[x, 1, 0]|min}", dict(x=_nan)),
 ("{[3, 2, 1, x]|sort}", dict(x=_nan)), ("{[x, 3, 2, 1]|sort(reverse=true)}", dict(x=_nan)),
 ("{[1, x, 0]|unique|list}", dict(x=_nan)), ("{[1, x, 0, x]|unique|list}", dict(x=_nan)), ("{[x, x]|unique|list|length}", dict(x=_nan)),
 ("{x in [x]}", dict(x=_nan)), ("{[x] == [x]}", dict(x=_nan)), ("{[x]|first == x}", dict(x=_nan)), ("{x == x} {x != x} {x is eq x}", dict(x=_nan)), ("{[x, 1].index(x)} {[x, 1].count(x)} {[1, x].__contains__(x)}", dict(x=_nan)), ("{ {'k': x} == {'k': x} }", dict(x=_nan)), ("{x in [1, x]}", dict(x=_nan)), ("{1 in [x, 1]}", dict(x=_nan)),
 ("{[1.5, x, 0.5, 2.5, x, -1]|max}", dict(x=_nan)), ("{[1.5, x, 0.5, 2.5, x, -1]|min}", dict(x=_nan)),
 ("{[1, 2, x]|sort}", dict(x=_nan)), ("{[x, 2, 1]|sort}", dict(x=_nan)), ("{[2, x, 1]|sort}", dict(x=_nan)), ("{[[1, x], [1, 0]]|sort}", dict(x=_nan)), ("{[[x], [1]]|sort}", dict(x=_nan)),
])

# ---- probe round 3 ------------------------------------------------------------------------------------------------
# What the third independent probe found, and its neighbours (the general behaviour, not the one template).

def _gen_sources():
    return ["[1,2,3]|select('odd')", "[2]|select('odd')", "[]|select('odd')", "[1,2,3]|reject('odd')", "[1,3]|reject('odd')",
            "[{'a':1},{'a':0}]|selectattr('a')", "[{'a':1}]|rejectattr('a')", "[1,2]|map('string')", "[]|map('string')",
            "[1,2,3]|batch(2)", "[]|batch(2)", "[1,2,3]|slice(2)", "[1,2,2]|unique", "[]|unique", "[1,2]|reverse", "[]|reverse", "(1,2)|reverse",
            "[3,1]|sort", "[]|sort", "{'a':1}|dictsort", "'ab'|list", "range(2)", "range(0)", "(1,2)", "[1,2]|list", "{'a':1}.items()", "{'a':1}.keys()", "{}.keys()", "{}.values()"]
def _gen_uses():
    return ["{% if X %}T{% else %}F{% endif %}", "{X|length}", "{X|first}", "{X|last}", "{X|sum}", "{X|join(',')}",
            "{X is sequence}{X is iterable}{X is string}{X is mapping}", "{(X)[0]}", "{X == []}", "{X|list == []}", "{X|list|length}{X|list|length}",
            "{% set g = X %}{g|list}|{g|list}", "{% set g = X %}{% for i in g %}{i}{% endfor %}|{% for i in g %}{i}{% endfor %}",
            "{% set g = X %}{% for i in g %}{loop.length}{% endfor %}{% for i in g %}{loop.index}{% else %}E{% endfor %}",
            "{% set g = X %}{g|length if g is sequence else 'gen'}", "{{ 'N' if not X else 'Y' }}", "{X|max}{X|min}", "{X|count}",
            "{X|select|list}", "{X + [9]}", "{[9] + X}", "{X * 2}", "{% set a, b = X %}{a}{b}", "{% set g = X %}{% if g %}{g|list}{% endif %}{g|list}",
            "{% set g = X %}{1 in g}{1 in g}{2 in g}{2 in g}", "{% set g = X %}{g|first}{g|first}", "{% set g = X %}{g|sum}{g|sum}",
            "{% macro m(l) %}{l|list}{l|list}{% endmacro %}{m(X)}", "{% set n = namespace(g=X) %}{n.g|list}{n.g|list}", "{{'k': X}|length}",
            "{(X)[1:]}", "{X|reverse|list}{X|reverse|list}", "{X|sort}", "{X|unique|list}", "{X|map('string')|join}", "{X|batch(1)|list}"]
def _gen_templates():
    return [u.replace('X', s) for s in _gen_sources() for u in _gen_uses()]
bulk('generators', "filters that return generators or iterators in Jinja2 2.11 (select, reject, selectattr, rejectattr, map, batch, slice, unique, reverse), dict views and ranges, against every use: truthiness, single pass, len, last, subscripts, +, *, is sequence, ==, unpacking",
     _gen_templates(), lambda t, ok, r: ' at 0x' not in r and 'object at' not in r)

group('genmisc', "generators in macros, namespaces and loops; the single pass of |first and of in", [
 ("{% if []|select %}Y{% else %}N{% endif %}", {}), ("{% set v = [1]|select %}{v|list}{v|list}", {}),
 ("{ [1,2,3]|batch(2)|last }", {}), ("{ [1,2,3]|map('string')|length }", {}), ("{ [1,2,3]|slice(2)|length }", {}), ("{ [1,2]|reverse|length }", {}),
 ("{ ([3,1,2]|reverse)[0] }|{ ([3,1,2]|reverse)[1:] }", {}),
 ("{% set g = [1,2,3]|select('odd') %}{g|first}{g|first}{g|first}", {}),
 ("{% set g = [1,2,3,4]|select('even') %}{2 in g}{2 in g}{4 in g}", {}),
 ("{% set g = [1,2,3]|reverse %}{g|list}{g|list}", {}),
 ("{% set g = [3,1,2]|sort %}{g|list}{g|list}", {}),
 ("{% set g = [3,1,2]|map('string')|reverse %}{g|list}", {}),
 ("{% set g = [1,2,3]|batch(2) %}{% for b in g %}{b|sum}{% endfor %}{% for b in g %}{b|sum}{% endfor %}", {}),
 ("{% set l = [1,2,3] %}{% set a = l|select('odd')|list %}{a}{a}{a|length}", {}),
 ("{% set x = [] %}{% for i in [1,2,3]|reject('odd') %}{% set _ = x.append(i) %}{% endfor %}{x}", {}),
 ("{ range(5) == [0,1,2,3,4] }{ range(3) == range(3) }{ range(0) == range(0) }{ range(3) != [0,1,2] }", {}),
 ("{ range(3) }{ range(1, 5) }{ range(0, 10, 3) }{ range(5, 0, -2) }{ range(0) }", {}),
 ("{{'a': 1}.keys()}{{'a': 1}.values()}{{'a': 1}.items()}{ {}.keys() }", {}),
 ("{ range(2) + [1] }", {}), ("{ [1] + range(2) }", {}), ("{ range(2) * 2 }", {}),
 ("{% set r = range(3) %}{r|length}{r[0]}{r[-1]}{r[1:]}{r|list}{r|reverse|list}{r|sum}{3 in r}{r|first}{r|last}{r|max}", {}),
 ("{% set d = {'a':1,'b':2} %}{% set k = d.keys() %}{k|length}{k|list}{k|first}{k|last}{'a' in k}{k|sort}{k|join(',')}{k is iterable}{k is sequence}", {}),
 ("{% set d = {'a':1} %}{ d.keys()[0] }|{ d.values()[0] }|{ d.items()[0] }|", {}),
 ("{% set d = {'a':1} %}{ d.items()[1:] }", {}), ("{% set d = {'a':1} %}{ d.keys() + ['b'] }", {}), ("{% set d = {'a':1} %}{ d.keys() * 2 }", {}),
 ("{% set d = {'a':1} %}{ d.values()|list }{ d.items()|list }{ d.keys()|reverse|list }", {}),
 ("{% set d = {'a':1,'b':2} %}{% for k, v in d.items() %}{k}{v}{% endfor %}{% for k in d.keys() %}{k}{% endfor %}{% for k in d.keys() %}{k}{% endfor %}", {}),
 ("{% if {}.keys() %}T{% else %}F{% endif %}{% if {'a':1}.items() %}T{% else %}F{% endif %}{% if range(0) %}T{% else %}F{% endif %}", {}),
 ("{ x|default('d') }{ [1]|select|default('d') is iterable }", {}),
 ("{range(2)|default('d')}{range(0)|default('d', true)}{range(0)|default('d')}", {}), ("{{'a':1}.keys()|default('d')}{{}.keys()|default('d', true)}{{'a':1}.items()|default('d')}", {}),
 ("{% set r = range(2)|default('d') %}{r == [0, 1]}{r|list == [0, 1]}{r|list}", {}), ("{% set l = range(3)|list %}{l == [0,1,2]}{l}{l|length}", {}),
 ("{% set r = range(10) %}{r[2:5]}{r[::2]}{r[::-1]}{r[5:2]}{r[20:]}{r[2:5]|list}{r[::3]|sum}", {}), ("{% set r = range(1, 10, 2) %}{r[1:3]}{r[::-1]}{r[1:]|list}{r[0]}{r[-1]}", {}),
])

group('scopes', "scope of the else part of a for loop, of a filter block and of a block set: a set inside does not leak out", [
 ("{% for q in [] %}{% else %}{% set n = 1 %}{% endfor %}{n|default('-')}", {}),
 ("{% set n = 0 %}{% for q in [] %}{% else %}{% set n = 1 %}{% endfor %}{n}", {}),
 ("{% for q in [] %}{% else %}{% set n = 1 %}{n}{% endfor %}", {}),
 ("{% for q in [1] if q > 3 %}{% else %}{% set n = 1 %}{% endfor %}{n|default('-')}", {}),
 ("{% for q in [] %}{% else %}{% if true %}{% set n = 1 %}{% endif %}{n}{% endfor %}{n|default('-')}", {}),
 ("{% for q in [] %}{% else %}{% for z in [1] %}{% set n = z %}{% endfor %}{n|default('-')}{% endfor %}{n|default('-')}", {}),
 ("{% for q in [] %}{% else %}{% set a, b = 1, 2 %}{% endfor %}{a|default('-')}{b|default('-')}", {}),
 ("{% for q in [] %}{% else %}{% set a %}z{% endset %}{% endfor %}{a|default('-')}", {}),
 ("{% set n = 5 %}{% for q in [] %}{% else %}{n}{% endfor %}", {}),
 ("{% for q in [1] %}{% else %}{% set n = 1 %}{% endfor %}{n|default('-')}", {}),
 ("{% set n = 'g' %}{% filter upper %}{% set n = 'a' %}{n}{% endfilter %}{n}", {}),
 ("{% set z %}{% set n = 'a' %}{n}{% endset %}{z}{n|default('-')}", {}),
 ("{% set n = 'g' %}{% set z %}{% set n = 'a' %}{n}{% endset %}{z}{n}", {}),
 ("{% set n = 'g' %}{% set z %}{n}{% endset %}{z}", {}),
 ("{% filter upper %}{% for i in [1,2] %}{% set k = i %}{k}{% endfor %}{% endfilter %}{k|default('-')}", {}),
 ("{% set n = namespace(a=1) %}{% filter upper %}{% set n.a = 2 %}{% endfilter %}{n.a}", {}),
 ("{% set n = namespace(a=1) %}{% set z %}{% set n.a = 3 %}{% endset %}{n.a}", {}),
 ("{% macro m() %}{% filter upper %}{% set x = 'a' %}{x}{% endfilter %}{x|default('-')}{% endmacro %}{m()}", {}),
])

group('macroscope', "a macro sees the names of the place it is DEFINED in, not those of its caller", [
 ("{% set speed = 100 %}{% macro show() %}F{speed}{% endmacro %}{% macro move(speed) %}G1 F{speed} {show()}{% endmacro %}{move(5)}", {}),
 ("{% set i = 7 %}{% macro show() %}{i}{% endmacro %}{% for i in range(2) %}{show()}{% endfor %}", {}),
 ("{% macro show() %}{i}{% endmacro %}{% for i in range(2) %}{show()}{% endfor %}", {}),
 ("{% macro m() %}{loop.index|default('nl')}{% endmacro %}{% for q in [1] %}{m()}{% endfor %}", {}),
 ("{% macro a() %}{x}{% endmacro %}{% macro b() %}{% set x = 'bx' %}{a()}{% endmacro %}{b()}", {}),
 ("{% macro a() %}{x}{% endmacro %}{% set x = 'late' %}{a()}", {}),
 ("{% set x = 'early' %}{% macro a() %}{x}{% endmacro %}{% set x = 'late' %}{a()}", {}),
 ("{% macro a() %}{x}{% endmacro %}{% macro b(x) %}{a()}{% endmacro %}{b(1)}{a()}", dict(x='g')),
 ("{% macro a() %}{x}{% endmacro %}{% macro b(x) %}{a()}{% endmacro %}{b(1)}{a()}", {}),
 ("{% macro m() %}{% macro n() %}{k}{% endmacro %}{% set k = 5 %}{n()}{% endmacro %}{m()}", {}),
 ("{% macro m(k) %}{% macro n() %}{k}{% endmacro %}{n()}{% endmacro %}{m(1)}{m(2)}", {}),
 ("{% macro m() %}{% macro fact(n) %}{% if n < 2 %}1{% else %}{n * fact(n - 1)|int}{% endif %}{% endmacro %}{fact(4)}{% endmacro %}{m()}", {}),
 ("{% for i in [1,2] %}{% macro p() %}{i}{% endmacro %}{p()}{% endfor %}", {}),
 ("{% macro even(n) %}{% if n == 0 %}E{% else %}{odd(n - 1)}{% endif %}{% endmacro %}{% macro odd(n) %}{% if n == 0 %}O{% else %}{even(n - 1)}{% endif %}{% endmacro %}{even(3)}{odd(3)}", {}),
 ("{% macro m(x) %}{% if caller %}C{caller()}{% else %}N{% endif %}{% endmacro %}{m(1)}{% call m(1) %}c{% endcall %}", {}),
 ("{% macro m() %}{% if caller is defined %}D{% else %}U{% endif %}{% endmacro %}{m()}{% call m() %}x{% endcall %}", {}),
 ("{% macro m() %}{caller()}{% endmacro %}{% set n = 'v' %}{% for q in [1] %}{% call m() %}{n}{q}{% endcall %}{% endfor %}", {}),
 ("{% macro m() %}{{ 'x' if caller else 'y' }}{{ caller and 'a' }}{{ not caller }}{% endmacro %}{m()}{% call m() %}z{% endcall %}", {}),
 ("{% macro m() %}x{% endmacro %}{% if m %}T{% endif %}{% if not m %}F{% endif %}{{ m == m }}", {}),
 ("{% set x = 1 %}{% macro m(x=x) %}{x}{% endmacro %}{% set x = 2 %}{m()}{m(5)}", {}),
 ("{% macro m(a, b=a) %}{a}{b}{% endmacro %}{m(1)}{m(1,2)}", {}),
 ("{% macro m(a=b, b=2) %}{a}{b}{% endmacro %}{m()}{m(b=3)}{m(5)}", {}),
 ("{% set b = 9 %}{% macro m(a=b, b=2) %}{a}{b}{% endmacro %}{m()}", {}),
 ("{% macro m(a, b=2) %}{a}{b}{% endmacro %}{m()}{m(b=1)}", {}),
 ("{% macro m(x) %}{x}{% endmacro %}{% set f = m %}{f(3)}", {}),
 ("{% macro m(x) %}{x}{y}{% endmacro %}{% set y = 1 %}{% for y in [2] %}{m(0)}{% endfor %}", {}),
 ("{% macro m() %}{x}{% endmacro %}{% for x in [1] %}{% set x = 2 %}{m()}{% endfor %}", {}),
 ("{% macro m() %}{% for i in [1,2] %}{i}{% endfor %}{i|default('-')}{% endmacro %}{% set i = 'g' %}{m()}", {}),
 ("{% macro name() %}N{% endmacro %}{% macro m(name) %}{name}{% endmacro %}{m('x')}{name()}", {}),
 ("{% macro m() %}x{% endmacro %}{% macro n() %}{m()}{% endmacro %}{% macro m() %}y{% endmacro %}{n()}", {}),
])

group('macroattrs', "the attributes and the text of a macro object", [
 ("{% macro m(a, b=2) %}{% endmacro %}{m.name}{m.arguments}{m.catch_varargs}{m.catch_kwargs}{m.caller}", {}),
 ("{% macro m(a) %}{caller()}{% endmacro %}{m.caller}", {}),
 ("{% macro m(a) %}{varargs}{% endmacro %}{m.catch_varargs}{m.catch_kwargs}", {}),
 ("{% macro m(a) %}{kwargs}{% endmacro %}{m.catch_varargs}{m.catch_kwargs}", {}),
 ("{% macro m() %}x{% endmacro %}{ m }", {}), ("{% macro m() %}x{% endmacro %}{ [m] }", {}),
 ("{% macro m() %}{caller.name}{caller.arguments}{% endmacro %}{% call m() %}x{% endcall %}", {}),
 ("{% macro m() %}x{% endmacro %}{ m.nosuch|default('u') }", {}),
])

group('varargs', "varargs and kwargs of a macro, star arguments of a call", [
 ("{% macro f() %}{varargs}{kwargs}{% endmacro %}{f(1,2,a=3)}", {}),
 ("{% macro f() %}{varargs}{kwargs}{% endmacro %}{f()}", {}),
 ("{% macro m(a) %}{varargs}{% endmacro %}{m(1,2,3)}", {}), ("{% macro m(a) %}{varargs}{% endmacro %}{m(1)}", {}),
 ("{% macro m(a) %}{kwargs}{% endmacro %}{m(1,b=2)}", {}), ("{% macro m(a) %}{kwargs}{% endmacro %}{m(a=1)}", {}),
 ("{% macro m(a) %}{a}{% endmacro %}{m(1,2)}", {}), ("{% macro m(a) %}{a}{% endmacro %}{m(1,b=2)}", {}),
 ("{% macro m(a, b) %}{a}{b}{% endmacro %}{m(*[1,2])}{m(**{'a':3,'b':4})}{m(*[1], **{'b': 5})}", {}),
 ("{% macro m(a) %}{a}{varargs|length}{% endmacro %}{m(*'abc')}", {}),
 ("{% macro m(a, b) %}{a}{b}{% endmacro %}{m(*'xy')}{m(*(1, 2))}{m(*{'k': 1, 'j': 2})}", {}),
 ("{% macro m(a) %}{a}{% endmacro %}{m(*[1], *[2])}", {}),
 ("{ 'a b'.format(*'ab') }{ '{}{}'.format(*{'x':1,'y':2}) }{ '{}'.format(*[5]) }", {}),
 ("{% macro m(x) %}{x}{caller()}{% endmacro %}{% call m(1) %}c{% endcall %}", {}),
 ("{% macro m(x) %}{x}{caller()}{% endmacro %}{% call m(caller=1) %}c{% endcall %}", {}),
 ("{% macro m(x, caller) %}{x}{% endmacro %}{m(1)}", {}),
])

group('unpack', "tuple targets: nested, strings, dict keys, generators", [
 ("{% for a, b in {'xy':1} %}{a}{b}{% endfor %}", {}), ("{% for a, b in {(5,6):2} %}{a}{b}{% endfor %}", {}), ("{% for a, b in {1:2} %}{a}{b}{% endfor %}", {}),
 ("{% for a, b in {'ab': 1} %}{a}{b};{% endfor %}", {}), ("{% for a, b in {'a': 1} %}{a}{b};{% endfor %}", {}), ("{% for a, b in {'abc': 1} %}{a}{b};{% endfor %}", {}),
 ("{% for a, b in {'xy':1, 'zw': 2} %}{a}{b};{% endfor %}", {}), ("{% for a, b in {} %}{a}{b};{% else %}E{% endfor %}", {}),
 ("{% for a, (b, c) in [(1,(2,3))] %}{a}{b}{c}{% endfor %}", {}), ("{% for (a, b), c in [((1,2),3)] %}{a}{b}{c}{% endfor %}", {}),
 ("{% for a, (b, c) in [[1,[2,3]]] %}{a}{b}{c}{% endfor %}", {}), ("{% for (a, b), c in [[[1,2],3]] %}{a}{b}{c}{% endfor %}", {}),
 ("{% for a, (b, (c, d)) in [(1,(2,(3,4)))] %}{a}{b}{c}{d}{% endfor %}", {}), ("{% for a, (b, c) in [(1,(2,3,4))] %}{a}{b}{c}{% endfor %}", {}),
 ("{% for k, (a, b) in {'x': (1, 2)}.items() %}{k}{a}{b}{% endfor %}", {}),
 ("{% set a, (b, c) = 1, (2, 3) %}{a}{b}{c}", {}), ("{% set (a, b), c = (1, 2), 3 %}{a}{b}{c}", {}), ("{% set a, (b, c) = [1,[2,3]] %}{a}{b}{c}", {}),
 ("{% set (a, b), c = [[1,2],3] %}{a}{b}{c}", {}), ("{% set a, (b, c) = 1, 2 %}{a}{b}{c}", {}),
 ("{% for a, b in ['ab','cd'] %}{a}{b};{% endfor %}", {}), ("{% for a, b in ['xy','zw'] %}{a}-{b};{% endfor %}", {}), ("{% for a, b in ['abc'] %}{a}{b};{% endfor %}", {}),
 ("{% for a, b in [{'x':1,'y':2}] %}{a}{b}{% endfor %}", {}), ("{% for a, b in [{'k':1,'j':2}] %}{a}{b};{% endfor %}", {}),
 ("{% set a, b = 'xy' %}{a}{b}", {}), ("{% set a, b = 'xyz' %}{a}{b}", {}), ("{% set a, b = {'x': 1, 'y': 2} %}{a}{b}", {}), ("{% set a, b = {'x': 1} %}{a}{b}", {}),
 ("{% for a, b in {'ab':2}|list %}{a}{b}{% endfor %}", {}), ("{% for a, b in {'ab':2}.keys() %}{a}{b}{% endfor %}", {}),
 ("{% for a, b in {'a':1}.keys() %}{a}{b}{% endfor %}", {}), ("{% for a, b in 'abc' %}{a}{b}{% endfor %}", {}),
 ("{% for a, b in [1,2,3] %}{a}{b}{% endfor %}", {}), ("{% for a, b in [1,2,3,4,5,6]|batch(4)|list %}{a}{b}{% endfor %}", {}),
 ("{% set a, b = [1,2]|select %}{a}{b}", {}),
 ("{% for a, b in [[1,2],[3,4]] if true %}{loop.previtem}{loop.nextitem}|{% endfor %}", {}),
 ("{% for a, b in [[1,2],[3,4]] if b > 0 %}{loop.nextitem == [3,4]}{loop.nextitem == (3,4)}|{% endfor %}", {}),
 ("{% for a, (b, c) in [[1,[2,3]],[4,[5,6]]] if a > 0 %}{loop.nextitem}|{loop.previtem}|{% endfor %}", {}),
 ("{% for k, v in {'a':1,'b':2}.items() if v > 0 %}{loop.nextitem}{loop.previtem}|{% endfor %}", {}),
 ("{% for a, b in ['ab','cd'] if true %}{loop.nextitem}|{% endfor %}", {}), ("{% set a, b = [1,2,3]|select('odd') %}{a}{b}", {}),
 ("{% for a, b in [[1,2],[3,4]]|batch(1) %}{a}{b}{% endfor %}", {}), ("{% for a, b in [[1,2],[3,4]]|batch(2)|first %}{a}{b}{% endfor %}", {}),
 ("{% for a, b in [[1,2],[3,4]] if a > 1 %}{a}{b}{% endfor %}", {}),
 ("{% for a, b in [[1,2],[3,4]] %}{loop.previtem}{loop.nextitem}|{% endfor %}", {}),
 ("{% set a, b = 1 %}{a}", {}), ("{% set a, b = none %}{a}", {}),
 ("{% for a, b in {'k': 'v'}.items() %}{a}{b}{% endfor %}", {}),
])

group('recursive', "for loops with the recursive modifier: loop(children), loop.depth, loop.depth0", [
 ("{% for x in tree recursive %}{x.n}{% if x.c %}({loop(x.c)}){% endif %}{% endfor %}", dict(tree=[{'n':'a','c':[{'n':'b','c':[{'n':'c','c':[]}]},{'n':'d','c':[]}]}])),
 ("{% for x in tree recursive %}{x.n}{loop.depth}{loop.depth0}{loop.index}{loop.length}{% if x.c %}[{loop(x.c)}]{% endif %}{% endfor %}", dict(tree=[{'n':'a','c':[{'n':'b','c':[]},{'n':'c','c':[{'n':'d','c':[]}]}]},{'n':'e','c':[]}])),
 ("{% for x in [] recursive %}x{% endfor %}", {}), ("{% for x in [1] recursive %}{x}{loop.depth}{% endfor %}", {}),
 ("{% for x in [1,2,3,4] if x != 2 recursive %}{x}{% endfor %}", {}),
 ("{% for x in tree if x.k recursive %}{x.n}{% if x.c %}({loop(x.c)}){% endif %}{% endfor %}", dict(tree=[{'n':'a','k':1,'c':[{'n':'b','k':0,'c':[]},{'n':'c','k':1,'c':[]}]},{'n':'z','k':0,'c':[]}])),
 ("{% for x in tree recursive %}{x.n}{% if x.c %}({loop(x.c)}){% endif %}{% else %}E{% endfor %}", dict(tree=[])),
 ("{% for x in tree recursive %}{x}{% if x is iterable and x is not string %}<{loop(x)}>{% endif %}{% endfor %}", dict(tree=[1,[2,[3]],4])),
 ("{% for k, v in d.items() recursive %}{k}{% if v is mapping %}{{{loop(v.items())}}}{% else %}={v}{% endif %};{% endfor %}", dict(d={'a': 1, 'b': {'c': 2}})),
 ("{% for x in [1,2] %}{loop.depth}{loop.depth0}{% endfor %}", {}),
 ("{% for x in [1,2] recursive %}{loop(5)}{% endfor %}", {}),
 ("{% for x in tree recursive %}{x}{% if x < 3 %}{loop([x + 1])}{% endif %}{% endfor %}", dict(tree=[0])),
 ("{% for x in [1] %}{{ loop(1) }}{% endfor %}", {}),
])

group('groupby', "|groupby yields (grouper, list) named tuples", [
 ("{% for g in [{'k':1,'v':'a'},{'k':2,'v':'b'},{'k':1,'v':'c'}]|groupby('k') %}{g.grouper}:{g.list|map(attribute='v')|join}|{% endfor %}", {}),
 ("{% for k, l in [{'k':1,'v':'a'}]|groupby('k') %}{k}{l}{% endfor %}", {}), ("{ [{'k':1}]|groupby('k') }", {}), ("{ ([{'k':1}]|groupby('k'))|first }", {}),
 ("{% set g = [{'k':1}]|groupby('k')|first %}{g.grouper}{g.list}{g[0]}{g[1]}{g|length}", {}), ("{% set g = [{'k':1}]|groupby('k')|first %}{g.nosuch|default('u')}", {}),
 ("{% for g in [{'k':'b'},{'k':'a'},{'k':'b'}]|groupby('k') %}{g.grouper}{g.list|length}{% endfor %}", {}), ("{ []|groupby('k')|list }", {}),
 ("{% for g in [{'a': {'b': 1}}, {'a': {'b': 2}}, {'a': {'b': 1}}]|groupby('a.b') %}{g.grouper}{g.list|length}{% endfor %}", {}),
])

group('filterblock', "a chain of filters on a filter block", [
 ("{% filter upper|replace('A','x') %}abc{% endfilter %}", {}), ("{% filter trim|upper %}  abc {% endfilter %}", {}),
 ("{% filter upper %}abc{% endfilter %}{% filter lower|title %}ABC DEF{% endfilter %}", {}),
 ("{% filter replace('a','b')|replace('b','c')|upper %}aab{% endfilter %}", {}),
 ("{% filter wordcount|string %}a b c{% endfilter %}", {}), ("{% filter center(7)|trim %}ab{% endfilter %}", {}),
])

group('strip', "the - markers strip every character of Python's \\s, not only ASCII whitespace; one line terminator of any kind at the end is dropped", [
 ("x {%- if true %}y{% endif %}", {}), ("{% if true -%} y{% endif %}", {}), ("{ 1 -} y", {}), ("{# c -#} y", {}), ("{% raw -%} y {%- endraw %}z", {}),
 ("a  {%- if true %}y{% endif %}", {}), ("a{% if true -%}  y{% endif %}", {}), ("a　{%- if true %}y{% endif %}", {}), ("a{% if true -%}　y{% endif %}", {}),
 ("a  {%- if true %}y{% endif %}", {}), ("a{# x -#} b", {}), ("a {%- raw %}b{% endraw %}", {}),
 ("a\x1f{%- if true %}y{% endif %}", {}), ("a\x0b{%- if true %}y{% endif %}", {}), ("a\x1c{%- if true %}y{% endif %}", {}), ("a\u0085{%- if true %}y{% endif %}", {}),
 ("a {%- if true %}y{% endif %}", {}), ("a {%- if true %}y{% endif %}", {}), ("a {%- if true %}y{% endif %}", {}), ("a {%- if true %}y{% endif %}", {}),
 ("a​{%- if true %}y{% endif %}", {}), ("a﻿{%- if true %}y{% endif %}", {}), ("a᠎{%- if true %}y{% endif %}", {}),
 ("{% if true -%}   x\n y{% endif %}", {}), ("{{- 1 }} ", {}), (" {{- 1 }}", {}),
 ("{% raw %}a {% endraw -%} b", {}), ("{%- raw %} a {% endraw %}", {}), ("{% raw %} a {%- endraw %}", {}),
 ("{% for i in [1,2] -%} {i} {%- endfor %}", {}), ("{% set x -%} a {%- endset %}[{x}]", {}),
])

group('lines', "the lexer rebuilds the source as '\\n'.join(source.splitlines())", [
 ("a\fb", {}), ("a\x0bb", {}), ("a\x1cb", {}), ("a\x1db", {}), ("a\x1eb", {}), ("a\u0085b", {}), ("a b", {}), ("a b", {}), ("a\rb", {}), ("a\r\nb", {}), ("a\n\rb", {}),
 ("a\r", {}), ("\r", {}), ("a\r\r", {}), ("{ 1 }\x0c", {}), ("a\n\r", {}), ("a\n", {}), ("a\n\n", {}), ("\n", {}), ("\n\n", {}), ("", {}), ("a ", {}), ("a\u0085", {}), ("a\x0b\x0b", {}),
 ("{ 'a\x0cb' }", {}), ("{% set s %}a\x0cb{% endset %}{s}", {}), ("{% raw %}a\x0cb c{% endraw %}", {}), ("{ 'a\rb' }", {}),
 ("{ 'a' }\x0c{ 'b' }", {}), ("{% if true %}\x0c{% endif %}x", {}), ("{# a\x0cb #}c", {}), ("a\x0c\x0cb", {}), ("a\r\n\r\nb\r\n", {}),
 ("x\n{%- if true %}\ry{% endif %}\x0c", {}), ("a\x1fb", {}), ("a b", {}),
])

group('sigs', "a surplus positional or an unknown keyword argument of a filter is a TypeError", [
 ("{ [1]|first(1) }", {}), ("{ [1]|length(1) }", {}), ("{ [1]|list(1) }", {}), ("{ [1]|reverse(1) }", {}), ("{ [1]|string(1) }", {}), ("{ [1]|first(a=1) }", {}),
 ("{ [1]|last(1) }", {}), ("{ 'a'|upper(1) }", {}), ("{ 'a'|trim(1, 2) }", {}), ("{ 'a'|trim('a') }", {}), ("{ [2,1]|sort(false, false, none, 1) }", {}),
 ("{ [2,1]|sort(reverse=true) }{ [2,1]|sort(true) }{ [2,1]|sort(foo=1) }", {}), ("{ [1,2]|join(',', none, 3) }", {}), ("{ [1,2]|join(d=',') }", {}),
 ("{ 'a'|replace('a','b',1,2) }", {}), ("{ 'a'|replace('a') }", {}), ("{ 'abc'|truncate(2, true, '', 0, 1) }", {}), ("{ x|default(1, true, 3) }", {}),
 ("{ x|default(default_value=1) }{ x|default(1, boolean=true) }{ x|default(nosuch=1) }", {}), ("{ 1.5|round(1, 'floor', 3) }", {}), ("{ 1.5|round(precision=1, method='ceil') }", {}),
 ("{ [1,2]|batch(2, 0, 1) }", {}), ("{ [1,2]|slice(2, 0, 1) }", {}), ("{ [1]|map('string', 5)|list }", {}), ("{ [1]|sum(none, 0, 1) }", {}),
 ("{ [{'x':1}]|selectattr('x','odd')|list }", {}), ("{ [{'x':1}]|selectattr('x','odd',1)|list }", {}), ("{ [{'x':1}]|selectattr('x','defined',1)|list }", {}),
 ("{ [1]|tojson(1,2) }", {}), ("{ [1]|tojson(indent=2) }", {}), ("{ 'x'|int(1, 2, 3) }", {}), ("{ 'x'|float(1, 2) }", {}), ("{ 'x'|int(base=2) }", {}), ("{ 'x'|int(default=3) }", {}),
 ("{ [3,1]|max(true, none, 1) }", {}), ("{ [3,1]|unique(true, none, 1)|list }", {}), ("{ 'a'|center(5, 1) }", {}), ("{ {'a':1}|dictsort(false, 'key', false, 1) }", {}),
 ("{ [1]|first|string(1) }", {}), ("{ 'a%s'|format(1) }", {}), ("{ [[1,2]]|groupby(0, 1) }", {}), ("{ [1]|attr('x', 1) }", {}), ("{ [1]|items }", {}), ("{ {'a':1}|items }", {}),
])

group('namespace', "namespace() is its own class: always true, attributes only, not iterable, equal only to itself", [
 ("{% set n = namespace(a=1) %}{ n == namespace(a=1) }{ n == n }{ n != n }", {}), ("{% set n = namespace(a=1) %}{ n|list }", {}), ("{% set n = namespace(a=1) %}{ n.items() }", {}),
 ("{% set n = namespace(a=1) %}{ 'a' in n }", {}), ("{% set n = namespace(a=1) %}{n}", {}), ("{% set n = namespace() %}{n}", {}), ("{% set n = namespace(a=[1,'x']) %}{n}{ [n] }", {}),
 ("{% if namespace() %}T{% else %}F{% endif %}", {}), ("{% set n = namespace(a=1) %}{ n is mapping }{ n is iterable }{ n is sequence }{ n is defined }{ n is string }", {}),
 ("{% set n = namespace(a=1) %}{ n.a }{ n['a'] }{ n.b|default('d') }", {}), ("{% set n = namespace(a=1) %}{% set n.a = n.a + 1 %}{% set n.b = 5 %}{ n.a }{ n.b }", {}),
 ("{% set n = namespace(a=1) %}{ n.get('a') }", {}), ("{% set n = namespace(a=1) %}{ n.keys() }", {}), ("{% set n = namespace(a=1) %}{ n.update({'a': 2}) }", {}),
 ("{% set n = namespace(a=1) %}{ n|tojson }", {}), ("{% set n = namespace(a=1) %}{ n|length }", {}), ("{% set n = namespace(a=1) %}{ n|string }", {}),
 ("{% set n = namespace(a=1) %}{ [n]|map('string')|join }", {}), ("{% set n = namespace(a=1) %}{% for k in n %}{k}{% endfor %}", {}),
 ("{% set ns = {} %}{% set ns.a = 1 %}{ ns }", {}), ("{% set ns = [] %}{% set ns.a = 1 %}", {}), ("{% set ns = namespace(a=1, a=2) %}{ns.a}", {}),
 ("{% set n = namespace(a=1) %}{% set m = n %}{% set m.a = 9 %}{ n.a }", {}), ("{% set n = namespace(a=1) %}{% macro f(x) %}{% set x.a = 5 %}{% endmacro %}{ f(n) }{ n.a }", {}),
 ("{% set n = namespace({'a': 1}) %}{ n.a }", {}), ("{% set n = namespace(**{'a': 1}) %}{ n.a }", {}),
 ("{% set ns = namespace(c=0) %}{% for i in [1,2,3] %}{% set ns.c = ns.c + i %}{% endfor %}{ ns.c }", {}),
 ("{% set n = namespace(a=1) %}{ n == {'a': 1} }{ {'a': 1} == n }", {}),
 ("{% set ns = namespace(a=1) %}{ ns.a|string }{ ns|attr('a') }{ ns|attr('b') is undefined }", {}), ("{% set ns = namespace(a=1) %}{% set ns.a = ns %}{ ns.a.a }", {}),
 ("{% set ns = namespace(a=1) %}{% set ns.l = [ns] %}{ ns }", {}),
])

group('constfold', "constants Jinja2 folds when it compiles: a list repeated by an int has independent members; a subscript of constants gives an Undefined", [
 ("{% set l = [[0]] * 3 %}{% set _ = l[0].append(1) %}{l}", {}), ("{% set t = ([0],) * 2 %}{% set _ = t[0].append(1) %}{t}", {}), ("{% set l = 2 * [[]] %}{% set _ = l[0].append(1) %}{l}", {}),
 ("{% set l = [{}] * 2 %}{% set _ = l[0].update({'a':1}) %}{l}", {}), ("{% set b = [0] %}{% set l = [b] * 3 %}{% set _ = l[0].append(1) %}{l}", {}),
 ("{% set l = [[[0]]] * 2 %}{% set _ = l[0][0].append(1) %}{l}", {}), ("{% set l = [[0]] * 3 %}{% set m = l * 2 %}{% set _ = m[0].append(1) %}{m}", {}),
 ("{% set n = 3 %}{% set l = [[0]] * n %}{% set _ = l[0].append(1) %}{l}", {}),
 ("{ [1,2,3,4][0:4/2] }|{ 'abc'['a':] }|{ [1,2,3][1.0:] }|", {}), ("{ {'a':1}[1:] }|{ {}[::-1] }|{ {'a':1}[[0]] }|{ {(1,2):3}[[]] }|", {}),
 ("{ {'a':1}[(1,[2])] }|{ [1][1:'x'] }|{ (1,2)[None:'a'] }|", {}), ("{% set d = {'a':1} %}{ d[[0]] }|{ d[{}] }|{ [1,2][[0]] }|{ d[(1,[2])] }|", {}),
 ("{ {(1,2):3}[1,2] }|{ {(1,2):3}[(1,2)] }|{ {(1,2):3}[2,1] }", {}), ("{% set d = {(1,2):3} %}{ d[1,2] }|", {}),
 ("{ ([1]|first)[1:] }|", {}), ("{% set d = {'a': 1} %}{ d['a'][1:] }", {}), ("{ [1,2,3][::0] }", {}),
 ("{% set d = {'a':1} %}{ d[1:] }", {}), ("{% set l = [1] %}{ l[1:'x'] }", {}),
])

group('livelist', "a for loop over a list follows the list while the body changes it; a dict may not change size under its loop", [
 ("{% set l = [1,2,3] %}{% for x in l %}{x}{% set _ = l.pop(0) %}{% endfor %}{l}", {}),
 ("{% set l = [1,2,3,4] %}{% for i in l %}{% set _ = l.remove(i) %}{i}{% endfor %}{l}", {}),
 ("{% set l = [1,2,3] %}{% for x in l %}{x}{% if x==1 %}{% set _ = l.append(9) %}{% endif %}{% endfor %}{l}", {}),
 ("{% set l = [3,1,2] %}{% for x in l %}{% set _ = l.sort() %}{x}{% endfor %}{l}", {}),
 ("{% set l = [1,2,3] %}{% for x in l %}{x}{loop.last}{% if x==1 %}{% set _ = l.pop() %}{% endif %}{% endfor %}", {}),
 ("{% set l = [1,2,3] %}{% for x in l %}{x}{% if loop.first %}{% set _ = l.insert(0, 0) %}{% endif %}{% endfor %}", {}),
 ("{% set l = [1,2,3] %}{% for x in l %}{x}{% set _ = l.clear() %}{% endfor %}{l}", {}),
 ("{% set l = [1,2,3] %}{% for x in l %}{x}{% if loop.first %}{% set _ = l.extend([7, 8]) %}{% endif %}{% endfor %}", {}),
 ("{% set l = [1,2,3] %}{% for x in l %}{x}{loop.revindex}{loop.length}{% if x == 1 %}{% set _ = l.pop() %}{% endif %}{% endfor %}", {}),

 ("{% set l = [1,2,3] %}{% for x in l|list %}{x}{% set _ = l.pop() %}{% endfor %}{l}", {}),
 ("{% set l = [1,2,3] %}{% for x in l %}{loop.nextitem}{% set _ = l.pop() %}{% endfor %}", {}),
 ("{% set l = [1,2] %}{% for x in l %}{% for y in l %}{x}{y}{% endfor %}{% set _ = l.pop() %}{% endfor %}", {}),
 ("{% set t = (1,2,3) %}{% for x in t %}{x}{% endfor %}", {}),
 ("{% set d = {'a':1} %}{% for k in d %}{% set _ = d.update({'n':1}) %}{% endfor %}ok", {}),
 ("{% set d = {'a':1,'b':2} %}{% for k in d %}{% set _ = d.pop('b') %}{% endfor %}ok", {}),
 ("{% set d = {'a':1,'b':2} %}{% for k in d %}{% set _ = d.update({'a': 5}) %}{k}{d[k]}{% endfor %}", {}),
 ("{% set d = {'a':1} %}{% for k in d %}{% set _ = d.update({'n':1}) %}{% break %}{% endfor %}ok", {}),
 ("{% set d = {'a':1,'b':2} %}{% for k in d %}{% if k == 'a' %}{% set _ = d.pop('a') %}{% endif %}{% endfor %}ok", {}),
 ("{% set d = {'a':1} %}{% for k in d.keys() %}{k}{% endfor %}{% set _ = d.update({'n':1}) %}{% for k in d.keys() %}{k}{% endfor %}", {}),
 ("{% set l = [1,2,3] %}{% for x in l %}{% set _ = l.append(x) %}{% if loop.index > 5 %}{% set _ = l.clear() %}{% endif %}{x}{% endfor %}", {}),
])

group('reprcf', "repr of format and private-use characters inside containers; \\U escapes above U+FFFF", [
 ("{ ['؀'] }{ ('￹',) }{ {'': 1} }{ ['\U000e0001'] }", {}), ("{ [''] }{ [''] }{ ['\U000f0000'] }{ ['\U0010fffd'] }", {}),
 ("{ ['؜'] }{ ['۝'] }{ ['܏'] }{ ['࢐'] }{ ['࣢'] }{ ['￺'] }{ ['\U0001d173'] }{ ['\U000e0020'] }{ ['\U000e007f'] }", {}),
 ("{ ['a؀b']|string|length }", {}), ("{ 'a؀b'|list|length }{ ['؀'][0]|length }", {}), ("{ {'؀': ''} }", {}),
 ("{ ['­', '​', '⁠', '﻿', '⁦'] }", {}), ("{ ['؅', '؆'] }", {}), ("{ ['\U00013430', '\U0001bca0', '\U000110bd'] }", {}),
 ("{ ['\U0001f600'] }{ ['é', 'ü', '日本'] }", {}), ("{ '؀'|string }{ ['؀']|join }", {}), ("{ ('؀', '') }", {}),
])

group('tojsonkeys', "|tojson of a dict with non-string keys", [
 ("{ {1:2}|tojson }{ {None:1}|tojson }{ {true:1}|tojson }{ {false:1}|tojson }{ {1.5:1}|tojson }", {}), ("{ {(1,2):3}|tojson }", {}),
 ("{ {1:2, 'a': 3}|tojson }", {}), ("{ {2:1, 1:2}|tojson }", {}), ("{ {'b': 1, 2: 1, None: 0}|tojson }", {}), ("{ {1: {2: 3}}|tojson }", {}), ("{ {1e20: 1}|tojson }{ {0.1: 1}|tojson }", {}),
])

group('undefarg', "an Undefined given as an argument is a value, not a missing argument", [
 ("{ 'x'|int(nosuch) }|{ 'x'|float(nosuch) }|{ 'x'|int(5) }{ 'x'|float(2) }{ 'x'|int }{ 'x'|float }", {}), ("{ '7'|int(nosuch) }{ '7'|float(nosuch) }", {}),
 ("{ x|int(nosuch) }", {}), ("{ none|int(nosuch) }|{ none|float(nosuch) }|{ [1]|int(nosuch) }|{ {}|float(nosuch) }", {}),
 ("{ 'x'|int(default=nosuch) }|{ 'x'|float(default=nosuch) }", {}), ("{ params.X|int(params.Y) }", {}), ("{ 'x'|int(nosuch, 16) }|", {}), ("{ 'ff'|int(nosuch, 16) }", {}),
 ("{ 'x'|int(nosuch) + 1 }", {}), ("{ ('x'|int(nosuch)) is defined }{ ('x'|int(nosuch)) is undefined }", {}), ("{ 'x'|int(nosuch)|default('d') }", {}),
 ("{ (1.5)|round(nosuch) }", {}), ("{ (1.5)|round(precision=nosuch) }", {}), ("{ (1.5)|round(1, nosuch) }", {}), ("{ [1,2,3]|sum(start=nosuch) }", {}), ("{ [1,2,3]|sum(0, nosuch) }", {}),
])

group('attrundef', "|attr of an Undefined raises; an Undefined is callable until it is called", [
 ("{ []|first|attr('x') }", {}), ("{ ((1,)[3])|attr('0') }", {}), ("{ {}.x|attr('y') }", {}), ("{ x_|attr('y') }", {}), ("{ [1]|attr('x') }|{ 'a'|attr('upper') is callable }", {}),
 ("{ ([]|first) is callable }", {}), ("{ u_ is callable }{ x is callable }", {}), ("{ u_ is callable != 0 }", {}), ("{ [] is callable }{ 1 is callable }{ none is callable }", {}),
 ("{% macro m() %}{% endmacro %}{ m is callable }{ range is callable }{ namespace is callable }", {}),
])

group('loopctl', "Klipper's environment has no loop controls: break and continue are unknown tags", [
 ("{% for i in [1,2,3] %}{% if i == 2 %}{% break %}{% endif %}{i}{% endfor %}", {}), ("{% for i in [1,2,3] %}{% if i == 2 %}{% continue %}{% endif %}{i}{% endfor %}", {}),
 ("{% if false %}{% break %}{% endif %}x", {}), ("{% break %}", {}), ("{% for i in [] %}{% continue %}{% endfor %}x", {}), ("{% for i in [1] %}{%- break -%}{% endfor %}", {}),
])

group('rawend', "a raw block that never ends: an error, except at the very end of the template", [
 ("{% raw %}", {}), ("{% raw %}abc", {}), ("a{% raw %}", {}), ("{% raw %}abc{% endraw %}d", {}), ("{%- raw -%}", {}), ("{% raw %}\n", {}), ("{% raw %} {% raw %}", {}), ("{% raw %}{% endraw", {}),
 ("{% raw %}{{ x }}{% endraw %}{ 1 }", {}), ("{% raw %}{% endraw %}", {}),
])

group('cycles', "a container that contains itself prints as [...] / {...} / (...)", [
 ("{% set a = [1] %}{% set _ = a.append(a) %}{a}", {}), ("{% set a = {} %}{% set _ = a.update({'a': a}) %}{a}", {}), ("{% set a = (1,[2]) %}{% set _ = a[1].append(a) %}{a}", {}),
 ("{% set a = [1] %}{% set _ = a.append(a) %}{a|string|length}", {}), ("{% set a = [1] %}{% set _ = a.append([a]) %}{a}", {}), ("{% set a = [1] %}{% set b = [a, a] %}{b}", {}),
 ("{% set a = [1] %}{% set _ = a.append(a) %}{[a]}{ {'k': a} }", {}), ("{% set a = {'x': 1} %}{% set b = {'a': a, 'b': a} %}{b}", {}),
 ("{% set a = [1] %}{% set _ = a.extend(a) %}{a}", {}), ("{% set a = [1,2] %}{% set _ = a.extend(a) %}{a}", {}),
])

group('testops', "the operator names of the tests, as selectattr('x', '==', 1) uses them", [
 ("{ [{'x':1},{'x':2}]|selectattr('x','==',1)|list }", {}), ("{ [1,2,3]|select('>=', 2)|list }", {}), ("{ [1,2,3]|select('<=', 2)|list }", {}), ("{ [1,2,3]|reject('!=', 2)|list }", {}),
 ("{ [1,2,3]|select('<', 2)|list }", {}), ("{ [1,2,3]|select('>', 2)|list }", {}), ("{ [1,2,3]|select('eq', 2)|list }{ [1,2,3]|select('ne', 2)|list }", {}),
 ("{ [1,2,3]|select('lt', 2)|list }{ [1,2,3]|select('le', 2)|list }{ [1,2,3]|select('gt', 2)|list }{ [1,2,3]|select('ge', 2)|list }", {}),
 ("{ [1,2,3]|select('lessthan', 2)|list }{ [1,2,3]|select('greaterthan', 2)|list }{ [1,2,3]|select('equalto', 2)|list }", {}),
 ("{ [{'x':'a'},{'x':'b'}]|selectattr('x','==','a')|map(attribute='x')|list }", {}), ("{ [{'x':1}]|selectattr('x','nosuch')|list }", {}), ("{ [1]|select('nosuch')|list }", {}),
 ("{ [1,2,3]|select('in', [2,3])|list }", {}), ("{ [1,2,3]|select('divisibleby', 2)|list }", {}), ("{ ['a','B']|select('lower')|list }{ ['a','B']|select('upper')|list }", {}),
])

group('kwnames', "a keyword argument name that is not an identifier is a syntax error, not a crash", [
 ("{ dict(1=2) }", {}), ("{ dict('a'=2) }", {}), ("{ range(1=2) }", {}), ("{ f(1=2) }", {}), ("{ [1]|sort(1=2) }", {}), ("{ [1]|map(1=2) }", {}), ("{ [].append(1=2) }", {}),
 ("{ {}.update('a'=2) }", {}), ("{ 'a'.join(1=2) }", {}), ("{ namespace(1=2) }", {}), ("{ dict(a=1, 2=3) }", {}), ("{ dict(a=1) }", {}), ("{ dict(a.b=1) }", {}),
 ("{ [1]|first(x.y=1) }", {}), ("{% macro m(a) %}{% endmacro %}{ m(1=2) }", {}), ("{% macro m(a) %}{% endmacro %}{% call m(1=2) %}{% endcall %}", {}), ("{ dict(a=) }", {}), ("{ dict(=1) }", {}),
 ("{ ('a')=1 }", {}), ("{ f(a=1)=2 }", {}), ("{ 'a'.upper(1=2)(3=4) }", {}),
])

group('views', "dict views are live: they follow later changes of the dict; a loop over a dict (or a view) raises when its size changes and shows the values as they are now", [
 ("{% set d = {'a':1} %}{% set k = d.keys() %}{% set _ = d.update({'b':2}) %}{k|list}{k|length}", {}),
 ("{% set d = {'a':1} %}{% set k = d.values() %}{% set _ = d.clear() %}{k|list}{k|length}", {}),
 ("{% set d = {'a':1} %}{% set k = d.items() %}{% set _ = d.update({'b':2}) %}{k|list}{k|length}", {}),
 ("{% set d = {'a':1} %}{% set k = d.items() %}{% set _ = d.__setitem__('a', 5) %}{k|list}{k|first}", {}),
 ("{% set d = {'a':1} %}{% set k = d.keys() %}{% set _ = d.pop('a') %}{k|list}{k|length}{'a' in k}{k}", {}),
 ("{% set d = {'a':1} %}{% set k = d.values() %}{% set _ = d.update({'b':2}) %}{k}{k|sum}{k|max}{1 in k}{2 in k}", {}),
 ("{% set d = {'a':1} %}{% set k = d.keys() %}{% set _ = d.update({'b':2}) %}{% for x in k %}{x}{% endfor %}", {}),
 ("{% set d = {'a':1} %}{% set k = d.keys() %}{% set _ = d.update({'b':2}) %}{% set _ = d.update({'c':3}) %}{k|join(',')}", {}),
 ("{% set d = {'a':1} %}{% set a = d.keys() %}{% set b = d.keys() %}{a == b}{% set _ = d.update({'b':2}) %}{a|list == b|list}", {}),
 ("{% set p = {'a':1,'b':2} %}{% for k in p.keys() %}{% set _ = p.pop(k) %}{% endfor %}{p}", {}),
 ("{% set p = {'a':1,'b':2} %}{% for k in p.values() %}{% set _ = p.clear() %}{% endfor %}{p}", {}),
 ("{% set p = {'a':1,'b':2} %}{% for k, v in p.items() %}{% set _ = p.update({'c':3}) %}{k}{% endfor %}", {}),
 ("{% set p = {'a':1,'b':2} %}{% for k in p %}{% set _ = p.update({'c':3}) %}{k}{% endfor %}", {}),
 ("{% set p = {'a':1,'b':2} %}{% for k in p %}{% set _ = p.pop('b') %}{k}{% endfor %}", {}),
 ("{% set p = {'a':1,'b':2} %}{% for k in p %}{% set _ = p.update({'a':9}) %}{k}{p[k]}{% endfor %}", {}),
 
 ("{% set l = {'a':[1],'b':[2]} %}{% for k, x in l.items() %}{% set _ = l.__setitem__('b', [9]) %}{x}{% endfor %}", {}),
 ("{% set l = {'a':[1],'b':[2]} %}{% for x in l.values() %}{% set _ = l.__setitem__('b', [9]) %}{x}{% endfor %}", {}),
 ("{% set l = {'a':[1],'b':[2]} %}{% for k, x in l.items() %}{% set _ = l.__setitem__('a', [7]) %}{x}{% endfor %}", {}),
 
 
 ("{% set l = {'a':1,'b':2} %}{% for k, x in l.items() %}{% set _ = l.pop('zz', 0) %}{k}{x}{% endfor %}", {}),
 ("{% set l = {'a':1} %}{% for k in l %}{% set _ = l.__setitem__('a', 2) %}{k}{% endfor %}{l}", {}),
 ("{% set l = {'a':1} %}{% for k in l %}{% set _ = l.setdefault('a', 2) %}{k}{% endfor %}{l}", {}),
 ("{% set l = {'a':1} %}{% for k in l %}{% set _ = l.setdefault('b', 2) %}{k}{% endfor %}{l}", {}),
 ("{% set l = {'a':1} %}{% for k in l %}{% set _ = l.popitem() %}{% set _ = l.update({'z': 1}) %}{k}{% endfor %}{l}", {}),
 ("{% set l = {'a':1,'b':2} %}{% for k in l %}{% set _ = l.popitem() %}{k}{% endfor %}{l}", {}),
 ("{% set d = {'a':1} %}{% for k in d %}{% endfor %}{% set _ = d.update({'b':2}) %}{% for k in d %}{k}{% endfor %}", {}),
 ("{% set d = {'a':1,'b':2} %}{% for k in d.keys() %}{% if k == 'a' %}{% break %}{% endif %}{% endfor %}x", {}),
 ("{% set d = {'a':1} %}{{d.keys()}{d.values()}{d.items()}}", {}),
 ("{% set d = {'a':1} %}{d.keys()|list}{d.values()|list}{d.items()|list}{d.keys()|length}", {}),
])

group('rangeobj', "range: start, stop, step; a long range is never built (length, first, last are arithmetic); it prints as its class", [
 ("{ range(3).start }{ range(3).stop }{ range(3).step }", {}), ("{ range(2, 9, 3).start }{ range(2, 9, 3).stop }{ range(2, 9, 3).step }", {}),
 ("{ range(9, 2, -3).start }{ range(9, 2, -3).stop }{ range(9, 2, -3).step }", {}), ("{ range(5)[1:3].start }{ range(5)[1:3].stop }{ range(10)[::2].step }", {}),
 ("{ range(3).nosuch|default('n') }", {}), ("{ range(3).count(1) }{ range(3).index(2) }", {}),
 ("{ range(2**40)|length }", {}), ("{ range(2**40)|first }{ range(2**40)|last }", {}), ("{ range(2**62)|first }{ range(2**62)|last }", {}),
 ("{ range(-2**40, 0)|length }{ range(0, -2**40, -1)|length }{ range(0, -2**40, -1)|last }", {}), ("{ range(0, 2**40, 2**38)|list }", {}),
 ("{ range(0, 2**40, 2**38)|length }{ range(0, 2**40, 2**38)|last }", {}), ("{ range(0, 2**62, 2**60)|list|length }", {}),
 ("{ range(10**6)|length }{ range(10**6)|first }{ range(10**6)|last }{ range(10**5 + 1)|length }", {}), ("{ range(100000)|sum }{ range(10**5 + 7)|sum }", {}),
 ("{% if range(2**40) %}T{% else %}F{% endif %}{% if range(2**40, 0) %}T{% else %}F{% endif %}", {}), ("{ range(2**40) is iterable }{ range(2**40) is sequence }", {}),
 ("{ []|first|default('e') }{ range(0)|first|default('e') }{ range(0)|last|default('e') }", {}), ("{ range(5)|first }{ range(5)|last }{ range(1, 6, 2)|last }{ range(6, 1, -2)|last }", {}),
 ("{ range(3)|length }{ range(0)|length }{ range(3, 1)|length }{ range(1, 3)|count }", {}), ("{ range(3) == range(3) }{ range(3) == range(0, 3, 1) }{ range(0) == range(5, 1) }", {}),
 ("{ range }|{ dict }|{ namespace }", {}), ("{ range(3) }{ range(1, 3) }{ range(1, 9, 2) }{ range(2**40) }", {}),
 ("{ range.__name__ }{ namespace.__name__ }{ dict.__name__ }", {}), ("{ range(2**40)|string }{ range(2**40)|string|length }", {}),
 ("{% for i in range(2**40) %}{i}{% if i == 3 %}{% set _ = 1 %}{% break %}{% endif %}{% endfor %}", {}), ("{ range(2**30)|first }", {}),
 ("{ range(10**6)|list|length }", {}), 
])

group('genrepr', "generators and iterators print as objects (the address cannot match, the text is as long as CPython's)", [
 ("{% set d = {'k': []|select} %}{d|string|length > 10}", {}), ("{ ([]|select|string)|length > 10 }{ ([1]|map('string')|string)|length > 10 }", {}),
 ("{ [1]|reverse|string|length > 10 }{ (1,)|reverse|string|length > 10 }{ range(3)|reverse|string|length > 10 }", {}),
 ("{ {'a':1}|reverse|string|length > 10 }{ {'a':1}.items()|reverse|string|length > 10 }", {}),
 ("{ [1]|batch(1)|string|length > 10 }{ [1]|slice(1)|string|length > 10 }{ [1]|unique|string|length > 10 }", {}),
 ("{ [{'a':1}]|selectattr('a')|string|length > 10 }{ [1]|reject('odd')|string|length > 10 }{ [{'a':1}]|rejectattr('a')|string|length > 10 }", {}),
 ("{ 'select_or_reject' in ([1]|select|string) }{ 'do_map' in ([1]|map('string')|string) }{ 'do_batch' in ([1]|batch(1)|string) }", {}),
 ("{ 'do_slice' in ([1]|slice(1)|string) }{ 'do_unique' in ([1]|unique|string) }{ 'list_reverseiterator' in ([1]|reverse|string) }", {}),
 ("{ 'generator object' in ([1]|select|string) }{ 'generator object' in ([1]|list|string) }{ [[1]|select]|string|length > 10 }", {}),
 ("{ [1]|select|string is string }{ ([1]|select|string)[0] }{ ([1]|select|string)[-1] }", {}),
 ("{ [1]|select|string|first }{ [1]|reverse|string|first }{ range(3)|reverse|string|first }", {}),
 ("{% set g = [1,2]|select %}{ g|string|length > 10 }{ g|list }", {}), ("{% set g = [1,2]|select %}{ g|list }{ g|string|length > 10 }", {}),
])

group('undefarg2', "an Undefined passed as an argument is a value: map/select/sum/groupby attributes, sort, min, max, unique, join, dict.update; attributes found by getattr", [
 ("{ [1,2,3]|sum(nosuch) }", {}), ("{ []|sum(nosuch) is defined }", {}), ("{ [1,2,3]|sum(attribute=nosuch) }", {}), ("{ [1,2,3]|sum(start=nosuch) }", {}),
 ("{ [1,2,3]|map(attribute=nosuch)|list }", {}), ("{ [{'a':1}]|map(attribute=nosuch)|list }", {}), ("{ [1,2,3]|map(attribute=nosuch)|join('-') }", {}),
 ("{ [{'a':1}]|map(attribute='a')|list }{ [{'a':1}]|map(attribute='b', default=5)|list }{ [{'a':1}]|map(attribute='b')|list }", {}),
 ("{ [1,2,3]|map(attribute=nosuch, default=7)|list }", {}),
 ("{ [3,1,2]|sort(attribute=nosuch) }", {}), ("{ [3,1,2]|min(attribute=nosuch) }", {}), ("{ [3,1,2]|max(attribute=nosuch) }", {}),
 ("{ [3,1,2]|unique(attribute=nosuch)|list }", {}), ("{ [3,1,2]|join(attribute=nosuch) }", {}), ("{ [3,1,2]|join('-', nosuch) }", {}),
 ("{ [3,1,2]|sort(false, false, nosuch) }", {}), ("{ [{'a':2},{'a':1}]|sort(attribute='a')|map(attribute='a')|list }", {}),
 ("{% set d = {} %}{ d.update(nosuch) }", {}), ("{% set d = {'a':1} %}{ d.update(nosuch) }{d}", {}), ("{% set d = {} %}{ d.update(a=nosuch) }{d|length}", {}),
 ("{% set d = {} %}{ d.update({'a':nosuch}) }{d|length}", {}), ("{% set l = [] %}{ l.extend(nosuch) }{l}", {}), ("{% set l = [1] %}{ l.append(nosuch) }{l|length}", {}),
 ("{ {nosuch: 1} }{ {nosuch: 1}|length }{ {nosuch: 1}[nosuch] }{ {nosuch: 1}[other] }", {}), ("{ {}.get(nosuch) }{ {'a':1}.get(params.X) }{ {'a':1}.get(nosuch, 5) }", {}),
 ("{% set d = {} %}{ d.setdefault(nosuch) }{ d.setdefault(nosuch, 3) }{d|length}{ d.pop(nosuch, 1) }{d|length}", {}), ("{% set d = {'a':1} %}{ nosuch in d }{ d[nosuch] is defined }{ d.pop(nosuch, 'x') }", {}),
 ("{% set d = {} %}{% set _ = d.update({nosuch: 1}) %}{ d }{ nosuch in d }{ d.keys()|list }{ d.keys()|first is undefined }", {}), ("{ [] in {}.keys() }", {}), ("{ [] in {}.values() }{ [1] in {'a':[1]}.values() }", {}),
 ("{ {'a':1}.get([]|first) }{ [nosuch, nosuch]|unique|list|length }{ {nosuch: 1, other: 2}|length }", {}), ("{ (nosuch,) == (other,) }{ nosuch == other }{ [nosuch] == [other] }{ {nosuch: 1} == {other: 1} }", {}),
 ("{ [1,2,3]|selectattr(0)|list }", {}), ("{ [[1],[0],[]]|selectattr(0)|list }", {}), ("{ [[1],[0],[]]|rejectattr(0)|list }", {}),
 ("{ [1,0,2]|selectattr(none)|list }", {}), ("{ [1,0,2]|rejectattr(none)|list }", {}), ("{ [1,0,2]|selectattr(nosuch)|list }", {}),
 ("{ [[1],[0],[]]|selectattr(0, 'odd')|list }", {}), ("{ [[1],[0],[]]|selectattr(-1, 'even')|list }", {}), ("{ [1,0,2]|selectattr(none, 'odd')|list }", {}),
 ("{ [[1],[2]]|selectattr(true)|list }", {}), ("{ [1,2]|map(attribute=none)|list }", {}), ("{ [[1],[2]]|map(attribute=0)|list }", {}),
 ("{ [[1],[2]]|map(attribute='0')|list }", {}), ("{ [[1],[2]]|map(attribute=1.5)|list }", {}),
 ("{% for g, l in [1,2,3]|groupby('real') %}{g}:{l}{% endfor %}", {}), ("{ [1,2,3]|map(attribute='real')|list }{ [1.5]|map(attribute='imag')|list }", {}),
 ("{ [1,2,2]|groupby('real')|map(attribute='grouper')|list }", {}), 
 ("{ [{'keys': 5}]|map(attribute='keys')|list }", {}),
 ("{ [1,2]|groupby(nosuch)|list }", {}), ("{ [1,2]|groupby('nosuch')|list }", {}),
 ("{ [1,2]|sum(attribute='real') }{ [1,2]|max(attribute='real') }{ [1,2]|min(attribute='real') }{ [1,1,2]|unique(attribute='real')|list }", {}),
 ("{ [1,2]|sort(attribute='real', reverse=true) }", {}), ("{ [1,2]|join('-', 'real') }", {}),
])

group('dunders', "dunder methods of lists, tuples, dicts and strs, and __class__", [
 ("{ [1].__add__([2]) }{ [].__mul__(2) }{ [1].__mul__(3) }{ [1].__radd__([0]) }{ [1].__rmul__(2) }", {}),
 ("{% set l = [1] %}{ l.__eq__([1]) }{ l.__ne__([1]) }{ l.__lt__([5]) }{ l.__le__([1]) }{ l.__gt__([0]) }{ l.__ge__([2]) }", {}),
 ("{% set l = [1] %}{ l.__iadd__([1]) }{l}{ l.__iadd__((5,)) }{l}{ l.__imul__(2) }{l}{ l.__imul__(0) }{l}", {}),
 ("{% set l = [1] %}{% set m = l %}{% set _ = l.__iadd__([2]) %}{m}{ l.__iadd__(l) }{m}", {}),
 ("{% set l = [1] %}{ l.__repr__() }{ l.__str__() }{ l.__class__.__name__ }{ l.__class__ }", {}),
 ("{% set d = {'a':1} %}{ d.__eq__({'a':1}) }{ d.__ne__({}) }{ d.__repr__() }{ d.__str__() }{ d.__class__.__name__ }{ d.__class__ }", {}),
 ("{ (1,2).__mul__(2) }{ (1,).__class__.__name__ }{ (1,2).__add__((3,)) }{ (1,2).__eq__((1,2)) }{ (1,2).__repr__() }", {}),
 ("{% set t = (1,) %}{ t.__iadd__((2,)) }{t}{ t.__imul__(2) }{t}", {}),
 ("{ 'a'.__add__('b') }{ 'a'.__mul__(3) }{ 'a'.__eq__('a') }{ 'a'.__class__.__name__ }{ 'a'.__repr__() }{ 'a'.__str__() }{ 'ab'.__lt__('b') }", {}),
 ("{ (1).__class__.__name__ }{ (1.5).__class__.__name__ }{ true.__class__.__name__ }{ none.__class__.__name__ }", {}),
 ("{ range(2).__class__.__name__ }{ range(2).__class__ }{ [1]|select|first }{ [1]|select|list|first }", {}),
 ("{ {'a':1}.keys().__class__.__name__ }{ {'a':1}.values().__class__.__name__ }{ {'a':1}.items().__class__.__name__ }", {}),
 ("{ [1,2]|attr('__class__') }{ [1,2]|attr('__class__')|attr('__name__') }", {}),
 ("{ [1,2].__len__() }{ [1].__contains__(1) }{ [1].__getitem__(0) }{ [1,2].__reversed__ is defined }", {}),
 ("{ [1].__add__((2,)) }", {}), ("{ [1].__add__(2) }", {}), ("{ [1].__mul__('a') }", {}), ("{ [1].__eq__() }", {}), ("{ [1].__add__([2], 3) }", {}),
 ("{% set l = [1] %}{ l.__class__.__name__ == 'list' }{ l.__class__ == [].__class__ }", {}), ("{ [].__class__.__name__.upper() }", {}),
 ("{% set d = {'__class__': 5} %}{ d.__class__ }{ d['__class__'] }", {}), ("{ {}.__class__.__name__ ~ [].__class__.__name__ }", {}),
 ("{% set m = [] %}{ m.__class__.__class__ }", {}),
])

group('parsecheck', "what Jinja2 refuses when it compiles a template: names, targets, signatures, filters and tests that do not exist, a conditional expression in an if or for head", [
 ("{% set true = 5 %}x", {}), ("{% set none = 5 %}x", {}), ("{% set false = 5 %}x", {}), ("{% set True = 5 %}x", {}), ("{% set None = 5 %}x", {}),
 ("{% for true in [5] %}x{% endfor %}", {}), ("{% for a, none in [[1,2]] %}x{% endfor %}", {}), ("{% macro true() %}x{% endmacro %}", {}), ("{% macro m(none) %}x{% endmacro %}", {}),
 ("{% macro m(a=1, true=2) %}x{% endmacro %}", {}), ("{% set a, true = 1, 2 %}x", {}), ("{% set true, a = 1, 2 %}x", {}),
 ("{% for loop in [1,2] %}x{% endfor %}", {}), ("{% for i in [1] %}{% set loop = 3 %}{% endfor %}", {}), ("{% for i in [1] %}{% if true %}{% set loop = 3 %}{% endif %}{% endfor %}", {}),
 ("{% for i in [1] %}{% for loop in [2] %}x{% endfor %}{% endfor %}", {}), ("{% for i in [1] %}{% macro m() %}{% set loop = 1 %}{% endmacro %}{% endfor %}", {}),
 ("{% for i in [1] %}{% else %}{% set loop = 3 %}{% endfor %}", {}), ("{% for i in [1] %}{% macro m(loop) %}{loop}{% endmacro %}{m(5)}{% endfor %}", {}),
 ("{% for i in [1] %}{% macro loop() %}x{% endmacro %}{loop()}{% endfor %}", {}), ("{% set loop = 3 %}{loop}", {}), ("{% for i in [1] %}x{% endfor %}{% set loop = 3 %}{loop}", {}),
 ("{% macro m(loop) %}{loop}{% endmacro %}{m(1)}", {}), ("{% macro loop() %}x{% endmacro %}{loop()}", {}), ("{% set ns = namespace(loop=1) %}{% for i in [1] %}{% set ns.loop = 2 %}{% endfor %}{ns.loop}", {}),
 ("{% macro m(x, x) %}x{% endmacro %}", {}), ("{% macro m(x, y, x=1) %}x{% endmacro %}", {}), ("{% macro m(x=1, y) %}x{% endmacro %}", {}), ("{% macro m(x=1, y=2, z) %}x{% endmacro %}", {}),
 ("{% macro m(x, caller) %}{caller()}{% endmacro %}", {}), ("{% macro m(caller, x) %}{caller()}{% endmacro %}", {}), ("{% macro m(x, caller) %}x{% endmacro %}{m(1, 2)}", {}),
 ("{% macro m(x, caller=none) %}{caller}{x}{% endmacro %}{m(1)}", {}), ("{% macro m(caller=1) %}{caller}{% endmacro %}{m()}", {}),
 ("{% set a, = [1] %}{a}", {}), ("{% set a, b, = [1, 2] %}{a}{b}", {}), ("{% for a, in [[1]] %}{a}{% endfor %}", {}), ("{% for a, b, in [[1, 2]] %}{a}{b}{% endfor %}", {}),
 ("{% set (a, b,) = [1, 2] %}{a}{b}", {}), ("{% set (a,) = [1] %}{a}", {}), ("{% set a = 1, %}{a}", {}),
 ("{% for 1 in [1] %}x{% endfor %}", {}), ("{% for 'a' in [1] %}x{% endfor %}", {}), ("{% for a.b in [1] %}x{% endfor %}", {}), ("{% for f(a) in [1] %}x{% endfor %}", {}),
 ("{% for [a, b] in [[1, 2]] %}x{% endfor %}", {}), ("{% set 1 = 2 %}", {}), ("{% set a.b.c = 2 %}", {}), ("{% set a[0] = 2 %}", {}), ("{% set f(a) = 2 %}", {}),
 ("{% macro 1() %}{% endmacro %}", {}), ("{% macro m(1) %}{% endmacro %}", {}), ("{% macro m(a.b) %}{% endmacro %}", {}), ("{% macro m.a() %}{% endmacro %}", {}),
 ("{% if 1 if a else 2 %}x{% endif %}", {}), ("{% if true %}{% elif 1 if a else 2 %}x{% endif %}", {}), ("{% if (1 if a else 2) %}x{% endif %}", {}),
 ("{% for x in 1 if a else [2] %}{x}{% endfor %}", {}), ("{% for x in (1, 2) if x else [2] %}{x}{% endfor %}", {}), ("{% for x in [1,2] if x > 1 else 3 %}{x}{% endfor %}", {}),
 ("{% for x in [1,2] if (3 if x else 4) %}{x}{% endfor %}", {}), ("{% for x in 1, 2 %}{x}{% endfor %}", {}), ("{% for x in 1, 2 if x > 1 %}{x}{% endfor %}", {}),
 ("{% for x in [3,4] if x > 3 recursive %}{x}{% endfor %}", {}), ("{% for x in [3,4] recursive if x > 3 %}{x}{% endfor %}", {}),
 ("{% if 1, 2 %}x{% endif %}", {}), ("{% if () %}x{% else %}y{% endif %}", {}), ("{% if 1 == 1 and 2 %}x{% endif %}", {}), ("{% if not 1 if a else 2 %}x{% endif %}", {}),
 ("{% if false %}{ 1|nosuch }{% endif %}x", {}), ("{ true or 1|nosuch }", {}), ("{ 1 if true else 2|nosuch }", {}), ("{% for x in [] %}{ 1|nosuch }{% endfor %}x", {}),
 ("{% macro m() %}{ 1|nosuch }{% endmacro %}x", {}), ("{% if false %}{ 1 is nosuch }{% endif %}x", {}), ("{ 1 is nosuch }", {}), ("{ 1 is not nosuch }", {}),
 ("{ 1 is nosuch(2) }", {}), ("{ 1|nosuch(2) }", {}), ("{% filter nosuch %}abc{% endfilter %}", {}), ("{% if false %}{% filter nosuch %}abc{% endfilter %}{% endif %}x", {}),
 ("{% filter upper|nosuch %}abc{% endfilter %}", {}), ("{ {'a':1}|items }", {}), ("{ 1|bool }", {}), ("{ [1]|strip }", {}), ("{ 'a'|split }", {}),
 ("{ [1]|sort|nosuch|list }", {}), ("{ 1 is defined|nosuch }", {}), ("{% if false %}{ 1 is divisibleby(2)|nosuch }{% endif %}", {}),
 ("{ 1 is eq 1 }{ 1 is equalto 1 }{ 1 is ne 2 }{ 2 is gt 1 }{ 2 is greaterthan 1 }{ 1 is lt 2 }{ 1 is lessthan 2 }{ 1 is ge 1 }{ 1 is le 1 }", {}),
 ("{ 'a'|d('b') }{ 'a'|e }{ 'a'|escape }{ [1]|count }{ 1|string }{ 'a'|safe }{ 1.5|float }{ 1|int }{ [1]|list }{ 'a'|lower }{ 'a'|upper }", {}),
 
])

group('filterblock2', "the value of a filter block is yielded as it is: a result that is not a str cannot be joined; a chain passes values on", [
 ("{% filter length %}x{% endfilter %}", {}), ("{% filter int %}5{% endfilter %}", {}), ("{% filter float %}5{% endfilter %}", {}), ("{% filter list %}ab{% endfilter %}", {}),
 ("{% filter first %}ab{% endfilter %}", {}), ("{% filter upper|list %}ab{% endfilter %}", {}), ("{% filter list|join('-') %}ab{% endfilter %}", {}),
 ("{% filter list|length %}ab{% endfilter %}", {}), ("{% filter int|string %}5{% endfilter %}", {}), ("{% filter int|string|length %}5{% endfilter %}", {}),
 ("{% filter int|string|upper|trim %} 5 {% endfilter %}", {}), ("{% filter trim|int|string %} 5 {% endfilter %}", {}), ("{% filter trim|int %} 5 {% endfilter %}", {}),
 ("{% filter default('d') %}{% endfilter %}", {}), ("{% filter wordcount %}a b c{% endfilter %}", {}), ("{% filter wordcount|string %}a b c{% endfilter %}", {}),
 ("{% filter upper %}ab{% endfilter %}{% filter lower %}CD{% endfilter %}", {}), ("{% filter replace('a', 'b')|upper %}aa{% endfilter %}", {}),
 ("{% filter sum %}12{% endfilter %}", {}), ("{% filter tojson %}ab{% endfilter %}", {}), ("{% filter string %}ab{% endfilter %}", {}), ("{% filter safe %}ab{% endfilter %}", {}),
 ("{% filter striptags %}<b>a</b>{% endfilter %}", {}), ("{% filter reverse %}ab{% endfilter %}", {}), ("{% filter sort|join %}ba{% endfilter %}", {}), ("{% filter sort %}ba{% endfilter %}", {}),
 ("{% filter format(1) %}%s{% endfilter %}", {}), ("{% filter truncate(2) %}abcdef{% endfilter %}", {}), ("{% filter center(5) %}a{% endfilter %}", {}),
 ("{% filter title %}a b{% endfilter %}", {}), ("{% filter e %}<{% endfilter %}", {}), ("{% filter abs %}-5{% endfilter %}", {}), ("{% filter round %}2.5{% endfilter %}", {}),
 ("{% filter indent(2) %}a\\nb{% endfilter %}", {}), ("{% filter pprint %}a{% endfilter %}", {}), ("{% filter attr('upper') %}a{% endfilter %}", {}),
])

group('randomf', "|random picks an item of a sequence (an empty one is an Undefined)", [
 ("{ []|random }|{ ([]|random)|string }|{ ([]|random) is undefined }", {}), ("{ [5]|random }{ (7,)|random }{ 'a'|random }{ range(3, 4)|random }", {}),
 ("{ [1,2,3]|random in [1,2,3] }{ 'abc'|random in 'abc' }{ range(4)|random in range(4) }", {}), ("{ ''|random is undefined }{ ()|random is undefined }{ range(0)|random is undefined }", {}),
 ("{ {'a':1}|random }", {}), ("{ [1]|select|random }", {}), ("{ 5|random }", {}), ("{ none|random }", {}), ("{ [1]|random(1) }", {}), ("{ {'a':1}.keys()|random }", {}),
 ("{ [1,2]|reverse|random }", {}), ("{ nosuch|random }", {}), ("{ [[1],[2]]|random|length }", {}), ("{ [1,2,3]|map('string')|list|random|length }", {}),
])

group('loopobj', "the loop variable prints as a LoopContext", [
 ("{% for a in [1,2] %}{loop}{% endfor %}", {}), ("{% for a in [1,2,3] %}{[loop]}{% endfor %}", {}), ("{% for a in [1,2] %}{loop|string}{% endfor %}", {}),
 ("{% for a in [1,2] %}{% for b in [3] %}{loop}{% endfor %}{loop}{% endfor %}", {}), ("{% for i in [1] %}{% macro m(x=loop) %}{x}{% endmacro %}{m()}{% endfor %}", {}),
 ("{% for i in [] %}{loop}{% else %}{loop|default('n')}{% endfor %}", {}), ("{% for a in range(3) if a > 0 %}{loop}{% endfor %}", {}),
 ("{% for a in [1,2] %}{loop.index}{loop.length}{loop.first}{loop.last}{% endfor %}", {}), ("{% for a in [1,2] %}{loop is mapping}{loop.nosuch|default('n')}{% endfor %}", {}),
 ("{% for a in [1,2] %}{loop == loop}{% endfor %}", {}), ("{% for a in [1] %}{loop.depth}{loop.depth0}{% endfor %}", {}),
])


# ---- probe round 4 ---------------------------------------------------------------------------------------------------------------
def _fam(templates, g=None): return [(t, dict(g or {})) for t in templates]

group('p4undef', "an Undefined object raises for any key, an Undefined key included; a defined object with an Undefined key is Undefined", _fam([
 "{nosuch[nosuch]}", "{nosuch[nosuch2]}", "{nno[e]}", "{nosuch[nosuch]|default('d')}", "{nosuch[nosuch]|default('d', true)}",
 "{% if nosuch[nosuch] %}Y{% else %}N{% endif %}", "{% set o = nosuch %}{o[nosuch]|length}", "{% set o = nosuch %}{o[nosuch] ~ 'x'}",
 "{% set o = nosuch %}{o[nosuch] is defined}", "{% for i in nosuch[nosuch] %}x{% endfor %}", "{% set v = nosuch[nosuch] %}done",
 "{printer.toolhead.nosuch[nosuch]}", "{printer.toolhead.nosuch[params.NOPE]}", "{params.NOPE[params.NOPE2]}", "{params.A[params.B]}",
 "{[][0][params.NOPE]}", "{(none).x[nosuch]}", "{nosuch.x[nosuch]}", "{nosuch[nosuch][nosuch]}", "{nosuch[nosuch].x}", "{nosuch.x.y}",
 "{nosuch[none]}", "{nosuch[0]}", "{nosuch['a']}", "{nosuch[1.5]}", "{nosuch[true]}", "{nosuch[[1]]}", "{nosuch[::2]}", "{nosuch[0:1]}",
 "{'abc'[nosuch]}", "{[1,2][nosuch]}", "{ {}[nosuch] }", "{none[nosuch]}", "{5[nosuch]}", "{ {'a':1}[nosuch] }", "{(1,2)[nosuch]}",
 "{'abc'[nosuch] is undefined}", "{[1][nosuch] is undefined}", "{({})[nosuch]|default('d')}", "{'abc'[nosuch]|default('d')}",
 "{[1,2][nosuch]|length}", "{'abc'[nosuch] ~ 'x'}", "{ {'a':1}[nosuch]|string }",
 "{d.a[nosuch]}", "{d.zz[nosuch]}", "{d['zz'][nosuch]}", "{d.a[d.zz]}", "{l[nosuch]}", "{l[3][nosuch]}", "{s[nosuch]}",
], dict(d={'a': {'b': 1}}, l=[1, 2], s='abc')))

group('p4replace', "|replace and str.replace: the count must be an int (Undefined, str, float, list are TypeErrors; none means all)", _fam(
 ["{'ab'|replace('a','b',%s)}" % c for c in ("nosuch", "count=nosuch", "'x'", "1.5", "[1]", "none", "true", "false", "-1", "0", "1", "2", "count=1", "count=none", "count=true", "3")] +
 ["{'aaa'|replace('a','b',count=%s)}" % c for c in ("nosuch", "'x'", "1.5", "none", "2", "0", "-1")] +
 ["{'aaa'.replace('a','b',%s)}" % c for c in ("nosuch", "'x'", "1.5", "none", "2", "0", "-1", "true")] +
 ["{'ab'|replace(nosuch,'b')}", "{'ab'|replace('a',nosuch)}", "{'ab'|replace('a')}", "{'ab'|replace}", "{nosuch|replace('a','b',nosuch)}", "{nosuch|replace('a','b')}"]))

group('p4map', "|map takes a filter name or attribute=, nothing else: a stray keyword is a FilterArgumentError", _fam([
 "{[1]|map(x='y')|list}", "{[3,1]|map(bute=1)|list}", "{[3,1]|map(attribut='x')|list}", "{[1]|map()|list}", "{[1]|map(default=1)|list}",
 "{[{'a':1}]|map(attribute='a', x=1)|list}", "{[{'a':1}]|map(x=1, attribute='a')|list}", "{[{'a':1},{}]|map(attribute='a', default=0)|list}",
 "{[{'a':1},{}]|map(default=0, attribute='a')|list}", "{[{'a':1}]|map(attribute='a')|list}", "{[{'a':1}]|map('upper', attribute='a')|list}",
 "{['a']|map('upper')|list}", "{['a']|map('upper', x=1)|list}", "{['a']|map('replace', 'a', 'b')|list}", "{[1]|map('nosuch')|list}", "{[1]|map(1)|list}",
 "{[1]|map(attribute='a', default=1, x=2)|list}", "{[]|map(x=1)|list}", "{[]|map()|list}", "{nosuch|map(x=1)|list}", "{none|map(x=1)|list}",
]))

group('p4rangeview', "a range, a dict view and a generator have no list methods: append, pop, copy, sort and the rest are missing attributes", _fam(
 ["{range(3).%s}" % m for m in ("append(1)", "insert(0, 1)", "remove(1)", "sort()", "reverse()", "clear()", "pop()", "copy()", "extend([1])", "__setitem__(0, 1)", "__delitem__(0)",
                                  "count(1)", "index(1)", "index(5)", "count(7)", "start", "stop", "step", "__len__()", "__getitem__(1)", "__contains__(1)", "__contains__(5)", "__add__([1])", "__mul__(2)", "__iadd__([1])", "__imul__(2)", "__eq__(range(3))", "nosuch")] +
 ["{ {'a':1,'b':2}.%s().%s }" % (v, m) for v in ("keys", "values", "items") for m in ("pop()", "copy()", "count(1)", "index(1)", "append(1)", "sort()", "clear()", "__len__()", "__contains__('a')", "__getitem__(0)", "__add__([1])", "isdisjoint(['x'])", "isdisjoint(['a'])", "isdisjoint([])", "nosuch")] +
 ["{[1,2]|map('string').append(1)}", "{[1,2]|map('string').pop()}", "{[1,2]|select|first}", "{[1,2]|map('string').__next__()}", "{[1,2]|reverse.__len__()}",
  "{% set g = [1,2]|select %}{g.append(1)}", "{% set g = [1,2]|select %}{g.__len__()}", "{% set g = [1,2]|select %}{g.copy()}",
  "{[1,2].append(3)}", "{[1,2].copy()}", "{[1,2].pop()}", "{(1,2).count(1)}", "{(1,2).append(1)}", "{(1,2).copy()}",
  "{% set l = [3,1] %}{l.sort()}{l}", "{% set l = [3,1] %}{% set r = range(3) %}{l + r}", "{range(2) + range(2)}", "{range(2) * 2}", "{[0] + range(2)}"]))

group('p4order', "ordering of ranges, generators and dict views: a range and a generator do not order, keys/items views compare as sets", _fam(
 ["{range(3) %s range(4)}" % o for o in ("<", "<=", ">", ">=", "==", "!=")] +
 ["{range(3) %s range(3)}" % o for o in ("<", "<=", ">", ">=", "==", "!=")] +
 ["{range(3) %s [0, 1, 2]}" % o for o in ("<", "<=", "==", "!=")] + ["{[0,1] < range(3)}", "{range(0) < range(0)}", "{range(0) <= range(0)}",
 "{[1]|select < [2]|select}", "{([1]|select) < ([2]|select)}", "{([1]|select) == ([1]|select)}", "{([1]|select) < [1]}"] +
 ["{ {'a':1}.keys() %s {'a':1,'b':2}.keys() }" % o for o in ("<", "<=", ">", ">=", "==", "!=")] +
 ["{ {'a':1,'b':2}.keys() %s {'a':1}.keys() }" % o for o in ("<", "<=", ">", ">=")] +
 ["{ {'a':1}.keys() %s {'b':1}.keys() }" % o for o in ("<", "<=", ">", ">=", "==")] +
 ["{ {'a':1}.keys() %s {'a':2}.keys() }" % o for o in ("<", "<=", ">", ">=", "==")] +
 ["{ {'a':1}.items() %s {'a':1,'b':2}.items() }" % o for o in ("<", "<=", ">", ">=")] + ["{ {'a':1}.items() %s {'a':2,'b':2}.items() }" % o for o in ("<", "<=", ">", ">=")] +
 ["{ {'a':1}.values() %s {'a':1,'b':2}.values() }" % o for o in ("<", "<=", ">", ">=", "==")] +
 ["{ {'a':1}.keys() < ['a','b'] }", "{ ['a'] < {'a':1,'b':2}.keys() }", "{ {'a':1}.keys() < {'a':1,'b':2}.values() }", "{ {'a':1}.keys() < {'a':1,'b':2}.items() }",
  "{ {}.keys() < {}.keys() }", "{ {}.keys() <= {}.keys() }", "{ {}.keys() < {'a':1}.keys() }", "{ {'a':1}.keys() > {}.keys() }", "{ [1,2] < [1,3] }", "{ (1,2) < (1,3) }", "{ [1] <= [1] }", "{ [] < [1] }",
  "{[range(2), range(1)]|sort}", "{[range(2), range(1)]|min}", "{[[2],[1]]|sort}", "{[{'a':1}.keys(), {'b':1}.keys()]|sort|length}"]))

group('p4zeroargs', "a method that takes no arguments raises TypeError for a surplus one", _fam([
 "{5.bit_length(1)}", "{5.bit_length()}", "{(-5).bit_length()}", "{2.5.is_integer('x')}", "{2.5.is_integer()}", "{'abc'.__len__(1)}", "{'abc'.__len__()}", "{[1,2].__len__(1)}", "{[1,2].__len__()}",
 "{printer.toolhead.__len__(1)}", "{params.__len__(1, 2)}", "{params.__len__()}", "{ {'a':1}.__len__(1) }", "{ {'a':1}.__len__() }", "{(1,2).__len__(1)}", "{(1,2).__len__()}",
 "{ {'a':1}.keys().__len__(1) }", "{range(3).__len__(1)}", "{range(3).__len__()}", "{ {'a':1}.clear(1) }", "{ {'a':1}.copy(1) }", "{[1].clear(1)}", "{[1].copy(1)}", "{[1].reverse(1)}",
 "{'a'.upper(1)}", "{'a'.lower(1)}", "{'a'.isdigit(1)}", "{'a'.title(1)}", "{'a'.capitalize(1)}", "{'a'.swapcase(1)}", "{'a'.isalpha(1)}", "{'ab'.splitlines(1, 2)}", "{(5).__index__(1)}", "{(5).__index__()}",
 "{ {'a':1}.popitem(1) }", "{[1].sort(1)}", "{5.bit_count()}", "{(-7).bit_count()}", "{0.bit_count()}", "{5.bit_count(1)}", "{true.bit_length()}", "{true.bit_count()}",
]))

group('p4tojson', "|tojson(indent): None is compact, an int or bool is a number of spaces, a str is the indent itself, anything else is a TypeError (a str value never reaches it)", _fam(
 ["{%s|tojson(%s)}" % (v, a) for v in ("[3,1,2]", "{'b':[1,{'c':2}],'a':[]}", "[]", "{}", "[[],{}]", "5", "none", "true", "1.5") for a in ("indent=true", "indent=false", "indent=0", "indent=1", "indent=2", "indent=4", "indent=-1", "indent=none", "indent='\\t'", "indent='ab'", "indent=''", "2", "none", "true")] +
 ["{'a<b>&c\\''|tojson(indent=2)}", "{'x'|tojson(1.5)}", "{'x'|tojson(nosuch)}", "{'x'|tojson([1])}", "{5|tojson(nosuch)}", "{5|tojson(1.5)}", "{5|tojson([1])}", "{[1]|tojson(1.5)}", "{[1]|tojson(nosuch)}", "{[1]|tojson({})}", "{[]|tojson(1.5)}",
  "{5|tojson(1, 2)}", "{5|tojson(indent=1, x=2)}", "{5|tojson(x=2)}", "{ {'a':1,'b':{'c':[1,2]}}|tojson(indent=1) }", "{[{'a':1}]|tojson(indent=3)}", "{[1.5, none, true, 'é']|tojson(indent=1)}", "{[1]|tojson(indent=1)|length}",
  "{[1]|tojson(indent=100)|length}"]))

group('p4constfold', "a subscript of constants is folded only where the whole output expression is constant; elsewhere the subscript runs and raises", _fam([
 "{(1)[1:]}", "{(10**3)[1:]}", "{(2.5)[1:]}", "{(none)[1:]}", "{(true)[1:]}", "{({})[1:]}", "{({'a':1})[1:]}", "{(1)[::2]}", "{'abc'['a':]}", "{[1,2,3][1.0:]}", "{[1,2,3,4][0:4/2]}",
 "{(1)[1:]|string}", "{(1)[1:]|length}", "{(1)[1:]|default('d')}", "{(1)[1:] ~ 'x'}", "{(1)[1:] ~ x}", "{x ~ (1)[1:]}", "{[(1)[1:]]}", "{(1)[1:] if true else 2}", "{(1)[1:] if x else 2}", "{2 if x else (1)[1:]}", "{2 if false else (1)[1:]}",
 "{% set v = (10**3)[1:] %}{v}|{v is defined}", "{% set v = (1)[1:] %}x", "{% set v = (2.5)[1:] %}{v}", "{% if (2.5)[1:] %}Y{% else %}N{% endif %}", 
 "{% for q in [({})[1:]] %}{q}{% endfor %}", "{% for q in (1)[1:] %}{q}{% endfor %}x", "{% macro m(a) %}{a}{% endmacro %}{m((1)[1:])}", "{% macro m() %}{(1)[1:]}{% endmacro %}{m()}", "{% macro m() %}{(1)[1:] ~ x}{% endmacro %}{m()}",
 "{% for i in [1] %}{(1)[1:]}{% endfor %}", "{% for i in [1] %}{(1)[1:] ~ i}{% endfor %}", "{% for i in [] %}x{% else %}{(1)[1:]}{% endfor %}", "{% if true %}{(1)[1:]}{% endif %}", "{% if true %}{(1)[1:] ~ x}{% endif %}",
 "{% filter upper %}{(1)[1:]}{% endfilter %}", "{% set v %}{(1)[1:]}{% endset %}{v}|", "{% set v %}{(1)[1:] ~ x}{% endset %}{v}|",
 "{[1,2,3][1.0:]}", "{[1,2,3][1.0:] ~ x}", "{% set v = [1,2,3][1.0:] %}x", "{'abc'[1:2] ~ (1)[1:]}", "{(1)[1:]}{(1)[1:] ~ x}", "{ ((1)[1:]) }", "{ (1)[1:] == '' }", "{ not (1)[1:] }", "{ (1)[1:] or 'd' }",
 "{ 1 + (2)[1:] }", "{ (1)[1:] + 1 }", "{(o)[1:]}", "{% set o = 1 %}{o[1:]}", "{% set o = 1 %}{% if o[1:] %}x{% endif %}", "{% set o = {} %}{o[1:]}", "{(1)[1]}", "{(1)[x]}", "{[1][5]}", "{[1][(1)[1:]]}",
], dict(x='X')))

group('p4trim', "|trim(chars=...): the argument may be given by name; none means whitespace", _fam(
 ["{%s|trim(%s)}" % (v, a) for v in ("'xabcx'", "'  abc  '", "'xxaxx'", "'abc'", "''", "5", "none") for a in ("chars='x'", "chars=none", "'x'", "none", "chars='ab'", "chars=''", "chars=' '", "chars=5", "chars=[1]", "chars=nosuch", "5", "'x', 'y'", "x='y'")] +
 ["{'xabcx'|trim(chars='x')|upper}", "{'xabcx'|trim(chars='x')|length}", "{[' a ', 'xbx']|map('trim', chars='x')|list}", "{[' a ', 'xbx']|map('trim', 'x')|list}", "{'  abc'|trim()}"]))

group('p4falsyiter', "a falsy non-iterable is an empty sequence for map, select, reject, selectattr and rejectattr; a truthy one is not iterable", _fam(
 ["{%s|%s%s}" % (v, f, tail) for v in ("0", "false", "0.0", "none", "''", "()", "[]", "{}", "1", "true", "2.5", "nosuch", "x", "'ab'") for f, tail in (
     ("map('string')|list", ""), ("select|list", ""), ("reject|list", ""), ("selectattr('x')|list", ""), ("rejectattr('x')|list", ""), ("map('string')|join(',')", ""), ("map(attribute='a')|list", ""), ("select('odd')|list", ""))] +
 ["{% if 0|select %}Y{% else %}N{% endif %}", "{% if 0|map('string') %}Y{% else %}N{% endif %}", "{0|select|first}", "{0|select|length}", "{(0|select) is iterable}", "{0|map('string') == []}", "{0|map('string')|sum}", "{0|map('string')|max}",
  "{% for i in 0|select %}x{% else %}E{% endfor %}", "{% set g = false|reject %}{g|list}{g|list}", "{false|select|string|truncate(12, true, '')}", "{0|batch(2)|list}", "{0|slice(2)|list}", "{0|unique|list}"], dict(x=0)))

group('p4unpack', "an Undefined unpacks to no arguments", _fam([
 "{% macro m(a) %}{a}{% endmacro %}{m(*nosuch)}", "{% macro m(a) %}[{a}]{% endmacro %}{m(1, *nosuch)}", "{% macro m(a) %}{a}{% endmacro %}{m(**nosuch)}", "{% macro m(*a) %}{a}{% endmacro %}{m(*nosuch)}",
 "{% macro m(a=5) %}{a}{% endmacro %}{m(*nosuch)}", "{[1,2]|max(*nosuch)}", "{'abc'|truncate(*nosuch)}", "{[1,2]|join(*nosuch)}", "{range(*nosuch)}", "{dict(**nosuch)}", "{[*nosuch]}",
 "{% macro m(a) %}{a}{% endmacro %}{m(*none)}", "{% macro m(a) %}{a}{% endmacro %}{m(*5)}", "{% macro m(a) %}{a}{% endmacro %}{m(*[1])}", "{% macro m(a, b) %}{a}{b}{% endmacro %}{m(*'xy')}",
 "{% macro m(a) %}{a}{% endmacro %}{m(*printer.nosuch)}", "{% macro m(a) %}{a}{% endmacro %}{m(*params.NOPE)}", "{max(*nosuch)}", "{'a'.upper(*nosuch)}", "{'a'.upper(*[1])}", "{'a,b'.split(*nosuch)}",
]))

group('p4truncate', "|truncate evaluates its arguments only as Jinja2 does: len(end), two asserts, len(s) <= length + leeway, then the cut", _fam(
 ["{'abc'|truncate(%s)}" % a for a in ("2, false, nosuch", "end=[]", "printer.extruder.target", "2, false, []", "2", "3", "4", "1", "1.5", "5.5", "2.5, false, '..'", "none", "true", "'x'", "[1]", "nosuch", "length=nosuch", "255", "-1", "0", "false",
   "3, false, '...', 0", "2, false, '.', 0", "2, false, '.', 1.5", "2, false, '.', nosuch", "2, false, '.', none", "2, false, '.', -1", "2, false, '.', 'x'", "1, killwords=true, end='', leeway=1", "2, true, nosuch, 0", "2, true, [], 0", "2, true, none, 0",
   "2, true, 5, 0", "2, true, {}, 0", "2, true, ['a'], 0", "end=none", "end=5", "end=nosuch", "end='>>'", "killwords=true", "leeway=0", "2, leeway=0", "2, true, '', 0", "1, true, '', 0")] +
 ["{'a long text with words'|truncate(%s)}" % a for a in ("10", "10, true", "10, false", "10, true, '', 0", "10, false, '', 0", "10, leeway=0", "10, end='~', leeway=0", "10.0, leeway=0", "10, false, '..', 0", "10, true, nosuch, 0", "10.5, true, '', 0", "255", "3, true, '', 0", "3, true, '...', 0", "2, true, '...', 0")] +
 ["{[1,2,3]|truncate(2)}", "{[1,2,3]|truncate(1, leeway=0)}", "{nosuch|truncate(2)}", "{5|truncate(2)}", "{ {'a':1}|truncate(1, leeway=0) }", "{ {'a':1}|truncate(5) }", "{(1,2)|truncate(1, leeway=0)}", "{(1,2)|truncate(1, leeway=0, end=nosuch)}"], dict(printer=dict(extruder=dict(target=0.0)))))

group('p4dunder', "dunder and numeric methods of int, float, bool, None and Undefined that reflection-style calls reach", _fam(
 ["{%s.%s}" % (v, m) for v in ("(0)", "(5)", "(-5)", "(2.5)", "(-2.5)", "(3.5)", "(0.0)", "true", "false") for m in ("__abs__()", "__neg__()", "__pos__()", "__int__()", "__float__()", "__bool__()", "__str__()", "__repr__()", "__floor__()", "__ceil__()", "__trunc__()", "__round__()", "conjugate()", "__hash__()",
    "__round__(1)", "__add__(1)", "__radd__(2)", "__mul__(3)", "__rmul__(3)", "__eq__(0)", "__ne__(0)", "__lt__(1)", "__le__(1)", "__gt__(1)", "__ge__(1)", "__abs__(1)", "__int__(1)", "real", "imag")] +
 ["{%s.%s}" % (v, m) for v in ("(2.5)", "(-2.5)", "(3.5)", "(0.0)", "(1e-5)", "(123456.789)") for m in ("__round__(none)", "__add__(1.5)", "__radd__(1.5)", "__mul__(1.5)", "__eq__(2.5)", "__ne__(2.5)", "__lt__(3.5)", "__le__(2.5)", "__gt__(1.5)", "__ge__(2.5)", "__round__(2)", "__hash__()")] +
 ["{%s.__round__(none)}" % v for v in ("(0)", "(5)", "true")] +
 ["{(5).__invert__()}", "{(0).__invert__()}", "{(-1).__invert__()}", "{true.__invert__()}", "{(2.5).__invert__()}", "{(5).numerator}", "{(5).denominator}", "{(2.5).numerator}", "{(-1).__hash__()}", "{(2305843009213693951).__hash__()}", "{(2305843009213693952).__hash__()}", "{(-2305843009213693952).__hash__()}",
  "{(5.0).__hash__()}", "{(7).__index__()}", 
  "{none.__str__()}", "{none.__repr__()}", "{none.__bool__()}", "{none.__str__(1)}", "{none.__len__()}", "{nosuch.__len__()}", "{nosuch.__str__()}", "{nosuch.__bool__()}", "{nosuch.__len__(1)}", "{nosuch.__foo__()}", "{nosuch.upper()}", "{nosuch.x}",
  "{nosuch.__add__(1)}", "{(5).__class__}", "{(5).__foo__}", "{(1.5).__round__(1)}", "{(2.675).__round__(2)}", "{(25).__round__(-1)}", "{(0.5).__round__()}", "{(1.5).__round__()}", "{(2.5).__round__()}", "{(-0.5).__round__()}",
  "{(float('nan')).__int__()}", "{(1.5).__mul__(2)}", "{(1.5).__lt__(2)}", "{(nan).__int__()}"]))

group('p4joiner', "joiner(sep): '' on the first call, sep on every later one", _fam([
 "{% set j = joiner(',') %}{j()}{j()}{j()}", "{% set j = joiner() %}{j()}|{j()}|{j()}", "{% set j = joiner(sep='-') %}{j()}{j()}", "{% set j = joiner('; ') %}{% for i in [1,2,3] %}{j()}{i}{% endfor %}",
 "{% set j = joiner(5) %}{j()}{j()}", "{% set j = joiner(none) %}{j()}{j()}", "{% set j = joiner(',') %}{% set k = joiner(',') %}{j()}{j()}{k()}{k()}", "{% set j = joiner(',') %}{j(1)}", "{joiner(x=1)}", "{joiner(',', ';')}",
 "{% macro m() %}{% set j = joiner('/') %}{j()}{j()}{% endmacro %}{m()}{m()}", "{% set j = joiner(',') %}{% for i in [1,2] %}{j()}a{% endfor %}{% for i in [1,2] %}{j()}b{% endfor %}", "{% set j = joiner(',') %}{j() ~ 'x'}{j() ~ 'y'}",
 "{% set j = joiner(',') %}{j is callable}", "{% set j = joiner(',') %}{j() is string}{j() is string}", "{% set j = joiner(',') %}{j()|length}{j()|length}", "{% set j = joiner(',') %}{{ 'a': j() }}",
]))

group('p4parse', "a filter or test is a name with an optional argument list and nothing after it; a TemplateSyntaxError, never a crash", _fam([
 "{3|default(3)[0]}", "{3|default(3).x}", "{3|int(2)[1:]}", "{nosuch|default(3)[0]}", "{'abc'|replace(\"a\",\"b\").x}", "{1|5}", "{1|(5)}", "{1|[1]}", "{3|default(3)(1)}", "{1|}", "{3|string.x}", "{3|string[0]}",
 "{1|'a'}", "{1|1.5}", "{1|{}}", "{1|-1}", "{1|true}", "{1|none}", "{1|nosuch}", "{1|default(1)|}", "{1|default(1)|5}", "{1|default(1)|int(2).x}", "{1|default(1)|int(2)[0]}", "{1|default(1)|int(2)(3)}", "{1|int.real}",
 "{1|int()}", "{1|int(2)}", "{1|int(2)|string}", "{1|int(2)|string|length}", "{1|int(2) + 1}", "{(1|int(2))[0]}", "{[1|int(2)][0]}", "{ {'a': 1|int(2)} }", "{ 1|int(2), 3 }", "{(1|int(2),)}",
 "{3 is odd(1).x}", "{3 is divisibleby(3).x}", "{3 is divisibleby(3)[0]}", "{3 is 5}", "{3 is 'a'}", "{3 is [1]}", "{3 is (5)}", "{3 is odd.x}", "{3 is odd[0]}", "{3 is not 5}", "{3 is not odd(1)}", "{3 is divisibleby 3}", "{3 is divisibleby(3)}",
 "{3 is divisibleby(3) and true}", "{3 is divisibleby(3)|string}", "{3 is none}", "{3 is not none}", "{3 is odd or 5}", "{3 is sameas none}", "{3 is in [3]}", "{3 is in([3])}", "{3 is eq 3}", "{3 is eq(3)}", "{3 is eq(3).x}",
 "{% filter upper(1) %}a{% endfilter %}", "{% filter upper.x %}a{% endfilter %}", "{% filter upper[0] %}a{% endfilter %}", "{% filter 5 %}a{% endfilter %}", "{% filter indent(2)[0] %}a{% endfilter %}", "{% filter indent(2).x %}a{% endfilter %}",
 "{% filter indent(2)|upper %}a{% endfilter %}", "{% filter indent(2)|upper(1)(2) %}a{% endfilter %}", "{% filter indent(2)|upper|%}a{% endfilter %}", "{% filter %}a{% endfilter %}", "{% filter | upper %}a{% endfilter %}",
 "{% if 3|default(3)[0] %}x{% endif %}", "{% for i in 3|default(3).x %}x{% endfor %}", "{% set a = 3|default(3)[0] %}", "{% set a = 1|5 %}", "{% macro m(a=1|5) %}{% endmacro %}", "{% macro m(a=1|int(2).x) %}{% endmacro %}",
 "{ x|int(2).y }", "{ x|upper|int(2)[0] }", "{[x|int(1)[0]]}", "{ {x|int(1).y: 1} }", "{f(x|int(1).y)}", "{x|int(1)(2)}", "{x[0]|int(1).y}", "{% set a = [[1,2],[3]] %}{a.0.1}", "{% set a = [[1,2],[3]] %}{a.1.0}{a.0.0}", "{% set a = {'0': {'1': 5}} %}{a.0.1}", "{% set a = [[1,2]] %}{a.0.1.5}", "{% set a = [[1,2]] %}{a.0 .1}", "{% set a = [1,2] %}{a.(1)}", "{% set a = [1,2] %}{a.'x'}", "{% set a = [1,2] %}{a.[0]}", "{x.}", "{x.-1}", "{1.5.real}", "{1.5.is_integer()}", "{(1.5).real}", "{x.1e1}", "{[1,2].0}", "{(1,2).1}", "{'ab'.1}", "{ {'a':1}.a }", "{ {'a':1}.0 }", "{[1 2]}", "{[1, 2 3]}", "{[1,2]}", "{[1,2,]}", "{[1,]}", "{[,1]}", "{ {'a':1 'b':2} }", "{ {'a':1, 'b':2} }", "{ {'a':1,} }", "{ {'a' 1} }", "{max(1 2)}", "{max(1, 2)}", "{max(1, 2,)}", "{max(1,, 2)}", "{(1 2)}", "{(1, 2)}", "{[x|int(1)[0]]}", "{[x|int(1) [0]]}", "{[x|int(1), [0]]}", "{[x|int(1)][0]}", "{f(x|int(1)[0])}", "{max([1]|first(1) 2)}", "{% macro m(a b) %}{% endmacro %}", "{% macro m(a, b) %}{a}{b}{% endmacro %}{m(1 2)}", "{% macro m(a, b) %}{a}{b}{% endmacro %}{m(1, 2)}", "{% for i in [1 2] %}{% endfor %}", "{% set l = [1 2] %}", "{% set d = {'a':1 'b':2} %}", "{x|int(1) .y}", "{x|int(1)\n.y}", "{x |int (1)}", "{x | int ( 1 )}",
], dict(x='5')))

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
'''

# ---- probe round 5 (the filters-and-tests probe) ----------------------------------------------------------------------------------
_DIGITSETS = {'arabic': 0x660, 'extarabic': 0x6f0, 'devanagari': 0x966, 'bengali': 0x9e6, 'thai': 0xe50, 'fullwidth': 0xff10, 'mathbold': 0x1d7ce, 'nko': 0x7c0, 'tibetan': 0xf20, 'khmer': 0x17e0}
def _dig(name, text='0123456789'): return ''.join(chr(_DIGITSETS[name] + int(c)) if c.isdigit() else c for c in text)
_DIGS = [_dig(n, '12') for n in _DIGITSETS] + [_dig(n, '9') for n in ('arabic', 'thai', 'mathbold')] + [_dig('arabic', '007'), _dig('devanagari', '3.5'), _dig('arabic', '-12'),
         _dig('extarabic', '+4'), _dig('fullwidth', '1_0'), _dig('arabic', '1e2'), _dig('thai', '2.50e-1'), ' ' + _dig('arabic', '12') + ' ', _dig('arabic', '1') + '2' + _dig('thai', '3'),
         _dig('arabic', '1') + 'x', _dig('arabic', '1') + ' 2', '²', '½', '①', '一', 'Ⅷ', '༳', _dig('mathbold', '1234567890'), '．5', _dig('arabic', '.5'), _dig('arabic', '5.'),
         _dig('arabic', 'inf'), 'inｆ', '٣٫٥', _dig('arabic', '0x1f')]
# strings whose letter/identifier classes are outside the engine's coarse tables (Nl numerals, Tibetan half digits, Arabic and fullwidth punctuation): only the numeric methods are compared
_ODD = ['\u2167', '\u0f33', '\uff0e5', _dig('arabic', '.5'), _dig('devanagari', '3.5'), '\u0663\u066b\u0665', _dig('thai', '2.50e-1'), _dig('arabic', '5.')]
group('p5digits', "int(), float() and the digit methods read every Unicode decimal digit; other numerals are no digits for int/float", _fam(
 [t % "'%s'" % d for d in _DIGS for t in ("{%s|int}", "{%s|float}", "{%s|int(5)}", "{%s|float(1.5)}", "{%s|int(base=16)}", "{%s|int(7, 8)}", "{%s|filesizeformat}")] +
 ["{'%s'.%s()}" % (d, m) for d in _DIGS for m in ("isdigit", "isdecimal", "isnumeric")] +
 ["{'%s'.%s()}" % (d, m) for d in _DIGS if d not in _ODD for m in ("isalpha", "isalnum", "isidentifier", "isspace", "isupper", "islower", "isprintable")] +
 ["{'%s'|float|string}{'%s'|int + 1}{('%s'|int) is integer}" % (_dig('arabic', '12'), _dig('thai', '4'), _dig('khmer', '9')),
  "{'%s'|wordcount}" % (_dig('arabic', '12') + ' ' + _dig('thai', '3x')), "{'a%s'.isidentifier()}{'%sa'.isidentifier()}" % (_dig('arabic', '1'), _dig('arabic', '1')),
  "{'%s'|int|round(1)}{'%s'|float|round(1)}" % (_dig('arabic', '25'), _dig('arabic', '2.25')),
  "{('%s'|float) is float}{('%s'|int) == 12}" % (_dig('thai', '12'), _dig('devanagari', '12')),
  "{[%s]|map('int')|sum}" % ', '.join("'%s'" % _dig(n, '12') for n in _DIGITSETS),
  "{'%s'|int(base=2)}{'%s'|int(base=0)}{'%s'|int(0, 16)}" % (_dig('arabic', '101'), _dig('arabic', '10'), _dig('arabic', '10')),
  "{'%s %s'|int}" % (_dig('arabic', '1'), _dig('arabic', '2')), "{x|int}{x|float}", "{'%s'.isdigit()}{'%s'.isdigit()}{'a%s'.isalnum()}" % ('²³', '①②', '½')]))
group('p5digits2', "the same through a parameter", [("{params.P|int}|{params.P|float}|{params.P|int(5)}|{params.P|float(1.5)}", {'params': {'P': d}}) for d in _DIGS[:12]])

group('p5testkw', "a test's arguments by name (sameas other, divisibleby num, in seq); the operator tests take none by name; surplus, doubled and unknown names are TypeErrors", _fam(
 ["{%s is %s}" % (v, t) for v in ("3", "none", "[1]", "true", "3.0") for t in ("sameas(other=3)", "sameas(other=none)", "sameas(other=[1])", "sameas(3)", "sameas(other=true)", "sameas(3, other=3)", "sameas(value=3)", "sameas(x=3)", "sameas()", "sameas(3, 4)")] +
 ["{%s is %s}" % (v, t) for v in ("3", "6", "7", "6.0") for t in ("divisibleby(num=3)", "divisibleby(3)", "divisibleby(num=2)", "divisibleby(3, num=3)", "divisibleby(num=0)", "divisibleby(n=3)", "divisibleby()", "divisibleby(2, 3)")] +
 ["{%s is %s}" % (v, t) for v in ("3", "'a'", "none", "[1]") for t in ("in(seq=[3])", "in([3])", "in(seq=['a'])", "in(seq='abc')", "in(seq={'a':1})", "in(seq=3)", "in([3], seq=[3])", "in(s=[3])", "in()", "in(seq=nosuch)", "in(seq=none)")] +
 ["{3 is %s(%s)}" % (t, a) for t in ("eq", "equalto", "ne", "lt", "gt", "le", "ge", "lessthan", "greaterthan") for a in ("other=3", "zzz=1", "b=4", "a=3", "3", "3, other=3", "3, 4", "")] +
 ["{3 is %s(x=1)}" % t for t in ("odd", "even", "defined", "undefined", "none", "number", "string", "iterable", "callable", "mapping", "sequence", "boolean", "float", "integer", "lower", "upper", "true", "false", "escaped")] +
 ["{3 is %s(1)}" % t for t in ("odd", "even", "defined", "none", "number", "string")] +
 ["{3 is eq 3}{3 is ne 4}{3 is lt 4}{3 is sameas 3}{6 is divisibleby 3}{3 is in [3]}{3 is not eq(4)}{3 is not sameas(other=4)}", "{(3 is divisibleby(num=3)) ~ (4 is not divisibleby(num=3))}"]))

group('p5selectkw', "select/reject/selectattr/rejectattr: keywords go to the named test; without a name they are not used; names are looked up per item", _fam(
 ["{%s|%s(%s)|list}" % (l, f, a) for l in ("[1,2,3,4]", "[0,1,'',2]", "[]") for f in ("select", "reject") for a in ("test='odd'", "'odd'", "", "'divisibleby', num=2", "'divisibleby', 2", "'in', seq=[2,3]", "'in', [2]", "'eq', 2", "'sameas', other=2", "'sameas', 2", "'ne', 2", "'lt', 3", "'gt', 2", "'eq', other=2", "'odd', 1", "'divisibleby'", "'divisibleby', num=2, x=1", "'divisibleby', 2, num=2", "'nosuch'", "'odd', x=1", "none", "1", "nosuch", "'string'", "'number'", "'defined'", "'none'")] +
 ["{%s|%s(%s)|list}" % (l, f, a) for l in ("[{'a':1},{'a':2},{'a':0},{}]", "[{'a':1}]", "[]", "[[1,2],[3,4]]", "[{'a':'x'}]") for f in ("selectattr", "rejectattr") for a in ("'a'", "'a', 'odd'", "'a', test='odd'", "'a', 'eq', 2", "'a', 'eq', value=2", "'a', 'divisibleby', num=2", "'a', 'in', seq=[1,2]", "'a', 'sameas', other=none", "attribute='a'", "attribute='a', test='odd'", "", "'a', 'nosuch'", "'a', 'eq'", "'a', 'odd', 1", "none", "0", "'0', 'odd'", "'a.b'", "'a', none", "'a', 1", "'a', 'string'", "'a', 'defined'", "'a', 'undefined'")] +
 ["{%s|%s(%s)|list}" % (l, f, a) for l in ("nosuch", "none", "0", "''", "{}", "[]") for f in ("select", "reject", "selectattr", "rejectattr", "map") for a in ("", "'odd'", "'a'", "'a', 'odd'", "attribute='a'", "test='odd'", "none", "'nosuch'")] +
 ["{%s|map(%s)|list}" % (l, a) for l in ("[]", "[1,2]", "['a']") for a in ("'upper'", "none", "1", "nosuch", "'nosuch'", "'nosuch', 1", "none, 1", "'replace', 'a', 'b'", "'int'", "'string'", "'round', 1", "'round', precision=1", "attribute='a'", "attribute='a', default=1")] +
 []))

group('p5multi', "a parameter given by position and by name is a TypeError (about every filter)", _fam(
 ["{7|round(1,precision=1)}", "{7|round(precision=1)}", "{7|round(1,'floor',method='floor')}", "{7|round(1,method='floor')}", "{7|round('floor')}", "{'x'|int(7,default=7)}", "{'x'|int(default=7)}", "{'x'|int(7,8,base=8)}", "{'1'|int(7,base=8)}",
  "{'x'|float(1,default=1)}", "{'x'|float(default=1)}", "{[3,1,2]|join('-',d='-')}", "{[3,1,2]|join(d='-')}", "{[3,1,2]|join('-',attribute='a')}", "{[{'a':1}]|join('-',attribute='a')}", "{[{'a':1}]|join(attribute='a')}", "{[{'a':1}]|join('-','a',attribute='a')}",
  "{'Hello World'|truncate(3,length=3)}", "{'Hello World'|truncate(length=3)}", "{'Hello World'|truncate(3,True,end='x')}", "{'Hello World'|truncate(3,True,'x',leeway=0)}", "{'Hello World'|truncate(3,True,'x',0,leeway=0)}", "{'Hello World'|truncate(3,killwords=True,end='x')}",
  "{[3,1,2]|sort(true,reverse=true)}", "{[3,1,2]|sort(reverse=true)}", "{[3,1,2]|sort(false,true,case_sensitive=true)}", "{[3,1,2]|sort(false,true,false,attribute='a')}", "{[3,1,2]|sort(false,case_sensitive=true)}",
  "{[3,1,2]|max(true,case_sensitive=true)}", "{[3,1,2]|max(case_sensitive=true)}", "{[3,1,2]|min(true,case_sensitive=true)}", "{[3,1,2]|min(true,false,attribute='a')}", "{[3,1,2]|max(true,false,'a',attribute='a')}",
  "{7|default('D',default_value='D')}", "{nosuch|default('D',default_value='E')}", "{nosuch|default(default_value='E')}", "{nosuch|default('D',true,boolean=true)}", "{nosuch|default('D',boolean=true)}", "{nosuch|d('D',default_value='E')}",
  "{7|format(value=1)}", "{'%s'|format(1, value=1)}", "{'%s'|format(1, x=1)}", "{'%(a)s'|format(a=1)}",
  "{[{'a':2}]|groupby('a',attribute='a')}", "{[{'a':2}]|groupby(attribute='a')|list}", "{[3,1,2]|batch(2,linecount=2)|list}", "{[3,1,2]|batch(linecount=2)|list}", "{[3,1,2]|batch(2,0,fill_with=0)|list}", "{[3,1,2]|batch(2,0)|list}", "{[3,1,2]|batch(2,fill_with=0)|list}",
  "{[3,1,2]|slice(2,slices=2)|list}", "{[3,1,2]|slice(slices=2)|list}", "{[3,1,2]|slice(2,0,fill_with=0)|list}", "{[3,1,2]|slice(2,fill_with=0)|list}", "{[3,1,2]|unique(true,case_sensitive=true)|list}", "{[3,1,2]|unique(case_sensitive=true)|list}", "{[3,1,2]|unique(true,'a',attribute='a')|list}",
  "{[{'a':2}]|sum('a',attribute='a')}", "{[{'a':2}]|sum(attribute='a')}", "{[{'a':2}]|sum('a',1,start=1)}", "{[{'a':2}]|sum('a',start=1)}", "{[1]|sum(1,start=1)}", "{[1]|sum(start=1)}",
  "{'a b'|indent(6,width=6)}", "{'a\nb'|indent(width=6)}", "{'a\nb'|indent(6,True,first=True)}", "{'a\nb'|indent(6,True,True,blank=True)}", "{'a\nb'|indent(6,True,True,True,indentfirst=True)}", "{'a\nb'|indent(6,first=True)}", "{'a\nb'|indent(6,indentfirst=True)}",
  "{'abc'|replace('a','b',1,count=1)}", "{'abc'|replace('a','b',count=1)}", "{'abc'|replace('a','b',old='a')}", "{'abc'|replace('a',old='a',new='b')}", "{'abc'|replace('a','b',new='b')}", "{'abc'|replace(old='a',new='b',count=1)}",
  "{'abc'|center(10,width=10)}", "{'abc'|center(width=10)}", "{'abc'|trim('a',chars='a')}", "{'abc'|trim(chars='a')}", "{{'b':1}|dictsort(false,'key',by='key')}", "{{'b':1}|dictsort(by='key')}", "{{'b':1}|dictsort(true,reverse=true)}", "{{'b':1}|dictsort(true,'key',true,reverse=true)}", "{{'b':1}|dictsort(true,case_sensitive=true)}",
  "{[1,2]|attr('a',name='a')}", "{x|attr(name='a')}", "{1|filesizeformat(true,binary=true)}", "{1|filesizeformat(binary=true)}", "{[1]|pprint(true,verbose=true)}", "{[1]|pprint(verbose=true)}", "{[1]|tojson(2,indent=2)}", "{[1]|tojson(indent=2)}",
  "{'x'|urlize(5,trim_url_limit=5)}", "{'x'|wordwrap(5,width=5)}", "{'x'|xmlattr(true,autospace=true)}", "{'x'|wordcount(x=1)}", "{'abc'|round(1,2,3)}", "{3|abs(x=1)}", "{3|abs(1)}", "{[1]|first(x=1)}", "{[1]|last(1)}", "{'x'|upper(1)}", "{1|string(1)}",
  "{[1,2]|list(1)}", "{[1,2]|length(1)}", "{'a'|capitalize(1)}", "{[1]|reverse(1)}", "{[1]|reverse(x=1)}", "{'a'|e(1)}", "{'a'|safe(1)}", "{'a'|title(1)}", "{'a'|lower(1)}", "{'a'|striptags(1)}", "{'a'|urlencode(1)}", "{[1]|random(1)}",
 ], dict(x=[1])))

group('p5replacekw', "|replace takes old, new and count by position or by name", _fam(
 ["{'%s'|replace(%s)}" % (v, a) for v in ("abc", "aaa", "", "aéa") for a in ("old='a',new='b'", "'a',new='b'", "new='b',old='a'", "'a','b',count=1", "'a',new='b',count=2", "old='a',new='b',count=none", "old='a',new='b',count=0", "old='a',new='b',count=-1", "'a','b',2", "old='a'", "new='b'", "'a'", "", "'a','b',1,2", "old='',new='-'", "'','-',count=2", "old='a',new='b',count='x'", "old=1,new=2", "old=nosuch,new='b'", "old='a',new=nosuch", "x='a',new='b'", "'a',new='b',old='a'", "'a','b',count=nosuch")] +
 ["{[3,1,2]|replace(old='a')}", "{3|replace(old=1,new=2)}", "{nosuch|replace(old='a',new='b')}", "{none|replace(old='n',new='m')}", "{[1,2]|replace(old='1',new='9')}", "{1.5|replace(old='.',new=',')}", "{true|replace(old='T',new='t')}"]))

group('p5tojson', "|tojson of a range, a generator, an iterator or a dict view is a TypeError (it needs |list), also nested", _fam(
 ["{%s|tojson}{%s|list|tojson}" % (v, v) for v in ("range(3)", "range(0)", "range(1,5,2)", "[3,1,2]|select('odd')", "[3,1,2]|map('string')", "[3,1,2]|batch(2)", "[3,1,2]|slice(2)", "[3,1,2]|unique", "[3,1,2]|reverse", "(3,1,2)|reverse", "{'b':1}.keys()", "{'b':1}.values()", "{'b':1}.items()", "[]|select", "{}|reverse", "'abc'|reverse")] +
 ["{%s|tojson(%s)}" % (v, a) for v in ("range(2)", "[1]|select", "{'a':1}.keys()") for a in ("2", "indent=2", "none", "indent=none")] +
 ["{[%s]|tojson}" % v for v in ("range(2)", "range(0)", "{'a':1}.keys()", "[1]|select", "[1]|reverse", "{'a':1}.items()", "{'a':1}.values()")] +
 ["{ {'k':%s}|tojson }" % v for v in ("range(2)", "{'a':1}.values()", "[1,2]|batch(1)", "[1]|map('string')")] +
 ["{ {'k':[%s|list]}|tojson }" % v for v in ("range(2)", "{'a':1}.keys()", "[1,2]|batch(1)")] +
 ["{([%s]|list)|tojson}" % v for v in ("range(2)", "{'a':1}.keys()")] + ["{%s|list|tojson(indent=1)}" % v for v in ("range(2)", "{'a':1}.items()")]))

group('p5lazystr', "string filters on a range or a dict view work on its repr (range(0, 3), dict_keys([..])), truncate returns the object itself or raises", _fam(
 ["{%s|%s}" % (v, f) for v in ("range(3)", "range(1,5,2)", "range(0)", "{'b':1}.keys()", "{'b':1,'a':[2]}.values()", "{'b':1}.items()", "{}.keys()") for f in
  ("upper", "lower", "title", "capitalize", "e", "escape", "forceescape", "center(40)", "wordcount", "replace('a','b')", "replace('r','R')", "trim", "trim('r')", "striptags", "string", "pprint", "truncate(50)", "truncate(1)", "truncate(3)", "truncate(255)", "truncate(length=2)", "truncate(2.5)", "truncate(5, true)", "truncate(0)", "center", "center(width=3)", "list|string", "length", "first", "last")] +
 ["{([3,1,2]|%s)|truncate(5)}" % f for f in ("reverse", "select('odd')", "map('string')", "batch(2)", "slice(2)", "unique")] +
 ["{([3,1,2]|%s)|truncate(500)}" % f for f in ("reverse", "select('odd')", "map('string')")] +
 ["{(%s)|truncate(%s)}" % (v, n) for v in ("[3,1,2]", "'abc'", "(1,2)", "{'a':1}", "nosuch", "none", "5") for n in ("5", "1", "255")] +
 ["{range(3)|string|upper}{range(3)|list|upper}{range(2)|map('string')|list|upper}", "{ {'b':1}.keys()|list|upper }"]))

group('p5views', "equality of dict views: values views compare by identity, keys and items views as sets in any order, different kinds never", _fam(
 ["{% set d = {'b':1,'a':2} %}" + t for t in (
  "{d.values() == d.values()}", "{d.values() != d.values()}", "{d.keys() == d.keys()}", "{d.items() == d.items()}", "{d.keys() == d.items()}", "{d.keys() == d.values()}", "{d.values() == d.items()}",
  "{% set v = d.values() %}{v == v}{v != v}{v == d.values()}", "{% set k = d.keys() %}{k == d.keys()}{k == k}", "{[d.values()] == [d.values()]}", "{% set v = d.values() %}{[v] == [v]}{v in [v]}{v in [d.values()]}",
  "{d.values() in [d.values()]}", "{d.keys() in [d.keys()]}", "{d.values() == [2, 1]}", "{d.keys() == ['b','a']}", "{d.items() == [('b',1),('a',2)]}",
  "{d.keys() == {'a':1,'b':2}.keys()}", "{d.keys() == {'a':1,'b':2,'c':3}.keys()}", "{d.keys() == {'a':1,'c':2}.keys()}", "{d.items() == {'a':2,'b':1}.items()}", "{d.items() == {'a':2,'b':2}.items()}", "{d.items() == {'a':2}.items()}",
  "{d.values() == {'b':1,'a':2}.values()}", "{{}.values() == {}.values()}", "{{}.keys() == {}.keys()}", "{{}.items() == {}.items()}", "{{}.keys() == {}.values()}", "{{'a':'a'}.keys() == {'a':'a'}.values()}",
  "{d.keys() == d.keys() and d.items() == d.items()}", "{d.keys()|list == ['b','a']}", "{d.values()|list == [1,2]}", "{(d.keys()|list) == (d.keys()|list)}", "{d.values() is sameas d.values()}", "{% set v = d.values() %}{v is sameas v}",
  "{[1,2] == d.values()}", "{d.values() == none}", "{d.keys() == 1}", "{{'a':[1]}.items() == {'a':[1]}.items()}", "{{'a':[1]}.values() == {'a':[1]}.values()}")]))

group('p5revundef', "|reverse of an Undefined is a `reversed` object with no items: no len, not reversible, not JSON", _fam(
 ["{%s|%s}" % (v, f) for v in ("nosuch", "nosuch.x", "params.nope") for f in ("reverse|length", "reverse|list", "reverse|join", "reverse|first", "reverse|last", "reverse|sort", "reverse|sum", "reverse|max", "reverse|min", "reverse|batch(2)|list", "reverse|tojson", "reverse|map('string')|list", "reverse|unique|list", "reverse|count", "reverse|random", "reverse|string|length", "reverse|reverse|list", "reverse|select|list", "reverse|truncate(5)", "reverse|attr('x')", "reverse|dictsort", "reverse|slice(2)|list", "reverse|groupby('a')")] +
 ["{% for i in nosuch|reverse %}x{% endfor %}done", "{% for i in nosuch|reverse %}x{% else %}none{% endfor %}", "{(nosuch|reverse) is iterable}{(nosuch|reverse) is sequence}{(nosuch|reverse) is defined}{(nosuch|reverse) is string}{(nosuch|reverse) is mapping}", "{% if nosuch|reverse %}Y{% else %}N{% endif %}"]))

group('p5attr', "|attr on a range reaches start, stop, step, count, index and __class__ like the dot does", _fam(
 ["{%s|attr('%s')}" % (v, a) for v in ("range(1)", "range(3)", "range(1,5,2)", "range(5,0,-2)", "range(0)") for a in ("start", "stop", "step", "nosuch", "__class__")] +
 ["{% set f = range(3)|attr('count') %}{f(1)}{f(7)}", "{% set f = range(3)|attr('index') %}{f(2)}", "{(range(3)|attr('__class__')).__name__}", "{range(3).__class__.__name__}", "{(range(3)|attr('__class__')) == range(2).__class__}", "{range(3)|attr('__class__') == [].__class__}",
  "{ {'a':1}.keys()|attr('__class__') }", "{ {'a':1}.values()|attr('__class__') }", "{ {'a':1}.items()|attr('__class__') }", "{[1]|attr('__class__')}", "{(1,2)|attr('__class__')}", "{ {}|attr('__class__') }", "{'a'|attr('__class__')}", "{1|attr('__class__')}", "{1.5|attr('__class__')}", "{none|attr('__class__')}",
  "{true|attr('__class__')}", "{(1,2)|attr('count')|string|length > 0}", "{range(3)|attr('stop') + 1}", "{range(3)|attr('step') * 2}", "{range(2,9,3)|attr('start')|string}", "{[range(3)]|map(attribute='stop')|list}", "{range(3)|attr('stop')|string}"]))

group('p5loopctx', "the loop object is a LoopContext: sequence-less, callable, with a length, its properties as attributes and a class of its own", _fam(
 ["{% for i in [1,2,3] %}{loop is " + t + "}{% endfor %}" for t in ("sequence", "callable", "iterable", "mapping", "string", "number", "defined", "undefined", "none", "boolean", "true", "false", "odd", "even", "lower", "upper")] +
 ["{% for i in [1,2,3] %}{loop|attr('" + a + "')}{% endfor %}" for a in ("index", "index0", "revindex", "revindex0", "first", "last", "length", "depth", "depth0", "previtem", "nextitem", "nosuch")] +
 ["{% for i in [1,2,3] %}{loop|length}{% endfor %}", "{% for i in [1,2,3] %}{loop|count}{% endfor %}", "{% for i in [1,2] %}{loop.__len__()}{% endfor %}", "{% for i in [1,2] %}{loop.__class__}{% endfor %}", "{% for i in [1,2] %}{loop.__class__.__name__}{% endfor %}",
  "{% for i in [1,2] %}{loop.cycle.__name__}{% endfor %}", "{% for i in [1,2] %}{loop.cycle('a','b')}{% endfor %}", "{% for i in [1,2,3] %}{loop|last}{% endfor %}", "{% for i in [1,2,3] %}{loop|tojson}{% endfor %}", "{% for i in [1,2,3] %}{loop|string}{% endfor %}",
  "{% for i in [1,2,3] %}{(loop|attr('index')) + 1}{% endfor %}", "{% for i in [1,2,3] %}{loop|attr('length') - loop.index}{% endfor %}", "{% for i in [1,2,3] %}{loop == loop}{% endfor %}", "{% for i in [] %}{% else %}{loop is defined}{% endfor %}",
  "{% for i in [1,2] %}{% for j in [1,2,3] %}{loop|length}{loop|attr('depth')}{% endfor %}{% endfor %}", "{% for i in [1,2] if i > 1 %}{loop|length}{% endfor %}", "{% for i in range(4) %}{loop|length}{loop.length}{% endfor %}",
  "{% for i in [1,2,3] %}{loop.__class__ == loop.__class__}{% endfor %}", "{% for i in {'a':1} %}{loop is mapping}{loop is sequence}{% endfor %}", "{% for i in 'ab' %}{loop|length}{% endfor %}",
  "{% for i in [1,2,3] %}{loop|dictsort}{% endfor %}"]))

group('p5dict', "dict(iterable): every item is an iterable of exactly two items, a 2-character str included", _fam(
 ["{dict(%s)}" % a for a in ("['ab','cd']", "['ab']", "['abc']", "['']", "['a']", "['ab',[1,2]]", "[[1,2],'ab']", "('ab','cd')", "{'ab':1}", "['ab','cd'], x=1", "x=1, y=2", "[(1,2)]", "[[1,2,3]]", "[1]", "5", "[none]", "[[1,2],[3,4]]", "[{'a':1,'b':2}]", "[{'a':1}]", "range(0)", "[range(2)]", "[range(3)]",
  "['éa']", "['é']", "'ab'", "''", "'a'", "[]", "none", "[['a',1],['a',2]]", "['xy', 'xz']", "[['k',[1]]]", "[[[1],2]]", "[(1,2),'ab']", "nosuch", "[nosuch]", "[['a']]", "{}", "[{}]", "[{'a':1,'b':2}.keys()]", "[[1,2]|reverse]", "[[1,2]|select]", "([1,2],[3,4])", "[1,2]|map('string')|batch(2)")] +
 ["{dict(['ab','cd'])|length}{dict(['ab','cd']).a}{dict(['ab','cd']).keys()|list}", "{namespace(['ab']).a}", "{namespace(a=1).a}{namespace([('a',2)]).a}", "{% set n = namespace(['xy']) %}{n.x}"]))

group('p5divisible', "divisibleby (and odd/even) on a str is `str % x`: a format string takes x or raises, the text is never 0", _fam(
 ["{%s is %s}" % (v, t) for v in ("'abc'", "'%s'", "'%d'", "''", "'%(a)s'", "'%%'", "'100%%'") for t in ("divisibleby([1,2,3])", "divisibleby(nosuch)", "divisibleby(3)", "divisibleby('a')", "divisibleby([])", "divisibleby({})", "divisibleby({'a':1})", "divisibleby(none)", "divisibleby(1.5)", "divisibleby(true)", "divisibleby((1,2))", "divisibleby((1,))", "divisibleby(())", "divisibleby(0)", "odd", "even")] +
 ["{[1] is divisibleby(2)}", "{none is divisibleby(2)}", "{nosuch is divisibleby(2)}", "{3.5 is divisibleby(2)}", "{6.0 is divisibleby(2)}", "{6 is divisibleby(0)}", "{6 is divisibleby('a')}", "{6 is divisibleby(nosuch)}", "{6 is divisibleby(none)}", "{6 is divisibleby([])}", "{true is divisibleby(true)}", "{{} is divisibleby(2)}",
  "{'%s' is not divisibleby(3)}", "{'abc'|select('divisibleby', [1])|list}", "{['%s','abc']|select('divisibleby', 3)|list}", "{['%s']|reject('divisibleby', [1])|list}"]))

group('p5random', "random of an empty dict is an Undefined; unique accepts the hashable range", _fam(
 ["{{}|random}|", "{{}|random is defined}", "{[]|random is defined}", "{{}|random|default('d')}", "{{'a':1}|random}", "{{'a':1,'b':2}|random}", "{{0:'x'}|random}", "{{1:'x'}|random}", "{{0:'x',1:'y'}|random in ['x','y']}", "{{2:'x'}|random}", "{''|random is defined}",
  "{[range(3)]|unique|list}", "{[range(3), range(3)]|unique|list}", "{[range(3), range(4), range(0,3)]|unique|list}", "{[range(0), range(1,1)]|unique|list}", "{[range(3), [0,1,2]]|unique|list}", "{[range(3), (0,1,2)]|unique|list}",
  "{[{'a':1}.keys()]|unique|list}", "{[{'a':1}.items()]|unique|list}", "{[[1]]|unique|list}", "{[{}]|unique|list}", "{[{'a':1}.values(), {'a':1}.values()]|unique|list|length}", "{% set v = {'a':1}.values() %}{[v, v]|unique|list|length}", "{[(range(2),1), (range(2),1)]|unique|list|length}",
  "{[[1],[1]]|unique|list}", "{[range(2)|list, range(2)|list]|unique|list}"]))

_ENTS = ['nbsp', 'copy', 'eacute', 'euro', 'hellip', 'deg', 'amp', 'lt', 'gt', 'quot', 'apos', 'aacute', 'Aacute', 'ntilde', 'uuml', 'szlig', 'mdash', 'ndash', 'laquo', 'raquo', 'trade', 'reg', 'times', 'pi', 'alpha', 'Omega', 'rarr', 'larr', 'hearts', 'sum', 'infin', 'ne', 'le', 'ge', 'plusmn', 'frac12', 'sup2', 'micro', 'para', 'sect', 'bull', 'lsquo', 'rsquo', 'ldquo', 'rdquo', 'dagger', 'permil', 'prime', 'oline', 'euml', 'THORN', 'yuml', 'foo', 'AMP', 'Copy', 'nbsp1', 'amp;amp', 'x y']
group('p5striptags', "|striptags unescapes every HTML 4 entity name and numeric references, leaves anything else; one match per &name;", _fam(
 ["{'&%s;'|striptags}{'<b>&%s;</b>'|striptags|length}" % (e, e) for e in _ENTS] +
 ["{'%s'|striptags}" % t for t in ("&#65;&#x42;&#X43;&#97;", "&#;", "&#x;", "&#xZZ;", "&#65", "&amp", "&;", "& amp;", "&&amp;", "&amp;amp;", "&amp;lt;", "&#38;lt;", "&#x110000;", "&#1114111;", "&#x10ffff;", "&#233;&#xE9;&#X00e9;", "&#+65;", "&#-1;", "&#x+41;", "&#0x41;", "&#x0x41;", "&#1_0;", "&#x4_1;",
   "&#١٢;", "&#x١٢;", "a &lt;b&gt; c", "1 &lt; 2 &amp;&amp; 3 &gt; 2", "&lt;b&gt;x&lt;/b&gt;", "<b>&lt;i&gt;</b>", "<!-- c &amp; -->&amp;", "&nbsp;&nbsp;x", " &nbsp; ", "a&nbsp;b c", "&nbsp;", "&copy; 2026 <a href='x'>name</a>", "&AMP;&Amp;", "&hellip;&hellip;", "x&y;z", "x&y z;", "&a&amp;b;",
   "&quot;q&quot;", "&apos;", "&#39;", "&lsquo;&rsquo;&ldquo;&rdquo;", "&euro;100", "&sup2;&sup3;&frac14;", "&alpha;&beta;&gamma;&delta;", "&Alpha;&Beta;", "&forall;&exist;&empty;", "&rarr;&larr;&uarr;&darr;", "&le;&ge;&ne;&asymp;", "&spades;&clubs;&hearts;&diams;")]))


# ---- probe round 6 ----------------------------------------------------------------------------------------------------
# Jinja2 folds a Test node at compile time like a Filter node (nodes.Test.as_const), so a literal-only test in the exponent makes
# the whole `-2 ** (...)` constant, evaluated as (-2) ** n; only a name, a call or a context filter keeps the run-time rule -(2 ** n)
_TESTS6 = ["3 is even", "1 is eq 2", "2 is odd", "\"x\" is number", "1 is none", "3 is not defined", "1 is in [2]", "([1]|first is even)", "1 is true", "3 is odd", "2 is even", "1 is eq 1", "none is none",
           "1 is defined", "4 is divisibleby 2", "4 is divisibleby 3", "1 is lt 2", "1 is gt 2", "\"a\" is string", "1 is string", "1 is sameas 1", "2 is integer", "2.5 is float", "[1] is sequence",
           "'' is mapping", "{} is mapping", "1 is callable", "1 is not even", "1 is not odd", "none is not none", "1 is ne 2", "1 is ge 1", "1 is le 0", "'a' is upper", "'a' is lower", "true is boolean",
           "1 is false", "0 is false", "1 is iterable", "'ab' is iterable", "3 is divisibleby(nosuch)", "'a' is divisibleby 2", "nosuch is defined", "nosuch is not defined", "nosuch is none"]
group('p6testfold', "a Test node with constant operand and arguments folds at compile time, so `-2 ** (3 is even)` is (-2) ** False; a test that raises, a name or a random filter keeps the run-time rule -(2 ** n)", _fam(
 ["{ -2 ** (%s) }" % t for t in _TESTS6] + ["{ (-2) ** (%s) }" % t for t in _TESTS6[:20]] + ["{ -2.0 ** (%s) }" % t for t in _TESTS6[:20]] + ["{ -3 ** (%s) }" % t for t in _TESTS6[:12]] +
 ["{ 2 ** (%s) }" % t for t in _TESTS6[:12]] + ["{ -1 ** (%s) }" % t for t in _TESTS6[:12]] + ["{ (-1) ** (%s) }" % t for t in _TESTS6[:12]] +
 ["{ (3 is even and 1) }", "{ -2 ** (3 is even and 1) }", "{ -2 ** (3 is even or 1) }", "{ -2 ** (3 is odd and 1) }", "{ -2 ** (1 if 3 is even else 2) }", "{ -2 ** (1 if 3 is odd else 2) }", "{ -2 ** (3 is not even) }",
  "{ -2 ** ((3 is even) ~ 'x'|length) }", "{ -2 ** ((3 is even)|int) }", "{ -2 ** ([3 is even]|first) }", "{ -2 ** ({'a': 3 is even}.a) }", "{ -2 ** (3 is even) + 1 }", "{ (-2 ** (3 is even)) * 3 }", "{ [-2 ** (3 is even), -2 ** (2 is even)] }", "{ {'k': -2 ** (3 is even)} }",
  "{ 'v=' ~ -2 ** (3 is even) }", "{ (-2 ** (3 is even))|abs }", "{ (-2 ** (3 is even))|string }", "{% set x = -2 ** (3 is even) %}{x}", "{% if -2 ** (3 is even) == 1 %}Y{% else %}N{% endif %}", "{% for i in [-2 ** (3 is even)] %}{i}{% endfor %}",
  "{% macro m() %}{ -2 ** (3 is even) }{% endmacro %}{m()}", "{% macro m(a) %}{ -2 ** (a is even) }{% endmacro %}{m(3)}{m(2)}", "{% for i in [1,2,3] %}{ -2 ** (i is even) }{% endfor %}",
  "{ -2 ** ([2]|random) }", "{ -2 ** ([2]|first) }", "{ -2 ** ([2]|select('even')|first) }", "{ -2 ** ([2]|map('string')|first|int) }", "{ -2 ** (\"a\" is divisibleby 2) }", "{ -2 ** (1 is divisibleby 0) }", "{ -2 ** (1 is divisibleby 'a') }",
  "{ -2 ** (x is even) }", "{ -2 ** (x is odd) }", "{ -2 ** (3 is even(1)) }", "{ -2 ** (1 is eq) }", "{ -2 ** (3 is sameas 3) }", "{ -2 ** (none is sameas none) }", "{ -2 ** ([1,2] is sameas [1,2]) }"]) , )
GROUPS[-1][2][:] = [(t, g if 'x is' not in t else {'x': 3}) for t, g in GROUPS[-1][2]]

def _nx(f, k): return math.nextafter(f, k)
import math
_FSF = []
for _u in (1e3, 1e6, 1e9, 1e12, 1e15, 1e18, 1e21, 1e24, 1e27, 1e30):
    for _v in (_u, _nx(_u, 0.0), _nx(_u, float('inf')), _nx(_nx(_u, 0.0), 0.0), _u / 2, _u * 1.5, _u * 999):
        _FSF.append(repr(_v))
for _k in range(1, 10):
    for _v in (1024.0 ** _k, _nx(1024.0 ** _k, 0.0), _nx(1024.0 ** _k, float('inf')), 1024.0 ** _k * 1000):
        _FSF.append(repr(_v))
_FSF += ['0.0', '1.0', '0.5', '999.0', '999.9', '1000.0', '1000.5', '999999.9', '1e300', '1.7976931348623157e308', '5e-324', '1e22', '1e23', '9.999e23', '9.9999999e26', '9.99999999999e26', '1e26']
group('p6filesize', "filesizeformat compares the float with the exact int base ** n: 1e24 is below 10 ** 24 and stays in ZB, the next float up is YB; binary units are exact powers of two", _fam(
 ["{ (%s)|filesizeformat }" % v for v in _FSF] + ["{ (%s)|filesizeformat(true) }" % v for v in _FSF[:40] + _FSF[-30:]] +
 ["{ 1e24|filesizeformat }", "{ 1e24|float|filesizeformat }", "{ (1e24)|filesizeformat }", "{ 999999999999999983222784.0|filesizeformat }", "{ 1000000000000000000000.0|filesizeformat }", "{ 999999999999999900000.0|filesizeformat }",
  "{ 1000000000000000|filesizeformat }", "{ 999999999999999|filesizeformat }", "{ 1000000000000000000|filesizeformat }", "{ 9223372036854775807|filesizeformat }", "{ -1e24|filesizeformat }", "{ '1e24'|filesizeformat }", "{ 1e24|filesizeformat(binary=true) }",
  "{ 1e24|filesizeformat(false) }", "{ 1e24 * 1 |filesizeformat }", "{ 1e24 + 0.5 |filesizeformat }" ]))

group('p6viewformat', "|format and |safe of a range or dict view print its repr (range(0, 3), dict_keys([..])) like |string; lists, tuples and dicts are unchanged", _fam(
 ["{ %s|%s }" % (v, f) for v in ("range(2)", "range(3)", "range(0)", "range(1, 10, 3)", "range(0, 10, 3)", "range(5, 0, -2)", "range(-3)", "{'a':1}.keys()", "{'a':1,'b':2}.keys()", "{}.keys()", "{'a':1}.values()", "{'a':1,'b':2}.values()", "{}.values()", "{'a':1}.items()", "{'a':1,'b':[2]}.items()", "{}.items()",
    "[1,2]", "(1,2)", "{'a':1}", "'abc'", "12", "1.5", "none", "true") for f in ("format", "safe", "format()", "string", "upper", "e", "trim", "capitalize", "title", "lower")] +
 ["{ range(2)|format(1) }", "{ range(2)|format('a') }", "{ '%s'|format(range(2)) }", "{ '%s %s'|format(range(2), {'a':1}.keys()) }", "{ '%d'|format(range(2)) }", "{ 'x'|format(range(2)) }", "{ range(2)|safe|length }", "{ range(2)|format|length }", "{ range(2)|format|upper }", "{ range(2)|safe ~ 'x' }",
  "{ {'a':1}.items()|format|replace('a', 'b') }", "{% set r = range(2) %}{ r|format }{ r|list }", "{ range(2)|safe|e }", "{ range(2)|format|trim }", "{ range(2)|format|first }", "{ range(2)|format|list|length }", "{ range(2)|safe|string|length }",
  "{ range(2)|format(x=1) }", "{ range(2)|format(value=1) }"]))

_BIG = ["2147483648", "9223372036854775807", "-9223372036854775807", "-2147483649", "4294967296", "(2 ** 62)", "(-(2 ** 62))"]   # beyond a C int: refused before anything is built
_BIGW = ["9223372036854775807", "(2 ** 62)", "(2 ** 40)"]   # sizes no machine has: MemoryError in Python at once (an allocation of a few GB would succeed there)
_NEGW = ["-9223372036854775807", "(-(2 ** 62))", "-1", "0"]   # nothing to pad
group('p6hugefmt', "a star width or precision, a tab size, a pad width or an indent beyond a C int or a size that cannot be allocated is OverflowError or MemoryError, never a render", _fam(
 ["{ \"%%.*f\" %% (%s, 5) }" % b for b in _BIG] + ["{ \"%%*d\" %% (%s, 5) }" % b for b in _BIG] + ["{ \"%%0*d\" %% (%s, 5) }" % b for b in _BIG] + ["{ \"%%+*d\" %% (%s, 5) }" % b for b in _BIG] + ["{ \"%%*.*f\" %% (%s, %s, 5.5) }" % (b, b) for b in _BIG[:4]] +
 ["{ \"%%*s\" %% (%s, 'a') }" % b for b in _BIG] + ["{ \"%%-*s\" %% (%s, 'a') }" % b for b in _BIG] + ["{ \"%%.*s\" %% (%s, 'abc') }" % b for b in _BIG] + ["{ \"%%.*e\" %% (%s, 1.5) }" % b for b in _BIG] + ["{ \"%%.*g\" %% (%s, 1.5) }" % b for b in _BIG] +
 ["{ \"abcabcabc\".expandtabs(%s) }" % b for b in _BIG + ["2147483647", "-2147483648", "0", "-5", "1", "3"]] + ["{ \"a\\tb\".expandtabs(%s) }" % b for b in _BIG[:2] + _BIG[2:4]] +
 ["{ \"abc\".zfill(%s) }" % b for b in _BIGW + _NEGW] + ["{ \"abc\".center(%s) }" % b for b in _BIGW + _NEGW] + ["{ \"abc\".ljust(%s) }" % b for b in _BIGW + _NEGW] + ["{ \"abc\".rjust(%s) }" % b for b in _BIGW + _NEGW] + ["{ 1.5|center(%s) }" % b for b in _BIGW + _NEGW] + ["{ \"abc\"|center(%s) }" % b for b in _BIGW + _NEGW] +
 ["{ [1,2,3,4,5]|tojson(indent=%s) }" % b for b in _BIGW + _NEGW] + ["{ 1.5|tojson(indent=%s) }" % b for b in _BIGW + _NEGW] + ["{ 12345|tojson(indent=%s) }" % b for b in _BIGW + _NEGW] + ["{ 'a'|tojson(indent=%s) }" % b for b in _BIGW + _NEGW] + ["{ none|tojson(indent=%s) }" % b for b in _BIGW + _NEGW] + ["{ {'a':1}|tojson(indent=%s) }" % b for b in _BIGW] +
 ["{ 'a\\nb'|indent(%s) }" % b for b in _BIGW + _NEGW[:1]] + ["{ \"%s\" % (1,) }", "{ '%5d|%-5d|' % (1, 2) }", "{ '%*d' % (-3, 5) }", "{ '%*d' % (3, 5) }", "{ '%.*f' % (-1, 2.5) }", "{ '%.*f' % (0, 2.5) }", "{ '%.*f' % (3, 2.5) }",
  "{ \"\" * 2**40 }", "{ 2**40 * \"\" }", "{ \"\" * 2**62 }", "{ \"\" * 9223372036854775807 }", "{ [] * 2**40 }", "{ 2**40 * [] }", "{ () * 2**62 }", "{ \"\" * 3 }|", "{ \"ab\" * 0 }|", "{ [1] * 0 }", "{ \"\" * (-5) }|", "{ \"\" * 2**40 ~ 'x' }",
  "{ range(5, -9223372036854775807, -1) }", "{ range(5, -9223372036854775807, -1)|length }", "{ range(5, -9223372036854775807, -1)|first }", "{ range(5, -9223372036854775807, -1)|last }", "{ range(5, -9223372036854775807, -1)|list|length }",
  "{ range(0, 9223372036854775807)|length }", "{ range(0, 9223372036854775807)|first }", "{ range(0, 9223372036854775807)|last }", "{ range(-9223372036854775807, 9223372036854775807)|length }", "{ range(-9223372036854775807, 9223372036854775807) }", "{ range(-9223372036854775807, 9223372036854775807)|first }", "{ range(-9223372036854775807, 9223372036854775807)|last }",
  "{ range(-9223372036854775807, 9223372036854775807, 2)|length }", "{ range(-9223372036854775807, 9223372036854775807, 3)|length }", "{ range(-9223372036854775807, 9223372036854775807, 4)|last }", "{ range(9223372036854775807, -9223372036854775807, -2)|last }", "{ range(0, -9223372036854775807, -1)|length }",
  "{ range(2**62)|length }", "{ range(2**62, 0, -1)|length }", "{ range(2**62, -2**62, -1)|length }", "{ range(2**62, -2**62, -1)|last }", "{ range(5, -9223372036854775807, -1)|list }", "{ range(5, -9223372036854775807, -1) is sequence }", "{ range(5, -9223372036854775807, -1)|string }", "{ range(5, -9223372036854775807, -1)|first|string }"]))

_CNT = ['abc', '', 'a', 'abcabc']
_BND = [-5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5]
group('p6countbounds', "str.count with an empty needle counts len+1 positions only when start <= end after clamping, and 0 when the range is inverted or starts past the end", _fam(
 ["{ %r.count(%r, %d, %d) }" % (s, n, a, b) for s in _CNT[:2] for n in ('', 'b', 'a') for a in _BND for b in _BND] + ["{ %r.count(%r, %d, %d) }" % (s, n, a, b) for s in _CNT[2:] for n in ('', 'a') for a in (-4, -1, 0, 1, 2, 3, 7) for b in (-4, -1, 0, 1, 2, 3, 7)] +
 ["{ 'abc'.count('') }", "{ 'abc'.count('', 1) }", "{ 'abc'.count('', 4) }", "{ 'abc'.count('', 3) }", "{ 'abc'.count('', none, 1) }", "{ 'abc'.count('', 2, none) }", "{ 'abc'.count('', 1, 0) }", "{ 'abc'.count('', 2, 1) }", "{ 'abc'.count('', -1, -2) }", "{ 'é'.count('', 1, 0) }", "{ 'éé'.count('', 1, 2) }", "{ ''.count('', 0, 0) }", "{ ''.count('', 1, 0) }", "{ 'abc'.count('', true, false) }",
  "{ 'abc'.count('', 99, -99) }", "{ 'abc'.count('', -99, 99) }", "{ 'abc'.count('', -99, -99) }", "{ 'abc'.count('', 2, 2) }", "{ 'abc'.count('', 3, 3) }", "{ 'abc'.count('', 4, 4) }"]))

_SIG = ['Α', 'Σ', 'σ', '.', '­', ' ', '-']
_SIGT = "{%s.lower()}|{%s.capitalize()}|{%s.title()}|{%s.swapcase()}|{%s|title}|{%s|capitalize}|{%s|lower}|{%s|upper}"
def _sig_strings():
    out = []
    for n in (1, 2, 3, 4):
        for tup in itertools.product(_SIG, repeat=n): out.append(''.join(tup))
    return out
bulk('p6sigma', "Python's Final_Sigma rule (a capital sigma after a cased letter and before no cased letter, case-ignorable characters skipped) in lower(), capitalize(), title(), swapcase() and the filters; the |title filter lowers each word's tail on its own",
     [_SIGT % tuple(["'%s'" % x] * 8) for x in _sig_strings()])
group('p6sigmahand', "Final_Sigma by hand: the examples of the report and the word boundaries", _fam(
 ["{ %s }" % t for t in ("\"ΑΣ\"|capitalize", "\"Α.Σ\"|lower", "\"ΑΣ\".title()", "\"ΑΣ\".swapcase()", "\"aΣΣ\".title()", "\"ΑΣ\"|lower", "\"ΑΣ\".lower()", "\"ΑΣ \"|lower", "\"ΑΣΑ\"|lower", "\"Σ\"|lower", "\"ΑΣ\".casefold()", "\"ΑΣ\"|title", "\"ΑΒΣ\"|title", "\"ΑΒΣ\".title()", "\"ΑΒΣ\"|capitalize", "\"ΑΒΣ\".capitalize()", "\"ΑΒΣ ΑΒΣ\"|title",
    "\"ΑΒΣ-ΑΒΣ\"|title", "\"ΑΒΣ(ΑΒΣ\"|title", "\"ΑΒΣ<ΑΒΣ\"|title", "\"ΑΒΣ_ΑΒΣ\"|title", "\"ΑΒΣ'ΑΒΣ\"|title", "\"ΑΒΣ'ΑΒΣ\".title()", "\"ΣΑΣΑΣ\".swapcase()", "\"ΣΑΣΑΣ\".capitalize()", "\"σας ΣΑΣ\"|upper", "\"ς\".upper()", "\"ς\".swapcase()", "\"ς\".title()", "\"ΑΣ.\"|lower", "\"ΑΣ.Β\"|lower", "\"ΑΣ'\"|lower", "\"ΑΣ\\u0301\"|lower", "\"Α\\u0301Σ\"|lower", "\"ΑΣ\\u00ad\"|lower",
    "\"1Σ\"|lower", "\"Σ1\"|lower", "\"Α1Σ\"|lower", "\"ΑΣ1\"|lower", "\"ΑΣΣ\"|lower", "\"ΣΣ\"|lower", "\"ΑΣΣΑ\"|lower", "\"A.Σ\"|lower", "\"AΣ\"|lower", "\"ΑΣ\"|replace('Α', 'Β')|lower", "(\"Α\" ~ \"Σ\")|lower", "[\"ΑΣ\"]|map('lower')|list", "[\"ΑΣ\"]|map('capitalize')|list", "[\"ΑΣ\"]|map('title')|list")]))

_MAPN = ['split', 'strip', 'lstrip', 'rstrip', 'rsplit', 'startswith', 'endswith', 'get', 'keys', 'values', 'pop', 'append', 'items', 'splitlines', 'join', 'count', 'find', 'format', 'isdigit', 'capitalize', 'zfill', 'nosuch', 'test', 'is_odd', 'test_is_odd']
group('p6mapnames', "map(), select(), reject() and the attr forms look names up in Jinja2's filter and test tables only: a method name, a Jinja 3 test or an unknown name is a TemplateRuntimeError (an empty sequence never looks)", _fam(
 ["{ [\"a b\"]|map(%r)|list }" % n for n in _MAPN] + ["{ [{'k': 1}]|map(%r)|list }" % n for n in _MAPN[:12]] + ["{ [\"ab\"]|map(%r, \"a\")|list }" % n for n in _MAPN[:8]] +
 ["{ [\"a b\"]|select(%r)|list }" % n for n in _MAPN] + ["{ [\"a b\"]|reject(%r)|list }" % n for n in _MAPN] + ["{ [{'a': 'x'}]|selectattr('a', %r)|list }" % n for n in _MAPN[:12]] + ["{ [{'a': 'x'}]|rejectattr('a', %r)|list }" % n for n in _MAPN[:12]] +
 ["{ []|map(%r)|list }" % n for n in _MAPN[:6]] + ["{ []|select(%r)|list }" % n for n in _MAPN[:6]] + ["{ [1,2,3]|select('test')|list }", "{ [1,2,3]|reject('test')|list }", "{ [1,2,3]|select('test', 'odd')|list }", "{ [1,2,3]|select('odd')|list }", "{ [1,2,3]|select('even')|list }", "{ ['a','B']|select('lower')|list }", "{ ['a','B']|select('upper')|list }",
  "{ ['a','B']|select('string')|list }", "{ [1,2,3]|select('in', [2,3])|list }", "{ [1,2,3]|select('==', 2)|list }", "{ [1,2,3]|select('>', 1)|list }", "{ [1,2,3]|select('divisibleby', 3)|list }", "{ [1,2,3]|reject('odd')|list }", "{ ['a b']|map('upper')|list }", "{ ['a b']|map('title')|list }", "{ ['a b']|map('length')|list }", "{ ['a b']|map('trim')|list }",
  "{ ['a b']|map('replace', 'a', 'x')|list }", "{ [1.5]|map('round')|list }", "{ [1.5]|map('string')|list }", "{ ['a']|map('first')|list }", "{ [[1,2]]|map('last')|list }", "{ [[2,1]]|map('sort')|list }", "{ ['a']|map('d')|list }", "{ ['ab']|map('count')|list }", "{ [none]|map('default', 'x')|list }",
  "{ [1,2,3]|select('lt', 3)|list }", "{ [1,2,3]|select('le', 2)|list }", "{ [1,2,3]|select('ne', 2)|list }", "{ [1,2,3]|select('sameas', 2)|list }", "{ [1,2,3]|select('none')|list }", "{ [1,2,3]|select('defined')|list }", "{ [1,2,3]|select('number')|list }", "{ [1,2,3]|select('integer')|list }", "{ [1,2,3]|select('escaped')|list|length }", "{ [1,2,3]|select('is')|list }", "{ [1,2,3]|select('')|list }"]))

group('p6globals', "Jinja2 2.11 has no globals named strftime_now, tojson or raise_exception (the llama.cpp chat-template ones) and none named like a test: such a name is an Undefined, a variable of that name wins, tojson stays a filter", _fam(
 ["{ %s }" % t for t in ("strftime_now(\"a\")", "tojson(\"a\")", "tojson is defined", "raise_exception is defined", "strftime_now is defined", "strftime_now", "tojson", "raise_exception", "raise_exception('x')", "tojson|default('d')", "strftime_now|default('d')", "tojson is undefined", "tojson|length", "tojson ~ 'x'", "tojson|string", "[tojson]", "{'a': tojson}", "tojson is none",
    "test_is_odd", "test_is_odd is defined", "test_is_odd(1)", "test_is_even|default('d')", "test_is_in", "test_is_defined is defined", "test_is_test is defined", "range is defined", "dict is defined", "namespace is defined", "joiner is defined", "range(3)|list", "dict(a=1)", "namespace(a=1).a", "joiner('x')()", "[1]|tojson", "'a'|tojson", "{'a':1}|tojson", "(1,2)|tojson", "1.5|tojson(indent=2)",
    "[tojson]|length", "range|string|length > 0", "dict is callable", "tojson is callable", "range is callable")] +
 ["{% if tojson is defined %}Y{% else %}N{% endif %}", "{% if strftime_now is defined %}Y{% else %}N{% endif %}", "{% if raise_exception is defined %}Y{% else %}N{% endif %}", "{% set tojson = 5 %}{ tojson }", "{% set strftime_now = 'a' %}{ strftime_now }", "{% set raise_exception = [1] %}{ raise_exception }", "{% macro tojson(x) %}m{x}{% endmacro %}{ tojson(1) }",
  "{% macro strftime_now() %}m{% endmacro %}{ strftime_now() }", "{% for tojson in [1,2] %}{ tojson }{% endfor %}", "{% set d = {'tojson': 3} %}{ d.tojson }", "{ x.tojson }", "{ tojson.x }", "{ nosuch|tojson }", "{% set ns = namespace(tojson=1) %}{ ns.tojson }"]) +
 [("{ tojson }", {'tojson': 7}), ("{ tojson is defined }", {'tojson': 7}), ("{ strftime_now }", {'strftime_now': 'z'}), ("{ raise_exception|length }", {'raise_exception': [1, 2]}), ("{ test_is_odd }", {'test_is_odd': 1}), ("{ [1]|tojson ~ tojson }", {'tojson': 'T'})])

_RV = ['2.5', '4.35', '-0.5', '0.0', '-0.0', '1234.5678', '7', 'true', '1e15', '5e-324', '1e22', '-2.5', '0.5', '1.5']
_RP = ['1.0', '0.0', '2.5', '-1.0', '-1.5', '0.5', '3.0', '22.0', '23.0', '2', '1', '0', '-1', '-2', 'true', '1.5']
group('p6roundfloat', "|round(precision, 'floor'|'ceil') takes a float precision (10 ** precision is a float power, floor and ceil are taken of the product); a float precision with 'common' is a TypeError; an Undefined operand is an UndefinedError", _fam(
 ["{ (%s)|round(%s, %r) }" % (v, p, m) for v in _RV for p in _RP for m in ('floor', 'ceil')] + ["{ (%s)|round(%s) }" % (v, p) for v in _RV[:4] for p in ('1.0', '2.5', '0.0')] + ["{ (%s)|round(%s, 'common') }" % (v, p) for v in _RV[:3] for p in ('1.0', '2')] +
 ["{ (2.5)|round(1.0,\"ceil\") }", "{ (4.35)|round(2.5,\"floor\") }", "{ (-0.5)|round(0.0,\"floor\") }", "{ (7)|round(nosuch,\"floor\") }", "{ (nosuch)|round(1,\"ceil\") }", "{ (nosuch)|round(1.0,\"ceil\") }", "{ (nosuch)|round(nosuch,\"ceil\") }", "{ (7)|round(nosuch) }", "{ (nosuch)|round(1) }", "{ (nosuch)|round }", "{ (7)|round(1, nosuch) }", "{ (7)|round(nosuch, 'bad') }",
  "{ 2.5|round(400.0, 'floor') }", "{ 2.5|round(-400.0, 'floor') }", "{ 2.5|round(-400.0, 'ceil') }", "{ 2.5|round(309.0, 'ceil') }", "{ 2.5|round(1e400, 'floor') }", "{ 2.5|round(none, 'floor') }", "{ 2.5|round('a', 'floor') }", "{ 2.5|round([1], 'floor') }", "{ 2.5|round(precision=1.0, method='ceil') }", "{ 2.5|round(method='ceil', precision=2.5) }",
  "{ 12|round(1.0, 'floor') }", "{ 12|round(2.5, 'ceil') }", "{ 12|round(0.0, 'ceil') }", "{ [2.51, 2.55]|map('round', 1.0, 'floor')|list }", "{ [2.51, 2.55]|map('round', 1.0, 'ceil')|list }", "{ 2.5|round(1.0, 'floor')|string }", "{ 1e300|round(1.0, 'floor') }", "{ 1e300|round(10.0, 'floor') }", "{ -1e300|round(10.0, 'ceil') }"]))

group('p6dictin', "a range, a generator and a dict values() view are hashable: `in` a dict is False and get/pop find nothing; a list, a dict and the keys and items views are unhashable", _fam(
 ["{ %s }" % t for t in ("(range(2)) is in {1:2}", "range(2) in {1:2}", "range(2) not in {1:2}", "{1:2}.get(range(2))", "{1:2}.get(range(2), 'd')", "range(0) in {}", "range(0) in {1:2}", "(1,2) in {(1,2):3}", "(1,2) in {1:3}", "[1] in {1:2}", "[1] not in {1:2}", "{'a':1}.keys() in {1:2}", "{'a':1}.values() in {1:2}", "{'a':1}.items() in {1:2}", "{} in {1:2}",
    "([1]|map('string')) in {1:2}", "range(2) in {}", "{1:2}.pop(range(2))", "{1:2}.pop(range(2), 'd')", "{1:2}.__contains__(range(2))", "{1:2}.__contains__([1])", "range(2) in [range(2)]", "range(2) in (range(2),)", "range(2) in {'a': 1}", "(range(2)) in {'range(0, 2)': 1}",
    "range(2) is in({1:2})", "{1:2}.get([1])", "{1:2}.get({})", "{1:2}.get((1,[2]))", "(1,[2]) in {1:2}", "(1,range(2)) in {1:2}", "none in {1:2}", "none in {none: 1}", "1.0 in {1:2}", "true in {1:2}", "'a' in {1:2}", "range(2)|list in {1:2}")] ))

group('p6formatmap', "str.format_map(mapping) is str.format with every field looked up in the mapping; a missing key is a KeyError, a positional field a ValueError, a non-mapping a TypeError", _fam(
 ["{ %s }" % t for t in ("\"{a}\".format_map({\"a\":1})", "\"{a}-{b}\".format_map({\"a\":1,\"b\":[1,2]})", "\"{a}\".format_map({\"a\":1,\"b\":2})", "\"{a}{a}\".format_map({\"a\":'x'})", "\"{a:>5}|{b:<5}|\".format_map({\"a\":1,\"b\":'x'})", "\"{a!r}\".format_map({\"a\":'x'})", "\"{a!s}\".format_map({\"a\":1.5})", "\"{a:.2f}\".format_map({\"a\":1.5})", "\"{a[0]}\".format_map({\"a\":[7,8]})",
    "\"{a[k]}\".format_map({\"a\":{'k':9}})", "\"{a.k}\".format_map({\"a\":{'k':9}})", "\"{a}\".format_map({})", "\"{b}\".format_map({\"a\":1})", "\"{}\".format_map({\"a\":1})", "\"{0}\".format_map({\"a\":1})", "\"x\".format_map({\"a\":1})", "\"{{a}}\".format_map({\"a\":1})", "\"\".format_map({})", "\"{a}\".format_map(1)", "\"{a}\".format_map(none)", "\"{a}\".format_map([1])", "\"{a}\".format_map('a')",
    "\"{a}\".format_map(a=1)", "\"{a}\".format_map({\"a\":1}, {\"a\":2})", "\"{a}\".format_map()", "\"{a}\".format_map(nosuch)", "\"{a}\".format_map({\"a\":nosuch})", "\"{a}\".format_map({\"a\":none})", "\"{a}\".format_map({\"a\":true})", "\"{a} {b}\".format_map({\"b\":2,\"a\":1})", "\"{1}\".format_map({1:2})", "\"{a:{w}}\".format_map({\"a\":'x',\"w\":4})|length",
    "\"é{a}é\".format_map({\"a\":\"ü\"})", "\"{a}\".format_map({\"a\":range(2)})", "\"{a}\".format_map({\"a\":{'x': [1]}})", "\"{a}\".format_map(dict(a=3))", "[\"{a}\"]|map('format_map', {'a': 1})|list", "\"{a}\".format_map(namespace(a=1))", "\"{a:,}\".format_map({\"a\":1234567})")]) +
 [("{ s.format_map(d) }", {'s': '{x}/{y}', 'd': {'x': 1.5, 'y': 'q'}}), ("{ s.format_map(d) }", {'s': '{x}', 'd': {}})])

# ---- probe round 7 ---------------------------------------------------------------------------------------------------------------
_P7LAZY = ["select", "reject", "map('string')", "unique", "batch(2)", "slice(2)", "selectattr('real')", "rejectattr('real')", "reverse", "map(attribute='real')", "map('abs')", "select('odd')", "reject('odd')"]
group('p7lazygen', "|select, |reject, |map, |unique, |batch, |slice, |selectattr, |rejectattr and |reverse of a list read the list when the result is consumed, not when the filter is applied (reverse: from the index the last item had)", _fam(
 ["{%% set x = [1,2,3,1] %%}{%% set g = x|%s %%}{%% set _ = x.%s %%}{ g|list }" % (f, m) for f in _P7LAZY
  for m in ("append(9)", "clear()", "pop()", "pop(0)", "extend([5,6])", "remove(2)", "sort(reverse=true)", "insert(0, 7)", "reverse()")] +
 ["{%% set x = [1,2,3,1] %%}{%% set g = x|%s %%}{ g|list }{%% set _ = x.append(9) %%}{ g|list }" % f for f in _P7LAZY] +
 ["{%% set x = [1,2,3,1] %%}{%% set g = x|%s %%}{%% set _ = x.append(9) %%}{ g|first }{ g|list }" % f for f in ("select", "map('string')", "unique", "reverse")] +
 ["{%% set x = [1,2,3,1] %%}{%% set g = x|%s|%s %%}{%% set _ = x.append(9) %%}{ g|list }" % (f, h) for f in ("select", "unique", "reverse") for h in ("map('string')", "select('odd')", "list|length", "batch(2)")] +
 ["{% set l=[[1],[2]] %}{% set g=l|map('sum') %}{% set _=l[0].append(5) %}{ g|list }",
  "{% set l=[{'v':1}] %}{% set g=l|map(attribute='v') %}{% set _=l[0].update({'v':9}) %}{ g|list }",
  "{% set lim=[1,2] %}{% set g=[1,2,3]|select('in', lim) %}{% set _=lim.append(3) %}{ g|list }",
  "{% set l=[1,2,3] %}{% set g=l|reverse %}{% set _=l.pop() %}{ g|list }",
  "{% set l=[1,2,3] %}{% set g=l|reverse %}{% set _=l.append(4) %}{ g|list }",
  "{% set l=[1,2,3] %}{% set g=l|reverse %}{% set _=l.insert(0, 4) %}{ g|list }",
  "{% set l=[1,2,3] %}{% set g=l|reverse %}{% set _=l.clear() %}{ g|list }",
  "{% set l=[] %}{% set g=l|reverse %}{% set _=l.append(4) %}{ g|list }",
  "{% set d={'a':1} %}{% set g=d.values()|select %}{% set _=d.update({'b':2}) %}{ g|list }",
  "{% set d={'a':1} %}{% set g=d.items()|map('string') %}{% set _=d.update({'b':2}) %}{ g|list }",
  "{% set d={'a':1} %}{% set g=d.keys()|unique %}{% set _=d.update({'b':2}) %}{ g|list }",
  "{% set x = [1,2] %}{% set g = x|select %}{ g|length }", "{% set x = [1,2] %}{% set g = x|map('string') %}{ g[0] }",
  "{% set a = [3,1] %}{% set g = a|select %}{% set a = [9] %}{ g|list }",
  "{% set l = [1,2,3] %}{% macro f(v) %}{ v|list }{% endmacro %}{% set g = l|select %}{% set _ = l.append(4) %}{ f(g) }",
  "{% macro mk(l) %}{ l|select }{% endmacro %}{% set l = [1] %}{ mk(l)|length }",
  "{% macro mk(l) %}{{ 'g': l|select }}{% endmacro %}{% set r = mk([1,0,2]) %}{ r.g|list }",
  "{% macro mk(l) %}{% set g = l|select %}{% set _ = l.append(7) %}{ g|list }{% endmacro %}{ mk([1,0,2]) }",
  "{% set ns = namespace(g=none) %}{% for i in [1] %}{% set ns.g = [i, 0, 2]|select %}{% endfor %}{ ns.g|list }",
  "{% set ns = namespace(l=[1]) %}{% set ns.g = ns.l|select %}{% set _ = ns.l.append(5) %}{ ns.g|list }",
 ]))

group('p7lazyerr', "an unconsumed |select, |map, |unique, |batch or |slice is a generator that has not run: a bad name, a bad input or a bad argument only raises when it is consumed", _fam(
 ["{% set g = [[1],[2]]|unique %}{ g is defined }", "{% set g = [[1],[2]]|unique %}{ g|upper|length > 0 }", "{% set g = [[1],[2]]|unique %}{ g.__class__ }", "{% set g = [[1],[2]]|unique %}{ g|list }",
  "{ [1,2]|map('list') is defined }", "{ [1,2]|map('list')|list }", "{ [1,2]|select('nosuch') is defined }", "{ [1,2]|select('nosuch')|list }", "{ []|select('nosuch')|list }",
  "{ [1,2]|map('nosuch') is defined }", "{ [1,2]|map('nosuch')|list }", "{ [1,2]|selectattr('a', 'nosuch') is defined }", "{ [{'a':1}]|selectattr('a', 'nosuch')|list }",
  "{ 5|unique is defined }", "{ not 2|unique }", "{ (true) if x|unique else not 3 }", "{ -(2)|unique is defined }", "{ 5|unique|list }", "{ 5|batch(2) is defined }", "{ 5|select is defined }", "{ 5|map('string') is defined }",
  "{ 'abc'|slice(nosuch) is defined }", "{ 'abc'|slice(nosuch)|list }", "{ 5|batch(nosuch) is defined }", "{ [1]|batch(nosuch)|list }",
  "{ [1]|map is defined }", "{ [1]|map|list }", "{ [1]|selectattr is defined }", "{ [1]|selectattr|list }", "{ []|map|list }",
  "{% if [[1]]|unique %}Y{% else %}N{% endif %}", "{% if [1,2]|select('nosuch') %}Y{% else %}N{% endif %}", "{% for x in [1,2]|select('nosuch') %}x{% endfor %}",
  "{% set g = [1,2]|select('nosuch') %}ok", "{% set g = [[1]]|unique %}ok", "{ [[1],[1]]|unique|first }",
 ], dict(x=0)))

_P7LOOPIF = ["{% set ns = namespace(f=false) %}{% for i in [1,2,3] if not ns.f %}{i}{% set ns.f = true %}{% endfor %}",
 "{% set ns = namespace(n=0) %}{% for i in [1,2,3,4] if ns.n < 2 %}{i}{% set ns.n = ns.n + 1 %}{% endfor %}{ns.n}",
 "{% set ns = namespace(l=[]) %}{% for i in [1,2,3] if not ns.l %}{i}{% set _ = ns.l.append(i) %}{% endfor %}",
 "{% set ns = namespace(n=0) %}{% for i in [1,2,3,4] if i > ns.n %}{i}{% set ns.n = i + 1 %}{% endfor %}",
 "{% set l = [] %}{% for i in [1,2,3] if l.append(i) is none %}{l}{% endfor %}",
 "{% set ns = namespace(f=false) %}{% for i in [1,2] %}{% for j in [1,2,3] if not ns.f %}{i}{j}{% set ns.f = true %}{% endfor %}{% set ns.f = false %}{% endfor %}",
 "{% set ns = namespace(f=false) %}{% for p in [[1,2],[3,4],[5,6]] if not ns.f %}{p[0]}{% if p[0] == 3 %}{% set ns.f = true %}{% endif %}{% endfor %}",
 "{% set ns = namespace(f=false) %}{% for a, b in [[1,2],[3,4],[5,6]] if not ns.f %}{a}{b}{% set ns.f = true %}{% endfor %}",
 "{% set ns = namespace(f=false) %}{% for i in [1,2,3] if not ns.f %}{i}{loop.index}{loop.length}{loop.last}{% set ns.f = true %}{% endfor %}",
 "{% set ns = namespace(f=false) %}{% for i in [1,2,3] if not ns.f %}{i}{loop.nextitem}{% set ns.f = true %}{% endfor %}",
 "{% set ns = namespace(n=0) %}{% for i in [1,2,3,4,5] if ns.n < 3 %}{i}{loop.previtem}{% set ns.n = ns.n + 1 %}{% endfor %}",
 "{% set ns = namespace(f=false) %}{% for i in [1,2,3] if not ns.f %}{i}{% else %}E{% endfor %}",
 "{% set ns = namespace(f=true) %}{% for i in [1,2,3] if not ns.f %}{i}{% else %}E{% endfor %}",
 "{% set l = [1,2,3,4,5,6] %}{% for i in l if i is odd %}{i}{% set _ = l.pop() %}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l if i is odd %}{% set _ = l.append(5) if loop.first %}{i}{% endfor %}",
 "{% set l = [1,2,3] %}{% for i in l if i > 1 %}{i}{% set _ = l.append(i + 10) if l|length < 6 %}{% endfor %}",
 "{% set l = [1,2,3,4] %}{% for i in l if i %}{i}{% set _ = l.pop(0) %}{% endfor %}{l}",
 "{% set d = {'a':1,'b':2} %}{% for k in d.keys() if d[k] < 5 %}{k}{% set _ = d.update({'b':9}) %}{% endfor %}",
 "{% set d = {'a':1,'b':2} %}{% for k in d if d[k] < 5 %}{k}{% set _ = d.update({'b':9}) %}{% endfor %}",
 "{% set d = {'a':1,'b':2} %}{% for x in d.values() if x > 0 %}{x}{% set _ = d.update({'b':-9}) %}{% endfor %}",
 "{% set d = {'a':1,'b':2} %}{% for k, v in d.items() if v > 0 %}{k}{v}{% set _ = d.update({'b':-9}) %}{% endfor %}",
 "{% set d = {'a':1,'b':2} %}{% for x in d.values() if x < 5 %}{x}{loop.nextitem}{% set _ = d.update({'b':9}) %}{% endfor %}",
 "{% set d = {'a':1,'b':2} %}{% for x in d.values() %}{x}{loop.nextitem}{% set _ = d.update({'b':9}) %}{% endfor %}",
 "{% set d = {'a':1,'b':2} %}{% for x in d.values() %}{x}{% set _ = d.update({'b':9}) %}{% endfor %}",
 "{% set d = {'a':1,'b':2} %}{% for x in d.values() %}{x}{loop.last}{% set _ = d.update({'b':9}) %}{% endfor %}",
 "{% set d = {'a':1,'b':2} %}{% for x in d %}{x}{loop.last}{% set _ = d.__setitem__('c', 3) if loop.last %}{% endfor %}",
 "{% set d = {'a':1,'b':2} %}{% for x in d %}{x}{% set _ = d.__setitem__('c', 3) %}{% endfor %}",
 "{% set d = {'a':1,'b':2} %}{% for x in d if x %}{x}{% set _ = d.clear() %}{% endfor %}",
 "{% set d = {'a':1,'b':2} %}{% for x in d %}{x}{loop.last}{% set _ = d.clear() if loop.last %}{% endfor %}",
 "{% for i in [1,2,3] if i is odd %}{loop.length}{loop.revindex}{loop.revindex0}{loop.last}{% endfor %}",
 "{% for i in [1,2,3,4] if i is even %}{loop.index}{loop.length}{loop.nextitem}{loop.previtem}{% endfor %}",
 "{% for i in [1,2,3] if i > 5 %}{i}{% else %}none{% endfor %}",
 "{% for i in [1,2,3]|select('odd') %}{loop.length}{loop.last}{% endfor %}",
 "{% for i in [1,2,3]|select('odd') %}{loop.index}{loop.revindex}{loop.nextitem}{% endfor %}",
 "{% for i in range(3) %}{loop.length}{loop.revindex}{loop.last}{% endfor %}",
 "{% for i in (1,2,3) %}{loop.length}{loop.revindex0}{loop.last}{% endfor %}",
 "{% for c in 'abc' %}{loop.length}{loop.nextitem}{loop.last}{% endfor %}",
 "{% for i in [1,2,3] %}{loop.nextitem}{loop.previtem}{% endfor %}",
 "{% for i in [1,2,3] %}{ loop }{% endfor %}", "{% for i in [1,2,3] if i is odd %}{ loop }{% endfor %}",
 "{% for i in [1,2,3] %}{ loop|length }{ loop.cycle('a','b') }{% endfor %}",
 "{% set l = [1,2,3] %}{% for i in l %}{loop.length}{% set _ = l.append(0) if loop.first %}{% endfor %}",
 "{% set l = [1,2,3] %}{% for i in l %}{% set _ = l.append(0) if loop.first %}{loop.length}{% endfor %}",
 "{% set l = [1,2,3] %}{% for i in l %}{i}{loop.revindex}{% set _ = l.pop() if loop.first %}{% endfor %}",
 "{% set l = [1,2,3] %}{% for i in l|select %}{i}{loop.length}{% set _ = l.append(0) if loop.first %}{% endfor %}",
 "{% set l = [1,2,3] %}{% for i in l if i %}{loop.length}{i}{% set _ = l.append(4) if loop.first %}{% endfor %}",
 "{% set l = [1,2,3] %}{% for i in l if i %}{i}{% set _ = l.append(4) if loop.first %}{loop.length}{% endfor %}",
 "{% set ns = namespace(s='') %}{% for i in [1,2,3] if (ns.s ~ i)|length < 3 %}{% set ns.s = ns.s ~ i %}{i}{% endfor %}{ns.s}",
 "{% set ns = namespace(c=0) %}{% for i in [1,2,3] if i is odd and (ns.c == 0 or i > 2) %}{i}{% set ns.c = ns.c + 1 %}{% endfor %}",
 "{% macro f(n) %}{% for i in [1,2,3] if i != n %}{i}{% endfor %}{% endmacro %}{ f(2) }",
 "{% set ns = namespace(f=false) %}{% for i in [1,2,3] if not ns.f %}{% for j in [1,2] if not ns.f %}{i}{j}{% set ns.f = (j == 1) %}{% endfor %}{% endfor %}",
 "{% set ns = namespace(f=false) %}{% for i in [1,2,3] if not ns.f recursive %}{i}{% set ns.f = true %}{% endfor %}",
 "{% set ns = namespace(f=false) %}{% for i in [[1,[2,3]],[4,[]]] if not ns.f recursive %}{i[0]}{{ loop(i[1]) }}{% set ns.f = (i[0] == 2) %}{% endfor %}",
 "{% set ns = namespace(f=false) %}{% for i in [1,2,3] if not ns.f %}{% if i == 1 %}{% set ns.f = true %}{% endif %}{loop.last}{% endfor %}",
 "{% set ns = namespace(f=false) %}{% for i in [1,2,3,4] if not ns.f %}{% if i == 2 %}{% set ns.f = true %}{% endif %}{loop.index}{loop.last}{% endfor %}",
 "{% set ns = namespace(f=false) %}{% for i in [1,2,3,4] if not ns.f %}{% if i == 2 %}{% set ns.f = true %}{% endif %}{loop.index}{loop.length}{% endfor %}",
 "{% set ns = namespace(k=0) %}{% for i in [1,2,3,4] if loop.index <= 3 or true %}{i}{% endfor %}",
]
group('p7loopif', "a for loop's inline `if` is a generator: each item is tested only when the loop asks for it, after the bodies before it ran (the find-first idiom with a namespace flag); the list, dict or view it reads is the live one; loop.length of a filtered loop takes the rest of the iterator out", _fam(_P7LOOPIF))

group('p7looplast', "loop.last, loop.nextitem, loop.length and loop.revindex take the next item out of the iterator when they are read (one item of lookahead): a body that changes the list it iterates after reading them differs; an exhausted list iterator stays exhausted", _fam([
 "{% set l = [1,2,3] %}{% for i in l %}{i}{loop.last}{% set _ = l.pop(0) %}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l %}{loop.last}{i}{% set _ = l.clear() %}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l %}{i}{loop.last}{% set _ = l.extend([7]) if loop.index == 3 %}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l %}{i}{% set _ = l.extend([7]) if loop.last %}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l %}{i}{% set _ = l.append(7) if loop.last %}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l %}{i}{% set _ = l.append(7) if loop.nextitem is undefined %}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l %}{i}{% set _ = l.append(7) if loop.index == 3 %}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l %}{i}{% set _ = l.append(7) if loop.index == 3 and not loop.last %}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l %}{i}{loop.nextitem}{% set _ = l.pop(0) %}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l %}{i}{% set _ = l.pop(0) %}{loop.nextitem}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l %}{i}{% set _ = l.__setitem__(1, 9) %}{loop.nextitem}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l %}{loop.nextitem}{% set _ = l.__setitem__(1, 9) %}{i}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l %}{i}{loop.length}{% set _ = l.pop() %}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l %}{i}{loop.revindex}{% set _ = l.pop() %}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l %}{i}{loop.revindex0}{loop.length}{% set _ = l.append(0) if loop.first %}{% endfor %}{l}",
 "{% set l = [1,2,3,4] %}{% for i in l %}{i}{loop.last}{% set _ = l.pop() %}{% endfor %}{l}",
 "{% set l = [1,2,3,4] %}{% for i in l %}{i}{loop.last}{% set _ = l.pop(0) %}{% set _ = l.pop(0) %}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l %}{i}{% set _ = l.pop(0) %}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l %}{i}{% set _ = l.append(i) if l|length < 6 %}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l %}{i}{loop.index}{% set _ = l.append(i) if l|length < 5 %}{% endfor %}",
 "{% set l = [1,2] %}{% for i in l %}{i}{loop.last}{% set _ = l.append(3) if loop.first %}{% endfor %}{l}",
 "{% set l = [1,2] %}{% for i in l %}{loop.last}{i}{% set _ = l.append(3) if loop.first %}{% endfor %}{l}",
 "{% set l = [1] %}{% for i in l %}{i}{loop.last}{% set _ = l.append(2) %}{% endfor %}{l}",
 "{% set l = [1] %}{% for i in l %}{i}{% set _ = l.append(2) if l|length < 3 %}{% endfor %}{l}",
 "{% set l = [1,2,3] %}{% for i in l %}{loop.first}{i}{loop.last}{% endfor %}",
 "{% set l = [] %}{% for i in l %}{i}{% else %}empty{% endfor %}",
 "{% set l = [1,2,3] %}{% for i in l %}{% if loop.last %}!{% endif %}{i}{% endfor %}",
 "{% set l = [1,2,3] %}{% for i in l %}{i}{% if not loop.last %},{% endif %}{% endfor %}",
 "{% set l = [1,2,3] %}{% for i in l %}{i}{{ ',' if not loop.last }}{% endfor %}",
 "{% set l = [1,2,3] %}{% for i in l %}{ loop.previtem }{ i }{ loop.nextitem }|{% endfor %}",
 "{% set l = [1,2,3] %}{% for i in l %}{% set l = [9] %}{i}{loop.last}{% endfor %}",
 "{% set ns = namespace(l=[1,2,3]) %}{% for i in ns.l %}{i}{loop.last}{% set ns.l = [7,8] %}{% endfor %}",
 "{% set l = [1,2,3] %}{% set ns = namespace(lp=none) %}{% for i in l %}{% set ns.lp = loop %}{% endfor %}{ ns.lp.index }{ ns.lp.first }{ ns.lp.length }{ ns.lp.last }",
 "{% set l = [1,2,3] %}{% set ns = namespace(lp=none) %}{% for i in l if i > 1 %}{% set ns.lp = loop %}{% endfor %}{ ns.lp.index }{ ns.lp.length }{ ns.lp.last }{ ns.lp.nextitem }",
 "{% set l = [1,2,3] %}{% set ns = namespace(lp=none) %}{% for i in l %}{% set ns.lp = loop %}{% endfor %}{ ns.lp.revindex }{ ns.lp.nextitem }",
 "{% set l = [1,2,3] %}{% set ns = namespace(lp=[]) %}{% for i in l %}{% set _ = ns.lp.append(loop) %}{% endfor %}{ ns.lp|map(attribute='index')|list }{ ns.lp|map(attribute='length')|list }",
 "{% for i in [1,2,3] %}{% set lp = loop %}{% endfor %}{ lp is defined }",
]))

group('p7evalorder', "a method call evaluates its receiver expression before its arguments (a call, a subscript, a conditional or a filter as the receiver, an attribute of a literal)", _fam([
 "{% set l = [] %}{ (l.append(1) or [1]).append(l.append(2) or 4) }{l}",
 "{% set l = [] %}{ (l.append(1) or 'x').replace('x', l.append(2) or 'y') }{l}",
 "{% set l = [] %}{ (l.append(1) or {}).update({'a': l.append(2)}) }{l}",
 "{% set l = [] %}{ (l.append(1) or [3, 4]).index(l.append(2) or 3) }{l}",
 "{% set l = [] %}{ (l.append(1) or [3, 4]).count(l.append(2) or 3) }{l}",
 "{% set l = [] %}{ (l.append(1) or [3, 4]).extend([l.append(2)]) }{l}",
 "{% set l = [] %}{ (l.append(1) or [3, 4]).insert(0, l.append(2)) }{l}",
 "{% set l = [] %}{ (l.append(1) or [3, 4]).pop(l.append(2) or 0) }{l}",
 "{% set l = [] %}{ (l.append(1) or {'a': 1}).get('a', l.append(2)) }{l}",
 "{% set l = [] %}{ (l.append(1) or {'a': 1}).setdefault('b', l.append(2)) }{l}",
 "{% set l = [] %}{ (l.append(1) or {'a': 1}).pop('a', l.append(2)) }{l}",
 "{% set l = [] %}{ (l.append(1) or 'abc').startswith(l.append(2) or 'a') }{l}",
 "{% set l = [] %}{ (l.append(1) or ',').join([l.append(2) or 'a', 'b']) }{l}",
 "{% set l = [] %}{ (l.append(1) or '{}').format(l.append(2)) }{l}",
 "{% set l = [] %}{ (l.append(1) or 'a').center(l.append(2) or 5) }{l}",
 "{% set l = [] %}{ (l.append(1) or 'a,b').split(l.append(2) or ',') }{l}",
 "{% set l = [] %}{ ([[3, 4]][l.append(1) or 0]).index(l.append(2) or 3) }{l}",
 "{% set l = [] %}{ (('x' if l.append(1) is none else 'y')).replace('x', l.append(2) or 'z') }{l}",
 "{% set l = [] %}{ ('x'|upper ~ (l.append(1) or '')).replace('X', l.append(2) or 'z') }{l}",
 "{% set l = [] %}{ ({'a': (l.append(1) or 'x')}.a).replace('x', l.append(2) or 'z') }{l}",
 "{% macro m() %}{% set _ = ns.l.append(2) %}z{% endmacro %}{% set ns = namespace(s='xx', l=[]) %}{ ns.s.replace('x', m()) }{ ns.l }",
 "{% macro m() %}{% set ns.s = 'yy' %}z{% endmacro %}{% set ns = namespace(s='xx') %}{ ns.s.replace('x', m()) }",
 "{% macro m() %}{% set ns.s = 'yy' %}z{% endmacro %}{% set ns = namespace(s='xx') %}{ (ns.s).replace('x', m()) }",
 "{% macro m() %}{% set ns.s = 'yy' %}z{% endmacro %}{% set ns = namespace(s='xx') %}{ ns.s|string|replace('x', m()) }",
 "{% macro m() %}{% set ns.s = 'yy' %}z{% endmacro %}{% set ns = namespace(s='xx') %}{ [ns.s][0].replace('x', m()) }",
 "{% macro m() %}{% set ns.s = 'yy' %}z{% endmacro %}{% set ns = namespace(s=['xx']) %}{ ns.s[0].replace('x', m()) }",
 "{% set l = [] %}{ (l.append(1) or [1]).append(l.append(2) or 4) }{l}{ (l.append(3) or [1]).append(l.append(4) or 5) }{l}",
 "{% set l = [] %}{ (l.append(1) or {}).update(a=l.append(2)) }{l}",
 "{% set l = [] %}{ (l.append(1) or 'a').ljust(l.append(2) or 3, l.append(3) or '-') }{l}",
]))

group('p7subscript', "a subscript is a comma-separated list of expressions and slices a:b:c with no trailing comma and at most three parts", _fam(
 ["{ [1,2,3][1,] }", "{ {(1,):5}[1,] }", "{ {(1,):5}[1,2] }", "{ {(1,2):5}[1,2] }", "{ {(1,2):5}[1,2,] }", "{ x[:::] }", "{ x[1:2:3:4] }", "{ x[::-1:] }", "{ x[1::] }", "{ x[::] }", "{ x[:] }", "{ x[1:] }", "{ x[:2] }",
  "{ x[::2] }", "{ x[::-1] }", "{ x[-1:] }", "{ x[1:3:1] }", "{ x[1,2] }", "{ x[1:2, 3] }", "{ x[,] }", "{ x[] }", "{ x[1 2] }", "{ x[1:2 3] }", "{ x[:2:] }", "{ x[: :2] }", "{ x[1: :] }",
  "{ x[1:3,] }", "{ x[(1,2)] }", "{ x[0][0:1] }", "{ s[1:] }{ s[::-1] }{ s[:::] }", "{ x[2:1:-1] }", "{ x[ : ] }", "{ x[1:2][0] }"], dict(x=[10, 20, 30, 40], s='abcd')))

group('p7callargs', "call arguments: `*args` comes first among the unpackings, keywords may follow `*args`, `**kwargs` is last, no positional argument after a keyword or an unpacking, a keyword given twice is a TypeError", _fam(
 ["{% macro m(a, b=2) %}{ a }{ b }{% endmacro %}" + t for t in (
  "{ m(1, b=5) }", "{ m(*[1], b=5) }", "{ m(*[1], **{'b':3}) }", "{ m(**{'a':1}, b=5) }", "{ m(**{'a':1}) }", "{ m(*[1, 2]) }", "{ m(*[1], 5) }", "{ m(b=1, a=2) }", "{ m(a=1, 2) }", "{ m(b=1, 2) }",
  "{ m(**{'a':1}, *[2]) }", "{ m(*[1], *[2]) }", "{ m(**{'a':1}, **{'b':2}) }", "{ m(1, 2, 3) }", "{ m(a=1, **{'a':2}) }", "{ m(1, **{'a':2}) }", "{ m(*[1], a=2) }", "{ m(*[1], **{'a':2}) }",
  "{ dict(a=1, **{'b':2}) }", "{ dict(**{'a':1}, b=2) }", "{ dict(a=1, **{'a':2}) }", "{ dict(**{'a':1}, **{'a':2}) }", "{ dict(**{'a':1}, *[1]) }", "{ range(*[1,3]) }", "{ range(*[1,3], 1) }", "{ range(1, *[3]) }",
  "{ '%s %s'|format(*[1,2]) }", "{ '%s %s'|format(*[1], 2) }", "{ '{} {}'.format(*[1], 2) }", "{ '{} {}'.format(1, *[2]) }", "{ '{a} {b}'.format(a=1, **{'b': 2}) }", "{ '{a} {b}'.format(**{'a':1}, b=2) }",
  "{ namespace(**{'a':1}, b=2) }", "{ namespace(a=1, **{'b':2}).b }", "{ [1,2,3]|join(*[',']) }", "{ [1,2,3]|join(',', *[]) }", "{ [3,1,2]|sort(*[false], **{'reverse': true}) }", "{ [3,1,2]|sort(reverse=true, *[false]) }",
  "{ m(1,) }", "{ m(a=1,) }", "{ m(1, b=2,) }", "{ m(*[1],) }", "{ m(**{'a':1},) }", "{ m(,) }", "{ m(1,,) }", "{ m(*) }", "{ m(**) }", "{ m(*[1] *[2]) }")]))

group('p7macrosig', "a macro or call-block signature takes no trailing comma; a call may", _fam(
 ["{% macro m(a,) %}{a}{% endmacro %}{m(1)}", "{% macro m(a=1,) %}{a}{% endmacro %}{m()}", "{% macro m(a, b=2,) %}{a}{b}{% endmacro %}{m(1)}", "{% macro m() %}x{% endmacro %}{m()}", "{% macro m(,) %}x{% endmacro %}{m()}",
  "{% macro m(a, b) %}{a}{b}{% endmacro %}{m(1, 2,)}", "{% macro m(a) %}{caller(a)}{% endmacro %}{% call(q,) m(1) %}{q}{% endcall %}", "{% macro m(a) %}{caller(a)}{% endmacro %}{% call(q) m(1) %}{q}{% endcall %}",
  "{% macro m(a) %}{a}{% endmacro %}{ m(1,) }", "{% macro m(a) %}{a}{% endmacro %}{ m(a=1,) }"]))

group('p7condchain', "a conditional expression without else may be chained: `a if b if c` is `(a if b) if c`, an Undefined when a test fails; a keyword argument may be named with a word that is an operator", _fam(
 ["{1 if true if false}", "{1 if true if true}", "{1 if false if true}", "{(1 if true) if false}", "{ 1 if true if true else 2 }", "{ 1 if true if false else 2 }", "{ (1 if false if true) is defined }", "{ (1 if true if true) is defined }", "{ (1 if true if false) is defined }",
  "{ [1 if true if true, 2 if true if false] }", "{ 'a' if true if true if true }", "{ 'a' if true if true if false }", "{ 1 if 1 if 2 if 3 }", "{ 1 if 1 else 2 if 3 }", "{ 1 if 0 else 2 if 0 else 3 }", "{ 1 if 0 else 2 if 0 }",
  "{% set ns = namespace(not=1) %}{ns.not}", "{% set ns = namespace(and=1, or=2, in=3, is=4, if=5, for=6) %}{ns.and}{ns.or}{ns.in}{ns.is}{ns.if}{ns.for}", "{ dict(not=1, if=2) }", "{ dict(not=1) }", "{ dict(in=1)['in'] }",
  "{% set ns = namespace(not=1, x=2) %}{ ns.x }", "{ namespace(not=1).not }", "{ namespace(is=1).is }", "{% macro m(not=1) %}{ not }{% endmacro %}{ m() }", "{ not=1 }", "{ namespace(not = 1).not }", "{ dict(not == 1) }", "{ dict(true=1) }", "{ dict(none=1) }", "{ dict(None=1) }"]))

group('p7lexmisc', "`{#-#}` is `{#-` and a plain `#}`; `{-+` is the strip opener and a unary plus; Unicode spaces inside a tag are skipped like \\s", _fam(
 ["a  {#-#}  b", "a\n{#-#}\nb", "  {#-#}  ", "a{#- x -#}b", "a {# x -#} b", "a {#- x #} b", "a {#-#} b", "a {#--#} b", "a {#- -#} b", "a {#-x#} b", "a {#+#} b", "a {#+ x -#} b", "a {#-\n#} b",
  "{-+\"abc\"}", "{-+true}", "{-+nosuch}", "{-+[1]}", "{-+not 1}", "{+\"abc\"}", "{ +\"abc\" }", "{(+\"abc\")}", "{-1}", "a  {-1}", "a  {-+1}", "a  {+1}  b", "a  {+-1}  b", "{-+}", "{-}",
  "{ 1 }", "{ 1}", "{1 }", "{  1  + 2}", "{% if 1 %}x{% endif %}", "a  {- 1}", "{1　}", "{\u00851}", "{\x1c1}", "{​1}", "{1  2}", "{% set a = 5 %}{a}",
  "{ }", "{ - 1 }", "{ 'a' ~ 'b' }", "{[1, 2]}", "{  1}", "{ 1}", "{ 1}", "{᠎1}", "{ 1 }", "{%　raw　%}{x}{%　endraw　%}"]))

group('p7strkw', "a str method given the same parameter by position and by keyword, or too many arguments, is a TypeError", _fam(
 ["{ 'a,b,c'.split(',', sep=',') }", "{ 'a,b,c'.split(',', 1, maxsplit=1) }", "{ 'a,b,c'.rsplit(',', 1, maxsplit=1) }", "{ 'a b'.splitlines(true, keepends=true) }", "{ 'a,b,c'.expandtabs(4, tabsize=4) }",
  "{ 'a,b,c'.split(',') }", "{ 'a,b,c'.split(sep=',') }", "{ 'a,b,c'.split(',', 1) }", "{ 'a,b,c'.split(',', maxsplit=1) }", "{ 'a,b,c'.split(maxsplit=1) }", "{ 'a b'.splitlines(keepends=true) }", "{ 'a\tb'.expandtabs(tabsize=4) }",
  "{ 'a,b,c'.rsplit(sep=',', maxsplit=1) }", "{ 'x'.center(5, 'a') }", "{ 'x'.center(5, fillchar='a') }", "{ 'x'.center(5, 'a', fillchar='a') }", "{ 'x'.center(width=5) }", "{ 'x'.center(5, 'a', 'b') }",
  "{ 'abc'.startswith('a', 1, start=1) }", "{ 'abc'.find('a', 0, 1) }", "{ 'abc'.find('a', 0, 1, 2) }", "{ 'abc'.strip('a', chars='a') }", "{ 'abc'.strip(chars='a') }", "{ 'abc'.count('a', 0, 1) }", "{ 'abc'.index('a', 0, 1) }",
  "{ 'abc'.replace('a', 'b', 1, count=1) }", "{ 'abc'.replace('a', 'b', count=1) }", "{ 'abc'.partition('b', sep='b') }", "{ 'abc'.partition(sep='b') }", "{ 'abc'.zfill(5, width=5) }", "{ 'abc'.ljust(5, '-', fillchar='-') }",
  "{ 'a-b'.join(['x', 'y'], iterable=['x']) }", "{ 'a-b'.join(iterable=['x', 'y']) }", "{ 'abc'.endswith('c', 0, 3, 4) }", "{ 'abc'.removeprefix('a', prefix='a') }", "{ 'abc'.removeprefix(prefix='a') }", "{ 'abc'.format(1, 2) }",
  "{ 'abc'.upper(1) }", "{ 'abc'.upper(x=1) }", "{ 'abc'.isdigit(1) }", "{ 'abc'.lower(1) }", "{ 'abc'.title(x=1) }", "{ 'abc'.casefold(1) }", "{ 'a.b'.rpartition('.', sep='.') }", "{ 'a b'.split(None, 1) }",
  "{ 'a b'.split(sep=None, maxsplit=1) }", "{ 'a b'.split(None, sep=None) }", "{ ' a b '.strip(None) }", "{ ' a b '.lstrip(chars=none) }", "{ 'abc'.swapcase(1) }", "{ 'abc'.capitalize(x=2) }", "{ 'a\tb'.expandtabs(4, 4) }"]))

group('p7viewcmp', "keys() and items() views are set-like: two empty ones are equal whatever their kind, and a keys view equals an items view with the same elements", _fam(
 ["{% set d = {'a':1} %}{% set _ = d.clear() %}{ d.items() == d.keys() }", "{ {}.keys() == {}.items() }", "{ {}.items() == {}.keys() }", "{ {}.keys() != {}.items() }", "{ {}.keys() == {}.values() }", "{ {}.values() == {}.keys() }",
  "{ {}.keys() == {}.keys() }", "{ {}.items() == {}.items() }", "{ {'a':1}.keys() == {'a':2}.items() }", "{ {(1,2):3}.keys() == {1:2}.items() }", "{ {(1,2):3}.keys() != {1:2}.items() }", "{ {1:2}.items() == {(1,2):3}.keys() }",
  "{ {(1,2):3}.keys() == {1:2}.values() }", "{ {'a':1}.keys() == {'a':1}.keys() }", "{ {'a':1}.items() == {'a':1}.keys() }", "{ {}.keys() == [] }", "{ {}.items() == () }", "{ {}.keys() == {} }", "{ {(1,2):3}.keys() <= {1:2}.items() }",
  "{ {(1,2):3}.keys() < {1:2}.items() }", "{ {}.keys() <= {}.items() }", "{ {}.keys() < {}.items() }", "{ {}.keys() in [{}.items()] }", "{ [{}.keys()] == [{}.items()] }", "{ ({}.keys(),) == ({}.items(),) }"]))

group('p7caller', "a macro takes the call block's caller only if its body LOADS the name caller (not `x.caller`, a set or for target, a keyword or a string); a macro that does not refuses the call block, one that collects kwargs gets it there; caller=... by keyword; a call block is an anonymous Macro", _fam(
 ["{% macro m() %}x{% endmacro %}{% call m() %}c{% endcall %}", "{% macro m(a=1) %}{ x.caller }{% endmacro %}{ m.caller }{ m.catch_kwargs }{ m.catch_varargs }", "{% macro m(a=1) %}{ x.caller }{% endmacro %}{% call m() %}c{% endcall %}",
  "{% macro m(a=1) %}{ kwargs }{% endmacro %}{% call m() %}c{% endcall %}", "{% macro m(a=1) %}{ kwargs }{% endmacro %}{ m(b=2) }", "{% macro m(a=1) %}{ kwargs }{% endmacro %}{ m(b=2, caller=3) }",
  "{% macro m(a) %}{caller}{% endmacro %}{ m(1, caller=5) }", "{% macro m(a) %}{caller()}{% endmacro %}{% call m(1) %}z{% endcall %}", "{% macro m() %}{caller}{% endmacro %}{% call m() %}c{% endcall %}",
  "{% macro m(caller=3) %}{caller}{% endmacro %}{% call m() %}x{% endcall %}", "{% macro m(caller=3) %}{caller}{% endmacro %}{ m() }", "{% macro m(a=1) %}{ caller|default(5) }{% endmacro %}{% call m() %}c{% endcall %}",
  "{% macro m(a=1) %}{ caller|default(5) }{% endmacro %}{ m() }", "{% macro m(a=1) %}{ caller is defined }{% endmacro %}{ m() }{% call m() %}c{% endcall %}",
  "{% macro m(q) %}{% set caller = 1 %}{% endmacro %}{% call m(1) %}c{% endcall %}", "{% macro m(q) %}{% set caller = 1 %}{caller}{% endmacro %}{% call m(1) %}c{% endcall %}",
  "{% macro m(q) %}{% for caller in [1] %}{% endfor %}{% endmacro %}{% call m(1) %}c{% endcall %}", "{% macro m(q) %}{ {'caller': 1} }{% endmacro %}{% call m(1) %}c{% endcall %}",
  "{% macro m(q) %}{ dict(caller=1) }{% endmacro %}{% call m(1) %}c{% endcall %}", "{% macro m(q) %}{ 'caller' }{% endmacro %}{% call m(1) %}c{% endcall %}", "{% macro m(q) %}{# caller #}{% endmacro %}{% call m(1) %}c{% endcall %}",
  "{% macro m(q) %}{% raw %}{caller}{% endraw %}{% endmacro %}{% call m(1) %}c{% endcall %}", "{% macro m(q) %}{ namespace(caller=1).caller }{% endmacro %}{% call m(1) %}c{% endcall %}",
  "{% macro m() %}{ caller.arguments }{% endmacro %}{% call(q) m() %}c{% endcall %}", "{% macro m() %}{ caller.arguments }{% endmacro %}{% call m() %}c{% endcall %}", "{% macro m() %}{ caller.name }{% endmacro %}{% call m() %}c{% endcall %}",
  "{% macro m(a) %}{ x.varargs }{% endmacro %}{ m(1, 2) }", "{% macro m(a) %}{ varargs }{% endmacro %}{ m(1, 2) }", "{% macro m(a) %}{ kwargs }{% endmacro %}{ m(1, b=2) }", "{% macro m(a) %}{ x.kwargs }{% endmacro %}{ m(1, b=2) }",
  "{% macro m(a) %}{% set kwargs = 1 %}{% endmacro %}{ m(1, b=2) }", "{% macro m(a) %}{% set varargs = 1 %}{% endmacro %}{ m(1, 2) }", "{% macro m() %}{ caller() }{% endmacro %}{ m(caller=none) }",
  "{% macro m() %}{ caller('a') }{% endmacro %}{ m(caller=namespace) }", "{% macro m() %}{% if caller %}Y{% else %}N{% endif %}{% endmacro %}{ m() }{% call m() %}c{% endcall %}",
  "{% macro m() %}{ caller() }{% endmacro %}{% call m() %}a{% endcall %}{% call m() %}b{% endcall %}", "{% macro m(x) %}{ caller(x) }{% endmacro %}{% call(v) m(3) %}<{v}>{% endcall %}",
  "{% macro m() %}{% for i in [1,2] %}{ caller(i) }{% endfor %}{% endmacro %}{% call(v) m() %}<{v}>{% endcall %}"], dict(x=1)))

group('p7attrdigits', "an attribute name that is str.isdigit() (any Unicode digit) is an int index in sort, map, sum, max, min, unique, groupby, join and selectattr; a superscript digit passes isdigit and then int() refuses it", _fam(
 ["{ [{0:'b'},{0:'a'}]|map(attribute='٠')|list }", "{ [{'٠':'b'}]|map(attribute='٠')|list }", "{ [[5,6]]|map(attribute='１')|list }", "{ [[5,6]]|map(attribute='1')|list }", "{ [[5,6]]|map(attribute='١')|list }",
  "{ [[2,1],[1,2]]|sort(attribute='٠')|list }", "{ [[2,1],[1,2]]|sort(attribute='0')|list }", "{ [{0:2},{0:1}]|sort(attribute='٠')|list }", "{ [[2,1],[1,2]]|groupby('٠')|list|length }", "{ [[2,1],[2,2]]|unique(attribute='٠')|list }",
  "{ [[2,1],[1,2]]|selectattr('١')|list }", "{ [[2,0],[1,2]]|rejectattr('١')|list }", "{ [[2,1],[1,2]]|sum(attribute='١') }", "{ [[2,1],[1,2]]|max(attribute='١') }", "{ [[2,1],[1,2]]|min(attribute='٠') }",
  "{ [[2,1],[1,2]]|join(',', attribute='١') }", "{ [[[3,4]],[[5,6]]]|map(attribute='٠.١')|list }", "{ [[[3,4]],[[5,6]]]|map(attribute='0.1')|list }", "{ [[5,6]]|map(attribute='²')|list }", "{ [[5,6]]|map(attribute='a٠')|list }",
  "{ [{'a٠': 1}]|map(attribute='a٠')|list }", "{ [[5,6]]|map(attribute='०१')|list }", "{ [[5,6]]|map(attribute='٠²')|list }", "{ [[5,6]]|map(attribute='')|list }", "{ [[5,6]]|map(attribute='.')|list }", "{ [[5,6]]|map(attribute='0.')|list }"]))

group('p7viewfmt', "a dict view or a generator is not subscriptable in a format field and, as the right operand of %, is one argument (not a mapping)", _fam(
 ["{ '{0[0]}'.format({'a':1}.keys()) }", "{ '{0[0]}'.format({'a':1}.values()) }", "{ '{0[0]}'.format({'a':1}.items()) }", "{ '' % {'a':1}.keys() }", "{ '%%' % {'a':1}.keys() }", "{ '%s' % {'a':1}.keys() }", "{ '' % {'a':1}.values() }", "{ '' % {'a':1}.items() }",
  "{ '{0[0]}'.format(range(3)) }", "{ '{0[0]}'.format([5]) }", "{ '{0[0]}'.format((5,)) }", "{ '' % [1] }", "{ '' % range(2) }", "{ '%%' % [1] }", "{ '' % (1,) }", "{ '' % 1 }", "{ '%(a)s' % {'a':1}.keys() }", "{ '%(a)s' % [1] }", "{ '%(a)s' % range(2) }",
  "{ '' % ([1]|select) }", "{ '{0[0]}'.format([1]|select) }", "{ '{0[0]}'.format([1]|reverse) }", "{ '{0[0]}'.format({'a':1}) }", "{ '{0.real}'.format({'a':1}.keys()) }", "{ '{0}'.format({'a':1}.keys()) }", "{ '%s' % ({'a':1}.keys(),) }", "{ '%d' % {'a':1}.keys() }"]))

group('p7dictupdate', "dict.update(iterable) takes items that are iterables of exactly two items, a 2-character str included, as dict() does; the class of a bad item is TypeError or ValueError as in CPython", _fam(
 ["{% set d = {} %}{ d.update(['ab']) }{ d }", "{% set d = {} %}{ d.update(['ab','cd']) }{ d }", "{% set d = {} %}{ d.update([1]) }{ d }", "{% set d = {} %}{ d.update(['a']) }{ d }", "{% set d = {} %}{ d.update([[1,2]]) }{ d }", "{% set d = {} %}{ d.update([(1,2)]) }{ d }",
  "{% set d = {} %}{ d.update(['abc']) }{ d }", "{% set d = {} %}{ d.update([{'x':1,'y':2}]) }{ d }", "{% set d = {} %}{ d.update([range(2)]) }{ d }", "{% set d = {} %}{ d.update(5) }{ d }", "{% set d = {} %}{ d.update('ab') }{ d }", "{% set d = {} %}{ d.update({'a':1}.items()) }{ d }",
  "{% set d = {} %}{ d.update([[1,2,3]]) }{ d }", "{% set d = {} %}{ d.update([[]]) }{ d }", "{% set d = {} %}{ d.update([none]) }{ d }", "{% set d = {} %}{ d.update(['ab'], c=1) }{ d }", "{% set d = {} %}{ d.update(c=1) }{ d }", "{% set d = {'a':0} %}{ d.update([['a',1]]) }{ d }",
  "{% set d = {} %}{ d.update([[[1],2]]) }{ d }", "{% set d = {} %}{ d.update([['ab', 'cd']]) }{ d }", "{% set d = {} %}{ d.update([1, 2]) }{ d }", "{% set d = {} %}{ d.update(['ab', 1]) }{ d }", "{% set d = {} %}{ d.update(([1,2],)) }{ d }", "{% set d = {} %}{ d.update(['ab']|select) }{ d }"]))

group('p7popargs', "list.pop checks its argument before the emptiness of the list, an empty dict never hashes the key it is asked to pop", _fam(
 ["{ [].pop('a') }", "{ [].pop(none) }", "{ [].pop(1.0) }", "{ [].pop() }", "{ [].pop(0) }", "{ [1].pop('a') }", "{ [1].pop(1.0) }", "{ [1].pop(true) }", "{ [].pop(true) }", "{ [1,2].pop(-1) }", "{ [1,2].pop(5) }",
  "{ {}.pop([1]) }", "{ {}.pop([1], 5) }", "{ {'a':1}.pop([1]) }", "{ {'a':1}.pop([1], 5) }", "{ {}.pop('a') }", "{ {}.pop('a', 2) }", "{ {'a':1}.pop('a') }", "{ {}.pop({}) }", "{ {}.pop() }", "{ {'a':1}.pop('b', 3) }"]))

group('p7genelems', "the elements made by map('unique'|'batch'|'slice'|'select'|'reverse') are generators or iterators: no element 0, no concatenation with a list, one pass; unpacking them in a for target or a set works", _fam(
 ["{ [[1,2],[3,4]]|map('%s'%s)|map(attribute=0)|list }" % (f, a) for f, a in (("unique", ""), ("batch", ", 1"), ("slice", ", 2"), ("select", ""), ("reverse", ""), ("list", ""), ("sort", ""))] +
 ["{ [[1,2],[3,4]]|map('%s'%s)|sum(start=[])|string }" % (f, a) for f, a in (("unique", ""), ("batch", ", 1"), ("select", ""), ("reverse", ""), ("list", ""))] +
 ["{ [[1,2],[3,4]]|map('%s'%s)|groupby(0)|list }" % (f, a) for f, a in (("unique", ""), ("batch", ", 1"), ("list", ""))] +
 ["{ [[2,1],[1,2]]|map('%s'%s)|sort(attribute=0)|list|length }" % (f, a) for f, a in (("unique", ""), ("list", ""))] +
 ["{ [[1,2],[3,4]]|map('%s'%s)|map('first')|list }" % (f, a) for f, a in (("unique", ""), ("batch", ", 1"), ("reverse", ""))] +
 ["{ [[1,2],[3,4]]|map('%s'%s)|map('list')|list }" % (f, a) for f, a in (("unique", ""), ("batch", ", 1"), ("reverse", ""))] +
 ["{ [[1,2],[3,4]]|map('%s'%s)|first|list }" % (f, a) for f, a in (("unique", ""), ("reverse", ""))] +
 ["{% for a, b in [[1,2]]|map('reverse') %}{ a }{ b }{% endfor %}", "{% for a, b in [[1,2]]|map('batch', 1) %}{ a }{ b }{% endfor %}", "{% set d = {'a':1} %}{% for a, b in d.items()|map('reverse') %}{ a }{ b }{% endfor %}",
  "{% for a, b in [[1,2]]|map('unique') %}{ a }{ b }{% endfor %}", "{% for a, b in [[1,2]]|map('slice', 2) %}{ a }{ b }{% endfor %}", "{% for a, b in [[1,2]]|map('select') %}{ a }{ b }{% endfor %}",
  "{% for a, b in [[1,2],[3,4]]|map('reverse') if a > 2 %}{ a }{ b }{% endfor %}", "{% set a, b = [1,2]|reverse %}{ a }{ b }",
  "{ [[1,2]]|map('reverse')|list|first|list }", "{ [[1,2]]|map('reverse')|first|first }", "{ [[1,2]]|map('reverse')|first|length }", "{ [[1,2]]|map('reverse')|first is sequence }"]))

def main():
    only = os.environ.get('KJ_ONLY')   # e.g. KJ_ONLY=repr,syntax: generate just those groups (for bisecting a history)
    out = [HEAD]
    n_ok = n_err = 0
    names = []
    for name, comment, cases in GROUPS:
        if only and name not in only.split(','): continue
        # one function per group: a single function with thousands of checks needs gigabytes to compile
        names.append(name)
        out.append('\n// ---- %s: %s\nstatic void test_group_%s() {\n' % (name, comment, name))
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
    out.append('\nvoid test_kjinja_py() {\n    test_kjinja_py_bulk();\n' + ''.join('    test_group_%s();\n' % n for n in names) + '}\n')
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
