// SPDX-License-Identifier: GPL-3.0-only
// McuAdc (contract 4.12): mcu.MCU_adc (mcu.py:485-541). The config callback runs inside klippy:connect; the analog_in_state handler is a shell
// (contract D2), and the response registration of _build_config has no effect in file mode, so it is not made.
#include <ph/kc/errors.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/pynum.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>

namespace ph::kc {

McuAdc::McuAdc(McuModel& mcu, KcPinParams& params) : mcu_(mcu), pin_(params.p.pin) {
    mcu_.register_config_callback([this] { build_config(); });
}

McuModel& McuAdc::get_mcu() { return mcu_; }

void McuAdc::setup_adc_sample(double sample_time, int sample_count, double minval, double maxval, int range_check_count) {
    sample_time_ = sample_time;
    sample_count_ = sample_count;
    min_sample_ = minval;
    max_sample_ = maxval;
    range_check_count_ = range_check_count;
}

void McuAdc::setup_adc_callback(double report_time, std::function<void(double read_time, double read_value)> callback) {
    report_time_ = report_time;
    callback_ = std::move(callback);
}

void McuAdc::build_config() {
    if (sample_count_ == 0) return;
    oid_ = mcu_.create_oid();
    mcu_.add_config_cmd("config_analog_in oid=" + std::to_string(oid_) + " pin=" + pin_);
    const int64_t clock = mcu_.get_query_slot(oid_);
    const int64_t sample_ticks = mcu_.seconds_to_clock(sample_time_);
    const double mcu_adc_max = mcu_.get_constant_float("ADC_MAX");
    const double max_adc = static_cast<double>(sample_count_) * mcu_adc_max;
    const int64_t report_clock = mcu_.seconds_to_clock(report_time_);
    // max(0, min(0xffff, int(x))); the upper bound goes through math.ceil
    const int64_t min_sample = std::max<int64_t>(0, std::min<int64_t>(0xffff, pynum::py_int(min_sample_ * max_adc)));
    const int64_t max_sample = std::max<int64_t>(0, std::min<int64_t>(0xffff, pynum::py_int(std::ceil(max_sample_ * max_adc))));
    mcu_.add_config_cmd("query_analog_in oid=" + std::to_string(oid_) + " clock=" + std::to_string(clock) + " sample_ticks=" + std::to_string(sample_ticks) +
                            " sample_count=" + std::to_string(sample_count_) + " rest_ticks=" + std::to_string(report_clock) +
                            " min_value=" + std::to_string(min_sample) + " max_value=" + std::to_string(max_sample) +
                            " range_check_count=" + std::to_string(range_check_count_),
                        true);
}

void McuAdc::handle_analog_in_state(const std::vector<Value>&) { throw NotPortedError("MCU_adc._handle_analog_in_state", 4); }

}  // namespace ph::kc
