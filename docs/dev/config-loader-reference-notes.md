# Config loader: reference notes (task 1 of the phase 1 plan)

What the pinned reference code does, read and run on 2026-12-01. Later tasks cite the sections by name (`N1` ... `N9`).
Interpreter: CPython 3.12.3 (`python3 -I -X utf8`, `/usr/lib/python3.12/`). Klipper: `Rat-OS/klipper`
`2817b348e23c779b68ae5f27f2b9b9af8cfcf0da`, files under `host/test/ratos/ref/klippy/` (flat names: `configfile.py`, `pins.py`,
`board_pins.py`, `mcu.py`, `stepper.py`, `msgproto.py`, `save_variables.py`, `gcode.py`, `klippy.py`, `gcode_macro.py`).
Configurator: `RatOS-configurator` `9a820c035a4f112a5c78087ab343b5523be62831`. "Run today" means run on the laptop interpreter
on 2026-12-01 with invented inputs; no RatOS text is quoted here. `cf:` = `configfile.py`, `cp:` = `configparser.py`.

Where this file differs from the design (`docs/superpowers/specs/2026-11-26-config-loader-design.md`), the design now carries an
amendment line that says so (task 1, step 4).

## N1 configparser

Klipper builds `RawConfigParser(strict=False, inline_comment_prefixes=(';', '#'))` (cf:176-182), so the defaults of the class
stay: delimiters `=` and `:`, full-line comment prefixes `#` and `;`, `empty_lines_in_values=True`, `allow_no_value=False`,
`default_section='DEFAULT'`, no interpolation. `ConfigParser()` (the save_variables profile) is the same class with
`BasicInterpolation` and `strict=True`.

`RawConfigParser._read(fp, fpname)` is cp:974-1096. The per-line algorithm, in order:

1. Inline comment cut (cp:1001-1012). For each prefix in `(';', '#')` the line is searched from index 0; a hit counts only at
   index 0 or when the character before it `isspace()`; the smallest such index wins. (Klipper already cut every `#` in
   `_parse_config`, cf:213-215 and `append_fileconfig` cf:166-170, so in practice only `;` matters here: `x: 1;2` keeps `1;2`,
   `y: 1 ;2` gives `1`. Run today.)
2. Full-line comment (cp:1013-1018): `line.strip().startswith(prefix)` for `#` and `;` sets `comment_start = 0`.
3. `value = line[:comment_start].strip()` (cp:1020). If empty (cp:1021-1032): with `empty_lines_in_values` an empty string
   is appended to the open option's list, but only when `comment_start is None` (a blank line, not a comment line), a section
   is open, `optname` is truthy and `cursect[optname] is not None`. Then `continue`. **Consequence**: Klipper has already cut
   every line at the first `#` (cf:213-215), so a tab-indented `# note` line reaches the parser as a bare tab, which is a BLANK
   line (`comment_start is None`) and adds an empty element to the open value; a tab-indented `; note` line is a comment line
   (`comment_start = 0`) and adds nothing. Run today: `g:`, tab-`# note`, tab-`body` gives `\n\nbody`; with `; note` gives `\nbody`.
4. Continuation (cp:1034-1039): `cur_indent_level` is the index of the first non-space (the regex `\S`, so the Unicode
   whitespace of `\s`; cp:1035-1036). It is a continuation when a section is open, `optname` is truthy and
   `cur_indent_level > indent_level`; the stripped `value` is appended. Otherwise `indent_level = cur_indent_level`.
5. Section header (cp:1040-1061): `SECTCRE.match(value)` on the STRIPPED value, pattern `\[(?P<header>.+)\]` with no end anchor
   and greedy `.+`: `[a] junk` has header `a`, `[b] c]` has header `b] c`; `[]` is not a header (needs one character); `[ ]` is
   header `' '`. A repeated section name with `strict=False` re-opens the section (cp:1045-1052; the `DuplicateSectionError`
   branch at :1049 needs `strict`). `sectname == 'DEFAULT'` opens `_defaults`. `optname = None` after a header.
6. No section yet (cp:1062-1064): `MissingSectionHeaderError(fpname, lineno, line)` is raised at once (not collected). Text:
   `File contains no section headers.\nfile: %r, line: %d\n%r` with the `%r` of the filename, the 1-based line number counted
   from the start of THIS buffer, and the `%r` of the unstripped line including its `\n`. Example run today:
   `File contains no section headers.\nfile: 'F', line: 1\n'x: 1\n'` (with the real newline escaped by `repr`).
