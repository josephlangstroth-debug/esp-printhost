# RatOS template scoreboard: kjinja against Klipper's Jinja2

Date: 2026-11-26. Engine and tool as of commit `7112ff4` on branch `ratos-on-esp`
(kjinja = llama.cpp `28148b5f0666` retargeted to Klipper's delimiters, no engine changes since the vendoring).
Reference: Klipper's own `gcode_macro.py` with Jinja2 2.11.3 (the pinned RatOS fork, `host/tools/ratos_oracle/README.md`).

This file is the first measurement the whole stage exists for. It only measures: no engine gap was fixed to
get these numbers, and the comparison is not softened (no trimming, no whitespace folding, no number
rounding; text must be byte-identical and the recorded `action_*` calls must be equal).

Nothing here is RatOS text. Every template below is one I wrote to reproduce a cause; the "Python" column is what
`oracle.py --eval` prints for it, the "kjinja" column what `ratos_diff --eval` prints.

## Current state

Branch `ratos-on-esp`, engine and tool as of the commit "kjinja renders all RatOS V-Minion macros identically to Klipper":

```
cases 936  match 936  mismatch 0
```

All 834 golden `ok` / `raise_error` cases render byte-identically with identical recorded `action_*` calls, and all 102
golden `exception` cases fail in the engine for the reason Python failed: `ratos_diff` now classifies a golden exception
case as WRONG_REASON unless the engine's error names the exception class Python raised (84 `UndefinedError` from
`Undefined.__int__` / an attribute of an Undefined, 6 `UndefinedError` on a missing printer object's attribute,
6 `UndefinedError` on a name that is undefined, 3 more on a missing sensor, 3 `KeyError`). No parse failure and no unrelated
gap is hiding among them (the "vacuous match" count is 0 by construction). `ph_tests` and `ph_tests_fixed`: 35781 passed after probe round 7 (35034 after round 6, 29586 after round 5, 27051 after round 4, 25684 after round 3, 23866 after round 2, 13318 after the review round),
0 failed (12916 before the review round below). `ratos_diff` is in `ctest` (skipped with a message when the gitignored `test/ratos/golden` is absent).

