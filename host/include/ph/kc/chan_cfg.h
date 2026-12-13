// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdio>
#include <vector>
#include <ph/kc/configfile.h>
#include <ph/kc/registry.h>
namespace ph::kc::chan {
void write_settings_jsonl(std::FILE* f, const std::vector<SettingLine>& lines);   // contract 5.2
void write_objects_jsonl(std::FILE* f, const ModuleRegistry& registry);           // contract 5.2
}  // namespace ph::kc::chan
