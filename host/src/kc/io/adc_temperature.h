// SPDX-License-Identifier: GPL-3.0-only
// K/extras/adc_temperature.py (PrinterADCtoTemperature, HelperTemperatureDiagnostics), K/extras/query_adc.py (QueryADC) and the factory body of
// K/extras/thermistor.py (PrinterThermistor.create): the ADC temperature sensor over McuAdc, its registration with query_adc, and the sensor that a
// thermistor section creates (contract 6.3, F2b 3.5 and 3.6).
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/config.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/module.h>
#include "sensors.h"

namespace ph::kc {

// query_adc.py:8-17: the object that every ADC sensor registers its McuAdc with. Registry name "query_adc"; the object has no get_status.
class QueryADC : public Module {
public:
    static constexpr const char* kLabel = "QueryADC";
    // query_adc.py:9-13: the command QUERY_ADC (help text "Report the last value of an analog pin")
    explicit QueryADC(Printer& printer);
    QueryADC(const QueryADC&) = delete;                      // the registered command captures `this`
    QueryADC& operator=(const QueryADC&) = delete;
    const char* class_label() const override { return kLabel; }
    void register_adc(const std::string& name, std::shared_ptr<McuAdc> mcu_adc);   // query_adc.py:14-15: a name that exists is replaced
    std::vector<std::string> adc_names() const;                                    // the keys of self.adc, in insertion order
    [[noreturn]] void cmd_QUERY_ADC();                                              // NotPortedError("QueryADC.cmd_QUERY_ADC", 4)

private:
    std::vector<std::pair<std::string, std::shared_ptr<McuAdc>>> adc_;   // a dict: insertion order, a replaced key keeps its place
};

// query_adc.py:36-37 load_config(config): the table row `query_adc`
ModulePtr query_adc_load_config(Printer& printer, Config& config);

// adc_temperature.py:44-60: registers the sensor's McuAdc with query_adc and loads error_mcu. `add_clarify` of error_mcu is not called (Changes 17 (c)).
class HelperTemperatureDiagnostics {
public:
    // adc_temperature.py:45-53: load_object query_adc (by HelperTemperatureDiagnostics.__init__), register_adc(config name, adc), load_object error_mcu
    HelperTemperatureDiagnostics(Config& config, std::shared_ptr<McuAdc> mcu_adc);
    void setup_diag_minmax(double min_temp, double max_temp, double min_adc, double max_adc);   // adc_temperature.py:54-56

private:
    std::string name_;
    std::shared_ptr<McuAdc> mcu_adc_;
    std::optional<std::pair<double, double>> temps_;   // (min_temp, max_temp) once setup_diag_minmax ran
    std::optional<std::pair<double, double>> adcs_;    // (min_adc, max_adc)
};

// adc_temperature.py:20-43: the sensor a thermistor section creates. calc_adc is the thermistor's temperature-to-ADC function (calc_temp is plan 4's).
class PrinterADCtoTemperature : public TempSensor {
public:
    // adc_temperature.py:20-26: sensor_pin (required), setup_pin("adc", pin), setup_adc_callback(0.300, ...), then the HelperTemperatureDiagnostics
    PrinterADCtoTemperature(Config& config, std::function<double(double)> calc_adc);
    PrinterADCtoTemperature(const PrinterADCtoTemperature&) = delete;
    PrinterADCtoTemperature& operator=(const PrinterADCtoTemperature&) = delete;
    // adc_temperature.py:34-40: adc_minmax of the two temperatures (the sorted pair), then McuAdc::setup_adc_sample(0.001, 8, min_adc, max_adc, 4)
    void setup_minmax(double min_temp, double max_temp) override;
    void setup_callback(std::function<void(double read_time, double temp)> cb) override;   // adc_temperature.py:27-28
    double get_report_time_delta() const override;                                          // adc_temperature.py:29-30: 0.300
    // the (min_adc, max_adc) pair of the last setup_minmax (before the scaling and rounding of McuAdc's _build_config)
    std::pair<double, double> adc_range() const { return adc_range_; }

private:
    std::function<double(double)> calc_adc_;
    std::shared_ptr<McuAdc> mcu_adc_;
    std::unique_ptr<HelperTemperatureDiagnostics> diag_helper_;
    std::function<void(double, double)> temperature_callback_;
    std::pair<double, double> adc_range_{0.0, 0.0};
};

// thermistor.py:72-83 PrinterThermistor(config, params)
std::shared_ptr<TempSensor> make_thermistor_sensor(Config& config, const ThermistorParams& params);

}  // namespace ph::kc
