// SPDX-License-Identifier: GPL-3.0-only
// FixedHostEnv (contract 4.7): PC only. The private home of kc_run (the --pi directory) is mounted at /home/pi as source and sink; symbolic links are
// followed by the operating system (the RatOS directory of the private home is a link, D34).
#include <ph/kc/fixed_hostenv.h>

namespace ph::kc {

FixedHostEnv::FixedHostEnv(const std::string& pi_dir) : backend_(pi_dir) { vfs_.mount("/home/pi", &backend_, &backend_); }
std::string FixedHostEnv::home() const { return "/home/pi"; }
ph::cfg::Vfs& FixedHostEnv::vfs() { return vfs_; }
bool FixedHostEnv::read_proc_meminfo(std::string& out) { out.clear(); return true; }
bool FixedHostEnv::read_host_temperature(const std::string&, std::string&) { return false; }

}  // namespace ph::kc
