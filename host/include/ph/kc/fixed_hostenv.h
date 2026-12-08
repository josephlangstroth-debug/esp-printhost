// SPDX-License-Identifier: GPL-3.0-only
// PC only (library ph_kc_runpc): the HostEnv of kc_run. home() is "/home/pi"; vfs() holds the private home directory (the --pi tree) mounted at
// /home/pi as source and sink (symbolic links are followed: the RatOS directory of the private home is a link, D34); read_proc_meminfo returns true
// with an empty text; read_host_temperature returns false.
#pragma once
#include <string>
#include "ph/cfg/dir_backend.h"
#include <ph/kc/hostenv.h>
namespace ph::kc {
class FixedHostEnv : public HostEnv {
public:
    explicit FixedHostEnv(const std::string& pi_dir);
    std::string home() const override;
    ph::cfg::Vfs& vfs() override;
    bool read_proc_meminfo(std::string& out) override;
    bool read_host_temperature(const std::string& path, std::string& out) override;
private:
    FixedHostEnv(const FixedHostEnv&) = delete;             // vfs_ holds a mount that points at backend_: a copy would point into the original
    FixedHostEnv& operator=(const FixedHostEnv&) = delete;
    ph::cfg::DirBackend backend_;                           // declared before vfs_: the mount points at it
    ph::cfg::Vfs vfs_;
};
}  // namespace ph::kc