What this does and does not say: the golden set is 936 renders of 193 templates in three contexts, a floor. Branches
that need other parameter values or printer objects than those contexts have are untested by it (see "What the numbers do
not say" below). The engine's Python semantics are checked well beyond the golden set by `test/test_kjinja_py.cpp`
(generated from real Jinja2 2.11.3, about 24,000 cases including operator, printf and filter tables); the known limits
are listed under "Known gaps" in `host/third_party/kjinja/VENDORED.md` (int64 integers, dict views as lists, case mapping
beyond Latin-1/Greek/Cyrillic).

## History

Each row is one commit on `ratos-on-esp` and the whole scoreboard re-run after it (`match` of 936).

| Date | Commit | Headline | What was closed |
|---|---|---|---|
| 2026-11-26 | `a03f558` | 753 / 183 | first measurement (the numbers below) |
| 2026-11-26 | `4758f7c` | 783 / 153 | one Python `str()`/`repr()` for every value: float repr, `None`, lists, tuples, dicts, `~` (causes 2, 6, 7) |
| 2026-11-26 | `4ceb2c7` | 789 / 147 | parser: float exponents, `**`, trailing commas, empty tuple, `~` precedence (cause 3) |
| 2026-11-26 | `b450720` | 897 / 39 | `%` on strings (printf) and Python's number operators (cause 1); exposed the next three groups |
| 2026-11-26 | `1cb2217` | 912 / 24 | `int`, `float`, `round` filters (cause 4 and the `float` of None that `%` had hidden) |
| 2026-11-26 | `d344387` | 921 / 15 | Undefined raises on attribute/item, `none[0]` is Undefined, `\|default` (cause 8; 6 SHOULD_FAIL cases that had been hidden) |
| 2026-11-26 | `5e957ad` | 936 / 0 | methods on dict/list/str, `str.format`, `pprint`, eager output (cause 5; `pprint` was hidden behind it) |
| 2026-11-26 | `f429a43` | 936 / 0 | oracle: tuples carried faithfully (`{"__tuple__": [...]}`); lossy cases 3 -> 0; whole scoreboard re-run, still 0 |
| 2026-11-26 | (the closing commit) | 936 / 0 | `WRONG_REASON` check of the 102 exception cases, `ratos_diff` in ctest |
| 2026-11-26 | review round, see below | 936 / 0 | `sort`/`unique`/`min`/`max`, Python operators and tests, macro arguments, more filters, `tojson`, `{% raw %}`; 12916 -> 13318 tests; golden unchanged |
| 2026-11-26 | probe round 2, see below | 936 / 0 | a second independent probe: 25 silently wrong findings, 19 fail-closed, 11 wrong-error-class; `(-b) ** n`, slices, ints above 2**53, trim/int whitespace, `indent`, `format` specs, `sum`, `{+`; 13318 -> 23866 tests; golden unchanged |
| 2026-12-01 | probe round 3, see below | 936 / 0 | a third independent probe (containers and control flow): about 30 silently wrong findings, 19 fail-closed, 8 wrong-kind; generators/iterators/ranges/dict views as classes, macro scope, loop mutation, unpacking, `recursive`, `varargs`, filter and test signatures, parse-time checks, whitespace/line endings, namespace, `printer` as GetStatusWrapper, Undefined as a value; 23866 -> 25684 tests; golden unchanged |
| 2026-12-01 | probe round 4, see below | 936 / 0 | a fourth independent probe (undefined values, idioms): 10 silently wrong findings, 15 fail-closed, 16 wrong-kind (the process abort is listed in the last two classes); filter/test parsing, `Undefined[Undefined]`, `replace`/`map`/`tojson`/`truncate`/`trim` arguments, range and dict-view classes, numeric dunders, folding of constant subscripts, the `action_*` calling conventions; 25684 -> 27051 tests; golden unchanged |
| 2026-12-01 | probe round 5, see below | 936 / 0 | a fifth independent probe (filters and tests): 11 silently wrong findings, 11 fail-closed, 8 wrong-kind (the testers' template count is not given); test keywords (`sameas(other=)`, `divisibleby(num=)`, `in(seq=)`), a parameter given twice, `select`/`reject` families (`test=`, lazy names), `replace` keywords, `tojson` of ranges/views/generators, string filters on ranges and views, `values()` view equality, `reverse` of an Undefined, `|attr` on ranges, the loop object, `striptags` entities, Unicode digits in `int`/`float`/`isdigit`; 27051 -> 29586 tests; golden unchanged |
| 2026-12-01 | probe round 6, see below | 936 / 0 | a sixth independent probe (numbers and strings; the testers ran a 121k-template numbers batch, a 41k strings sweep and more, the total is not stated; 9 silently wrong findings, 12 fail-closed, 6 wrong-kind): `Test` nodes folded like filters (`-2 ** (3 is even)`), `filesizeformat` of 1e24, `format`/`safe` of ranges and views, huge star widths, tab sizes and indents, `count` of an empty needle in an inverted range, Final_Sigma in every case method, `map`/`select` of method names, the llama.cpp globals, float `round` precision, `format_map`, `range in dict`; 29586 -> 35034 tests; golden unchanged |
| 2026-12-01 | probe round 7, see below | 936 / 0 | a seventh independent probe (containers and control flow; about 154,000 container templates, a 1510-template loop-filter family, a 1745-template method/keyword probe and fuzz batches; the total is not stated): 21 silently wrong findings, 13 fail-closed, 10 wrong-kind; generators that read their source when consumed (`select`/`reject`/`map`/`unique`/`batch`/`slice`/`reverse` of a list), the for loop as an iterator (the inline `if` runs when an item is pulled, `loop.last`/`nextitem`/`length` look ahead), receiver before arguments, subscript/call/macro-signature parse rules, `{#-#}`, `{-+`, Unicode spaces in tags, str-method duplicate keywords, view equality, Unicode digit attribute names, the `caller` rules; 35034 -> 35781 tests; golden unchanged |

## Review round (final reviewer's blocking findings)

The reviewer re-ran the 936 cases (936/936, 102 exception cases for the right reason, no weakened check) and then
probed about 800 templates the engineers had not seen. The golden set is a floor: no V-Minion macro uses `sort`,
`unique`, `min` or `max`, so 936/936 said nothing about them. Findings reproduced first (48 of the new generated tests
failed before the fix), then fixed in general, with every expected string taken from Jinja2 2.11.3:

| Finding | Was | Now |
|---|---|---|
| `sort` case-sensitive, unstable, no list/tuple order, no TypeError | `{['b','B','a','A']\|sort}` gave `['A','B','a','b']`; a 20-dict sort by `k` came out as `btrpnljhfdig..` | Jinja2's: case-insensitive by default, a stable sort to a list (a key is a list, `make_multi_attrgetter`, so `attribute='a,b'` works), `reverse` keeps ties in order, `py_compare` for lists and tuples, TypeError for mixed types |
| `unique`, `min`, `max` case-sensitive, lists not compared | `{['a','B']\|max}` gave `a`, `{[[1],[2]]\|max}` gave `[1]` | Jinja2's: case-insensitive default, Python ordering, `unique` by Python equality with TypeError for an unhashable key |
| `true is number`, `title`, `abs(-0.0)` | False, `Hello-world`, `-0.0` | `True`, `Hello-World` (Jinja2's `do_title`, not `str.title`), `0.0` |

Findings of the non-blocking list that were small and clearly right were fixed too (each has generated tests): macro
calls (a missing argument is Undefined, a surplus or unknown argument is TypeError, a default may use an earlier
parameter), `join` of any item, list and tuple `<`, `>`, `==`, `in` and repetition, the `le` test and the other
comparison tests by Python's operators, `even`/`odd`/`divisibleby` on floats, a str as an iterable (for, `list`, `first`,
`last`, `reverse`, `map`), `replace` with a count, `{% raw %}`, `{%+`, str `expandtabs`/`removeprefix`/`removesuffix`/
`casefold`/`istitle`, and the filters `center`, `truncate`, `escape`/`e`/`forceescape`, `urlencode`, `batch`, `slice`,
`groupby`, `attr`, `dictsort` (now a list of tuples).

A second probe of about 270 everyday templates (capitalize/lower/upper beyond ASCII, `wordcount`, `striptags`,
`filesizeformat`, `tojson`, `loop.cycle`, `safe`, ...) found more silent differences of the same kind; the worst was
`tojson`, which kept dict order and non-ASCII characters and printed `null` for an Undefined where Jinja2 sorts keys,
escapes to ASCII and raises. Fixed and tested the same way.

Not closed, with the reason (all listed under "Known gaps" in `VENDORED.md`): integers beyond int64 and a complex `**`
(a deliberate limit of the value model, they fail closed), generators and iterators printing as lists, the missing
`wordwrap`/`urlize`/`xmlattr`/`random`, `lipsum`/`cycler`/`joiner`, the `with`/`block`/`include` statements, `groupby`'s
namedtuple field names, non-ASCII digits, and the oracle's two limits (CPython 3.12's compensated float `sum`, which
differs from the 3.11 that RatOS hosts run, now stated in the oracle README; Coord namedtuples carried as dicts).

Result after the round: `cases 936  match 936  mismatch 0`, all eight failure classes 0, 193 of 193 macros,
102 matched exception cases and 0 vacuous matches; `ph_tests` and `ph_tests_fixed` 13318 passed, 0 failed; `ctest`
4 of 4. The new generated groups (`ordering`, `itemfilters`, `pyops`, `macros`, `strings`, `filters2`, `filters3`, `raw`) are
in `test/test_kjinja_py.cpp` via `tools/kjinja_gen_py_tests.py`. The honest reading of this round: the differential
probe is what finds this kind of defect, the golden set cannot, and the surface outside it is measured only as far as
someone has probed it.

Causes found that the first measurement did not list: the `float` filter of a `None`; a macro that pretty-prints a dict
(`pprint`); six cases where Klipper raises `UndefinedError` and the engine rendered (an attribute of an Undefined); dict
keys named like filters (`max`, `first`, ...) were shadowed by the filter; statement results were printed at the end, not
when they ran; `'a' + 1` and `'a' + none` were accepted.


## Probe round 2 (a second independent probe, then fixes)

A second set of independent testers compared kjinja with Jinja2 2.11.3 on numbers and strings and handed over 55 findings
(25 silently wrong renders, 19 where kjinja raised and Jinja2 renders, 11 where the error class differs). Their reports cite
batches of 40 to 2000 variants each; the number of templates tried in total was not given. The representative templates of every
finding and their neighbours went into generated tests whose expected strings come from Jinja2 (972 of the new checks failed on the
old engine, 0 now); the findings were taken as reported except two that needed correcting: `{+true}` is not an arithmetic unary plus
(`{+` is Jinja2's no-strip opener, so it prints `True`), and the slice with a float bound renders an empty string only when the whole
subscript is made of literals (Jinja2 folds it at compile time); with a variable both engines raise TypeError.

The one that matters most, a silent difference in a plausible idiom: Jinja2 constant-folds `(-1)` to the literal `-1` and writes it
into the generated Python without parentheses, so `(-1) ** i` with a run-time `i` is `-(1 ** i)` on Klipper (-1 for every i, and
`(-2) ** 2` is -4). kjinja now computes exactly that, and only when Jinja2 would have folded the base (a literal, `(0-2)`,
`('-2'|int)`, `(-2 if true else m)`, `([-2, 3][0])`, ...) and the exponent is not constant. The other silent ones that a macro could
meet: a slice with an explicit negative stop and a negative step (`s[n-1:-1:-1]` is `''` in Python, kjinja gave the reversed string),
an int above 2**53 mixed with a float (kjinja printed `inf`; conversion now rounds, `int / int` is correctly rounded, int and float
compare exactly), `|trim`, `int()` and `float()` with non-breaking and other Unicode spaces (and `\x1c`-`\x1f`, which `int()` refuses and
`trim` strips), `|indent` (Jinja2 uses `splitlines`, so a leading newline and CRLF behave differently), `format` with the `0` flag and
an alignment (`'{:<06d}'` is `500000`), `{:_x}`, `{:.0}`, `{:#}`, `sum` of ints (it was computed in double), the `le`/`ge` tests with nan,
`{+true}` (the `{+` opener), `\U00110000`, `tojson` of DEL, and a handful of Latin-1 and Latin Extended-A case and class results.

Fail-closed findings fixed because a macro could write them: `sum` of bools (and any `start`, lists, attributes), `round(x, none)`,
`range(true)`, `batch` with a float or none size, `truncate` of a list, `|default` of a dict, `isprintable`, `a is divisibleby n|int` (filters
after a test argument: one loop, as Jinja2 parses), `escaped`, `indent(-1)` and its 4-argument form, `filesizeformat` of `'1_000'`, every
zero-padded grouped format spec, `0 ** -inf` and the other float `**` special values (a port of CPython's `float_pow`). Two
things were found on the way and fixed too: `'ab' * 10**11` was killed by the kernel (now MemoryError above 100 MB), and
`round(int, p, 'floor')` overflowed in int arithmetic.

Narrowed or left as they are, each documented under "Known gaps" in `VENDORED.md` with what Jinja2 prints and what kjinja does:
a subscript of literals alone folds to an empty string in Jinja2 and raises here (with a variable both raise); a constant `inf`/`nan` as
a call argument (Jinja2 NameError); `is sameas` of equal string literals; no Markup type; nan in `sort`/`min`/`max`; `\N{NAME}`
(now a lexer error instead of kept as 17 characters); `round(x, p>22, 'floor')` (Jinja2 does it in big integers, kjinja raises); case
mapping beyond Latin-1/Latin Extended-A/Greek/Cyrillic, `repr` of unassigned code points; and the error class of eleven failures that both
engines reject.

My own check after the fixes: 7500 random templates (numbers, strings, filters, methods, format specs, in a constant and a
variable form), 56 differ, every one a documented gap (int64, complex `**`, a subscript of literals, no Markup, CPython 3.12 `sum`).
The first batch of 1500 found two more silent differences that were fixed (`casefold` of `µ` and `ŉ`, `round(int, 2, 'floor')` of a
huge int); the next 6000 found none.

Result: `cases 936  match 936  mismatch 0`, the four failure classes 0, 193 of 193 macros, 102 matched exception cases;
`ph_tests` and `ph_tests_fixed` 23866 passed, 0 failed (13318 before); `ctest` 4 of 4. New generated groups: `powfold`, `floatspecial`,
`bigint`, `sumfilter`, `slicing`, `numfilters2`, `trimspace`, `formatzero`, `floatformat`, `formatgroup`, `formatinvalid`, `strfmtmore`,
`isdivisible`, `plusopen`, `lexescape`, `jsonctl`, `escapedtest`, `latin1`, `truncatemisc`, `nanorder`, and the bulks `bigdiv`, `powfold`, `slices`,
`fmtspec` (the generator now writes one function per group: one function of 24,000 checks needs more than 12 GB to compile).

## Probe round 3 (a third independent probe, containers and control flow)

Testers aimed at lists, dicts, tuples, namespaces, generators, scopes and loops. They reported batches of 100 to 3500 templates each
(3500 random scope programs, 505 targeted scope templates, about 160 dict-subscript variants, about 100 invalid templates; the total is not
given) and handed over about 30 silently wrong findings, 19 where kjinja raises and Jinja2 renders, and 8 where the error class differs.
All were reproduced against the oracle before anything was changed; none was rejected, though a few examples in the reports were
address-dependent (`repr` of a bound method) or missing a method Python lacks (`list.__radd__`) and were corrected in the tests.

The ones that matter for a printer, because a plausible macro idiom renders differently on Klipper:

* `{% if l|select(..) %}`, `|map`, `|reject`, `|batch`, `|slice`, `|unique`, `|reverse`: Jinja2 returns a generator, which is true even when empty
  and gives its items once. A stored result used twice is empty the second time, a macro handed one sees it exhausted. kjinja returned lists.
  Now a one-pass generator class (no `len`, `last` or subscript either), dict views are live views of their dict (`d.keys()[0]` is Undefined), and
  `range` is its own class (`range(3) == [0,1,2]` is False, `.start .stop .step`, a long range is not built).
* Macros were dynamically scoped: a helper macro read the caller's parameter instead of the global (`speed`, `i`, `count`). Now lexical, as Jinja2.
  A `set` in the `else` of a for loop, in a filter block or in a block `set` does not leak (171 of 3500 random scope programs traced to these two).
* `'x'|int(missing)` printed `0` where Jinja2 prints nothing: an Undefined given as an argument is a value (`float`, `round`, `sum`, `map(attribute=..)`,
  `d.get(missing)`, a dict key).
* The `-` whitespace markers strip Python's whole `\s` set (NBSP in a copied indent), template text takes Jinja2's `splitlines` line endings.

The rest, also fixed: lists followed during a loop that changes them, dict size change during iteration, dict iterated with two loop variables,
nested, string and dict unpacking targets, `{% for .. recursive %}` with `loop(..)`/`loop.depth`, `varargs`/`kwargs` and star calls,
`{% if caller %}`, macro attributes, `{% filter a|b %}`, `groupby` named tuples and attribute lookup on ints, `printer` as Klipper's GetStatusWrapper
(`printer.get`, `.keys`, `|length`, mutation fail as on Klipper), `namespace()` as its own class, filter and test signatures (a surplus argument is a
TypeError), unknown filters and tests, assignment to `true`/`loop`, macro signature checks, `{% if a if b else c %}`, `break`/`continue` as unknown tags,
dunder methods and `__class__`/`__name__` of containers, `|random`, `|items`, constant folding of `[[0]] * 3`, repr of format and private-use
characters, `tojson` keys, recursive containers, large ranges, a keyword argument whose name is not an identifier (an abort of the process before,
a syntax error now: the one finding that crashed rather than rendered).

Left and documented under "Known gaps" in `VENDORED.md` (each with what Jinja2 prints and what kjinja does): loops with an `if` over a changing
`values()` view, the `keys changed` check, `loop.nextitem` read ahead of the body; subscript, slice and `in` of a range above 20 million items;
`is sameas` of equal ints, floats and `()`; `__doc__`; addresses in generator and method reprs; `wordwrap`, `urlize`, `xmlattr`, `lipsum`, `cycler`,
`autoescape`, `self`; calling a filter result; macro recursion above 128 levels; `.fromkeys`; an Undefined slice bound.

Result: `cases 936  match 936  mismatch 0`, 193 of 193 macros; `ph_tests` and `ph_tests_fixed` 25684 passed, 0 failed (23866 before; 1818 new checks,
generated from Jinja2 by `tools/kjinja_gen_py_tests.py`); `ctest` 4 of 4. A re-probe of the reports' own templates (about 330 of them, oracle against
kjinja on the cluster) leaves only the documented gaps.

## Probe round 4 (a fourth independent probe, undefined values and macro idioms)

Testers aimed at Undefined values and at the idioms a macro uses. They quoted families of 23 to 4,689 templates (4,689 mutation-fuzz
templates, about 300 reflection-style calls, 235 big-integer, 190 `slice`/`center`/`indent`, 176 `sum(start=)`, 110 odd/even tests, 101 conditional-expression
shapes, 75 dict slices, 73 `dictsort`, 60 `truncate`; the grand total is not given) and handed over 10 silently wrong findings, 15 where kjinja
raises and Jinja2 renders, and 16 where the error KIND differs (the process abort is listed in both of those). Every finding was reproduced with the oracle before anything
was changed (167 templates, 112 differed on the first cluster run); none was rejected.

The abort first, because it is the one that can take a printer down: `{3|default(3)[0]}`, `{1|5}`, `{'abc'|replace("a","b").x}` and 260 of the
4,689 fuzz templates ended in `Assertion failed: dynamic_cast<T *>(ptr.get()) != nullptr` (SIGABRT) because the parser read a filter as a call with
a member postfix and `filter_expression` asserts its type. A filter or test is now a name with an optional argument list and nothing after it
(`parse_filter_node`), and a fresh mutation fuzz (21 seeds, 3129 templates, one to two edits each) finds no crash. The same fuzz found that the
parser accepted `[1 2]`, `f(1 2)` and `x.(3)`; all three are syntax errors now.

Silently wrong, fixed: `nosuch[nosuch]` (and the `default`, `if`, `~` and `|length` forms of it) rendered blank where Jinja2 raises;
`|replace` ignored an Undefined count; `|map(x='y')` gave `[Undefined]`; `range(3).append(1)`, `.pop()`, `.copy()` and the same on dict views rendered
(a range, a view and a generator have no list methods); `range(3) < range(4)` was True (and a dict view compared lexicographically; keys and items views
now compare as sets, ranges and generators do not order); surplus arguments to zero-argument methods were ignored; `|tojson(indent=..)` ignored
its argument (None, bool, int, negative, str indent, TypeError for others); `{% set v = (10**3)[1:] %}` and the `if`/`for` forms folded to an
Undefined where Jinja2 raises (the fold happens only for a whole constant output expression now, and a constant `and`/`or`/conditional on the left
of it is evaluated as Jinja2 does: this also cured a stack overflow the first version of the fix had on `{(1)[1:] or 'd'}`); the `action_*`
functions of the harness took `method=` twice and recorded an int for the emergency stop; a lone surrogate escape printed three bytes of garbage
(now a lexer error).

Fail-closed, fixed because a macro could write them or they were cheap: `|trim(chars=..)`, `|truncate` with an Undefined or odd `end`, `leeway`,
`length` (evaluated lazily in Jinja2's order), `m(*nosuch)`, `map`/`select`/`reject`/`selectattr`/`rejectattr` of a falsy number, keyword arguments of
the `action_*` functions (`msg=`), `joiner()`, `int.bit_count` and about 30 numeric, None and Undefined dunder methods.

Left and documented under "Known gaps" in `VENDORED.md` (each with what Jinja2 prints and what kjinja does): ints beyond int64, reflection calls with no
object to return (`encode`, `to_bytes`, `translate`, `float.hex`, bound-method and iterator addresses, `NotImplemented` results), unstarted generators
for bad arguments, a filter given a keyword twice, folding through a filter or test outside an output, `cycler`, `lipsum`, `wordwrap`, `urlize`,
`xmlattr`, and the error-kind differences (both engines refuse).

Result: `cases 936  match 936  mismatch 0`, 193 of 193 macros; `ph_tests` and `ph_tests_fixed` 27051 passed, 0 failed (25684 before; 1354 new generated checks in 15 groups plus the hand-written ones); `ctest` 5 of 5 (a new test, `ratos_diff_actions`, replays 52
`action_*` calls from the oracle). The new checks come from `tools/kjinja_gen_py_tests.py` (15 groups `p4*`, 1354 templates, expected strings
computed by Jinja2) and `tools/gen_action_cases.py`.

## Probe round 5 (a fifth independent probe, filters and tests)

The testers worked the filter and test tables and the comparison of Jinja2 call conventions. They handed over 11 silently wrong findings (the
quoted templates stand for families: about 40 doubled parameters, about 100 selectattr/rejectattr variants on a non-mapping, and the like), 11 where
kjinja raises and Jinja2 renders, and 8 where the error kind differs; the number of templates they tried is not stated. All 11 silent findings
and all the fail-closed ones that were reported with a template reproduced: 299 templates (the findings and their neighbours) were run through
the oracle and kjinja, 196 differed before any change and 26 do now, all of them listed in `VENDORED.md` (addresses in reprs, the loop object as an
iterator, calling the result of a filter, ints beyond int64, a mappingproxy). None was rejected.

Silently wrong, fixed: a test's keywords (`3 is sameas(other=3)` was False, `3 is eq(zzz=1)` rendered where `operator.eq` takes none; the
signatures now come from Jinja2's own and bind by name, a doubled or unknown name is a TypeError); a parameter given both by position and by name (about
40 filters) now raises; `selectattr`/`rejectattr` without an attribute name (also for an Undefined or None input); `tojson` of a range, a dict view, a
generator or an iterator (also nested); `truncate` of an iterator and the string filters of a range or dict view (`range(3)|upper` is `RANGE(0, 3)`,
`dict_keys(['b'])|e`, ...; `truncate` returns the object or raises as `do_truncate` does, including its `length >= len(end)` assertion);
`pprint` of a range or view; `d.values() == d.values()` (True here, False in Python, which compares views by identity; keys and items views now compare
as sets in any order); `nosuch|reverse|length` (a `reversed` object has no length); `range(1)|attr('stop')` and `|attr('__class__')`; the loop object
(`loop is sequence`/`callable`, `|attr('index')`, `|length`, `__class__`, `cycle.__name__`; iterating it was printing its key names and now raises);
`striptags` of every HTML 4 entity (253 names from markupsafe's table) and of any numeric reference; `int()`, `float()`, `filesizeformat` and
`isdigit`/`isdecimal`/`isnumeric` of Unicode digits (`'١٢'|int` is 12; the ranges come from the interpreter's Unicode 15.0 database).

Fail-closed, fixed: `replace` by keyword (`old=`, `new=`, `count=`), `select(test='odd')` (Jinja2 ignores the keyword without a test name and tests truth),
`select('divisibleby', num=3)`, an unknown or odd test or filter name on an empty or falsy input (looked up per item in Jinja2), `dict(['ab','cd'])` and
every iterable of two-item iterables, `divisibleby`/`odd`/`even` of a str (`str % x`), `{}|random` and `random` of a dict, `[range(3)]|unique`,
`nosuch|attr('__class__')`.

Left and documented under "Known gaps" in `VENDORED.md`: iterating the loop object (it raises here), lazy generator errors, reprs with addresses,
`is sameas` of equal strings, the error-kind differences.

Result: `cases 936  match 936  mismatch 0`, 193 of 193 macros; `ph_tests` and `ph_tests_fixed` 29586 passed, 0 failed (27051 before; 16 groups `p5*` in
`tools/kjinja_gen_py_tests.py`, expected strings computed by Jinja2). The generated tables are `tools/kjinja_gen_filter_sigs.py` (test keyword names) and
`tools/kjinja_gen_tables.py` (HTML entities, Unicode numeric ranges).

## Probe round 6 (a sixth independent probe, numbers and strings)

The testers swept numbers (about 121,000 generated templates: random expressions, bounds, formats, Unicode ranges) and strings (a 41,000 template
bounds sweep and others). They reported 9 silently wrong findings, 12 where kjinja raises and Jinja2 renders, and 6 where the error kind differs.
All the silent ones reproduced except one: `9007199254740991.0 ** -1` differs in the last digit, but CPython 3.12 on the cluster prints
`1.1102230246251568e-16` and on the laptop (same glibc version, other CPU) `...565e-16`, which is what kjinja prints, so the difference is the C
library's `pow`, not the engine (documented). The rest was fixed, each as a family generated from Jinja2 2.11.3: `Test` folded at compile time like
a filter (`-2 ** (3 is even)` is 1); `filesizeformat` of 1e24; `format` and `safe` of a range or dict view; a huge star width or precision, tab size,
pad width or indent (OverflowError or MemoryError, no more OOM kill of a whole batch); `str.count` of an empty needle in an inverted range; Final_Sigma
in `capitalize`, `title`, `swapcase`, `|title` and across case-ignorable characters (a 3-4 character bulk of 2800 strings); `map`/`select`/`reject`
of a method name or the Jinja 3 test `test`; the hidden globals `strftime_now`, `tojson`, `raise_exception`.
Fail-closed, fixed: `round` with a float precision and `floor`/`ceil`, `str.format_map`, `range(2) in {1:2}` (also inside a tuple), `'' * 2**40`,
the Undefined operand of `round(.., 'floor')` and `indent(nosuch)` (UndefinedError), and ranges longer than int64.
Left and documented under "Known gaps" in `VENDORED.md`: the libm last digit, non-ASCII identifiers, the integer dunder methods, int64, complex
`**` results, the error kinds.

Result: `cases 936  match 936  mismatch 0`, 193 of 193 macros; `ph_tests` and `ph_tests_fixed` 35034 passed, 0 failed (29586 before; 14 groups `p6*`
and the `p6sigma` bulk in `tools/kjinja_gen_py_tests.py`, expected strings computed by Jinja2).

## Probe round 7 (a seventh independent probe, containers and control flow)

The testers ran about 154,000 container templates (21k of them failing in both engines, 1,900 failing only in kjinja), a 1510-template family of loops with an
inline `if`, a 1745-template method and keyword probe, a 5643-template error-class comparison and several fuzz batches. They reported 21 silently wrong
findings, 13 where kjinja raises and Jinja2 renders, and 10 where the error kind differs. Every finding's template (and a family of neighbours around it, about
650 templates in 15 groups `p7*`) is in `tools/kjinja_gen_py_tests.py` with the expected string computed by Jinja2 2.11.3; all of them reproduced.
The only one a macro could plausibly write was the lazy inline `if` of a `for` loop (`for p in pts if not ns.found`): Jinja2 tests each item when the loop asks for it,
kjinja tested all of them first, so the find-first idiom printed every item. Fixed together with its relatives:

* the `for` loop now runs on a Python-style iterator: the filter runs per item, a list is read live and a finished list iterator stays finished, a dict or view
  raises when its size changes, and `loop.last`, `loop.nextitem`, `loop.length`, `loop.revindex` take the next item out of the iterator early as Jinja2 does (which also
  ends the `append ... if loop.last` infinite loop); there is one `loop` object per loop;
* `select`, `reject`, `selectattr`, `rejectattr`, `map`, `batch`, `slice`, `unique` and `reverse` of a list are lazy generators that read their source when consumed
  (later changes show; nothing raises until consumed; `not 2|unique` and `[[1]]|unique` unconsumed are fine);
* a method call evaluates its receiver before its arguments; `{#-#}`, `{-+`, NBSP and the other Python spaces inside a tag; subscripts without a trailing comma and
  with at most three slice parts; `*`/`**` argument order, a positional after a keyword, a keyword given twice through `**`, trailing comma in a macro signature;
  `a if b if c`; `namespace(not=1)`; str methods with a parameter given twice; empty keys/items views equal; Unicode digit attribute names; `format`/`%` of dict views;
  `dict.update` of 2-character strings; `pop` argument order; the `caller` rules (only a loaded name counts, `caller=` by keyword, `<Macro anonymous>`, `|default` of a macro).

Left and documented under "Round 7 leftovers" in `VENDORED.md`: a loop over `l|select` (and the other lazy filters) whose body changes `l`, call blocks that forward the
outer `caller`, `'nan'|float` as a constant outside a call argument, dunders and `format_map` of a non-mapping, `random` of a view, and a handful of error classes.

Result: `cases 936  match 936  mismatch 0`, 193 of 193 macros; `ph_tests` and `ph_tests_fixed` 35781 passed, 0 failed (35034 before).

## What the first measurement said

(Kept as it was written, for the record. Everything in it is closed.)

## Headline

```
cases 936  match 753  mismatch 183
```

| | |
|---|---|
| cases | 936 (3 contexts: cold, ready, printing) |
| match | 753 (80.4 %) |
| mismatch | 183 |
| macros (193 templates) matching in ALL their cases | 150 |
| macros matching in NONE of their cases | 21 |
| macros matching in some but not all | 22 |
| `ph_tests` | 2140 passed, 0 failed |

How to read "match": of the 753, **651** are golden `ok` / `raise_error` cases rendered identically (of 834 such
cases, so 78.0 % of the real renders), and **102** are golden `exception` cases (Klipper's Jinja2 raised, for
example `UndefinedError` on a missing parameter) in which the engine also failed. The rule for those does not
compare the error text, so a match only says "both failed". The engine's reasons for those 102: 84 times "no
`int` / `float` filter for an Undefined value" (the right outcome, since Python's `int(Undefined)` raises too,
though reached by a generic route), and 18 times a gap that is also a mismatch elsewhere: 6 a parse error
(**a vacuous match**: the engine cannot parse that template whatever the input; `ratos_diff` prints this count on
its own line), 6 an Undefined called like a function, 3 the `%` operator, 3 `__getitem__`. Those 18 will stop
matching by accident once the gaps are fixed and the engine has to fail for the right reason. The tool lists all
the reasons (`matched exception cases`). So the true "understands Klipper's templates" figure is somewhat below
80 %, and 78 % is the number to track for real renders.

## Class table

| Class | Cases | Meaning |
|---|---|---|
| PARSE | 18 | the template does not lex or parse |
| RUNTIME | 135 | golden ok/raise_error, engine failed while rendering |
| SHOULD_FAIL | 0 | golden is an exception, engine rendered ok |
| WRONG_ABORT | 0 | `action_raise_error` stop that does not agree with the golden |
| OUTPUT | 27 | both ok, text differs |
| ACTIONS | 3 | text equal, recorded `action_*` calls differ |
| CRASH | 0 | the engine process died (each case runs in its own child process) |

No case crashed or hung. (On a synthetic input outside the 936, a template with two million `1+` terms does
segfault the engine by stack overflow, so `kj_render`'s "never crashes on bad input" holds only up to
pathological depth. The nesting guard in the parser catches `((((` but not long left-associative chains. Not
related to any macro; recorded, not fixed.)

## Causes, ranked by case count

Counts are cases; "macros" is distinct macros affected. Groups of one cause that the tool splits (for example
by the type on the right of `%`) are added together here.

| # | Cases | Macros | Class | Cause |
|---|---|---|---|---|
| 1 | 114 | 29 | RUNTIME | the `%` operator on a string (printf-style formatting) is not implemented |
| 2 | 21 | 4 | OUTPUT | a list printed directly with `{ }` comes out as its items glued together |
| 3 | 18 | 3 | PARSE | three parser gaps, 6 cases each: float literal with an exponent, `**`, trailing comma in a tuple |
| 4 | 9 | 2 | RUNTIME | no `round` filter |
| 5 | 9 | 2 | RUNTIME | Python dict methods called by name (`__setitem__`, `__getitem__`) do not exist |
| 6 | 6 | 1 | OUTPUT | a float prints with at most 6 decimals instead of Python's shortest repr |
| 7 | 3 | 1 | ACTIONS | `None` prints as an empty string instead of `None` |
| 8 | 3 | 1 | RUNTIME | subscripting `None` (or any non-container) with an integer raises instead of giving Undefined |
| | 183 | | | |

The tool's own groups (the console view groups by exact error message and, for OUTPUT, by the first differing
line, so one cause above can be several groups): RUNTIME `%` between String and Integer 63 / String and String 27 /
String and Tuple 21 / String and Float 3; `round` 9; `__setitem__` 6; `__getitem__` 3; non-string subscript 3.
PARSE: `Unexpected token: )` 6, `Expected %} (Got e)` 6, `Expected ) (Got **)` 6. OUTPUT: 7 groups of 3 to 6 cases.
ACTIONS: 1 group, 3 cases (call 49 of 76 differs in its text).

### 1. `%` string formatting: 114 cases, 29 macros

Python's `str % value` formats like C's printf. The engine only knows `%` between numbers; between a string and
anything it raises `Unknown operator "%"` (the right operand's type shows in the message: Integer, String,
Tuple, Float).

| template | Python | kjinja |
|---|---|---|
| `{'x%s' % 'y'}` | `xy` | error: Unknown operator "%" between String and String |
| `{'%d' % 3}` | `3` | error: ... between String and Integer |
| `{'%s-%s' % ('a', 1)}` | `a-1` | error: ... between String and Tuple |
| `{'%.3f mm' % 0.12345}` | `0.123 mm` | error: ... between String and Float |

The 29 macros include several that RatOS' start sequence uses (`START_PRINT`, `M104`, `M109`,
`SET_HEATER_TEMPERATURE`), so this one cause has a large effect on how much of a print start can run. In the whole
macro set the formats are overwhelmingly `%s`, with a few `%.3f` and `%.5f`, and the right operand is a scalar or
a tuple. Note that `%s` of a float or a list needs Python's `str()` (items 2, 6 and 7) to be right.

