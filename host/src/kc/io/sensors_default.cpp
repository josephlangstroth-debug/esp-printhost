// SPDX-License-Identifier: GPL-3.0-only
// The embedded default-sensor table (K/extras/temperature_sensors.cfg:6-113); see sensors_default.h.
#include "sensors_default.h"

#include <cstddef>

namespace ph::kc {
namespace {

struct Opt {
    const char* name;
    const char* value;
};
struct Sec {
    const char* name;
    std::vector<Opt> opts;
};

// (t1, r1, t2, r2, t3, r3) thermistor rows, as written in the file
std::vector<Opt> three_points(const char* t1, const char* r1, const char* t2, const char* r2, const char* t3, const char* r3) {
    return {{"temperature1", t1}, {"resistance1", r1}, {"temperature2", t2}, {"resistance2", r2}, {"temperature3", t3}, {"resistance3", r3}};
}

const std::vector<Sec>& table() {
    static const std::vector<Sec> t = {
        {"adc_temperature", {}},
        {"bme280", {}},
        {"ds18b20", {}},
        {"htu21d", {}},
        {"sht3x", {}},
        {"aht10", {}},
        {"lm75", {}},
        {"spi_temperature", {}},
        {"temperature_host", {}},
        {"temperature_mcu", {}},
        {"temperature_combined", {}},
        {"thermistor ATC Semitec 104GT-2", three_points("20", "126800", "150", "1360", "300", "80.65")},
        {"thermistor ATC Semitec 104NT-4-R025H42G", three_points("25", "100000", "160", "1074", "300", "82.78")},
        {"thermistor EPCOS 100K B57560G104F", three_points("25", "100000", "150", "1641.9", "250", "226.15")},
        {"thermistor Generic 3950", three_points("25", "100000", "150", "1770", "250", "230")},
        {"thermistor SliceEngineering 450", three_points("25", "500000", "200", "3734", "400", "240")},
        {"thermistor TDK NTCG104LH104JT1", three_points("25", "100000", "50", "31230", "125", "2066")},
        {"thermistor Honeywell 100K 135-104LAG-J01", {{"temperature1", "25"}, {"resistance1", "100000"}, {"beta", "3974"}}},
        {"thermistor NTC 100K MGB18-104F39050L32", {{"temperature1", "25"}, {"resistance1", "100000"}, {"beta", "4100"}}},
    };
    return t;
}

}  // namespace

std::unique_ptr<DefaultSensors> make_default_sensors() {
    auto d = std::make_unique<DefaultSensors>();
    for (const Sec& s : table()) {
        ph::cfg::SectionRec& rec = d->store.open_section(s.name, ph::cfg::Origin{});
        for (const Opt& o : s.opts) d->store.set_value(rec, o.name, o.value, ph::cfg::Origin{});
    }
    return d;
}

const std::vector<std::string>& default_sensor_section_names() {
    static const std::vector<std::string> names = [] {
        std::vector<std::string> v;
        for (const Sec& s : table()) v.emplace_back(s.name);
        return v;
    }();
    return names;
}

}  // namespace ph::kc
