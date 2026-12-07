// SPDX-License-Identifier: GPL-3.0-only
// [save_variables] (K/extras/save_variables.py:10-35; F2c 3.7): the constructor in the order of the Python: the required filename, expanduser, the file
// created when it is missing, loadVariables over its text, then the registration of SAVE_VARIABLE. The command body is a shell.
#include "save_variables.h"
#include "shell.h"
#include <ph/cfg/vfs.h>
#include <ph/kc/config.h>
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/hostenv.h>
#include <ph/kc/labels_misc.h>
#include <ph/kc/printer.h>
#include <memory>
#include <string>

namespace ph::kc {
namespace {

// the text of the OSError that open(path, "w") raises for a failed write (the writer reports a Vfs code)
std::string create_error_text(int code, const std::string& path) {
    switch (code) {
        case ph::cfg::kFsIsDir: return "[Errno 21] Is a directory: '" + path + "'";
        case ph::cfg::kFsExists: return "[Errno 17] File exists: '" + path + "'";
        case ph::cfg::kFsIo: return "[Errno 5] Input/output error: '" + path + "'";
        default: return "[Errno 2] No such file or directory: '" + path + "'";
    }
}

const char* const kParseFailure = "Unable to parse existing variable file";

}  // namespace

SaveVariables::SaveVariables(Printer& printer, Config& config) {
    filename_ = printer.env().expanduser(as_str(config.get("filename")));
    ph::cfg::Vfs& vfs = printer.env().vfs();
    // if not os.path.exists(self.filename): open(self.filename, "w").close(); a failing open is no command_error: it passes through
    if (vfs.stat(filename_) == ph::cfg::NodeKind::None) {
        const int rc = vfs.write_replace(filename_, "");
        if (rc != ph::cfg::kFsOk) throw KcError(create_error_text(rc, filename_));
    }
    // loadVariables: any failure (an unreadable file included) is the command_error that the constructor turns into config.error
    std::string text;
    if (vfs.read(filename_, text, 1 << 20) != ph::cfg::kFsOk) throw ConfigError(kParseFailure);
    ph::cfg::VarsRead r = ph::cfg::variables_read(text);
    if (!r.ok || r.host_refused) throw ConfigError(kParseFailure);
    variables_ = std::move(r.vars);
    printer.gcode().register_command("SAVE_VARIABLE", lbl::SaveVariablesCmdSAVEVARIABLE, shell_handler(lbl::SaveVariablesCmdSAVEVARIABLE, 4), false,
                                     "Save arbitrary variables to disk");
}

ModulePtr make_save_variables(Printer& printer, Config& config) { return std::make_shared<SaveVariables>(printer, config); }

}  // namespace ph::kc
