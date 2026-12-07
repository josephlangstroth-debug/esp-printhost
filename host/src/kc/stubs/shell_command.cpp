// SPDX-License-Identifier: GPL-3.0-only
// gcode_shell_command (R/gcode_shell_command.py:13-27; F2c 3.6, 6.1): a stub that replays the three reads of the constructor and registers
// RUN_SHELL_COMMAND for the first section. Execution is a shell (plan 4).
#include "../misc/shell.h"
#include <ph/kc/hostenv.h>
#include <ph/kc/printer.h>
#include <ph/kc/stubs.h>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {
namespace {

class ShellCommand : public Module {
public:
    static constexpr const char* kLabel = "ShellCommand";
    const char* class_label() const override { return kLabel; }
};

// the last word of the section name (get_name().split()[-1])
std::string last_word(const std::string& name) {
    std::istringstream in(name);
    std::string w, last;
    while (in >> w) last = w;
    return last;
}

ModulePtr finish_shell_command(Printer& printer, Config& config, const std::map<std::string, PyVal>& results) {
    // os.path.expanduser on the command; the shlex split has no recorded effect and is not ported (as-built note)
    (void)printer.env().expanduser(as_str(results.at("command")));
    printer.gcode().register_mux_command("RUN_SHELL_COMMAND", "CMD", last_word(config.get_name()),
                                         shell_handler("ShellCommand.cmd_RUN_SHELL_COMMAND", 4), "Run a linux shell command");
    return std::make_shared<ShellCommand>();
}

StubSpec shell_command_spec() {
    StubRead command{};
    command.option = "command";
    command.kind = ReadKind::Get;
    StubRead timeout{};
    timeout.option = "timeout";
    timeout.kind = ReadKind::GetFloat;
    timeout.dflt = PyVal::real(2.0);
    timeout.above = PyNum::real(0.0);
    StubRead verbose{};
    verbose.option = "verbose";
    verbose.kind = ReadKind::GetBoolean;
    verbose.dflt = PyVal::boolean(true);
    return StubSpec{"gcode_shell_command", "stub", UnitStatus::Stub, {command, timeout, verbose}, &finish_shell_command};
}

}  // namespace

ModulePtr make_shell_command(Printer& printer, Config& config) {
    static const StubSpec spec = shell_command_spec();
    return replay_stub(spec, printer, config);
}

}  // namespace ph::kc
