# kjinja: vendored Jinja engine

Source: llama.cpp `common/jinja/`, MIT licence (see `LICENSE`, copied from the same commit).
Pinned commit: `28148b5f06666bf44e0975f2980960672c1f94d9` (short `28148b5f0666`), fetched with
`gh api repos/ggml-org/llama.cpp/contents/common/jinja/<file>?ref=<sha>`.
Vendored files: `lexer.{h,cpp}`, `parser.{h,cpp}`, `runtime.{h,cpp}`, `value.{h,cpp}`, `string.{h,cpp}`, `utils.h`.
Not vendored: `caps.h`, `caps.cpp` (chat-template capability probing, not needed), llama.cpp's
`unicode.{h,cpp}` (big tables) and `json.h` (nlohmann).
First-party files in this directory (GPL-3.0-only, not upstream): `kjinja.h`, `kjinja.cpp` (the
`kj_render` entry point and value-building helpers), `unicode_min.h`, this file.

Everything is kept verbatim except the local changes below. To update: re-fetch the files at the new
commit and re-apply each change (the "what" column says where to look).

## Local changes

| File | What | Why |
|---|---|---|
| `lexer.h` | removed `{{-`, `-}}`, `{{`, `}}` from `ordered_mapping_table`; comments on `open_expression` / `close_expression` | Klipper's expression delimiters are `{` and `}`, handled in `tokenize()` instead |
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
| `string.cpp` | `#include "jinja/string.h"` / `"jinja/value.h"` -> `"string.h"` / `"value.h"` | flat directory |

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
- `cmake -DKJ_KNOWN_GAPS=ON` compiles the parked gap tests of `test_kjinja.cpp` (off by default).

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

Measured, not fixed in this task. Each is a test in `host/test/test_kjinja.cpp` inside `#ifdef KJ_KNOWN_GAPS`
with a `// GAP:` comment. The case ids are group + index (`host/tools/kjinja_gen_tests.py`). Expected values are
real Jinja2 3.1 output with Klipper's environment; the last column is what the engine did on the cluster with
`-DKJ_KNOWN_GAPS=ON` (31 table cases plus the native None check: 32 failing checks when the table was written; the closed ones are removed below).

| id | template | what the engine does instead |
|---|---|---|
| `plan009` | `{1.0} {0.1 + 0.2} {2.5\|round} {3.5\|round} {1.25\|round(1)}` | error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist); the {1.0} and {0.1 + 0.2} parts are measured separately below |
| `filt068` | `{x\|round(1)}` | error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist) |
| `filt072` | `{'%s'\|format('a')} {'%d-%d'\|format(1, 2)}` | printed [%s %d-%d]: the format filter returns its input unchanged (no %-formatting) |
| `arith073` | `{2 ** 3} {7 % 3} {1 + 2 * 3} {(1 + 2) * 3} {10 // 3}` | parser error: Expected } (Got **): the ** operator is lexed but not parsed |
| `arith077` | `{-7 // 2} {7 // -2} {-7 % 3} {7 % -3} {-7 / 2}` | printed [3 -41 13.5]: Python's % takes the sign of the divisor, C++'s the dividend ({7 % -3} gives 1, not -2); the leading {- strips whitespace, as in Jinja2, so this is not a negative literal |
| `arith078` | `{1e3}` | parser error: Expected } (Got e3): no exponent notation in float literals |
| `arith079` | `{(-7) // 2} {7 // (-2)} {(-7) % 3} {7 % (-3)} {(-7) / 2}` | printed [-4 -4 -1 1 -3.5]: // is floor division as in Python, but % is C++ fmod semantics (-7 % 3 gives -1 not 2, 7 % -3 gives 1 not -2) |
| `gapx083` | `{2.5\|round}` | error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist) |
| `gapx084` | `{3.5\|round}` | error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist) |
| `gapx085` | `{1.25\|round(1)}` | error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist) |
| `gapx086` | `{2 ** 3}` | parser error: Expected } (Got **): the ** operator is lexed but not parsed |
| `gapx087` | `{2 ** 0.5}` | parser error: Expected } (Got **): the ** operator is lexed but not parsed |
| `gapx088` | `{(-7) % 3}` | printed [-1]: % has C++ sign semantics |
| `gapx089` | `{7 % (-3)}` | printed [1]: % has C++ sign semantics |
| `gapx094` | `{s[-1]}` | printed []: a negative index into a string gives undefined (works for lists) |
| `gapx096` | `{'%s'\|format('a')}` | printed [%s]: the format filter does not format |
| `gapx097` | `{'%d-%d'\|format(1, 2)}` | printed [%d-%d]: the format filter does not format |
| `gapx098` | `{x\|round(1)}` | error: Unknown (built-in) filter 'round' for type Float (the round filter does not exist) |
| `str116` | `{s[1:3]} {s[0]} {s[-1]}` | printed [el h ]: negative string index gives undefined |

Review Focus checks added by the differential-tool task (plan stage 0/1, Task 5), expected strings from
`oracle.py --eval`; the passing ones live in `test_kjinja_review_focus()`, these fail today and are parked the
same way (ids `rf...`; the full measurement is `docs/dev/ratos-template-scoreboard.md`):

| id | template | what the engine does instead |
|---|---|---|
| `rf1c` | `{2.5\|round} {3.5\|round} {1.25\|round(1)} {2.675\|round(2)}` | error: no `round` filter |
| `rf2` (4 checks) | `{printer.nosuch.x}`, the same with `\|default('G')`, `{printer.toolhead.nokey.x\|default('H')}`, `{undefinedname.x}` | renders as empty (or the default); Jinja2 raises UndefinedError for an attribute of an Undefined, and `\|default` does not rescue it |
| `rf5b` | `{(-7) % 3} {7 % (-3)} {(-7) / 2} {7 / 2}` | `%` takes the sign of the dividend (`-1 1`), Python's takes the divisor's (`2 -2`) |
| `rf5c` | `{(-7) // 2.0} {7.5 % 2} {(-7.5) % 2}` | float `%` is fmod: `-1.5` instead of `0.5` |

Notes for Task 6: `{-7 // 2}` in the plan's step-1 list is not a negative literal in Klipper's environment (see the
`{-` change above), so the plan's expected `"3 -4 2 3.5"` for `"{7 // 2} {-7 // 2} {-7 % 3} {7 / 2}"` is not what
real Jinja2 prints; it prints `"331 3.5"` (the `{-` also strips the space before it), which the engine now matches
(`plan008` passes). `{1.0}` already prints `1.0`. `//` is Python floor division in the engine; `%` is not (C++ sign).
