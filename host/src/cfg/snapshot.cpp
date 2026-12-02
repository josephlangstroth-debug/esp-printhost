// SPDX-License-Identifier: GPL-3.0-only
#include "ph/cfg/snapshot.h"

namespace ph::cfg {

std::shared_ptr<const ConfigSnapshot> build_snapshot(const Loaded& loaded, const std::vector<SettingEntry>& settings, const DeprecationLog& dep) {
    if (!loaded.report.loaded()) return nullptr;
    auto s = std::make_shared<ConfigSnapshot>();
    s->store = loaded.config;
    s->settings = settings;
    s->warnings = dep.status_warnings();
    return s;
}

}  // namespace ph::cfg
