// SPDX-License-Identifier: GPL-3.0-only
// HostEnv::expanduser (contract 4.7): os.path.expanduser for the one form the config uses, "~" or "~/..."; "~user" and every other text stay unchanged.
#include <ph/kc/hostenv.h>

namespace ph::kc {

std::string HostEnv::expanduser(std::string_view path) const {
    if (path == "~") return home();
    if (path.size() >= 2 && path[0] == '~' && path[1] == '/') return home() + std::string(path.substr(1));
    return std::string(path);
}

}  // namespace ph::kc
