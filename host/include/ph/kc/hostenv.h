// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <string>
#include <string_view>
#include "ph/cfg/vfs.h"
namespace ph::kc {
class HostEnv {                                        // everything a constructor touches outside the config; the ESP has its own in stage 4
public:
    virtual ~HostEnv() = default;
    virtual std::string home() const = 0;              // HOME for os.path.expanduser; "/home/pi" in kc_run (C12)
    virtual ph::cfg::Vfs& vfs() = 0;                   // the config tree and the save_variables file (read with FileSource, created with FileSink)
    virtual bool read_proc_meminfo(std::string& out) = 0;                                   // PrinterSysStats.__init__ (statistics.py:15-18); false = cannot open
    virtual bool read_host_temperature(const std::string& path, std::string& out) = 0;      // Temperature_HOST (not reached in file mode)
    // os.path.expanduser: "~" or a text that starts "~/" becomes home() + the rest; every other text is returned unchanged
    std::string expanduser(std::string_view path) const;
};
}