### 2. Printing a list directly: 21 cases, 4 macros

`{x}` of a list or dict should print Python's repr. The engine concatenates the items. (Joined with `~` it is
already right, which shows the repr code exists; only the direct-output path does not use it.)

| template | Python | kjinja |
|---|---|---|
| `{[0, 0]}` | `[0, 0]` | `00` |
| `{('a', 1)}` | `('a', 1)` | `a1` |
| `{ {'a': 1.0, 'b': 'x'} }` | `{'a': 1.0, 'b': 'x'}` | (empty) |
| `{% set l = [0.0, 1.0] %}{ 'rgb: ' ~ l }` | `rgb: [0.0, 1.0]` | `rgb: [0.0, 1.0]` (already equal) |

Affected: the bed-margin debug lines of the two homing macros and two other debug macros. Eight RatOS variables
are tuples in Klipper; the golden has lists (README, "Lossy mappings"), so matching the golden prints `[..]`.

### 3. Parser gaps: 18 cases, 3 macros

| template | Python | kjinja |
|---|---|---|
| `{1e-3}` | `0.001` | parse error: Expected } (Got e) |
| `{2 ** 3}` | `8` | parse error: Expected } (Got **) |
| `{('a', 'b',)\|length}` | `2` | error: Unexpected token: ) |

