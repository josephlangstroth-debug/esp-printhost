// SPDX-License-Identifier: GPL-3.0-only
// FixedHostEnv (contract 4.7): PC only. The skeleton's body answers with empty reads over a default Vfs; the core track mounts the private home.
#include <ph/kc/fixed_hostenv.h>

namespace ph::kc {

FixedHostEnv::FixedHostEnv(const std::string&) {}
std::string FixedHostEnv::home() const { return "/home/pi"; }
ph::cfg::Vfs& FixedHostEnv::vfs() { return vfs_; }
bool FixedHostEnv::read_proc_meminfo(std::string& out) { out.clear(); return true; }
bool FixedHostEnv::read_host_temperature(const std::string&, std::string&) { return false; }

}  // namespace ph::kc
