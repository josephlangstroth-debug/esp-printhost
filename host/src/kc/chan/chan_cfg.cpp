// SPDX-License-Identifier: GPL-3.0-only
// The settings and objects writers (contract 4.13 and 5.2): one JSON line per touched option and one per registry entry, byte-identical to hooks.py.
#include <ph/kc/chan_cfg.h>
#include <ph/kc/chan_json.h>
#include <ph/kc/pyval.h>
#include <stdexcept>
#include <string>

namespace ph::kc::chan {

namespace {

void put_line(std::FILE* f, const std::string& line, const char* what) {
    if (std::fwrite(line.data(), 1, line.size(), f) != line.size()) throw std::runtime_error(what);
}

}  // namespace

void write_settings_jsonl(std::FILE* f, const std::vector<SettingLine>& lines) {
    for (size_t i = 0; i < lines.size(); i++) {
        const SettingLine& s = lines[i];
        std::string r = "{\"i\":" + std::to_string(i) + ",\"sec\":";
        json_str(r, s.section);
        r += ",\"opt\":";
        json_str(r, s.option);
        r += ",\"ty\":";
        json_str(r, type_tag(s.value));
        r += ",\"val\":";
        json_pyval(r, s.value);
        r += ",\"acc\":" + std::to_string(s.access_index) + ",\"file\":" + (s.in_file ? "true" : "false") + "}\n";
        put_line(f, r, "write_settings_jsonl: write error");
    }
}

void write_objects_jsonl(std::FILE* f, const ModuleRegistry& registry) {
    const auto& entries = registry.entries();
    for (size_t i = 0; i < entries.size(); i++) {
        std::string r = "{\"i\":" + std::to_string(i) + ",\"name\":";
        json_str(r, entries[i].name);
        r += ",\"cls\":";
        json_str(r, ModuleRegistry::class_of(entries[i]));
        r += "}\n";
        put_line(f, r, "write_objects_jsonl: write error");
    }
}

}  // namespace ph::kc::chan