Each hits one macro (6 cases): an exponent float literal in a comparison, `**` in an arithmetic expression, a trailing
comma in a tuple literal. All three are lexer or parser additions. A fourth, not exercised by these macros but in
the same family: `{1e3}` prints `1000.0` in Python.

### 4. `round` filter: 9 cases, 2 macros

| template | Python | kjinja |
|---|---|---|
| `{2.5\|round} {3.5\|round}` | `2.0 4.0` | error: Unknown (built-in) filter 'round' for type Float |
| `{1.25\|round(1)} {2.675\|round(2)}` | `1.2 2.67` | the same |

Python's `round` goes to the even neighbour and returns a float when the input is a float (`2.0`); with digits it
rounds the decimal expansion of the stored double (`2.675` is `2.67`).

### 5. Dict methods by name: 9 cases, 2 macros

| template | Python | kjinja |
|---|---|---|
| `{% set d = {'k': 1} %}{% set _ = d.__setitem__('k', 2) %}{d}` | `{'k': 2}` | error: Callee is not a function: got Undefined (hint: '__setitem__') |
| `{% set d = {'k': 1} %}{d.__getitem__('k')}` | `1` | error (hint: '__getitem__') |

The two macros that save and restore toolhead settings use these as a way to mutate a dict from inside an
expression. Probing around them shows the same family is missing more than the two names the macros need:
`d.pop('k', None)` and `d.update({...})` are errors too, `{l.append(5)}` returns the list where Python returns
`None`, and `s.split(',')` prints its pieces glued. `d.get`, `d.items`, `s.lower`, `s.upper`, `s.replace`,
`namespace(...)` all work.

