// SPDX-License-Identifier: GPL-3.0-only
// The embedded default-sensor table: the text of K/extras/temperature_sensors.cfg as the private store PrinterHeaters reads its
// default sections from (K/extras/heaters.py:253-263, the 11 module sections and the 8 default thermistors).
#pragma once
#include "ph/cfg/store.h"
#include "ph/cfg/wrapper.h"

#include <memory>
#include <string>
#include <vector>

namespace ph::kc {

// The store and the tracker that its reads are recorded in: private to the default sensors, never the printer's.
struct DefaultSensors {
    ph::cfg::ConfigStore store;
    ph::cfg::AccessTracker tracker;
};

// The 19 sections in file order (the 11 module sections without options, then the 8 "thermistor <name>" sections with the options of
// the file); values are the text of the file, option names lower case.
std::unique_ptr<DefaultSensors> make_default_sensors();

// The names of those 19 sections, in the same order.
const std::vector<std::string>& default_sensor_section_names();

}  // namespace ph::kc
