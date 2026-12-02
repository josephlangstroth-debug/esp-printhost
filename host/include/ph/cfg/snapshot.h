// SPDX-License-Identifier: GPL-3.0-only
// ConfigSnapshot (design section 8): what the rest of the firmware sees of a loaded configuration. Plain C++ here; phase 2 wraps it.
#pragma once
#include "ph/cfg/loader.h"
#include "ph/cfg/store.h"
#include "ph/cfg/validate.h"
#include "ph/cfg/wrapper.h"

#include <memory>
#include <vector>

namespace ph::cfg {

struct ConfigSnapshot {
    std::shared_ptr<const ConfigStore> store;       // `config` is a view over it (the very store of Loaded::config, shared, not copied)
    std::vector<SettingEntry> settings;             // insertion order of first access (as given: check_unused fills it grouped by section)
    std::vector<DeprecationLog::Warning> warnings;  // DeprecationLog::status_warnings(): runtime warnings, then the deprecation records
};

// nullptr when the load did not succeed (!loaded.report.loaded()): the store of a failed load must never reach the printer.
std::shared_ptr<const ConfigSnapshot> build_snapshot(const Loaded&, const std::vector<SettingEntry>& settings, const DeprecationLog&);

}  // namespace ph::cfg