7. Option line (cp:1065-1091): `OPTCRE` = `(?P<option>.*?)\s*(?P<vi>=|:)\s*(?P<value>.*)$` on the stripped value (cp:550-557,
   572). Match fails (no `=` or `:`): `_handle_error` (collect, keep going). Match with an EMPTY option name
   (`= v`): the error is collected too, **but the option is still stored under the name `''`** and the walk goes on
   (cp:1070-1072); the `ParsingError` is raised at the end of this `read_file` call. Run today: `[a]`, `= v`, `x: 1`, ` y`
   leaves `_sections['a'] == {'': 'v', 'x': '1\ny'}` and raises `ParsingError` with `[line  2]: '= v\n'`.
   `optname = optionxform(optname.rstrip())` (`str.lower`, cp:852-853; Python's full Unicode `lower`, see design D7).
   `strict` is False for Klipper, so a repeated option just overwrites and keeps its original position in the dict.
   The value is `[optval.strip()]`, a list that continuation and blank lines extend.
8. At the end (cp:1092-1096): `_join_multiline_values` runs in a `finally` (so even after an exception the lists are
   joined); an exception collected by `_handle_error` is raised after it.

`_handle_error` (cp:1116-1120): the first call creates `ParsingError(fpname)`; every call appends `(lineno, repr(line))`. Text
(cp:298-310): `Source contains parsing errors: %r` of the source, then for each record `\n\t[line %2d]: %s` (two-wide,
space-padded line number) with the `repr` of the raw line including its newline. Run today:
`Source contains parsing errors: 'F'\n\t[line  2]: 'novalue\n'\n\t[line  3]: '\tnext\n'` (a line after a valueless line is not a
continuation because `optname` is still None after the header).

`_join_multiline_values` (cp:1098-1114): `'\n'.join(val).rstrip()`. So trailing empty elements vanish and `x:` gives `''`.

`options(section)` (cp:656-664): a copy of the section's own dict (insertion order), then `opts.update(defaults)`, so own keys
first, then the DEFAULT keys not already present; raises `NoSectionError` for an unknown section. `has_option(section, option)`
(cp:855-867): empty or falsy section, or `'DEFAULT'`, looks only in the defaults; an unknown section is False; otherwise the
lower-cased option is in the section or in the defaults. Run today: with `[DEFAULT] z`, `[a] y, z`, `[b]`: `options('a') ==
['y','z']`, `options('b') == ['z']`, `has_option('', 'z')` True, `has_option('DEFAULT','y')` False, `has_option('nosec','z')`
False.

`write(fp)` (cp:883-901) and `_write_section` (cp:903-915): `[DEFAULT]` first, only when it has options; then every section in
insertion order. A section is `[name]\n`, each option `key + " = " + str(value).replace('\n', '\n\t') + '\n'`, then one blank
line `\n`. Run today: `'[DEFAULT]\nz = 1\n\n[a]\ny = 2\nz = 3\n\n[b]\n\n'`; value `l1\nl2\n\nl4` writes
`multi = l1\n\tl2\n\t\n\tl4\n`. Klipper's `build_config_string` (cf:158-161) strips the whole result.

`add_section(name)` (cp:635-648): `'DEFAULT'` raises `ValueError("Invalid section name: 'DEFAULT'")`; an existing name raises
`DuplicateSectionError` with text `Section 'a' already exists` (no source).

ConfigParser (save_variables) specifics. `strict=True` (the default of the class) makes the reader raise on the first repeat:
`DuplicateSectionError` text `While reading from %r [line %2d]: section %r already exists`; `DuplicateOptionError` text
`While reading from %r [line %2d]: option %r in section %r already exists` (cp:191-242). Run today:
`While reading from 'S' [line  3]: section 'a' already exists`. Both `%2d` pad the line number to two characters.
`BasicInterpolation` (cp:348-423, `MAX_INTERPOLATION_DEPTH = 10` at cp:164):

- `before_set` (cp:370-376): remove every `%%`, remove every `%(...)s` (regex `%\(([^)]+)\)s`); if a `%` is left raise
  `ValueError("invalid interpolation syntax in %r at position %d")`, the position being an index into the REDUCED string.
  `set` calls it only when `value` is truthy (cp:869-871). A `%%` value passes `set` and is written as
  written; on read it becomes a single `%`.
- `before_get` (cp:365-368, `_interpolate_some` cp:378-423): scans for `%`; `%%` gives `%`; `%(` needs the full `%(name)s` or
  raises `InterpolationSyntaxError(option, section, "bad interpolation variable reference %r")` with the rest of the text;
  any other `%x` raises `InterpolationSyntaxError(..., "'%' must be followed by '%' or '(', found: %r")` with the rest of
  the text; the name goes through `optionxform` and is looked up in the section map merged with the defaults; a missing
  name raises `InterpolationMissingOptionError` (text `Bad value substitution: option %r in section %r contains an
  interpolation key %r which is not a valid option name. Raw value: %r`); a referenced value containing `%` recurses with
  `depth + 1`, and `depth > 10` raises `InterpolationDepthError` (text `Recursion limit exceeded in value substitution:
  option %r in section %r contains an interpolation key which cannot be substituted in 10 steps. Raw value: %r`). The
  depth error needs a cycle or a chain longer than 10 references. Run today for each text with invented names: all as above.
  Every `InterpolationError.__str__` is the message in the `Error` base (cp:169-180).
- `items(section)` applies `before_get` to every value, DEFAULT keys included.

## N2 glob and fnmatch

`glob.glob(pathname)` (glob.py:13-29) is `list(iglob(...))` with `recursive=False`, `include_hidden=False`, `root_dir=None`.
`_iglob` (glob.py:60-99):

- Without magic (`has_magic` is `[*?[]` anywhere, glob.py:220-228): a non-empty basename yields the path if
  `os.path.lexists(path)`; an EMPTY basename (path ends with `/`) yields it only if `os.path.isdir`. Run today: `D/sub/` gives
  `['D/sub/']`; `D/f/` for a regular file `f` gives `[]`.
- With magic and no directory part: `_glob1` over the current directory (not used by Klipper: the include path is always joined
  with a dirname, but `dirname(source)` can be empty, giving a relative pattern).
- With magic: the directory part is expanded recursively if it has magic (`dironly=True`), else it is used literally. The basename
  then goes through `_glob1` (magic) or `_glob0` (literal: only a `lexists` test, glob.py:111-120; an empty basename tests
  `isdir`). Results are `os.path.join(dirname, name)`.
- `_glob1` (glob.py:105-109): list the directory (`_listdir` -> `_iterdir`, glob.py:142-177: `os.scandir`, any `OSError`, a
  non-directory included, silently lists NOTHING), then **P1 of the plan**: names starting with `.` are dropped only when the
  PATTERN does not start with `.` (`if include_hidden or not _ishidden(pattern): names = (x for x in names if include_hidden
  or not _ishidden(x))`, `_ishidden` = first character is `.`, glob.py:230-231). Then `fnmatch.filter(names, pattern)`. Run
  today with files `.b`, `.hid`, `-a`, `x.cfg` in a directory: `.*` gives `.b` and `.hid`; `[.]*` gives nothing; `*` gives `-a`
  and `x.cfg`. The plan's test name is `glob_hidden_rule_depends_on_pattern_dot`. (The plan and design cite `glob.py:126-130`;
  the lines are 105-109 in this interpreter's file.)
- The order is the order of `os.scandir`; Klipper sorts the whole result (cf:196) as plain Python strings, i.e. by code point:
  `-` (0x2D) before `.` (0x2E) before digits before uppercase before `_` before lowercase. Run today:
  `sorted(['-a','.b','a','B','_'])` is `['-a', '.b', 'B', '_', 'a']`.
- `**` is plain `*` without `recursive` (glob.py:73-80 only branches on `recursive`).
- A pattern ending in `/` with magic, `D/su*/`: directory part `D/su*` expanded with `dironly=True`, basename `''` goes to
  `_glob0` which tests `isdir` of each match and returns `['']`, so matches are `D/sub/` with the trailing slash; a regular file
  match is dropped. Run today: `D/su*/` gives `['D/sub/']`, `D/f*/` gives `[]`.

Klipper uses it as `glob.glob(os.path.join(dirname, include_spec))` and treats an empty result as an error only when the joined
string has no magic (cf:191-195), so the `has_magic` test covers the directory part too.

`fnmatch.translate(pat)` (fnmatch.py:74-185), every branch:

- `*`: consecutive stars collapse into one `STAR` marker (:87-90). `?` is `.` (:91-92). The whole result is wrapped as
  `(?s:...)\Z` (:185), so `.` matches newlines and the match is anchored at the end (`re.match` anchors the start).
- `[` (:93-145): `j` starts after `[`; skip one `!`; skip one `]` (so `[]a]` and `[!]]` have a literal `]`); scan to the next `]`;
  no closing bracket (:101-102) gives the escaped literal `\[` and the scan continues after the `[` (so `[]` is `\[\]` and
  `[!]` is `\[!\]`). Otherwise `stuff = pat[i:j]`. Without `-` only backslashes are doubled (:105-106). With `-`: split at each
  `-` that is not in the first position (:108-121; a trailing `-` is kept literally by `chunks[-1] += '-'`), **merge reversed
  ranges** from the end (:123-126: `if chunks[k-1][-1] > chunks[k][0]` then `chunks[k-1] = chunks[k-1][:-1] + chunks[k][1:]`
  and `del chunks[k]`), then escape `\` and `-` inside each chunk and join with `-` (:129-130). Set operations `& ~ |` are
  escaped (:132). An empty `stuff` gives `(?!)` (never matches, :134-136); `stuff == '!'` gives `.` (:137-139); a leading `!`
  becomes `^`; a leading `^` or `[` is escaped with a backslash (:141-144).
- Run today (translate output): `[!a]` -> `(?s:[^a])\Z`; `[]a]` -> `(?s:[]a])\Z`; `[z-a]` -> `(?s:(?!))\Z`; `[!z-a]` ->
  `(?s:.)\Z` (the merge leaves `!`, so the `.` branch IS reachable this way, not through `[!]`); `[b-a]c` ->
  `(?s:(?!)c)\Z`; `[a-c-e]` -> `(?s:[a-c\-e])\Z`; `[a&&b]` -> `(?s:[a\&\&b])\Z`; `[^a]` -> `(?s:[\^a])\Z`; `[[]` -> `(?s:[\[])\Z`;
  `[a-]` -> `(?s:[a\-])\Z`; `[a--]` -> `(?s:(?!))\Z`; `[--z]` -> `(?s:[\--z])\Z`; `a*b*c` -> `(?s:a(?>.*?b).*c)\Z`;
  `**` -> `(?s:.*)\Z`; `*.cfg` -> `(?s:.*\.cfg)\Z`. Literal characters go through `re.escape`.
- Matching semantics to clone: the atomic group `(?>.*?fixed)` for interior stars means "the first occurrence of the fixed
  piece, no backtracking" (:159-183), which is why `a*b*c` is not the same as a backtracking glob. The C++ matcher must
  implement exactly this (the plan's Task 6 fuzzes it against CPython).
- `filter` normalises with `os.path.normcase`, a no-op on POSIX (:51, :53-57).

## N3 posixpath

`posixpath.py` of this interpreter. `join(a, *p)` (:71-93): a component starting with `/` replaces everything before it; an
empty or `/`-terminated `path` is concatenated without adding a separator; an empty last part gives a trailing `/`. Run
today: `join('/d', '/x')` is `/x`, `join('/d', '')` is `/d/`, `join('/d/', 'x')` is `/d/x`.
`split(p)` (:100-110): `i = p.rfind('/') + 1`, head `p[:i]`, tail `p[i:]`; head loses trailing slashes unless it consists only of slashes. Run today:
`split('/a/b/')` is `('/a/b', '')`, `split('//x')` is `('//', 'x')`. `dirname(p)` (:179-186) is the same head: `dirname('///')` is
`///`, `dirname('a')` is `''`.
`abspath` (:413-422): relative paths are joined to the cwd, then `normpath`. `normpath` is the C function `_path_normpath` (:371-410),
purely lexical: **exactly two leading slashes are kept**, one or three or more collapse to one; `..` at the root disappears; the
empty result is `.`. Run today: `//a/../..` -> `//`; `///a` -> `/a`; `//a//b/./c/..` -> `//a/b`; `/..` -> `/`; `/../a` -> `/a`;
`a/..` -> `.`; `''` -> `.`; `//` -> `//`; `/a/b/` -> `/a/b`; `a//b/../../..` -> `..`; `//..` -> `//`; `////..//x` -> `/x`.
Klipper uses `abspath(filename)` only as the key of the recursion check (cf:203-206, `visited` holds the abspath while the file
and its includes are being parsed, and `remove` on the way out, so a diamond is legal and a cycle raises). It never uses the
normalised path to open files (P6 of the plan; `glob.glob` and `open` get the string as joined, `..` and all).

## N4 pins and board_pins

`pins.py` (the numbers are lines of the pinned file). Everything raises `pins.error` (:8-9, plain `Exception`, not `configparser.Error`).

`PinResolver` (:18-53), one per chip (`register_chip` :131):

- `reserve_pin(pin, name)` (:24-28): `Pin %s reserved for %s - can't reserve for %s` (pin, old name, new name) when `pin` is
  reserved for a different name; the same name twice is fine.
- `alias_pin(alias, pin)` (:29-40), checks in this order: (1) `Alias %s mapped to %s - can't alias to %s` (alias, existing
  target, new pin) when `alias` already maps to a different value, comparing BEFORE the validation and before the
  chain resolution of `pin`; (2) `Invalid pin alias '%s'\n` (note the trailing newline in the text) when `pin` contains any of
  `^ ~ ! :` or any whitespace (`''.join(pin.split()) != pin`); (3) if `pin` is itself an alias key it is replaced by its
  target (forward resolution); (4) `aliases[alias] = pin`; (5) back-propagation: every existing alias whose target equals `alias`
  is re-pointed to `pin`. So the final map is fully flattened whatever the order of definition.
- `update_command(cmd)` (:41-53): `re_pin = (?P<prefix>[ _]pin=)(?P<name>[^ ]*)`. For each match: `pin_id = aliases.get(name, name)`;
  `active_pins.setdefault(pin_id, name)`: if the name differs from the first spelling used for that pin and
  `validate_aliases` (True from `register_chip`) is set: `pin %s is an alias for %s` (name, first spelling); then if `pin_id` is
  reserved: `pin %s is reserved for %s` (name as written, reserving name). The replacement is `prefix + str(pin_id)`. The
  first-spelling record is made BEFORE the reserved check, so a reserved-pin error still records the spelling.

`PrinterPins` (:60-135):

- `parse_pin(pin_desc, can_invert, can_pullup)` (:67-95): strip; if `can_pullup` and it starts with `^` or `~`, pullup is 1 (`^`)
  or -1 (`~`) and the rest is stripped; then if `can_invert` and it starts with `!`, invert 1 and the rest is stripped (so the
  ORDER is pullup first, then invert: `!^x` is an invalid description, `^!x` is valid). No `:` means chip `mcu`; otherwise
  `desc.split(':', 1)` with both halves stripped. Checks: `Unknown pin chip name '%s'` (:83, the chip name checked FIRST);
  then `Invalid pin description '%s'\nFormat is: %s[chip_name:] pin_name` (:90-92) when `pin` contains any of `^ ~ ! :` or
  whitespace; `pin_desc` in the text is the ORIGINAL argument, and the format part is built from the flags: `[^~] ` if
  `can_pullup`, then `[!] ` if `can_invert`.
- `lookup_pin(pin_desc, can_invert, can_pullup, share_type)` (:96-113): `share_name = "%s:%s" % (chip_name, pin)` as WRITTEN (no alias
  resolution, so the alias and its target are two different keys; the alias clash is found later by `update_command`). If
  already active: allowed when in `allow_multi_use_pins`; else with no `share_type`, or a different one:
  `pin %s used multiple times in config` (the bare pin, no chip); else a polarity mismatch is `Shared pin %s must have same
  polarity`; returns the FIRST pin_params (shared object). Otherwise it registers.
- `setup_pin(pin_type, pin_desc)` (:114-118): `can_invert` for `endstop`, `digital_out`, `pwm`; `can_pullup` only for `endstop`.
- `get_pin_resolver(chip)`: `Unknown chip name '%s'` (:124). `register_chip`: `Duplicate chip name '%s'` (:129); chip names are stripped.
- `allow_multi_use_pin` (:132-135) parses with no flags.

`board_pins.py` (:7-27): `mcu_names = config.getlist('mcu', ('mcu',))` (default is the TUPLE `('mcu',)`, comma separated); one
resolver per name, each looked up through `get_pin_resolver` (so an unknown chip is `Unknown chip name '%s'`); options are
`["aliases"] + get_prefix_options("aliases_")` in the section's option order (prefix match on the lower-cased option names);
each is read with `getlists(opt, seps=('=', ','), count=2)`: required (no default), so a missing `aliases` is `Option 'aliases'
in section '...' must be specified`. `getlists` (cf:87-106): with two separators the outer split is on `seps[1]` = `,`
(`pos = len(seps) - 1`), every part stripped, EMPTY parts dropped (`if p`, cf:97), each part then split on `=` into
elements that must number exactly 2 (`Option '%s' in section '%s' must have %d elements`, cf:100-101); a blank value gives `()`.
A value `<...>` (starts `<`, ends `>`) is `reserve_pin(name, value)` for every resolver, anything else `alias_pin(name, value)`.
Blank and comment lines inside a multi-line `aliases` value: comments are cut by Klipper before the parser sees them, a
blank line inside the value is kept as an empty element of the joined value, i.e. an empty line in the text, which `getlists`
drops after `split(',')`; a line without a comma after the previous one simply continues the text up to the `\n`, so
`a=b\nc=d` (newline instead of comma) is ONE part `a=b\nc=d` -> split on `=` gives three elements and the `must have 2 elements`
error. (Run the pairs through the real `getlists` in the Task 11 vectors; this paragraph is the reading, the vectors are
the proof.)

## N5 mcu and stepper

- `mcu.py:555-556`: the object name of `[mcu X]` is `config.get_name()[4:]` when it starts with `mcu ` (so a chip named `X`);
  plain `[mcu]` stays `mcu`. `add_printer_objects` (mcu.py:1013-1020) builds `MCU` for `config.getsection('mcu')` (which raises
  nothing if absent here: `getsection` is lazy; the MCU constructor's `config.get('serial')` is the first read) and for every
  `get_prefix_sections('mcu ')`.
- `mcu.py:562-572`: `canbus_uuid` is read first (default None); with it, `canbus_interface` defaults to `can0` and `serial` and
  `baud` are never read; without it `serial` is required, and `baud` is read (`getint('baud', 250000, minval=2400)`) only when the
  serial path does NOT start with `/dev/rpmsg_` or `/tmp/klipper_host_`. `restart_method` is read only when `baud` is non-zero.
  `register_chip(self._name, self)` at :586.
- `mcu.py:682-687` (`_send_config`): every config, restart and init command of the mcu goes through `pin_resolver.update_command`,
  i.e. alias resolution, the alias-spelling check and the reserved check happen here, at config send time, not at `lookup_pin`.
- `mcu.py:709-716`: a `msgproto.enumeration_error` whose enum name is `pin` becomes `config_error("Pin '%s' is not a valid pin
  name on mcu '%s'" % (value, mcu name))`; any other enumeration error propagates.
- `mcu.py:799-805`: `RESERVE_PINS_*` constants of the dictionary reserve pins at connect: for every comma-separated pin, `reserve_pin(pin,
  cname[13:])`.
- `msgproto.py:87-92`: `Unknown value '%s' in enumeration '%s'` is the text of the enumeration error itself (value first, enum name second).
- `stepper.py:243-245` (design U6, settled): step and dir pins use `ppins.lookup_pin(pin, can_invert=True)`, no `share_type`.
  A pin that was already looked up (any use) is `pin %s used multiple times in config`. `stepper.py:376-409`
  (`PrinterRail.add_extra_stepper`): the first stepper of a rail calls it from `__init__` (:307). The logic: if the rail already has endstops and this section has no `endstop_pin`, the stepper joins
  the primary endstop (:379-382); else `endstop_pin` is required, `parse_pin(endstop_pin, True, True)` normalises to
  `chip_name:pin` (:386-388, flags dropped), and `endstop_map` (one dict per rail, :306) holds one `ppins.setup_pin('endstop', ...)` per
  normalised name (:390-398). A second stepper of the same rail naming the same normalised pin reuses it and, if its invert or
  pullup differ from the first registration, raises `Pinter rail %s shared endstop pin %s must specify the same pullup/invert
  settings` (:405-408; `Pinter` is Klipper's spelling). A pin shared between two different rails, or between an endstop and any
  other function, fails in `lookup_pin` with `pin %s used multiple times in config`.
- `stepper.py:299-361`: `PrinterRail` reads, after the primary stepper: `position_endstop` (default or required), then (with
  `need_position_minmax`) `position_min` default 0 and `position_max` required above `position_min`, the range check
  `position_endstop in section '%s' must be between position_min and position_max`, `homing_speed` (default 5.0, above 0),
  `second_homing_speed`, `homing_retract_speed`, `homing_retract_dist`, `homing_positive_dir` with its two config errors.

## N6 save_variables

`save_variables.py:9-61`.

- `__init__` (:10-22): `filename = os.path.expanduser(config.get('filename'))`; if the path does not exist an EMPTY file is created
  with `open(filename, 'w')` (:15-16); then `loadVariables()`. A `command_error` from the load is re-raised as `config.error(str(e))`.
  So the file always exists after the constructor; a missing file never reaches `read`. (`ConfigParser.read` of a missing file
  is silent: returns `[]`, `has_section('Variables')` False, run today; the reading is done with the locale encoding, `open(f)`
  without `encoding=`, so `-X utf8` and a UTF-8 locale are the baseline, a non-UTF-8 file raises `UnicodeDecodeError`, which the bare `except` turns into the load
  error.)
- `loadVariables` (:23-35): a fresh `configparser.ConfigParser()`; `read(filename)`; if `has_section('Variables')`, for each `(name, val)`
  of `items('Variables')` (so interpolation runs, DEFAULT keys are included, names are lower-cased) `allvars[name] = ast.literal_eval(val)`.
  **Everything** inside the `try` (:26-34) is caught by a bare `except`: `msg = "Unable to parse existing variable file"` is
  logged and raised as `command_error(msg)`. Duplicate keys or sections (strict), a missing section header, interpolation errors,
  a literal that does not evaluate (SyntaxError, ValueError), a decoding error: all the same text. `self.allVariables = allvars`
  is assigned only on success (:35).
- `cmd_SAVE_VARIABLE` (:37-59): `VARIABLE` and `VALUE` are required `gcmd.get`; **only `ValueError`** around `ast.literal_eval` becomes
  `gcmd.error("Unable to parse '%s' as a literal" % (value,))` (:40-43). A `SyntaxError` (run today: `1 +`, `[1,2`, `1;2`, the empty
  string) is NOT caught (P5 of the plan): `gcode.py:217-223` turns it into `Internal error on command:"SAVE_VARIABLE"` and
  `invoke_shutdown`. Run today: `foo` and `a%b` give ValueError (a gcmd error), `'%'`, `{1:2}`, `(1,)`, `0x1F`, `1_0`, `-5`, `+5`, `1+2j`,
  `None` evaluate.
- Write (:44-58): `newvars = dict(self.allVariables)`, `newvars[varname] = value` (the name as given, any case), then a NEW
  `ConfigParser()`, `add_section('Variables')`, and for `name, val in sorted(newvars.items())` (sorted by the original names,
  uppercase before lowercase) `varfile.set('Variables', name, repr(val))`. `set` lower-cases the name, so two names that differ
  only in case collide and the LAST in sorted order wins (run today: `{'A': 1, 'a': 2}` writes `a = 2`). `set` runs
  `before_set` (N1): a `repr` containing a bare `%` raises `ValueError` OUTSIDE the `try` (:50), so it is an internal error and a
  shutdown (fact 15 of the design); `%%` is accepted and turns into `%` after the reload. Then `open(filename, 'w')` and `varfile.write(f)`:
  any exception is `gcmd.error("Unable to save variable")`. Output format (run today): `[Variables]\nname = repr\n...\n\n`, and with
  no variables `[Variables]\n\n`. Names with `=` or `:` or a newline or an empty name round-trip badly (`a=b` writes `a=b = 1`
  and reads back as `a` = `b = 1`; a name with a newline or the empty name makes the NEXT load a `ParsingError`, so the
  write succeeds and the reload at :59 raises `command_error("Unable to parse existing variable file")` from inside the command); a
  leading space in the name is stripped on read.
- After a successful write `loadVariables()` runs again (:59): `allVariables` then holds lower-case names with the values as
  `literal_eval` of the interpolated text. A value that fails its own re-read (`%%` -> `%` changes a string) is reproduced by
  the vectors, not fixed.
- `get_status`: `{'variables': allVariables}`.

## N7 save and autosave

`configfile.py:239-409`.

- `AUTOSAVE_HEADER` (:239-243) is `"\n#*# <---------------------- SAVE_CONFIG ---------------------->\n#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.\n#*#\n"`: it STARTS with a newline.
- `_find_autosave_data(data)` (:254-276). `pos = data.find(HEADER)`; found: `regular_data = data[:pos]` and `autosave_data =
  data[pos + len(HEADER):].strip()`. Then: if `"\n#*# " in regular_data` or `autosave_data.find(HEADER) >= 0` log
  `Can't read autosave from config file - autosave state corrupted` and return `(data, "")` (the WHOLE text is regular, the
  block empty). Else each line of `autosave_data.split('\n')` must start with `#*#` and, when it has at least 4 characters, start
  with `#*# ` -- unless `autosave_data` is empty: otherwise log `... - modifications after header` and return `(data, "")`.
  Success returns `(regular_data, "\n".join([""] + [line[4:] for lines] + [""]))`.
  The four outcomes, run today with invented text:
  1. No header, no `"\n#*# "`: `(data, "\n\n")`, a truthy two-newline string (the design's fact 8). The same for a header followed by
     nothing (`autosave_data` empty: the loop runs once over `''`, `out` is `["", "", ""]` -> `"\n\n"`).
  2. Header and a clean block of `#*# ` lines: `(regular, "\n" + text with 4 characters removed per line + "\n")`, e.g. `\n[b]\ny = 2\n`.
  3. Corrupt, case A: no header but `"\n#*# "` anywhere (`[a]` newline `#*# stray`), or the header on line 1 (no leading
     newline, so it is not found, and its own `#*# ` lines trigger the same test): `(data, "")` with the `autosave state corrupted` warning.
  4. Corrupt, case B: a line after the header that is not a `#*#` line: `(data, "")` with `modifications after header` (the text is
     `data`, so the header and block are then PART of the regular text and are cut by the reader's `#` rule, which is why the config
     still loads).
  Quirk found today: a SECOND header directly after the first is not detected as a duplicate, because `strip()` removes its leading
  newline before `autosave_data.find(HEADER)`; its lines all start with `#*# ` so they are accepted as block text, and the result
  contains the header text without the `#*# ` prefix (`<---...SAVE_CONFIG...--->` as a line), which the parser then rejects as a
  line without a section header.
- `_strip_duplicates(data, fileconfig)` (:277-300): `comment_r = [#;].*$` and `value_r = [^A-Za-z0-9_].*$` (:277-278). For each line, `pruned =
  comment_r.sub('', line).rstrip()` (the `;` is cut ANYWHERE here, unlike the reader); empty -> skip; leading whitespace ->
  a continuation: commented out (`'#' + line`) if the previous option was a duplicate; else `is_dup_field = False`; a line starting
  `[` sets `section = pruned[1:-1].strip()` (so `[ ]` gives `''`, and `has_option('', f)` is the DEFAULT lookup, N1); otherwise
  `field = value_r.sub('', pruned)` (everything from the first character outside `[A-Za-z0-9_]`, so `my-opt` becomes `my`, and
  `x: 1;2` becomes `x`) and a line is commented out when `fileconfig.has_option(section, field)`. Run today (with `[DEFAULT] foo`, `[s] bar`):
  `[ ]`,`foo: 9`,`baz: 1`,`[s]`,`bar: 3`,`my-opt: 4`, two-space `cont`, `[s2]`, `x: 1;2` gives `foo: 9` and `bar: 3`
  commented, the rest untouched.
- `load_main_config` (:301-313): read the file (`read_config_file`: any failure is `Unable to open config file %s`, text with the
  `%s` of the filename; `\r\n` replaced by `\n`, universal newlines already turned lone `\r` into `\n`), `_find_autosave_data`,
  `build_fileconfig_with_includes(regular_data, filename)`, `_strip_duplicates(autosave, regular_fileconfig)`, `build_fileconfig(autosave,
  filename)` (so an error inside the block names the TOP file), then `append_fileconfig(regular_fileconfig, autosave, '*AUTOSAVE*')`
  (the merge: the block's options override; this call's errors name `*AUTOSAVE*`). Returns `(merged, autosave-only)`.
- `set` (:317-330): add the section if missing, `str(value)`, `fileconfig.set`, pending bookkeeping (a copy of the dict each time),
  `save_config_pending = True`. Option names are lower-cased by `set`; the pending dict keeps the name as the caller wrote it.
  `remove_section` (:331-343).
- `_disallow_include_conflicts` (:344-350): for every section and option of the AUTOSAVE config, if the regular config of the NEW
  text has the option, raise `printer.command_error` `SAVE_CONFIG section '%s' option '%s' conflicts with included value`.
- `cmd_SAVE_CONFIG` (:352-409), in the order of its checks:
  1. `if not self.fileconfig.sections(): return` (silent no-op).
  2. Block text: `build_config_string(self.fileconfig)` (written config, stripped), each line `('#*# ' + l).strip()` (empty lines become
     `#*#`, trailing spaces vanish), the header minus its trailing newline inserted at index 0 after a leading `\n`, one empty
     element appended (final newline).
  3. Read the existing file; on `error`: `gcmd.error("Unable to read existing config on SAVE_CONFIG")`.
  4. `_find_autosave_data`, then `_strip_duplicates(regular_data, self.fileconfig)` (the STORED autosave config), then `data =
     regular_data.rstrip() + autosave_data`.
  5. `_find_autosave_data(data)` again; empty `new_autosave_data` (the old text had a corrupt marker): `gcmd.error("Existing config
     autosave is corrupted. Can't complete SAVE_CONFIG")`.
  6. `build_fileconfig_with_includes(new_regular_data, cfgname)`; on `error`: `gcmd.error("Unable to parse existing config on SAVE_CONFIG")`
     (only `configparser.Error` and its subclasses; including a missing include).
  7. `_disallow_include_conflicts` (the conflict text above).
  8. Names: `datestr = time.strftime("-%Y%m%d_%H%M%S")`; backup `cfgname + datestr` and temp `cfgname + "_autosave"`; if the name ends in
     `.cfg`: backup `cfgname[:-4] + datestr + ".cfg"` and temp `cfgname[:-4] + "_autosave.cfg"`.
  9. Write temp, `rename(cfgname, backup)`, `rename(temp, cfgname)`; any exception: `gcmd.error("Unable to write config file during SAVE_CONFIG")`.
     Then `request_restart('restart')`.
- Which texts come from `gcmd.error`: the four above (read, corrupted, parse, write) and, through `printer.command_error`, the conflict text.
  `gcmd.error` and `printer.command_error` are the same class, `gcode.CommandError` (gcode.py:8-14, klippy.py:27).

## N8 Klipper start order

`klippy.py:90-127` (`load_object`, `_read_config`) and `configfile.py:416-459,482-533`.

- `_read_config` (klippy.py:114-127): `PrinterConfig(printer)` registered as `configfile` (:115); `read_main_config()` (cf:482-489:
  `load_main_config`, then `start_access_tracking(autosave_fileconfig)`, then `ConfigWrapper(..., 'printer')`, then `_build_status_config`,
  which reads EVERY option of every section with `get(note_valid=False)` so it is recorded in no tracker); `pins` then `mcu`
  `add_printer_objects` (:120-121); every section in `config.get_prefix_sections('')` order (first appearance, `[DEFAULT]`
  excluded) goes through `load_object(config, name, None)` (:122-123); then `toolhead` (:124-125); then `check_unused_options` (:127).
- `load_object` (klippy.py:90-113): an already registered section is returned; `module_parts = section.split()`, `module_name = module_parts[0]`
  (:93-94); the module must exist as `extras/<name>.py` or `extras/<name>/__init__.py`, else, with the default `None` given by `_read_config`,
  it silently returns (:99-101). With a space in the name `load_config_prefix`, else `load_config`; absent: silently skipped (:108-111).
- **The `[ ]` IndexError**: a section named by whitespace only is legal (N1 step 5). The merged read keeps it (run today: sections `[' ', 'a']`).
  `' '.split()[0]` raises `IndexError: list index out of range` at klippy.py:94; it is not a `config_error`, so `_connect` (klippy.py:128-)
  reaches `except Exception` (:154-157) and the state message is `Internal error during connect: list index out of range` plus the
  restart message. The design's amendment (R26) records the loader's class `section.no-module-name` with that text.
- `check_unused` (cf:430-451): valid sections are the registered objects (`lookup_objects`) plus every section named in the access tracker;
  for each section of the fileconfig IN ORDER, `section = section_name.lower()` must be valid (`Section '%s' is not a valid config section`,
  the LOWER-CASED name in the text); then for each option of `fileconfig.options(section_name)` (own options, then DEFAULT
  keys not present) `option.lower()` must be in `access_tracking` after merging `autosave_options`
  (`Option '%s' is not valid in section '%s'`, option first). Then `_build_status_settings` from the original tracker (without the
  autosave items; dict insertion order = first access) and both dicts are cleared. `autosave_options` keys are lower-cased
  (cf:426-427). `get_status` returns `{'settings': status_settings}` (cf:457-458).
- Access tracking (cf:29-60): a getter on a missing option with a non-sentinel default records `(section.lower(), option.lower())` ->
  the DEFAULT OBJECT, unless the default is None or `note_valid` is False; a present option records the parsed value BEFORE
  the bound checks; the bound texts (cf:49-59) use `%s` of the bound as the caller wrote it.

## N9 Configurator output

Rows of the design's table of facts (section 2) re-run on the laptop interpreter, 2026-12-01, with the pinned `configfile.py` over the
Configurator's `baseline` and `owner` outputs plus the pinned tree (a scratch copy of the layout of `stage2-groundwork/configurator/check.py`).

| Row | Result | Detail |
|---|---|---|
| 1 | confirmed | `[a]` CR `x: 1` CR `y: 2` CR loads as section `a`, `x`=`1`, `y`=`2` (universal newlines) |
| 2 | confirmed | 29 code points, `isspace` and `not strip()` agree on all code points |
| 7 | confirmed | baseline: `build_config_string` is 215,923 bytes; re-parse gives the same 587 triples in the same order |
| 8 | confirmed | four outcomes in N7 |
| 9 | confirmed | header literal at cf:239-243 begins with `\n`; a header on line 1 is not found (N7) |
| 10 | **corrected** | indented `[include x]` right after an OPTION line is a continuation of that value, not a section (N1 step 4); after a header or blank it is a section named `include x`; `[include]` is a section `include`; `[include<TAB>x]` a section `include\tx`; `[include  x ]` is an include |
| 11 | confirmed | `[a] junk` is header `a`; `[b] c]` is header `b] c` |
| 12 | confirmed | text `File contains no section headers.\nfile: '<including file>', line: 1\n'x: 1\n'` for an option line right after an include |
| 13 | confirmed | `x: 1;2` keeps `1;2`; `y: 1 ;2` gives `1` |
| 14 | confirmed | tab-`#` line adds an empty line to the value (`\n\nbody`); tab-`;` adds none (`\nbody`) |
| 15 | confirmed, lines corrected | handler at gcode.py:213-223, not 218-223; and `SyntaxError` is also uncaught (P5) |
| 28 | confirmed | `gcode_macro.py:130-168`; first check is the illegal-whitespace name error, then `gcode`, `rename_existing`, `description`, then `variable_*` |

Re-measured numbers (the pinned `configfile.py` over each Configurator output with the pinned tree; the committed record is the counts
only):

| | baseline | owner |
|---|---|---|
| files read (distinct) | 23 (23) | 23 (23) |
| bytes of the 23 files | 269,435 | 269,419 |
| sections (distinct) | 236 | 236 |
| options (`options_total` of `*.klipper-check.json`) | 587 | 586 |
| section kinds (first word) | 37 | 37 |
| `gcode_macro` / `delayed_gcode` | 189 / 5 | 189 / 5 |
| merged value bytes | 192,671 | 192,663 |
| of which `gcode` values | 184,679 | 184,679 |
| longest source line (bytes) | 486 | 486 |
| largest file (bytes) | 60,034 | 60,034 |
| include chain depth (nested `_parse_config`) | 4 | 4 |

`options_total` of `baseline.klipper-check.json` is 587 and of `owner.klipper-check.json` 586 (sections_distinct 236 and
section_headers_read 272 in both), equal to the re-measurement. Every number the design quotes is confirmed; only the table row 10
needed a correction.
