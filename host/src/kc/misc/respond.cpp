// SPDX-License-Identifier: GPL-3.0-only
// [respond] (K/extras/respond.py:15-28; F2c 3.11): the constructor reads default_type (a choice: the key is recorded, the prefix is returned) and
// default_prefix, and registers M118 and RESPOND in the base table too (when_not_ready); both bodies are shells.
#include "shell.h"
#include <ph/kc/config.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_misc.h>
#include <ph/kc/printer.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {
namespace {

class HostResponder : public Module {
public:
    HostResponder(Printer& printer, Config& config) {
        // respond_types (respond.py:7-11)
        const std::vector<std::pair<PyVal, PyVal>> respond_types = {
            {PyVal::str("echo"), PyVal::str("echo:")}, {PyVal::str("command"), PyVal::str("//")}, {PyVal::str("error"), PyVal::str("!!")}};
        const PyVal choice = config.getchoice("default_type", respond_types, PyVal::str("echo"));
        default_prefix_ = as_str(config.get("default_prefix", choice));
        GCodeDispatch& gcode = printer.gcode();
        gcode.register_command("M118", lbl::HostResponderCmdM118, shell_handler(lbl::HostResponderCmdM118, 4), true);
        gcode.register_command("RESPOND", lbl::HostResponderCmdRESPOND, shell_handler(lbl::HostResponderCmdRESPOND, 4), true,
                               "Echo the message prepended with a prefix");
    }
    const char* class_label() const override { return "HostResponder"; }
private:
    std::string default_prefix_;   // used by the bodies of plan 4
};

}  // namespace

ModulePtr make_respond(Printer& printer, Config& config) { return std::make_shared<HostResponder>(printer, config); }

}  // namespace ph::kc
