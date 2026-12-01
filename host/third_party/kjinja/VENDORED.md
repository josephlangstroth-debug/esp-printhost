# kjinja: vendored Jinja engine

Source: llama.cpp `common/jinja/`, MIT licence (see `LICENSE`, copied from the same commit).
Pinned commit: `28148b5f06666bf44e0975f2980960672c1f94d9` (short `28148b5f0666`), fetched with
`gh api repos/ggml-org/llama.cpp/contents/common/jinja/<file>?ref=<sha>`.
Vendored files: `lexer.{h,cpp}`, `parser.{h,cpp}`, `runtime.{h,cpp}`, `value.{h,cpp}`, `string.{h,cpp}`, `utils.h`.
Not vendored: `caps.h`, `caps.cpp` (chat-template capability probing, not needed), llama.cpp's
`unicode.{h,cpp}` (big tables) and `json.h` (nlohmann).
First-party files in this directory (GPL-3.0-only, not upstream): `kjinja.h`, `kjinja.cpp` (the
`kj_render` entry point and value-building helpers), `unicode_min.h`, `pyfmt.h`, `pyfmt.cpp`, `pymethods.h`, `pymethods.cpp`, this file.

Everything is kept verbatim except the local changes below. To update: re-fetch the files at the new
commit and re-apply each change (the "what" column says where to look).

## Local changes