### 6. Float repr: 6 cases, 1 macro

| template | Python | kjinja |
|---|---|---|
| `{ 10 / 3 }` | `3.3333333333333335` | `3.333333` |
| `{ 0.1 + 0.7 }` | `0.7999999999999999` | `0.8` |
| `{ 1.0 }`, `{ 14 / 2 }` | `1.0`, `7.0` | `1.0`, `7.0` (equal) |

The engine prints floats through `std::to_string` (six decimals). Whole floats already print with `.0`; the gap is
the shortest round-trip repr and the exponent forms (`1e-05`, `1e+16`). `std::to_chars` produces the shortest
round-trip digits in C++17, so this is a formatting function, not a model change.

### 7. `None` prints as nothing: 3 cases, 1 macro

| template | Python | kjinja |
|---|---|---|
| `{% set e = none %}{ e }` | `None` | (empty) |
| `{ [true, none] }` | `[True, None]` | `True` (see item 2) |

The case is `ECHO_RATOS_VARS`, which prints every variable of the `RatOS` macro including one that is `None`
(`<name>: None`); it fails 3 times (one per context) in the 49th of 76 calls. Same print path as items 2 and 6.

### 8. Subscript of `None`: 3 cases, 1 macro

| template | Python | kjinja |
|---|---|---|
| `{% set pos = none %}[{pos[0]}]` | `[]` | error: Cannot access property with non-string: got Integer |
| `{% set pos = none %}[{pos.x}] [{pos['x']}]` | `[] []` | `[] []` (equal) |

