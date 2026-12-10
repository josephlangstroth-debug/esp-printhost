// SPDX-License-Identifier: GPL-3.0-only
// K/extras/heaters.py PrinterHeaters; see heaters.h.
#include "heaters.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "ph/cfg/modules.h"
#include "ph/cfg/wrapper.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/labels_io.h>
#include <ph/kc/printer.h>
#include <ph/kc/status.h>
#include "heater.h"
#include "sensors_default.h"

namespace ph::kc {

HeatersUnit::HeatersUnit(Printer& printer) : printer_(printer) {
    printer.register_event_handler("klippy:ready", lbl::PrinterHeatersHandleReady, [this](const EventArgs&) { handle_ready(); });
    printer.register_event_handler("gcode:request_restart", lbl::PrinterHeatersTurnOffAllHeaters, [this](const EventArgs&) { turn_off_all_heaters(); });
    GCodeDispatch& gcode = printer.gcode();
    gcode.register_command("TURN_OFF_HEATERS", lbl::PrinterHeatersCmdTURNOFFHEATERS, [this](ph::gc::GCodeCommand&) -> ph::gc::Step { cmd_TURN_OFF_HEATERS(); },
                           false, std::string("Turn off all heaters"));
    gcode.register_command("M105", lbl::PrinterHeatersCmdM105, [this](ph::gc::GCodeCommand&) -> ph::gc::Step { cmd_M105(); }, true);
    gcode.register_command("TEMPERATURE_WAIT", lbl::PrinterHeatersCmdTEMPERATUREWAIT, [this](ph::gc::GCodeCommand&) -> ph::gc::Step { cmd_TEMPERATURE_WAIT(); },
                           false, std::string("Wait for a temperature on a sensor"));
}

// The table is embedded, so the configfile object is not asked to read a file (heaters.py:256-263); dconfig is a Config over a private store and tracker.
void HeatersUnit::load_config(Config&) {
    have_load_sensors_ = true;
    std::unique_ptr<DefaultSensors> defaults = make_default_sensors();
    Config dconfig(printer_, ph::cfg::ConfigWrapper(defaults->store, defaults->tracker, "printer"));
    for (Config& c : dconfig.get_prefix_sections(""))
        printer_.load_object(dconfig, c.get_name(), Printer::OnMissing::Raise, lbl::PrinterHeatersLoadConfig);
}

void HeatersUnit::add_sensor_factory(const std::string& sensor_type, SensorFactory factory) {
    for (auto& f : factories_)
        if (f.first == sensor_type) { f.second = std::move(factory); return; }
    factories_.emplace_back(sensor_type, std::move(factory));
}

std::shared_ptr<TempSensor> HeatersUnit::setup_sensor(Config& config) {
    if (!have_load_sensors_) load_config(config);
    std::string sensor_type = as_str(config.get("sensor_type"));
    for (auto& f : factories_)
        if (f.first == sensor_type) return f.second(config);
    throw ConfigError("Unknown temperature sensor '" + sensor_type + "'");
}

void HeatersUnit::register_sensor(Config& config, const std::optional<std::string>& gcode_id) {
    available_sensors_.push_back(config.get_name());
    std::string id;
    if (gcode_id) {
        id = *gcode_id;
    } else {
        PyVal read = config.get("gcode_id", PyVal::none());
        if (is_none(read)) return;
        id = as_str(read);
    }
    if (gcode_ids_.count(id)) throw ConfigError("G-Code sensor id " + id + " already registered");
    gcode_ids_.insert(id);
}

void HeatersUnit::register_monitor(Config& config) { available_monitors_.push_back(config.get_name()); }

void HeatersUnit::handle_ready() { has_started_ = true; }

// heaters.py:306-309: the three lists in that key order; an empty list stays a List (REF/m01 s.jsonl line 1)
StatusVal HeatersUnit::get_status(double) {
    auto names = [](const std::vector<std::string>& from) {
        StatusVal list = StatusVal::list();
        for (const std::string& name : from) list.push(StatusVal::str(name));
        return list;
    };
    StatusVal status = StatusVal::dict();
    status.set("available_heaters", names(available_heaters_));
    status.set("available_sensors", names(available_sensors_));
    status.set("available_monitors", names(available_monitors_));
    return status;
}

std::vector<std::string> HeatersUnit::sensor_factory_names() const {
    std::vector<std::string> names;
    for (const auto& f : factories_) names.push_back(f.first);
    return names;
}

std::shared_ptr<Heater> HeatersUnit::setup_heater(Config& config, const std::string& gcode_id) {
    std::vector<std::string> words = ph::cfg::py_split_words(config.get_name());
    std::string heater_name = words.empty() ? std::string() : words.back();
    for (const auto& h : heaters_)
        if (h.first == heater_name) throw ConfigError("Heater " + heater_name + " already registered");
    std::shared_ptr<TempSensor> sensor = setup_sensor(config);
    std::shared_ptr<Heater> heater = std::make_shared<HeaterUnit>(config, sensor);
    heaters_.emplace_back(heater_name, heater);
    register_sensor(config, gcode_id);
    available_heaters_.push_back(config.get_name());
    return heater;
}

std::shared_ptr<Heater> HeatersUnit::lookup_heater(const std::string& name) {
    for (const auto& h : heaters_)
        if (h.first == name) return h.second;
    throw ConfigError("Unknown heater '" + name + "'");
}

void HeatersUnit::cmd_TURN_OFF_HEATERS() { throw NotPortedError("PrinterHeaters.cmd_TURN_OFF_HEATERS", 4); }
void HeatersUnit::cmd_M105() { throw NotPortedError("PrinterHeaters.cmd_M105", 4); }
void HeatersUnit::cmd_TEMPERATURE_WAIT() { throw NotPortedError("PrinterHeaters.cmd_TEMPERATURE_WAIT", 4); }
// heaters.py:310-312: set_temp(0.) of every heater in insertion order; print_time is unused
void HeatersUnit::turn_off_all_heaters(double) {
    for (const auto& h : heaters_) h.second->set_temp(0.);
}
void HeatersUnit::wait_for_temperature(const std::shared_ptr<Heater>&) { throw NotPortedError("PrinterHeaters._wait_for_temperature", 4); }

ModulePtr heaters_load_config(Printer& printer, Config&) { return std::make_shared<HeatersUnit>(printer); }

}  // namespace ph::kc