| File | What | Why |
|---|---|---|
| `lexer.h` | removed `{{-`, `-}}`, `{{`, `}}` from `ordered_mapping_table`; comments on `open_expression` / `close_expression` | Klipper's expression delimiters are `{` and `}`, handled in `tokenize()` instead |
| `lexer.h` | `{%+` added to `ordered_mapping_table` as an `open_statement` | Jinja2's "do not strip" opener was a parse error |
| `lexer.cpp` | `opt_lstrip_blocks` and `opt_trim_blocks` set to `false` | Klipper's environment sets neither; a newline after a `{% %}` tag is kept |
| `lexer.cpp` | text scan stops at every `{` (was: only `{%`, `{{`, `{#`); the `{#` comment test and the `{%` table match still come first, so `{%` and `{#` win over `{` | single-brace expressions |
| `lexer.cpp` | new `in_expression` flag; a `{` in the text state (after text, a close token or a comment) emits `open_expression`; a `}` at brace depth 0 inside an expression emits `close_expression`, deeper `}` are dict-literal braces (the existing `curly_bracket_depth`, now reset at `{%` and at the expression opener, and not allowed to go negative); braces in string literals never reach this code because strings are consumed whole | the expression ends at the MATCHING brace, `'a}b'` and `{'k': 1}` work, a lone `}` in text is plain text |
| `lexer.cpp` | `{-` (an expression opener followed by `-`) and `-}` at depth 0 are the whitespace-stripping forms, as the old `{{-` and `-}}`; `is_lstrip_block` and `is_rstrip_block` extended; the `}` case removed from the `-[%#]}` rstrip test | real Jinja2 does exactly this with `{` as variable_start: `{-7 // 2}` is `{- 7 // 2}`, not a negative literal. Use `{(-7) // 2}` for a negative |
| `lexer.cpp` | `#include "unicode.h"` -> `"unicode_min.h"` | see below |
| `parser.cpp` | error texts `Expected {{` / `Expected }}` -> `Expected {` / `Expected }` | match the new delimiters |
| `value.cpp` | `#include "unicode.h"` -> `"unicode_min.h"`; removed `#include "json.h"`, `from_json()`, `value_from_json()` and `global_from_json()` (the only nlohmann users) | json.h is not vendored; build globals with the `kj_*` helpers or `mk_val<>` (see `kjinja.h`) |
| `value.h` | removed the declarations of the `global_from_json` / `value_from_json` templates | same |
| `value.h` | `value_float_t::as_string()` is `float_repr()` (declared in `value.h`, defined in `value.cpp`, was `static` there); new declaration `value_to_py_str()` | one Python `str()` for floats: shortest round-trip repr (`0.30000000000000004`, `1e+16`, `1e-05`, `inf`, `-0.0`); it was `std::to_string` with the trailing zeros cut |
| `value.cpp` | `value_to_string_repr()` rewritten as Python's `repr()` (quote choice and escapes of `py_quote`, `Undefined` for an undefined, a depth guard for self-containing lists); new `value_to_py_str()` (str of a value: strings as is, Undefined empty, the rest repr) | lists, tuples and dicts print as `[1, 'a']`, `(1,)`, `{'k': None}`; was a debug format, and strings holding a `'` went through `tojson` |
| `runtime.h` | `gather_string_parts_recursive()`: the array it receives is the list of statement results; each result is printed with `value_to_py_str()` (None as `None`, a user's list as its repr) instead of concatenating the items of every array | `{[0, 0]}` printed `00`, `{none}` printed nothing |
| `runtime.cpp` | `exec_binary_op()`: `~` is `str(a) + str(b)` for any operands, handled first; the llama.cpp "null/undefined as empty string" workaround for `+` and `~` is removed; `+` of a string and a non-string is an error | Python: `'a' ~ none` is `aNone`, `'a' + none` and `'a' + 1` raise TypeError, `'a' + undefined` raises UndefinedError |
| `lexer.cpp` | `consume_numeric()` follows Jinja2 2.11's number regexes: a float may have an exponent (`1e3`, `1.5E-3`, `1e+3`; the exponent needs digits, so `1else` stays an int), digit groups may be joined by `_` (`1_000`); the token text is stored without the underscores | `{1e-3}` was a parse error; Jinja2 lexes it as the float 0.001 |
| `parser.cpp` | `parse_primary_expression()`: a numeric token with `.`, `e` or `E` is a float (read with `strtod`, so `1e999` is inf like in Python); `(` handles `()` (empty tuple), `(a,)` and `(a, b,)`; `parse_expression_sequence()` accepts a trailing comma; `{ a, b }` is a tuple expression | `(1,)` and `()` were parse errors; Jinja2 allows them |
| `parser.cpp` | new levels `parse_power_expression()` (`**`, left-associative, operands are unary expressions with their filters, so `-2 ** 2` is 4 and `2 ** 3 ** 2` is 64: Jinja2's `parse_pow`, NOT Python's grammar) and `parse_concat_expression()` (`~` binds tighter than `+` and `-`, looser than `*`) | the parser lexed `**` and never used it; `~` shared a level with `+`/`-` |
| `runtime.cpp` | `exec_binary_op()`: list + list is a list, tuple + tuple a tuple, a mix is an error | the result was always a list |
| `pyfmt.h`, `pyfmt.cpp` | NEW first-party files (GPL-3.0-only): `py_percent_format()` (CPython's `str % value`) and `py_num_mod/floordiv/truediv/pow` | the engine had no printf-style `%` on strings; its `%` on numbers was C's (sign of the dividend), `/` and `//` by zero gave inf, `**` did not exist |
| `runtime.cpp` | `exec_binary_op()`: `str % x` goes to `py_percent_format` before the None/Undefined checks (`'%s' % none` is `None`); the number block is rewritten: bool is an int, int `+ - *` are exact int64 with an overflow error (was double arithmetic), `/ // % **` call the `py_num_*` helpers, int/int comparisons are exact | Python semantics; Python integers have no limit, kjinja's are int64 and an overflow raises instead of rounding |
| `value.cpp` | `apply_filter_by_name()`: the `format` FILTER is `str(value) % (args or kwargs)` (Jinja2's `do_format`), handled before the per-type table whose `format` is the `str.format` METHOD | `'%s'\|format(x)` returned the format string unchanged |
| `pyfmt.cpp` | `py_filter_int()`, `py_filter_float()`, `py_filter_round()`: Jinja2 2.11's `do_int`, `do_float` and `do_round` | the `int` and `float` filters existed per type with std::stoi/stod semantics (an Undefined or a None had none), `round` did not exist |
| `value.cpp` | `apply_filter_by_name()` sends `int`, `float` and `round` to those functions before the per-type tables | in Jinja2 these filters accept every type |
| `runtime.cpp` | `member_expression::execute_impl()`: an attribute or item of an Undefined raises UndefinedError (was: Undefined); a subscript of None, a number, a bool or a function by anything but a name is Undefined (was: an error for an int index); a str index counts code points and accepts negative values | Jinja2's default Undefined; its getitem swallows the TypeError; Python's str |
| `runtime.cpp` | `exec_binary_op()`: `missing in [..]` / `in {..}` with an Undefined on the left is a membership test by equality | Jinja2 gives False, the engine raised |
| `value.cpp` | `default_value()` is Jinja2's `do_default(value, default_value='', boolean=False)`: only an Undefined is replaced (None stays None), one argument is enough, keyword names `default_value` and `boolean` | the llama.cpp version also replaced None and required the default |
| `value.cpp`, `value.h`, `runtime.cpp` | new `utf8_chars()`; the str `length` and `slice` builtins and the slice bound in `member_expression` count code points | `'日本語'|length` was 9, `'héllo'[::-1]` cut inside a character |
| `pymethods.h`, `pymethods.cpp` | NEW first-party files: Python's methods and attributes of dict, list, tuple, str, int and float (`py_get_attr`), `str.format` and the format-spec mini language, `py_compare`, `pprint.pformat` | the engine's builtin tables mix Jinja filters and methods (`append` returned the list, `split` joined its pieces, `get` needed a string key, no `pop`, `update`, `__setitem__`, `format` with specs) |
| `runtime.cpp` | `member_expression::execute_impl()`: a property is looked up with `py_get_attr()` (Python's own method and attribute names) instead of the per-type filter tables, so the filter names `min`, `max`, `first`, `length`, `list`, `default`, ... no longer shadow dict keys of the same name | `printer.x.max` returned the `max` filter instead of the value |
| `value.h` | `value_object_t::erase()` and `clear()` | `dict.pop`, `del d[k]`, `dict.clear` |
| `value.cpp` | `apply_filter_by_name()`: the `pprint` filter is `py_pformat()` | Jinja2's `do_pprint` |
| `lexer.cpp` | string literal escapes follow Python's unicode-escape as Jinja2 uses it: `\uhhhh`, `\Uhhhhhhhh`, octal, `\a`, backslash-newline vanishes, an unknown escape keeps its backslash (was a lexer error) | `'a\u00a0b'`, `'\q'` |
| `runtime.h`, `runtime.cpp` | `output_value()`: a statement result that is a value (`{ x }`) becomes its string at the moment it runs | the engine collected the VALUES and printed them at the end, so `{l.append(1)} {l}` printed the final list everywhere |
| `value.cpp`, `pymethods.h`, `pymethods.cpp` | `sort`, `min`, `max`, `unique` and `join` are Jinja2 2.11's: `apply_filter_by_name()` sends them to `py_filter_sort/minmax/unique/join` before the per-type tables, for any iterable (list, tuple, dict keys, str). Case-insensitive by default (`case_sensitive=true` turns it off, as `.lower()` of Jinja2's `ignore_case`), `sort` is a stable sort to a list whose key is a list (`make_multi_attrgetter`, comma-separated attributes), `reverse` keeps equal items in order, items are ordered by `py_compare` (lists and tuples by element, TypeError for mixed types), `unique` keys by Python equality and raises for an unhashable key. New `py_equal`, `py_iterate`, `py_attr_value` (dotted attribute path with int parts, shared by `map(attribute=)`, `selectattr`, `sum(attribute=)`, `join`); `py_compare` raises UndefinedError for an Undefined. The llama.cpp array builtins `sort`, `min`, `max`, `unique`, `join` and the static `get_attribute()` are deleted | llama.cpp's were always case sensitive (its own FIXME), used the unstable `std::sort`, did not order lists or tuples, did not raise on mixed types and `join` refused lists, None and dicts |
| `runtime.cpp` | `exec_binary_op()`: `==` and `!=` are `py_equal` (a list holding a dict compared unequal to itself, `[1.0] == [1]` was false); `<`, `>`, `<=`, `>=` of lists and tuples go to `py_compare`, a number against a str, None or an Undefined is a TypeError / UndefinedError whose text names the class; `[1, 2] in [[1, 2]]` works; `*` repeats a list, tuple or str by an int (a bool counts as one); the "Unknown operator" fall-through is a TypeError | Python semantics; these operators raised "Unknown operator" or compared by llama.cpp's loose `value_compare` |
| `runtime.cpp` | `unary_expression::execute_impl()`: `(-true)` is -1, `(+true)` is 1, `-`/`+` of a str, None, list is TypeError, of an Undefined UndefinedError, `-INT64_MIN` OverflowError | the bool case raised, the others had no Python exception class |
| `runtime.cpp` | `bind_parameters()` rewritten: positional arguments in order, keywords by name, a missing argument without a default is Undefined (Jinja2 gives `undefined("parameter 'b' was not provided")`), a default may use an earlier parameter, a surplus positional argument, an unknown keyword and a name given twice are TypeErrors | `m()` raised "Not enough arguments", `m(1, 2)` for one parameter was accepted, `m(b=3)` bound the keyword to the first parameter |
| `value.cpp`, `value.h` | tests `eq`, `ne`, `lt`, `gt`, `ge` use `py_equal` / `py_compare`, new test `le`; `in` compares with `py_equal`; `number` is true for a bool; `even`, `odd` and `divisibleby` are `value % n == 0` (`== 1` for odd) for ints, bools and floats; `lower` and `upper` test `str(value)`; the unhashable-key error text starts with `TypeError:` | llama.cpp's tests were loose (`value_compare`) or int-only; `{[1] is lt([2])}` was False, `{true is number}` False, `{4.0 is even}` raised |
| `value.cpp`, `pymethods.cpp` | filters `abs` (for every number, `abs(-0.0)` is 0.0, TypeError otherwise) and `title` (Jinja2's `do_title`: split at runs of `-`, whitespace, `(`, `{`, `[`, `<`; first character upper, rest lower; not `str.title()`) go to `py_filter_abs` / `py_filter_title` before the per-type tables | `-0.0|abs` stayed -0.0, `'hello-world'|title` was `Hello-world`, `abs` of a bool raised |
| `value.cpp` | `apply_filter_by_name()`: `list`, `first`, `last`, `map`, `select`, `reject`, `selectattr`, `rejectattr`, `sum`, `batch`, `slice` and `groupby` see a str as its characters and a dict as its keys; `reverse` of a str is a str, of a dict a list of keys, of a number FilterArgumentError; the filter `replace` is the str method (`count`, `None` = all, `old` and `new` through `str()`); an unknown filter for a type is a TypeError | Python iterates a str and a dict; `'abc'|first` and `'a-b-c'|replace('-', '+', 1)` raised |
| `runtime.cpp` | `for_statement::execute_impl()`: a str iterates over its characters | `{% for c in 'abc' %}` raised |
| `pymethods.cpp` | str methods `expandtabs`, `removeprefix`, `removesuffix`, `casefold` (exact for ASCII, Latin-1, Greek, Cyrillic, ss, final sigma) and `istitle` | missing |
| `pymethods.cpp`, `value.cpp` | filters `center`, `truncate` (Jinja2's algorithm with `leeway`), `escape`/`e` (markupsafe's five characters, returns a plain str), `urlencode` (quote_from_bytes, `+` in query values), `batch`, `slice` (both return lists, Jinja2 yields generators), `groupby` (sorted by key, a list of `(key, [items])` tuples, no `.grouper`/`.list` names), `attr` (getattr only, no dict key), `dictsort` (a list of `(key, value)` tuples, case-insensitive by default, `by`, `reverse`) in `py_apply_filter()`; the llama.cpp `dictsort` (which returned a dict) is no longer reached | missing, or returned the wrong type |
| `lexer.cpp` | `{% raw %}...{% endraw %}` (also `{%- raw -%}`, `{%- endraw -%}`) is lexed into one text token inside the main loop, the tags vanish; a missing `{% endraw %}` is a lexer error | `raw` was an unknown statement |
| `value.cpp`, `pymethods.cpp`, `runtime.cpp` | filters `wordcount` (`\w+` runs), `striptags` (tags and comments dropped, whitespace squeezed, the five named and the numeric entities unescaped), `filesizeformat`, `safe` (any value to its text), `forceescape`, and `upper`/`lower`/`capitalize` through the str methods (Latin-1, Greek and Cyrillic, not only ASCII); `tojson` is Jinja2's: sorted keys, ASCII escapes, `< > & '` as `\u003c ...`, only `indent`, TypeError for an Undefined inside the value; `loop.cycle(...)` | the llama.cpp `tojson` kept keys in order and non-ASCII characters, `capitalize` and `lower` only handled ASCII, the others were missing |
| `string.cpp` | `#include "jinja/string.h"` / `"jinja/value.h"` -> `"string.h"` / `"value.h"` | flat directory |
| `runtime.cpp` | `binary_expression::execute_impl`: `**` with a base that Jinja2's optimizer folds to a negative number and an exponent that is not constant computes `-(abs(base) ** n)`; helper `kj_is_const_expr()` mirrors `nodes.Expr.as_const` (literals, unary/binary operators, `and`/`or` short circuit, conditional expressions, literals of lists, getitem on constants, every filter except the context filters) | Jinja2 2.11 writes a folded negative literal into the generated Python without parentheses: `(-1) ** i` is -1 for every i on Klipper, `(-2) ** n` is `-(2 ** n)` |
| `runtime.cpp` | `member_expression::execute_impl` slice branch rewritten: Python's `slice.indices` for str, list and tuple (explicit `-1` stop, `None` bounds, bool bounds), a bound that is not int/bool/None is TypeError, a zero step ValueError, an Undefined object or bound UndefinedError, dict KeyError, other objects TypeError | the old code treated an explicit negative stop with a negative step as "to the beginning" (`'abcde'[1:-1:-1]` gave `ba`, Python `''`) and truncated float bounds |
| `runtime.cpp` | ordering of an int and a float through `py_num_cmp` (exact, nan is unordered); str repetition larger than 100 MB is MemoryError; "Callee is not a function" names UndefinedError / TypeError | the int was converted to a double (wrong above 2**53); `'ab' * 10**11` was killed by the kernel |
| `lexer.cpp` | `{+` after an expression opener is dropped (the no-strip form, as `{%+`); a `\N{...}` escape in a string literal is a lexer error; `\U` above U+10FFFF is a lexer error | Jinja2: `{+true}` is `{true}`; `\N{DEGREE SIGN}` needs the Unicode name table, and kjinja used to keep the 17 characters |
| `parser.cpp` | filters and tests are one loop (`parse_filter_expression`), so `a is divisibleby n\|int` is `(a is divisibleby n)\|int` | Jinja2's `parse_filter_expr`; it was a parse error |
| `value.h` | `value_int_t` keeps `double(v)` rounded to nearest (was: infinity for every int that is not exactly a double, so `9007199254740993 + 0.0` was `inf`); `cmp_int_double()`; `equivalent()` of int, float and bool compares int against float exactly | Python converts an int to float with rounding and compares int with float exactly |
| `value.cpp` | `test_ge` (the `le`/`ge` tests follow Python's operators, nan is false); `range()` takes bools; `escaped` test is False for every non-str and NotImplemented for a str (no Markup type); `default` filter on a dict; the `trim` filter is `str.strip` of the whole Unicode whitespace set (`py_get_attr`); the `indent` filter goes to `py_apply_filter`; `sum` goes to `py_filter_sum`; `tojson` escapes DEL (`\u007f`); `py_cp_nonprintable()` shared by `repr` and `isprintable` | each was a silent difference or an error where Jinja2 renders |
| `pyfmt.cpp` | `py_strip()` for `int()`/`float()` is the Unicode space set without `\x1c`-`\x1f` (`py_num_space`); `py_parse_float()` exported (used by `filesizeformat`); `py_num_pow` is CPython's `float_pow` (inf, nan, signed zero, odd integer exponents); `py_num_truediv` of two ints above 2**53 is the exactly rounded quotient; `round(x, none)` is the nearest int, `round(.., p > 22, 'floor'/'ceil')` is OverflowError; `int(x, base)` ignores a base for a non-str and falls back to `int(float())` for a base that is not an int; `%lld` is ValueError (one length modifier only) | the filters of `\xa012`, `1_000`; inf/nan powers; 1-ulp quotients; Jinja2's `do_round` / `do_int` |
| `pymethods.cpp` | `py_num_cmp`, `py_compare`/`py_equal` exact for int against float, `py_equal_elem` (a container's element comparison: the same object is equal to itself, a nan too) for `==` of lists, tuples and dicts, `in`, `unique`, `.index`, `.count`; `py_filter_sum` (a loop of Python's `+`: bool is int, any start, lists, attribute, errors); `indent` filter as Jinja2 (`(s + "\n").splitlines()` joined, all line boundaries, `first`/`blank`/`indentfirst`, width must be an int); `truncate` accepts anything with a length and checks `end` is a str; `batch` compares `len == linecount` as Python (float, none, str); format-spec parser: the `0` flag keeps an explicit alignment and fills with `0` unless a fill character is given, `z` and an explicit sign are errors for str/int as Python, `,`/`_` grouping rules (`_` groups hex, octal and binary by 4, `,n` is an error), grouping through zero fill (`_PyUnicode_InsertThousandsGrouping`), the omitted type of a float is `format_float_short` (`{:.0}`, `{:#}`), a non-number with a spec is TypeError before the spec is read; `isprintable`; `trim`/`wordcount`/`isdigit`/`isnumeric`/`isalnum` for the Latin-1 superscripts and fractions; Latin Extended-A case pairs, `ß`/`µ`/`ŉ`/`İ`/`ı`/`ſ`; `title`/`capitalize`/`swapcase` through full case mappings (`ß` is `Ss` / `SS`) | see the probe round in `docs/dev/ratos-template-scoreboard.md` |
| `value.h`, `value.cpp` | `value_array_t` carries a `seq` class (list, generator, dict view, range) with `aux`, `src`, `lazy`: `select`, `reject`, `selectattr`, `rejectattr`, `map`, `batch`, `slice`, `unique`, `reverse` return one-pass generators (true when empty, no `len`, `last` or subscript, `py_take_all()` empties them), `keys()`, `values()`, `items()` return live views of their dict (rebuilt by `sync()`), `range()` is its own class (`.start .stop .step`, never equal to a list, a range above 100000 items is built only when something needs its items; `length`, `first`, `last` are arithmetic); `value_tuple_t::field_names` (the `groupby` pairs: `.grouper`, `.list`) | Jinja2 2.11 returns generators and iterators from those filters; a stored result is single-use, an empty one is true; dict views and ranges are not lists |
| `value.h`, `value.cpp` | `value_object_t::is_namespace`, `is_status`, `is_loop`: `namespace()` is its own class (attributes only, always true, `<Namespace {..}>`), `printer` is Klipper's GetStatusWrapper (item access with `str(key).strip()`, `in` and iteration; no methods, no `len`, not a mapping), `loop` prints as `<LoopContext 1/3>` and is not a mapping | each is a class of its own in Python and Klipper |
| `value.h` | `value_func_t::is_class`, `class_like()`: class objects (`l.__class__`, `range`, `dict`, `namespace`) print as `<class 'x'>`, have `__name__`, compare equal by name, and their `__class__` is `type`; `value_undefined_t::is_hashable()` is true (Jinja2: `Undefined.__hash__` is `id(type)`) | `{}.get(missing)` is None in Jinja2, an Undefined is a valid dict key |
| `kjinja.h` | `kj_status_wrapper()`: wrap the object that holds the status objects with it before handing it over as the `printer` global (`ratos_diff` does) | `printer.get(..)`, `.keys()`, `|length` and mutation fail in Klipper |
| `filter_sigs.inc`, `test_sigs.inc`, `tools/kjinja_gen_filter_sigs.py` | NEW: the positional and keyword signatures of every filter and test of Jinja2 2.11, written by the generator from Jinja2's own `inspect.signature`; `check_filter_signature()` raises TypeError for a surplus argument or an unknown keyword; `kj_filter_known()` and `kj_test_known()` let the parser refuse an unknown filter or test at parse time | Jinja2 rejects both when it compiles the template, even in a branch that never runs |
| `parser.cpp` | assignment targets are checked (`true`, `false`, `none`, a `loop` target in a for, only `name` or `ns.attr` for `set`, a trailing comma in a for target is an error); macro signatures are checked (duplicate names, a non-default after a default, `caller` as an argument); `{% if a if b else c %}` and a conditional expression in a for head are errors; `{% for .. if cond recursive %}` is parsed; `{% filter a|b %}` chains filters; an `if` filter in a loop and tuple targets nest | what Jinja2's parser rejects or accepts |
| `lexer.cpp` | template text, raw blocks and strings are rebuilt with Python's `'\n'.join(source.splitlines())` (`\x0b \x0c \x1c-\x1e \x85 U+2028 U+2029` and a lone `\r` become `\n`) and the trailing newline is removed from the rebuilt text; the `-` strip markers remove Python's whole `\s` set; an unterminated `{% raw %}` swallows the rest | Jinja2's lexer |
| `runtime.cpp`, `runtime.h` | macros are lexically scoped (a macro sees the scope it was defined in, not its caller's: `macro_statement` captures it); else bodies, filter blocks and block `set` are scopes of their own; a for loop over a list follows later changes of the list (`live`), over a dict or a view raises when its size changes and a `values()`/`items()` view shows the value a key has now; tuple targets unpack any iterable and nest; `loop.previtem`/`nextitem` of a filtered tuple loop are tuples; recursive loops (`loop(children)`, `loop.depth`); `varargs`, `kwargs`, `*args` and `**kwargs` calls; `{% if caller %}`, macro attributes (`name`, `arguments`, `catch_varargs`, `catch_kwargs`, `caller`); the value of a filter block is yielded as it is (a non-str is TypeError); `break` and `continue` are unknown tags; `printer` item access and `in` go through `py_status_get()` | scoping, loops and macros as Jinja2 compiles them |
| `pymethods.h`, `pymethods.cpp` | `py_status_get()`, `py_binary_op()`, `dunder_attr()` (`__add__ __mul__ __rmul__ __eq__ __ne__ __lt__ .. __iadd__ __imul__ __repr__ __str__ __reversed__ __class__`, only where Python has them: lists have no `__radd__`, tuples and strs no `__iadd__`), `__name__` of a class object, `random` (an Undefined gives an Undefined, a dict view raises), a groupby namedtuple, `|attr` of an Undefined raises, an Undefined passed as an argument is a value (`int(nosuch)`, `sum(start=nosuch)`, `map(attribute=nosuch)`, `d.get(nosuch)`) | the Python methods that were missing or too lenient |
| `pyfmt.cpp`, `pyfmt.h` | `repr` of format (Cf) and private-use characters is escaped as Python does (U+0600-0605, U+061C, U+06DD, U+070F, U+0890-0891, U+08E2, U+FFF9-FFFB, U+E0001, U+E0020.., U+1D173, U+E000-F8FF); self-containing lists print `[...]` and `{...}`; `tojson` keys of None and bools are `null`, `true`, `false` | the Latin-1 and General Punctuation ones were done, not the rest |
| `runtime.cpp` | a `[[0]] * 3` of constants has independent members and a subscript of constants is folded the way Jinja2 does; `member_expression` on a dict with an Undefined key looks the key up | Jinja2's constant folding; Undefined keys |

What `unicode.h` was used for: `common_unicode_cpt_to_utf8` (the `\xNN` escape in string literals,
lexer.cpp) and `common_parse_utf8_codepoint` with `utf8_parse_result` (decoding non-ASCII text for the
`tojson` filter's `ensure_ascii` escaping, value.cpp). `unicode_min.h` re-implements exactly those, same
names and types (about 60 lines, no tables). What `json.h` was used for: only `from_json`, converting a
`nlohmann::json` document into jinja values (llama.cpp feeds chat messages this way). Nothing else.

## Build notes

- `host/CMakeLists.txt` (PC branch only for now): static library `ph_kjinja`, compiled with `-Wno-error`
  after the project-wide `-Wall -Wextra -Werror`; warnings stay visible (two `static` helpers in the
  headers are reported as unused in every file that includes them). `kjinja.h` silences exactly
  `-Wunused-function` around its includes so first-party code including it still builds with `-Werror`.
- The include directory is `host/third_party` (use `#include <kjinja/kjinja.h>`). Never add
  `host/third_party/kjinja` itself as an include directory: the vendored `string.h` would shadow the C
  library's `<string.h>` for `<cstring>`.
- `cmake -DKJ_KNOWN_GAPS=ON` compiles the parked gap tests of `test_kjinja.cpp` (off by default; none are parked now).

## What the engine needs, for an ESP32-S3

| Feature | Use in the engine | Consequence on the ESP |
|---|---|---|
| Exceptions | 132 `throw`, 16 `catch` sites; every error path (parse error, runtime error, `raise_exception`, loop `break`/`continue` signals) is an exception. A `-fno-exceptions` compile fails. | needs `CONFIG_COMPILER_CXX_EXCEPTIONS=y`; the unwinder tables cost flash. `kj_render` catches everything, so nothing escapes |
| RTTI | `dynamic_cast` (6, AST node checks in `runtime.h`), `typeid` (14, value hashing and debug) | needs `CONFIG_COMPILER_CXX_RTTI=y` (ESP-IDF default is off) |
| `std::function` | 7 (builtin tables `func_handler`, visitor, lexer predicate) | small heap use per closure; fine |
| `std::regex` | none | |
| iostream | none (`<iostream>` is not included) | |
| `std::ostringstream` / `<sstream>` | 11 uses (error text, array/object repr, number formatting) | pulls in the locale machinery (tens of KB of flash); replaceable later by snprintf if flash is tight |
| `thread_local` | none | |
| static initialisers | no namespace-scope objects with constructors except `bool g_jinja_debug`. 10 function-local `static const func_builtins` tables (`std::map<std::string, std::function>`, built on first use, thread-safe init via `__cxa_guard`) | a one-time heap allocation of the builtin tables at the first render (tens of KB of RAM, measure before the firmware build) |
| `std::shared_ptr` / `make_shared` | every value is a `shared_ptr<value_t>` | per-value heap allocation: render cost is allocation-heavy |
| `std::from_chars` (int), `std::strftime`/`std::localtime` | lexer `\x` escape; the `strftime_now` global | `localtime` needs a timezone setting on the ESP; macros do not use `strftime_now` |
| C++ standard | C++17 (`std::optional`, structured bindings, `string_view`) | ESP-IDF 5.x builds C++23 by default, fine |
| `printf` | `JJ_DEBUG` debug output, off at run time (`g_jinja_debug`) | the format strings stay in flash; could be `#define`d away |

## Size (cluster build, g++ 15.2.0 / musl, x86-64)

Default project flags (`-O2`), `libph_kjinja.a` = 1,772,976 bytes. Object files (`ls -l`, then `size`):

| Object | file bytes | text | data | bss |
|---|---|---|---|---|
| lexer.cpp.o | 48,072 | 19,063 | 192 | 0 |
| parser.cpp.o | 314,720 | 92,113 | 2,584 | 56 |
| runtime.cpp.o | 455,688 | 138,872 | 4,112 | 1 |
| string.cpp.o | 25,696 | 10,445 | 104 | 0 |
| value.cpp.o | 729,760 | 268,675 | 6,040 | 848 |
| kjinja.cpp.o | 106,384 | 27,411 | 912 | 0 |
| total | | 556,579 | 13,944 | 905 |

The same sources with `-Os -w` (x86-64, before any linker garbage collection): text 16,298 + 11,874 +
63,974 + 99,468 + 6,406 + 168,791 = 366,811 bytes, data 13,160. An ESP32-S3 (Xtensa) `-Os --gc-sections` figure
is not measured yet; expect the same order, roughly a third of a megabyte of flash.

## Known gaps in Python semantics

The parked-gap tests of the first measurement are all closed (the `KJ_KNOWN_GAPS` block of `test_kjinja.cpp` is
empty); every Python-semantics check now lives in `test/test_kjinja.cpp` (hand-written) and
`test/test_kjinja_py.cpp` (generated from Jinja2 2.11.3 by `tools/kjinja_gen_py_tests.py`). What still differs, on
purpose or for want of a use:

* **Integers are int64.** Python's are unlimited: `{9223372036854775807 + 1}`, `{10 ** 19}`, `{'1e30'|int}`, a `sum` of ints
  past int64 and `(-2) ** 64` raise OverflowError here instead of printing the big number (tests: `test_kjinja.cpp`,
  "deliberate limits"). A complex result of `**` (`(-8) ** (1/3)`, `(-2.0) ** 2.5`) raises too, and so does
  `round(x, p, 'floor'|'ceil')` with `p > 22` (Python does it in big integers: `3.0|round(100, 'floor')` is `3.0000000000000004`,
  kjinja raises OverflowError). `(-1e308) ** 2.5` is OverflowError in Python (through the constant-folding quirk) and ValueError here.
  Ints above 2**53 are exact now: conversion to float rounds, `int / int` is correctly rounded, int and float compare exactly.
* **Dict views, ranges and generators are classes of their own now** (live views, one-pass generators, `range` with start/stop/step, `.keys()[0]` is Undefined as in Jinja2). Left: the address in `<generator object .. at 0x..>`, `<list_reverseiterator ..>` and `<built-in method upper of str object at 0x..>` cannot match CPython's, and a bound method prints as `Function<upper>(..)`; `{range(3)|upper}` is `RANGE(0, 3)` in Jinja2 and `[0, 1, 2]` here; a range above 20 million items cannot be subscripted, sliced or tested with `in` (MemoryError; `|length`, `|first`, `|last`, `|list` of a smaller one and `if range(2**40)` are exact).
* **A loop that changes the dict or list it iterates**: lists and `keys()` views follow the change as Python does and a dict whose size changes raises, but a `values()`/`items()` loop with an `if` filter evaluates the filter at the start (Python: lazily, so `{% for x in d.values() if x > 0 %}` sees a value the body changed: `15` there, `12` here), `loop.nextitem` is read when the item starts, not when the body asks for it (a body that changes the next value before reading `nextitem` prints the old one), and the check Python 3.8+ makes when the size is the same but the keys changed (`pop(k)` then add another key) raises `RuntimeError: dictionary keys changed during iteration` there and renders here.
* **Case mapping and character classes** (`upper`, `lower`, `title`, `isalpha`, ...) are exact for ASCII, Latin-1 (including `ß`,
  `µ`, `ª`, the superscripts and fractions), Latin Extended-A (U+0100-U+017F), Greek and Cyrillic; other scripts are left unchanged /
  treated as letters by a coarse range test (combining marks and modifier symbols below U+0370 are not letters, but U+0370 and up have no
  table: `'ǆ'.title()`, Latin Extended-B, Greek with tonos, Armenian, ...). `repr()` and `isprintable()` know the control, separator and
  format characters but not unassigned or private-use code points above U+024F (Python writes `\u0378`, kjinja prints the character and
  `isprintable` says True).
* `str.format_map`, `float.hex`, `as_integer_ratio`, `dict.fromkeys` and slice objects are not there. `format()` accepts every spec
  Python accepts (the `0` flag with an alignment, `_` and `,` grouping through zero fill, `{:.0}`, `{:#}`) and rejects the ones Python rejects.
* The parser is looser than Jinja2's (a missing comma in `[1 2]` parses); only valid templates are in scope.
* `|groupby` yields named tuples now (`.grouper`, `.list`). `d.__doc__`, `l.__doc__` and the other `__doc__` attributes are empty here; `{}.fromkeys`, `'abc'.encode()`, calling the result of a filter (`[1,2]|attr('__len__')()`), `{ ([]|sum)|map('string')|join }` (Jinja2: mapping over an int is empty, here an error) and a slice bound that is an Undefined (`[1,2][nosuch:]`, deliberate since round 1: UndefinedError here, empty there) fail or differ as listed.
* **Filters and globals still missing**: `wordwrap`, `urlize`, `xmlattr`, `lipsum`, `cycler`, `joiner`, `loop.changed()`; the statements `with`, `block`,
  `include`, `import`, `extends`, `autoescape` (`{% autoescape true %}<{% endautoescape %}` prints `<` in Jinja2) and a filter on a block `set`; `self` (`{self}` is `<TemplateReference None>`, `self is defined` True there);
  calling the result of a filter (`|attr('upper')()`). `random` is there (an unpredictable result cannot be tested against the oracle beyond its set of values). Klipper's environment has no `do` extension and no loop controls, and kjinja agrees (`{% break %}` is an unknown tag).
  Macro recursion stops at 128 levels (`macro calls are nested more than 128 levels deep`), Jinja2 at about 240 (`f(150)` renders `done` there and raises here; the limit protects the ESP32's stack).
* Non-ASCII digits (`'١٢'|int` is 0, Python 12), `'ǆ'.title()`, case mapping outside Latin-1, Greek and Cyrillic.
* `float.hex`, `as_integer_ratio`, `str.encode` (no bytes type), `format_map` are not there.
* **Compile-time constant folding.** Jinja2 folds constant expressions when it compiles a template, and a few folds change what a
  template does. Reproduced: the negative literal base of `**` (above). Not reproduced, each fails or differs only for a literal
  that no macro writes: a subscript of literals alone (`{[1,2,3,4][0:4/2]}`, `{'abc'['a':]}`, `{[1,2,3][1.0:]}`) prints an empty
  string in Jinja2 (the fold turns the TypeError into an Undefined) and raises TypeError here, as it does in Jinja2 whenever the
  object is a variable; a constant `inf` or `nan` (`1e308 * 10`, `'inf'|float`) used as a call argument is a NameError in Jinja2 (its
  repr is written into the Python source) and works here (`{"{}".format('inf'|float)}`, `[..]|sort` of such a constant); `is sameas` of equal constants (strings, ints above 256, floats, `()`, the identical result of `|int`, `|abs`, `|float`, `|string`, `|trim`) is False here and True in CPython (interning, constant folding); a complex constant (`(-2) ** 0.5`) prints as `(8.659560562354934e-17+1.4142135623730951j)` in Jinja2 and raises ValueError here.
* **No Markup type.** `|safe`, `|e` and `|tojson` return plain strings, so everything that depends on a value being Markup differs: `'<'|safe + '<'`
  (Jinja2 escapes the plain half), `'<'|e|e` (idempotent in Jinja2), `('<%s>'|safe) % '<&>'`, `'<'|safe|trim('<')`, `'<'|e|list` items,
  `'a'|tojson|e`. The `escaped` test is NotImplemented for a str and False for every other value. Klipper's environment has autoescape
  off, and no RatOS macro uses `|safe`, `|e` or `|tojson`.
* **NaN in sort.** With a nan in the list CPython's sort (binary insertion, then timsort) gives an order that depends on its algorithm;
  kjinja's stable sort gives another one once the list has a few elements: `[2, 1, nan, 0, 3]|sort` is `[0, 1, 2, nan, 3]` in Python and
  `[1, 2, nan, 0, 3]` here (lists of up to four elements, `|min`, `|max`, `unique`, `in`, `==`, `.index`, `.count` agree, the same nan
  object is equal to itself inside a container as in Python).
* **Error class of some failures.** Both engines fail, only the text differs (the class name is not Python's): `[1,2,3]|truncate(1.0)`
  (AssertionError in Python, TypeError here), `[].pop(1.0)` (TypeError / IndexError), `{[x]|sum(0.5)}`-style attribute errors and the
  like. The filters that need a str and get a list (`[1,2]|indent` and its siblings) raise AttributeError in Python; `indent` says AttributeError here, the others TypeError.
* **Limits that stop a runaway template, not Python's:** a str or list repetition above 100 MB is MemoryError (Python allows it until the
  machine runs out); `\N{NAME}` in a string literal is a lexer error (needs the Unicode name table).
* **Python-version dependence of the reference.** The oracle venv is CPython 3.12, whose `sum()` compensates float sums
  (`{[0.1, 0.2, 0.3]|sum}` is `0.6` there, `0.6000000000000001` on CPython 3.11 and older, and in kjinja). kjinja follows
  3.11, the interpreter of Raspberry Pi OS Bookworm that RatOS hosts run. No macro of the golden set sums floats.
* **Coord namedtuples.** Klipper's `toolhead.position` and the axis limits are namedtuples; the oracle carries them as
  plain dicts (see the oracle README), so a macro that printed one whole would print `Coord(x=..)` on a printer.
* Every other Jinja2 filter and test is as in the 2.11 source; the ones listed in the rows above were checked
  differentially against `jinja2` 2.11.3 (see `docs/dev/ratos-template-scoreboard.md`, "Review round")
