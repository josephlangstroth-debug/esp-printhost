// SPDX-License-Identifier: GPL-3.0-only
// [ratos_homing] (R/ratos_homing.py:13-24; F2c 3.1): the constructor in the order of the Python, including the take-over of G28; the command body is a shell.
#include "shell.h"
#include <ph/kc/config.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_misc.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/gcode_macro.h>
#include <algorithm>
#include <cctype>
#include <memory>
#include <optional>
#include <string>

namespace ph::kc {
namespace {

class RatOSHoming : public Module {
public:
    RatOSHoming(Printer& printer, Config& config) {
        z_hop_ = as_real(config.getfloat("z_hop", PyVal::real(0.0)));
        z_hop_speed_ = as_real(config.getfloat("z_hop_speed", PyVal::real(15.0), {}, {}, PyNum::real(0.0)));
        axes_ = as_str(config.get("axes", PyVal::str("XYZ")));
        std::transform(axes_.begin(), axes_.end(), axes_.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        std::shared_ptr<PrinterGCodeMacro> gcode_macro = printer.load_as<PrinterGCodeMacro>(config, "gcode_macro", lbl::RatOSHomingInit);
        gcode_macro->load_template(config, "gcode");
        printer.load_object(config, "homing", Printer::OnMissing::Raise, lbl::RatOSHomingInit);
        GCodeDispatch& gcode = printer.gcode();
        prev_g28_ = gcode.take_command("G28");
        gcode.register_command("G28", lbl::RatOSHomingCmdG28, shell_handler(lbl::RatOSHomingCmdG28, 4));
    }
    const char* class_label() const override { return "RatOSHoming"; }
private:
    double z_hop_ = 0.0;
    double z_hop_speed_ = 15.0;
    std::string axes_;
    std::optional<ph::gc::Entry> prev_g28_;   // the handler that homing registered, for the recursive call of the body
};

}  // namespace

ModulePtr make_ratos_homing(Printer& printer, Config& config) { return std::make_shared<RatOSHoming>(printer, config); }

}  // namespace ph::kc
