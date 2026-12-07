// SPDX-License-Identifier: GPL-3.0-only
// K/extras/adc_temperature.py; see adc_temperature.h.
#include "adc_temperature.h"

#include <ph/kc/errors.h>

namespace ph::kc {

std::shared_ptr<TempSensor> make_thermistor_sensor(Config&, const ThermistorParams&) { throw NotPortedError("PrinterThermistor.create", 3); }

}  // namespace ph::kc
