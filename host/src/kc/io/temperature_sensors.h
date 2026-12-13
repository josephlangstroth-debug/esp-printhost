// SPDX-License-Identifier: GPL-3.0-only
// K/extras/temperature_sensor.py (PrinterSensorGeneric), K/extras/temperature_mcu.py (PrinterTemperatureMCU, the file-mode branch) and
// K/extras/temperature_host.py (Temperature_HOST, the C13 stub): the generic `temperature_sensor <name>` section and the two sensors that it can select
// that are not an ADC thermistor (contract 6.3, C13, F2b 3.7 and 3.8).
#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <ph/kc/config.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/module.h>
#include "adc_temperature.h"
#include "sensors.h"

namespace ph::kc {

// temperature_sensor.py:9-24: registry name `temperature_sensor <name>`; the sensor comes from PrinterHeaters::setup_sensor
class PrinterSensorGeneric : public Module {
public:
    static constexpr const char* kLabel = "PrinterSensorGeneric";
    // temperature_sensor.py:10-24 in order: load_object heaters, setup_sensor, min_temp, max_temp, setup_minmax, setup_callback, register_sensor
    explicit PrinterSensorGeneric(Config& config);
    PrinterSensorGeneric(const PrinterSensorGeneric&) = delete;     // the sensor's callback points at this object
    PrinterSensorGeneric& operator=(const PrinterSensorGeneric&) = delete;
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }            // temperature_sensor.py:34
    [[noreturn]] void temperature_callback();                         // NotPortedError("PrinterSensorGeneric.temperature_callback", 4)
    double min_temp() const { return min_temp_; }
    double max_temp() const { return max_temp_; }

private:
    std::string name_;
    std::shared_ptr<TempSensor> sensor_;
    double min_temp_ = 0.0;
    double max_temp_ = 0.0;
};

// temperature_sensor.py:41-42 load_config_prefix(config): the table row `temperature_sensor`
ModulePtr temperature_sensor_load_config_prefix(Printer& printer, Config& config);

// temperature_mcu.py:16-42 (lines 38-42 are the branches), the branch without a handler for klippy:mcu_identify (the config-phase read and the ADC): the calibration of the MCU types
// (handle_mcu_identify) runs only against a live MCU and is plan 4's.
class PrinterTemperatureMCU : public TempSensor {
public:
    // sensor_mcu (default "mcu"), sensor_temperature1 (default None) and, only when it is present, sensor_adc1 and sensor_temperature2 and, only when
    // that is present, sensor_adc2; setup_pin("adc", "<mcu>:ADC_TEMPERATURE"); setup_adc_callback(0.300); HelperTemperatureDiagnostics; setup_adc_sample(0.001, 8)
    explicit PrinterTemperatureMCU(Config& config);
    PrinterTemperatureMCU(const PrinterTemperatureMCU&) = delete;
    PrinterTemperatureMCU& operator=(const PrinterTemperatureMCU&) = delete;
    void setup_minmax(double min_temp, double max_temp) override;                        // temperature_mcu.py:48-50
    void setup_callback(std::function<void(double read_time, double temp)> cb) override;  // temperature_mcu.py:44-45
    double get_report_time_delta() const override;                                         // temperature_mcu.py:46-47: 0.300

private:
    std::shared_ptr<McuAdc> mcu_adc_;
    std::unique_ptr<HelperTemperatureDiagnostics> diag_helper_;
    std::function<void(double, double)> temperature_callback_;
    std::optional<double> temp1_, adc1_, temp2_, adc2_;
    double min_temp_ = 0.0;
    double max_temp_ = 0.0;
};

// temperature_host.py:13-23, the C13 stub: the constructor reads sensor_path and registers the object `temperature_host <name>` (add_object, by
// Temperature_HOST.__init__), then returns where the Python returns in file mode (no timer, no file, no handler). One object is the Module and the sensor.
class TemperatureHost : public Module, public TempSensor {
public:
    static constexpr const char* kLabel = "Temperature_HOST";
    // the Python constructor: reads, then printer.add_object; returns the registered object
    static std::shared_ptr<TemperatureHost> create(Config& config);
    explicit TemperatureHost(Config& config);               // reads sensor_path only
    TemperatureHost(const TemperatureHost&) = delete;
    TemperatureHost& operator=(const TemperatureHost&) = delete;
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }   // temperature_host.py:71
    void setup_minmax(double min_temp, double max_temp) override;                        // temperature_host.py:38-40
    void setup_callback(std::function<void(double read_time, double temp)> cb) override;  // temperature_host.py:42-44
    double get_report_time_delta() const override;                                         // temperature_host.py:45-46: 1.0
    const std::string& path() const { return path_; }

private:
    std::string name_;
    std::string path_;
    std::function<void(double, double)> callback_;
    double min_temp_ = 0.0;
    double max_temp_ = 0.0;
};

}  // namespace ph::kc
