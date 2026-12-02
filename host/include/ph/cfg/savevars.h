// SPDX-License-Identifier: GPL-3.0-only
// [save_variables]: loadVariables and the body of cmd_SAVE_VARIABLE (Klipper klippy/extras/save_variables.py:23-59, pinned) over the
// text of the variables file. No file I/O here; the phase 3 command reads and writes the file.
// Values are the macro engine's `jinja::value`, as ph::gc::py_literal_eval returns them.
#pragma once
#include <kjinja/kjinja.h>

#include <string>
#include <string_view>
#include <vector>

namespace ph::cfg {

struct VarEntry {
    std::string name;
    jinja::value value;
};

struct VarsRead {
    bool ok = false;
    std::vector<VarEntry> vars;  // in the order of ConfigParser.items('Variables'): [DEFAULT] options first, then the section's own
    // A byte >= 0x80 in a section or option name, or in the name of a "%(name)s" reference, was seen. Python lower-cases such names with
    // Unicode rules and this port with ASCII rules only, so the verdict may differ from Klipper's: the result is not comparable.
    bool host_refused = false;
};

// loadVariables (save_variables.py:23-35) over the file TEXT (a missing file is the empty text: ConfigParser.read ignores it).
// Text mode: invalid UTF-8 is a failure (the UnicodeDecodeError reaches the bare except), '\r\n' and lone '\r' become '\n'.
// A strict configparser.ConfigParser() with BasicInterpolation; no section 'Variables' is ok and empty; each item of the section goes
// through interp_before_get and py_literal_eval; any failure is ok=false (Klipper: "Unable to parse existing variable file").
VarsRead variables_read(std::string_view file_text);

enum class SaveVarCode { Ok, LiteralRejected, SetValueError, ReloadFailed, HostRefusedName };

struct SaveVarResult {
    SaveVarCode code = SaveVarCode::Ok;
    std::string file_text;       // the text Klipper would write (Ok and ReloadFailed)
    std::vector<VarEntry> vars;  // allVariables after the reload (Ok)
    std::string message;         // Klipper's text where it has one
};

// cmd_SAVE_VARIABLE (save_variables.py:37-59) without the file write: literal_eval(value_text); newvars = copy of `current` with
// newvars[varname] = value (a dictionary keyed by the exact name); sorted by name (byte order); each pair through `set` (name
// lower-cased by optionxform, repr(value) through interp_before_set_ok, a later pair with the same lower-cased name replaces the earlier
// one in its position); "[Variables]\nname = repr\n...\n\n"; then variables_read over that text.
// LiteralRejected: Python raises ValueError (a command error) or SyntaxError (an internal error and a shutdown, P5); the host does not
// tell them apart (deviation V1) and the command turns both into a command error. SetValueError: Python's `set` raised ValueError
// outside the try: an internal error and a shutdown there, nothing is written. ReloadFailed: the file was written and loading it
// fails. HostRefusedName: a name with a byte >= 0x80 (Python's lower() is not reproduced).
SaveVarResult variables_save(const std::vector<VarEntry>& current, std::string_view varname, std::string_view value_text);

}  // namespace ph::cfg
