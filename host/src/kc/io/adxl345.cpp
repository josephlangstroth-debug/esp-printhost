// SPDX-License-Identifier: GPL-3.0-only
// K/extras/adxl345.py and the config-phase half of K/extras/bulk_sensor.py; see adxl345.h.
#include "adxl345.h"

#include <ph/cfg/modules.h>
#include <ph/kc/errors.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/webhooks.h>

namespace ph::kc {

namespace {
constexpr double kFreefallAccel = 9.80665 * 1000.;          // adxl345.py:26
constexpr double kScaleXY = 0.003774 * kFreefallAccel;      // adxl345.py:27: 1 / 265 (at 3.3V) mg/LSB
constexpr double kScaleZ = 0.003906 * kFreefallAccel;       // adxl345.py:28: 1 / 256 (at 3.3V) mg/LSB

bool valid_rate(int64_t rate) {   // QUERY_RATES (adxl345.py:16-19)
    for (int64_t r : {25, 50, 100, 200, 400, 800, 1600, 3200})
        if (rate == r) return true;
    return false;
}
}  // namespace

std::vector<std::pair<int, double>> read_axes_map(Config& config, double scale_x, double scale_y, double scale_z) {
    const std::vector<std::pair<std::string, std::pair<int, double>>> am = {
        {"x", {0, scale_x}}, {"y", {1, scale_y}}, {"z", {2, scale_z}}, {"-x", {0, -scale_x}}, {"-y", {1, -scale_y}}, {"-z", {2, -scale_z}}};
    PyVal axes_map = config.getlist("axes_map", PyVal::tuple({PyVal::str("x"), PyVal::str("y"), PyVal::str("z")}), ",", 3);
    std::vector<std::pair<int, double>> out;
    bool bad = false;
    for (const PyVal& a : as_list(axes_map)) {
        bool found = false;
        for (const auto& entry : am) {
            if (entry.first != as_str(a)) continue;
            out.push_back(entry.second);
            found = true;
            break;
        }
        if (!found) bad = true;
    }
    if (bad) throw ConfigError("Invalid axes_map parameter");
    return out;
}

Adxl345::Adxl345(Config& config) {
    Printer& printer = config.get_printer();
    // AccelCommandHelper.__init__ (adxl345.py:107-118): base name and name are the first and last word of the section name
    std::vector<std::string> name_parts = ph::cfg::py_split_words(config.get_name());
    std::string name = name_parts.empty() ? std::string() : name_parts.back();
    register_commands(printer, name);
    if (name_parts.size() == 1) {
        if (name == "adxl345" || !config.has_section("adxl345")) register_commands(printer, std::nullopt);
    }
    axes_map_ = read_axes_map(config, kScaleXY, kScaleXY, kScaleZ);
    int64_t rate = as_int(config.getint("rate", PyVal::integer(3200)));
    if (!valid_rate(rate)) throw ConfigError("Invalid rate parameter: " + std::to_string(rate));
    data_rate_ = static_cast<int>(rate);
    // Setup mcu sensor_adxl345 bulk query code
    spi_.emplace(SpiUnit::from_config(config, 3, 5000000));
    mcu_ = &spi_->get_mcu();
    oid_ = mcu_->create_oid();
    mcu_->add_config_cmd("config_adxl345 oid=" + std::to_string(oid_) + " spi_oid=" + std::to_string(spi_->get_oid()));
    mcu_->add_config_cmd("query_adxl345 oid=" + std::to_string(oid_) + " rest_ticks=0", false, true);
    mcu_->register_config_callback([this] { build_config(); });
    // the FixedFreqReader and BatchBulkHelper objects (adxl345.py:131-136) create nothing observable in the cut; add_mux_endpoint looks up webhooks (bulk_sensor.py:97-100)
    printer.lookup_as<WebHooks>("webhooks")->register_mux_endpoint("adxl345/dump_adxl345", "sensor", name,
                                                                   [] { throw NotPortedError("BatchBulkHelper._add_api_client", 4); });
}

// AccelCommandHelper.register_commands (adxl345.py:119-134)
void Adxl345::register_commands(Printer& printer, const std::optional<std::string>& name) {
    GCodeDispatch& gcode = printer.gcode();
    gcode.register_mux_command("ACCELEROMETER_MEASURE", "CHIP", name, [this](ph::gc::GCodeCommand&) -> ph::gc::Step { cmd_ACCELEROMETER_MEASURE(); },
                               std::string("Start/stop accelerometer"));
    gcode.register_mux_command("ACCELEROMETER_QUERY", "CHIP", name, [this](ph::gc::GCodeCommand&) -> ph::gc::Step { cmd_ACCELEROMETER_QUERY(); },
                               std::string("Query accelerometer for the current values"));
    gcode.register_mux_command("ACCELEROMETER_DEBUG_READ", "CHIP", name, [this](ph::gc::GCodeCommand&) -> ph::gc::Step { cmd_ACCELEROMETER_DEBUG_READ(); },
                               std::string("Query register (for debugging)"));
    gcode.register_mux_command("ACCELEROMETER_DEBUG_WRITE", "CHIP", name, [this](ph::gc::GCodeCommand&) -> ph::gc::Step { cmd_ACCELEROMETER_DEBUG_WRITE(); },
                               std::string("Set register (for debugging)"));
}

void Adxl345::build_config() {
    uint32_t cmdqueue = spi_->get_command_queue();
    query_adxl345_cmd_ = mcu_->lookup_command("query_adxl345 oid=%c rest_ticks=%u", cmdqueue);
    query_status_cmd_ = mcu_->lookup_query_command("query_adxl345_status oid=%c",
                                                   "sensor_bulk_status oid=%c clock=%u query_ticks=%u next_sequence=%hu buffered=%u possible_overflows=%hu",
                                                   oid_, cmdqueue);
}

void Adxl345::cmd_ACCELEROMETER_MEASURE() { throw NotPortedError("AccelCommandHelper.cmd_ACCELEROMETER_MEASURE", 4); }
void Adxl345::cmd_ACCELEROMETER_QUERY() { throw NotPortedError("AccelCommandHelper.cmd_ACCELEROMETER_QUERY", 4); }
void Adxl345::cmd_ACCELEROMETER_DEBUG_READ() { throw NotPortedError("AccelCommandHelper.cmd_ACCELEROMETER_DEBUG_READ", 4); }
void Adxl345::cmd_ACCELEROMETER_DEBUG_WRITE() { throw NotPortedError("AccelCommandHelper.cmd_ACCELEROMETER_DEBUG_WRITE", 4); }

ModulePtr adxl345_load_config(Printer&, Config& config) { return std::make_shared<Adxl345>(config); }
ModulePtr adxl345_load_config_prefix(Printer&, Config& config) { return std::make_shared<Adxl345>(config); }

}  // namespace ph::kc
