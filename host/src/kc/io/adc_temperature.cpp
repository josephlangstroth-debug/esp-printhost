// SPDX-License-Identifier: GPL-3.0-only
// K/extras/adc_temperature.py, K/extras/query_adc.py and the factory body of K/extras/thermistor.py; see adc_temperature.h.
#include "adc_temperature.h"

#include <ph/kc/errors.h>
#include <ph/kc/labels_io.h>
#include <ph/kc/printer.h>
#include "thermistor.h"

namespace ph::kc {

namespace {
constexpr double kSampleTime = 0.001;    // adc_temperature.py:13-16
constexpr int kSampleCount = 8;
constexpr double kReportTime = 0.300;
constexpr int kRangeCheckCount = 4;
}  // namespace

QueryADC::QueryADC(Printer& printer) {
    printer.gcode().register_command("QUERY_ADC", lbl::QueryADCCmdQUERYADC, [this](ph::gc::GCodeCommand&) -> ph::gc::Step { cmd_QUERY_ADC(); },
                                     false, std::string("Report the last value of an analog pin"));
}

void QueryADC::register_adc(const std::string& name, std::shared_ptr<McuAdc> mcu_adc) {
    for (auto& a : adc_)
        if (a.first == name) { a.second = std::move(mcu_adc); return; }
    adc_.emplace_back(name, std::move(mcu_adc));
}

std::vector<std::string> QueryADC::adc_names() const {
    std::vector<std::string> names;
    for (const auto& a : adc_) names.push_back(a.first);
    return names;
}

void QueryADC::cmd_QUERY_ADC() { throw NotPortedError("QueryADC.cmd_QUERY_ADC", 4); }

ModulePtr query_adc_load_config(Printer& printer, Config&) { return std::make_shared<QueryADC>(printer); }

HelperTemperatureDiagnostics::HelperTemperatureDiagnostics(Config& config, std::shared_ptr<McuAdc> mcu_adc) : name_(config.get_name()), mcu_adc_(std::move(mcu_adc)) {
    Printer& printer = config.get_printer();
    std::shared_ptr<QueryADC> query_adc = printer.load_as<QueryADC>(config, "query_adc", lbl::HelperTemperatureDiagnosticsInit);
    query_adc->register_adc(name_, mcu_adc_);
    printer.load_object(config, "error_mcu", Printer::OnMissing::Raise, lbl::HelperTemperatureDiagnosticsInit);
}

void HelperTemperatureDiagnostics::setup_diag_minmax(double min_temp, double max_temp, double min_adc, double max_adc) {
    temps_ = std::make_pair(min_temp, max_temp);
    adcs_ = std::make_pair(min_adc, max_adc);
}

PrinterADCtoTemperature::PrinterADCtoTemperature(Config& config, std::function<double(double)> calc_adc) : calc_adc_(std::move(calc_adc)) {
    Printer& printer = config.get_printer();
    std::string pin = as_str(config.get("sensor_pin"));
    mcu_adc_ = std::static_pointer_cast<McuAdc>(printer.pins().setup_pin("adc", pin));
    // adc_callback (adc_temperature.py:31-33) needs calc_temp and runs only from McuAdc's _handle_analog_in_state: both are plan 4's
    mcu_adc_->setup_adc_callback(kReportTime, [](double, double) { throw NotPortedError("PrinterADCtoTemperature.adc_callback", 4); });
    diag_helper_ = std::make_unique<HelperTemperatureDiagnostics>(config, mcu_adc_);
}

void PrinterADCtoTemperature::setup_callback(std::function<void(double, double)> cb) { temperature_callback_ = std::move(cb); }

double PrinterADCtoTemperature::get_report_time_delta() const { return kReportTime; }

void PrinterADCtoTemperature::setup_minmax(double min_temp, double max_temp) {
    adc_range_ = adc_minmax(calc_adc_, min_temp, max_temp);
    mcu_adc_->setup_adc_sample(kSampleTime, kSampleCount, adc_range_.first, adc_range_.second, kRangeCheckCount);
    diag_helper_->setup_diag_minmax(min_temp, max_temp, adc_range_.first, adc_range_.second);
}

std::shared_ptr<TempSensor> make_thermistor_sensor(Config& config, const ThermistorParams& params) {
    double pullup = as_real(config.getfloat("pullup_resistor", PyVal::real(4700.0), std::nullopt, std::nullopt, PyNum::real(0.0)));
    double inline_resistor = as_real(config.getfloat("inline_resistor", PyVal::real(0.0), PyNum::real(0.0)));
    Thermistor thermistor(pullup, inline_resistor);
    if (params.beta) thermistor.setup_coefficients_beta(params.t1, params.r1, *params.beta);
    else thermistor.setup_coefficients(params.t1, params.r1, params.t2, params.r2, params.t3, params.r3);
    return std::make_shared<PrinterADCtoTemperature>(config, [thermistor](double adc_temp) { return thermistor.calc_adc(adc_temp); });
}

}  // namespace ph::kc
