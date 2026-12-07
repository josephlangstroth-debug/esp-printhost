// SPDX-License-Identifier: GPL-3.0-only
// K/extras/adc_temperature.py: the ADC-to-temperature sensor. Task I.5 declares only the factory body that the `thermistor` section rows call; the
// sensor class itself arrives with the ADC sensors.
#pragma once
#include <memory>
#include <ph/kc/config.h>
#include "sensors.h"

namespace ph::kc {

// thermistor.py:72-83 PrinterThermistor(config, params). A shell until the ADC sensors are ported: throws NotPortedError("PrinterThermistor.create", 3).
std::shared_ptr<TempSensor> make_thermistor_sensor(Config& config, const ThermistorParams& params);

}  // namespace ph::kc