Jinja2's subscript falls back to attribute lookup and then to Undefined, so indexing `None` (here a position
that is not known yet) prints nothing. The engine treats an integer index into a non-array as an error.

## Other gaps found by the Review Focus tests (not seen in these 936 cases)

(Closed too: all of them are active tests now, see `test/test_kjinja.cpp`.)

Parked in `test_kjinja.cpp` under `KJ_KNOWN_GAPS` (ids `rf*`, listed in `third_party/kjinja/VENDORED.md`):

* `%` between **numbers** takes the sign of the dividend like C: `{(-7) % 3}` is `2` in Python, `-1` in kjinja;
  `{7 % (-3)}` is `-2`, kjinja `1`; `{(-7.5) % 2}` is `0.5`, kjinja `-1.5`. (`//` is right.)
* An attribute of an Undefined raises in Jinja2, also in front of `|default`: `{printer.nosuch.x}`,
  `{printer.nosuch.x|default('G')}`, `{undefinedname.x}` all raise `UndefinedError`; kjinja renders them as empty
  or as the default. This cannot show up as SHOULD_FAIL in the RatOS cases unless a macro relies on the exception
  (the 102 exception cases are all required-parameter or missing-object failures that the engine also fails, for
  its own reasons), but it is a real semantic difference and a way for a wrong template to silently pass.
