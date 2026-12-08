// SPDX-License-Identifier: GPL-3.0-only
// K/extras/output_pin.py and the display template objects that it pulls in; see output_pin.h.
#include "output_pin.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "ph/cfg/modules.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_io.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/gcode_macro.h>

namespace ph::kc {

namespace {
constexpr double kMaxScheduleTime = 5.0;   // output_pin.py:180

// the default sections of K/extras/display/display.cfg (display_template and display_data groups) in file order: names only (D31)
const std::vector<std::string>& default_template_names() {
    static const std::vector<std::string> names = {"_heater_temperature", "_fan_speed", "_printing_time", "_print_status"};
    return names;
}
const std::vector<std::string>& default_group_names() {
    static const std::vector<std::string> names = {"_default_16x4", "_multiextruder_16x4", "_default_20x4"};
    return names;
}
}  // namespace

GCodeRequestQueue::GCodeRequestQueue(Config& config, McuModel& mcu) : printer_(config.get_printer()), mcu_(mcu) {
    mcu_.register_flush_callback([this](double print_time, uint64_t clock) { flush_notification(print_time, clock); });
    printer_.register_event_handler("klippy:connect", lbl::GCodeRequestQueueHandleConnect, [this](const EventArgs&) { handle_connect(); });
}

void GCodeRequestQueue::handle_connect() { toolhead_ = printer_.lookup_as<ToolHead>("toolhead"); }

// output_pin.py:29-31: `while rqueue:` does nothing for the empty queue; the body (the callback, next_min_flush_time and the toolhead note) is plan 4
void GCodeRequestQueue::flush_notification(double, uint64_t) {
    if (rqueue_.empty()) return;
    throw NotPortedError("GCodeRequestQueue._flush_notification", 4);
}
void GCodeRequestQueue::send_async_request() { throw NotPortedError("GCodeRequestQueue.send_async_request", 4); }
void GCodeRequestQueue::queue_gcode_request() { throw NotPortedError("GCodeRequestQueue.queue_gcode_request", 4); }

// display.py:115-141 with the two prefix lookups that read the default file only (user display_template and display_data sections are not startable, D33)
PrinterDisplayTemplate::PrinterDisplayTemplate(Config& config) {
    Printer& printer = config.get_printer();
    for (const std::string& name : default_template_names()) {
        printer.load_as<PrinterGCodeMacro>(config, "gcode_macro", lbl::DisplayTemplateInit);
        template_names_.push_back(name);
    }
    for (const std::string& name : default_group_names()) {
        printer.load_as<PrinterGCodeMacro>(config, "gcode_macro", lbl::DisplayGroupInit);
        group_names_.push_back(name);
    }
}

std::shared_ptr<PrinterDisplayTemplate> lookup_display_templates(Config& config) {
    Printer& printer = config.get_printer();
    ModulePtr found = printer.lookup_object("display_template", nullptr);
    if (found) return std::static_pointer_cast<PrinterDisplayTemplate>(found);
    auto dt = std::make_shared<PrinterDisplayTemplate>(config);
    printer.add_object("display_template", dt, lbl::LookupDisplayTemplates);
    return dt;
}

PrinterTemplateEvaluator::PrinterTemplateEvaluator(Config& config) {
    templates_ = lookup_display_templates(config);
    config.get_printer().load_as<PrinterGCodeMacro>(config, "gcode_macro", lbl::PrinterTemplateEvaluatorInit);
}

std::shared_ptr<PrinterTemplateEvaluator> lookup_template_eval(Config& config) {
    Printer& printer = config.get_printer();
    ModulePtr found = printer.lookup_object("template_evaluator", nullptr);
    if (found) return std::static_pointer_cast<PrinterTemplateEvaluator>(found);
    auto te = std::make_shared<PrinterTemplateEvaluator>(config);
    printer.add_object("template_evaluator", te, lbl::LookupTemplateEval);
    return te;
}

PrinterOutputPin::PrinterOutputPin(Config& config) {
    Printer& printer = config.get_printer();
    ChipRegistry& ppins = printer.pins();
    is_pwm_ = as_bool(config.getboolean("pwm", PyVal::boolean(false)));
    if (is_pwm_) {
        std::string pin = as_str(config.get("pin"));
        pwm_pin_ = std::static_pointer_cast<McuPwm>(ppins.setup_pin("pwm", pin));
        double cycle_time = as_real(config.getfloat("cycle_time", PyVal::real(0.100), std::nullopt, PyNum::real(kMaxScheduleTime), PyNum::real(0.0)));
        bool hardware_pwm = as_bool(config.getboolean("hardware_pwm", PyVal::boolean(false)));
        pwm_pin_->setup_cycle_time(cycle_time, hardware_pwm);
        scale_ = as_real(config.getfloat("scale", PyVal::real(1.0), std::nullopt, std::nullopt, PyNum::real(0.0)));
    } else {
        std::string pin = as_str(config.get("pin"));
        digital_pin_ = std::static_pointer_cast<McuDigitalOut>(ppins.setup_pin("digital_out", pin));
        scale_ = 1.0;
    }
    McuModel& mcu = is_pwm_ ? pwm_pin_->get_mcu() : digital_pin_->get_mcu();
    if (is_pwm_) pwm_pin_->setup_max_duration(0.0);
    else digital_pin_->setup_max_duration(0.0);
    last_value_ = as_real(config.getfloat("value", PyVal::real(0.0), PyNum::real(0.0), PyNum::real(scale_))) / scale_;
    shutdown_value_ = as_real(config.getfloat("shutdown_value", PyVal::real(0.0), PyNum::real(0.0), PyNum::real(scale_))) / scale_;
    if (is_pwm_) pwm_pin_->setup_start_value(last_value_, shutdown_value_);
    else digital_pin_->setup_start_value(last_value_, shutdown_value_);
    gcrq_ = std::make_unique<GCodeRequestQueue>(config, mcu);
    template_eval_ = lookup_template_eval(config);
    std::vector<std::string> words = ph::cfg::py_split_words(config.get_name());
    std::string pin_name = words.size() > 1 ? words[1] : std::string();
    printer.gcode().register_mux_command("SET_PIN", "PIN", pin_name, [this](ph::gc::GCodeCommand&) -> ph::gc::Step { cmd_SET_PIN(); },
                                         std::string("Set the value of an output pin"));
}

void PrinterOutputPin::cmd_SET_PIN() { throw NotPortedError("PrinterOutputPin.cmd_SET_PIN", 4); }

ModulePtr output_pin_load_config_prefix(Printer&, Config& config) { return std::make_shared<PrinterOutputPin>(config); }

}  // namespace ph::kc
