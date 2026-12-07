// SPDX-License-Identifier: GPL-3.0-only
// K/extras/temperature_sensor.py, K/extras/temperature_mcu.py (file mode) and K/extras/temperature_host.py (the C13 stub); see temperature_sensors.h.
#include "temperature_sensors.h"

#include <utility>
#include <vector>
#include <ph/cfg/modules.h>
#include <ph/kc/errors.h>
#include <ph/kc/labels_io.h>
#include <ph/kc/printer.h>
#include "heaters.h"

namespace ph::kc {

namespace {
constexpr double kMcuSampleTime = 0.001;     // temperature_mcu.py:12-14
constexpr int kMcuSampleCount = 8;
constexpr double kMcuReportTime = 0.300;
constexpr double kHostReportTime = 1.0;      // temperature_host.py:11
constexpr const char* kHostProcTempFile = "/sys/class/thermal/thermal_zone0/temp";
constexpr double kKelvinToCelsius = -273.15;   // temperature_sensor.py:7

// config.get_name().split()[-1]
std::string last_word(const std::string& section) {
    std::vector<std::string> words = ph::cfg::py_split_words(section);
    return words.empty() ? std::string() : words.back();
}
}  // namespace

PrinterSensorGeneric::PrinterSensorGeneric(Config& config) : name_(last_word(config.get_name())) {
    Printer& printer = config.get_printer();
    std::shared_ptr<HeatersUnit> pheaters = printer.load_as<HeatersUnit>(config, "heaters", lbl::PrinterSensorGenericInit);
    sensor_ = pheaters->setup_sensor(config);
    min_temp_ = as_real(config.getfloat("min_temp", PyVal::real(kKelvinToCelsius), PyNum::real(kKelvinToCelsius)));
    max_temp_ = as_real(config.getfloat("max_temp", PyVal::real(99999999.9), std::nullopt, std::nullopt, PyNum::real(min_temp_)));
    sensor_->setup_minmax(min_temp_, max_temp_);
    sensor_->setup_callback([this](double, double) { temperature_callback(); });
    pheaters->register_sensor(config, std::nullopt);
}

void PrinterSensorGeneric::temperature_callback() { throw NotPortedError("PrinterSensorGeneric.temperature_callback", 4); }

ModulePtr temperature_sensor_load_config_prefix(Printer&, Config& config) { return std::make_shared<PrinterSensorGeneric>(config); }

PrinterTemperatureMCU::PrinterTemperatureMCU(Config& config) {
    Printer& printer = config.get_printer();
    std::string mcu_name = as_str(config.get("sensor_mcu", PyVal::str("mcu")));
    PyVal temp1 = config.getfloat("sensor_temperature1", PyVal::none());
    if (!is_none(temp1)) {
        temp1_ = as_real(temp1);
        adc1_ = as_real(config.getfloat("sensor_adc1", std::nullopt, PyNum::real(0.0), PyNum::real(1.0)));
        PyVal temp2 = config.getfloat("sensor_temperature2", PyVal::none());
        if (!is_none(temp2)) {
            temp2_ = as_real(temp2);
            adc2_ = as_real(config.getfloat("sensor_adc2", std::nullopt, PyNum::real(0.0), PyNum::real(1.0)));
        }
    }
    mcu_adc_ = std::static_pointer_cast<McuAdc>(printer.pins().setup_pin("adc", mcu_name + ":ADC_TEMPERATURE"));
    // adc_callback (temperature_mcu.py:52-54) needs the calibration of handle_mcu_identify and runs only from McuAdc's _handle_analog_in_state: plan 4's
    mcu_adc_->setup_adc_callback(kMcuReportTime, [](double, double) { throw NotPortedError("PrinterTemperatureMCU.adc_callback", 4); });
    diag_helper_ = std::make_unique<HelperTemperatureDiagnostics>(config, mcu_adc_);
    mcu_adc_->setup_adc_sample(kMcuSampleTime, kMcuSampleCount);   // temperature_mcu.py:38-40: the debugoutput branch, no klippy:mcu_identify handler
}

void PrinterTemperatureMCU::setup_callback(std::function<void(double, double)> cb) { temperature_callback_ = std::move(cb); }

double PrinterTemperatureMCU::get_report_time_delta() const { return kMcuReportTime; }

void PrinterTemperatureMCU::setup_minmax(double min_temp, double max_temp) {
    min_temp_ = min_temp;
    max_temp_ = max_temp;
}

TemperatureHost::TemperatureHost(Config& config) : name_(last_word(config.get_name())) {
    path_ = as_str(config.get("sensor_path", PyVal::str(kHostProcTempFile)));
}

std::shared_ptr<TemperatureHost> TemperatureHost::create(Config& config) {
    auto host = std::make_shared<TemperatureHost>(config);
    config.get_printer().add_object("temperature_host " + host->name_, host, lbl::TemperatureHOSTInit);
    return host;   // temperature_host.py:21-23: in file mode the constructor returns here (no timer, no file, no handler)
}

void TemperatureHost::setup_minmax(double min_temp, double max_temp) {
    min_temp_ = min_temp;
    max_temp_ = max_temp;
}

void TemperatureHost::setup_callback(std::function<void(double, double)> cb) { callback_ = std::move(cb); }

double TemperatureHost::get_report_time_delta() const { return kHostReportTime; }

}  // namespace ph::kc