* What does pass: a missing printer object or key is Undefined and `|default(x)` applies; braces inside string
  and dict literals do not end an expression; `action_raise_error` stops the render with no earlier text emitted;
  `//` with negative operands is Python's; `/` always gives a float.

## What the numbers do not say

* A RUNTIME error stops the render, so everything after it in that template is unmeasured. Fixing `%` will
  probably move cases from RUNTIME into OUTPUT, ACTIONS or MATCH, and some will surface causes that are hidden
  today (`%s` of a float or a list needs items 2 and 6). Expect the first fixes to reveal work.
* 936 cases cover each macro with no parameters, with one placeholder per parameter and a few slicer-style calls,
  in three contexts of the default V-Minion. "Macro matches in all its cases" does not mean every branch was run:
  branches that need other parameter values or printer objects that do not exist in these contexts (a chamber, a
  beacon, a second toolhead, filament sensors) are untested. The golden set is the floor of the work, not the
  ceiling.
* Klipper builds `printer` lazily and deep-copies each object on first use; `ratos_diff` hands the engine the whole
  object, fresh for every case. Laziness, copying and cost on the ESP are Stage 2 questions, not measured here.

## Honest reading

**Small engine fixes (local additions to the parser, the builtin tables and the operators):** the parser gaps
(`**`, exponent literals, trailing comma in a tuple), the `round` filter, `%` between numbers with Python's sign,
subscripting a non-container giving Undefined, an attribute of Undefined raising, the missing dict/list/str
methods (`pop`, `update`, `__setitem__`, `__getitem__`, `append` returning `None`, `split` returning a list) and the
`%` string operator itself (a small printf: `%s`, `%d`, `%f` and `%.Nf` with a scalar or a tuple on the right).
That is 153 of the 183 mismatching cases (114 + 18 + 9 + 9 + 3; 39 without the `%` operator), and none of it
needs a change to how values are stored.

