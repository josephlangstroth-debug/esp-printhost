// SPDX-License-Identifier: GPL-3.0-only
// K/extras/output_pin.py (GCodeRequestQueue, PrinterTemplateEvaluator, lookup_template_eval, PrinterOutputPin) and the part of K/extras/display/display.py that
// the output pin pulls in (PrinterDisplayTemplate, lookup_display_templates): contract 6.3, D31 and F2b 3.10. Display templates are not compiled: the two display
// objects hold names only, but the constructors make every load_object and add_object call of the Python, in its order, so that E and objects.jsonl match.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/chips.h>
#include <ph/kc/config.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/module.h>
#include <ph/kc/units/toolhead.h>

namespace ph::kc {

// output_pin.py:17-77: the helper that queues the pin changes of G-code. The Python callback argument is dropped: only the plan 4 shells use it.
class GCodeRequestQueue {
public:
    // output_pin.py:18-26: mcu.register_flush_callback (no row), then the handler klippy:connect (owner GCodeRequestQueue._handle_connect). Public so that Fan builds one.
    GCodeRequestQueue(Config& config, McuModel& mcu);
    GCodeRequestQueue(const GCodeRequestQueue&) = delete;     // the registered callbacks capture this object
    GCodeRequestQueue& operator=(const GCodeRequestQueue&) = delete;
    void handle_connect();                                    // output_pin.py:27-28: lookup_object('toolhead')
    // output_pin.py:29-31 (`rqueue = self.rqueue; while rqueue:`): the MCU flush callback, run by every flush (the toolhead flushes the MCU while klippy:connect runs).
    // Only _queue_request fills the queue, and it is reached from queue_gcode_request and send_async_request (shells of plan 4), so the queue is empty in the cut and
    // the call returns at once, as the Python loop does. A request in the queue is the loop body of plan 4: NotPortedError("GCodeRequestQueue._flush_notification", 4).
    void flush_notification(double print_time, uint64_t clock);
    [[noreturn]] void send_async_request();                   // NotPortedError("GCodeRequestQueue.send_async_request", 4)
    [[noreturn]] void queue_gcode_request();                  // NotPortedError("GCodeRequestQueue.queue_gcode_request", 4)

private:
    Printer& printer_;
    McuModel& mcu_;
    std::shared_ptr<ToolHead> toolhead_;
    std::vector<std::pair<double, double>> rqueue_;           // output_pin.py:21: rqueue = [] of (print_time, value)
    double next_min_flush_time_ = 0.0;                        // output_pin.py:22: next_min_flush_time = 0. (read by the loop body of plan 4)
};

// display.py:90-166 (PrinterDisplayTemplate): registry name `display_template`; holds the names of the default display.cfg sections (D31)
class PrinterDisplayTemplate : public Module {
public:
    static constexpr const char* kLabel = "PrinterDisplayTemplate";
    // display.py:115-141: the four default display_template sections (the first load_object of gcode_macro is real, the other three are hits; by DisplayTemplate.__init__),
    // then the three default display_data groups (three hits; by DisplayGroup.__init__). User sections of the display kinds are not read (D33).
    explicit PrinterDisplayTemplate(Config& config);
    PrinterDisplayTemplate(const PrinterDisplayTemplate&) = delete;
    PrinterDisplayTemplate& operator=(const PrinterDisplayTemplate&) = delete;
    const char* class_label() const override { return kLabel; }
    const std::vector<std::string>& template_names() const { return template_names_; }
    const std::vector<std::string>& group_names() const { return group_names_; }

private:
    std::vector<std::string> template_names_;
    std::vector<std::string> group_names_;
};

// display.py:168-174 lookup_display_templates: printer.lookup_object("display_template", None); when absent, build it and printer.add_object (by lookup_display_templates)
std::shared_ptr<PrinterDisplayTemplate> lookup_display_templates(Config& config);

// output_pin.py:88-103: registry name `template_evaluator`; an empty object here (D31): lookup_display_templates, then load_object gcode_macro (a hit)
class PrinterTemplateEvaluator : public Module {
public:
    static constexpr const char* kLabel = "PrinterTemplateEvaluator";
    explicit PrinterTemplateEvaluator(Config& config);
    PrinterTemplateEvaluator(const PrinterTemplateEvaluator&) = delete;
    PrinterTemplateEvaluator& operator=(const PrinterTemplateEvaluator&) = delete;
    const char* class_label() const override { return kLabel; }

private:
    std::shared_ptr<PrinterDisplayTemplate> templates_;
};

// output_pin.py:167-172 lookup_template_eval: printer.lookup_object("template_evaluator", None); when absent, build it and printer.add_object (by lookup_template_eval)
std::shared_ptr<PrinterTemplateEvaluator> lookup_template_eval(Config& config);

// output_pin.py:182-247: registry name `output_pin <name>`
class PrinterOutputPin : public Module {
public:
    static constexpr const char* kLabel = "PrinterOutputPin";
    // the reads and registrations of output_pin.py:183-214 in order: pwm, then for pwm pin, cycle_time, hardware_pwm, setup_cycle_time, scale, else pin;
    // setup_max_duration(0.), value and shutdown_value, setup_start_value, the GCodeRequestQueue, lookup_template_eval, SET_PIN (mux on PIN)
    explicit PrinterOutputPin(Config& config);
    PrinterOutputPin(const PrinterOutputPin&) = delete;       // the registered command points at this object
    PrinterOutputPin& operator=(const PrinterOutputPin&) = delete;
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }     // output_pin.py:216
    GCodeRequestQueue& queue() { return *gcrq_; }
    bool is_pwm() const { return is_pwm_; }
    double scale() const { return scale_; }
    [[noreturn]] void cmd_SET_PIN();                          // NotPortedError("PrinterOutputPin.cmd_SET_PIN", 4)

private:
    bool is_pwm_ = false;
    double scale_ = 1.0;
    double last_value_ = 0.0;
    double shutdown_value_ = 0.0;
    std::shared_ptr<McuPwm> pwm_pin_;                         // set when pwm is true
    std::shared_ptr<McuDigitalOut> digital_pin_;              // set otherwise
    std::unique_ptr<GCodeRequestQueue> gcrq_;
    std::shared_ptr<PrinterTemplateEvaluator> template_eval_;
};

// output_pin.py:249-250 load_config_prefix(config): the table row `output_pin`
ModulePtr output_pin_load_config_prefix(Printer& printer, Config& config);

}  // namespace ph::kc
