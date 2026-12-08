// SPDX-License-Identifier: GPL-3.0-only
// The print-path units of the misc track (contract 6.4 rows virtual_sdcard, print_stats, pause_resume; K/extras/virtual_sdcard.py:17-48, print_stats.py:8-17,
// pause_resume.py:8-32; F2c 3.8, 3.9). Every body that runs after the config phase is a shell (plan 4).
#pragma once
#include <string>
#include <ph/kc/module.h>

namespace ph::kc {

// VirtualSD: the SD card directory (path option, expanded and normalised) and the twelve commands
class VirtualSd : public Module {
public:
    static constexpr const char* kLabel = "VirtualSD";
    VirtualSd(Printer& printer, Config& config);
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    // os.path.normpath(os.path.expanduser(path)); the file listing of plan 4 and the SD print path (R.12) start from it
    const std::string& sdcard_dirname() const { return sdcard_dirname_; }
    // virtual_sdcard.py:225 work_handler(eventtime): the print loop; a shell of plan 4 (contract 6.4 row virtual_sdcard)
    [[noreturn]] void work_handler(double eventtime);
private:
    std::string sdcard_dirname_;
};

ModulePtr make_virtual_sdcard(Printer& printer, Config& config);   // virtual_sdcard.cpp
ModulePtr make_print_stats(Printer& printer, Config& config);      // print_stats.cpp
ModulePtr make_pause_resume(Printer& printer, Config& config);     // pause_resume.cpp

}  // namespace ph::kc