**Needs Python's value semantics in one place (a single `str()` / `repr()` for every value, used by `{ }`, `~`,
`%s`, `|string`, `|join` and the action arguments):** floats as the shortest round-trip repr with exponent forms,
`None` as `None`, `True` / `False`, lists, tuples and dicts as `[1, 'a']`, `(1, 'a')`, `{'k': 1}` with quotes and
escaping as Python does. Items 2, 6 and 7 (30 cases, which with the 153 above make up the 183 mismatches) are exactly this, and the `~` operator shows the container
code half exists. This is the highest-risk area for an exact-bytes comparison, because every `%s` and every
`{ }` over a number or container will go through it, so a single wrong digit is a mismatch; the oracle's
`--eval` gives a cheap way to check it exhaustively.

**Nothing found that cannot be done in this engine's value model.** The model keeps int and float distinct
(`6.0` stays a float, `7` stays an int), has tuples, `None`, bool, mutable shared arrays and objects with
insertion order, and Undefined with the "fails on `|int`, prints as empty" behaviour Jinja2 has. What is missing is
behaviour, not representation. The two caveats are (a) the tuple-versus-list fidelity noted in the oracle README
(the golden uses lists, so the engine matches the golden and not Klipper for eight variables, which is invisible
unless a macro prints the whole tuple), and (b) the robustness issue above (deep expression chains overflow the
stack; irrelevant to the macros, relevant if a user's macro text is ever untrusted).

If the engine is taken to 0 mismatches, the remaining risk is the unmeasured part (the previous section), not the
engine's architecture. The hardest single piece is probably `%`/`str()` fidelity together, because it is where the
exact-bytes rule meets float formatting; the biggest single piece by volume is the `%` operator (114 cases, 29
macros).

## Reproduce

```
python3 host/tools/ratos_oracle/make_golden.py                      # golden files (gitignored)
host/tools/jogelab-test.sh --name diff --target ratos_diff --target ph_tests \
    --run './ph_tests | tail -1; ./ratos_diff $HOSTSRC/test/ratos/golden --show 2 --summary-json /work/summary.json'
# one template, both engines:
host/tools/ratos_oracle/.venv/bin/python host/tools/ratos_oracle/oracle.py --eval "{[0, 0]}" --ctx ready
./ratos_diff $HOSTSRC/test/ratos/golden --eval "{[0, 0]}" --ctx ready      # inside --run
```

`ratos_diff` exits 0 only at `mismatch 0`; it is in `ctest` (test `ratos_diff`, skipped when the golden directory is
absent). The summary JSON has ids, counts, causes and macro names only (no macro text).
