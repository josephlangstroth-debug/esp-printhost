// SPDX-License-Identifier: GPL-3.0-only
// K/extras/adxl345.py (ADXL345), the part of K/extras/adxl345.py that the constructor reaches in AccelCommandHelper (the four mux commands) and read_axes_map, plus the
// config-phase half of K/extras/bulk_sensor.py (FixedFreqReader.setup_query_command and BatchBulkHelper.add_mux_endpoint): contract 6.3 and F2b 3.12.
// The measurement (start, finish, the batch callback, the register access) and the bodies of the four commands run after the cut and are shells of plan 4 (D2).
// The BulkDataQueue.register_response of setup_query_command has no effect in file mode and no 4.12 interface, so it is not called (task I.15 (c)).
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/config.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/module.h>
#include "spi_bus.h"

namespace ph::kc {

// adxl345.py:179-185: the (axis index, scale) of each of the three axes named by axes_map (default ('x', 'y', 'z')); ConfigError "Invalid axes_map parameter"
std::vector<std::pair<int, double>> read_axes_map(Config& config, double scale_x, double scale_y, double scale_z);

// adxl345.py:190-300: registry name `adxl345 <name>` (or `adxl345`), class label ADXL345; it has no get_status
class Adxl345 : public Module {
public:
    static constexpr const char* kLabel = "ADXL345";
    // adxl345.py:191-219 in order: the four mux commands (key CHIP; a second round with value None only for a one-word section name that is `adxl345` or when no section
    // `adxl345` exists), axes_map, rate, the SPI (mode 3, default speed 5000000), create_oid, config_adxl345 and the restart query_adxl345, the config callback, then
    // the webhooks mux endpoint adxl345/dump_adxl345 (key sensor, value the last word of the section name)
    explicit Adxl345(Config& config);
    Adxl345(const Adxl345&) = delete;                      // the registered callback and commands point at this object
    Adxl345& operator=(const Adxl345&) = delete;
    const char* class_label() const override { return kLabel; }
    // adxl345.py:220-225 (_build_config), on the SPI's command queue: lookup_command query_adxl345, then the FixedFreqReader's query lookup
    void build_config();
    const std::vector<std::pair<int, double>>& axes_map() const { return axes_map_; }
    int data_rate() const { return data_rate_; }
    int oid() const { return oid_; }

    // shells of plan 4: the bodies of AccelCommandHelper's commands
    [[noreturn]] void cmd_ACCELEROMETER_MEASURE();         // NotPortedError("AccelCommandHelper.cmd_ACCELEROMETER_MEASURE", 4)
    [[noreturn]] void cmd_ACCELEROMETER_QUERY();           // NotPortedError("AccelCommandHelper.cmd_ACCELEROMETER_QUERY", 4)
    [[noreturn]] void cmd_ACCELEROMETER_DEBUG_READ();      // NotPortedError("AccelCommandHelper.cmd_ACCELEROMETER_DEBUG_READ", 4)
    [[noreturn]] void cmd_ACCELEROMETER_DEBUG_WRITE();     // NotPortedError("AccelCommandHelper.cmd_ACCELEROMETER_DEBUG_WRITE", 4)

private:
    void register_commands(Printer& printer, const std::optional<std::string>& name);   // AccelCommandHelper.register_commands
    std::vector<std::pair<int, double>> axes_map_;
    int data_rate_ = 3200;
    std::optional<SpiUnit> spi_;
    McuModel* mcu_ = nullptr;
    int oid_ = 0;
    std::optional<CommandWrapper> query_adxl345_cmd_;
    std::optional<QueryCommand> query_status_cmd_;         // the FixedFreqReader's query_status_cmd
};

// adxl345.py:301-305: the table row `adxl345`, load_config and load_config_prefix
ModulePtr adxl345_load_config(Printer& printer, Config& config);
ModulePtr adxl345_load_config_prefix(Printer& printer, Config& config);

}  // namespace ph::kc
