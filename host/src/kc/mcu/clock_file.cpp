// SPDX-License-Identifier: GPL-3.0-only
// ClockFile (contract 4.12): ClockSync and SecondarySync, file-mode paths only (clocksync.py:13-57, 164-217). The timer is registered like Klipper's
// `_get_clock_event` timer, with waketime NEVER, so its E row exists and its callback never runs in the config phase; a later run reaches a shell.
#include <ph/kc/errors.h>
#include <ph/kc/labels_mcu.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/printer.h>
#include <ph/kc/pynum.h>

namespace ph::kc {

ClockFile::ClockFile(Printer& printer, ClockFile* main) : printer_(printer), main_(main) {
    const char* owner = main ? lbl::SecondarySyncGetClockEvent : lbl::ClockSyncGetClockEvent;
    timer_ = printer_.register_timer(owner, [owner](double) -> double { throw NotPortedError(std::string(owner), 5); });
}

void ClockFile::connect_file(McuSink& sink, double mcu_freq, double eventtime) {
    freq_ = mcu_freq;
    sink.set_clock_est(1e12, eventtime, 0, 0);
    if (main_) { adj_offset_ = 0.0; adj_freq_ = mcu_freq; }
}

int64_t ClockFile::print_time_to_clock(double print_time) const {
    if (main_) return pynum::py_int((print_time - adj_offset_) * adj_freq_);
    return pynum::py_int(print_time * freq_);
}

double ClockFile::clock_to_print_time(int64_t clock) const {
    if (main_) return pynum::py_div(static_cast<double>(clock), adj_freq_) + adj_offset_;
    return pynum::py_div(static_cast<double>(clock), freq_);
}

double ClockFile::estimated_print_time(double) const { return 0.0; }

double ClockFile::mcu_freq() const { return freq_; }

void ClockFile::calibrate_clock(double, double) { throw NotPortedError("SecondarySync.calibrate_clock", 5); }

}  // namespace ph::kc
