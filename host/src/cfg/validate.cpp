// SPDX-License-Identifier: GPL-3.0-only
#include "ph/cfg/validate.h"

#include "ph/cfg/pyrules.h"

#include <map>

namespace ph::cfg {

void check_unused(const ConfigStore& config, const AccessTracker& tracker, const ConfigStore& autosave, const std::set<std::string>& objects,
                  LoadReport& report, std::vector<SettingEntry>& settings) {
    settings.clear();
    std::set<std::string> valid(objects.begin(), objects.end());
    for (const auto& it : tracker.items()) valid.insert(it.first.first);
    std::set<std::pair<std::string, std::string>> exempt;  // autosave_options
    std::vector<std::string_view> opts;
    for (const SectionRec& s : autosave.sections()) {
        std::string sec = ascii_lower(autosave.name_of(s));
        autosave.options(autosave.name_of(s), opts);
        for (std::string_view o : opts) {
            exempt.emplace(sec, ascii_lower(o));
            valid.insert(sec);  // valid_sections gets the sections of the keys, so a section with no options adds nothing
        }
    }
    bool failed = false;
    auto fail = [&](const char* code, std::string text, Origin where, const std::string& section, const std::string& option) {
        Diag d;
        d.sev = Sev::Error;
        d.code = code;
        d.klipper_text = text;
        d.text = std::move(text);
        d.where = where;
        d.section = section;
        d.option = option;
        report.add(std::move(d));
        failed = true;
    };
    for (const SectionRec& s : config.sections()) {
        std::string_view name = config.name_of(s);
        std::string sec = ascii_lower(name);
        if (!valid.count(sec)) {
            fail("config.section-unknown", "Section '" + sec + "' is not a valid config section", s.origin, std::string(name), "");
            continue;
        }
        config.options(name, opts);
        for (std::string_view raw : opts) {
            std::string o = ascii_lower(raw);
            if (tracker.contains(sec, o) || exempt.count({sec, o})) continue;
            Origin where = s.origin;  // own option, else the [DEFAULT] one
            bool own = false;
            for (const OptionRec& r : s.opts)
                if (config.name_of(r) == raw) {
                    where = r.origin;
                    own = true;
                }
            if (!own)
                for (const OptionRec& r : config.defaults().opts)
                    if (config.name_of(r) == raw) where = r.origin;
            fail("config.option-unknown", "Option '" + o + "' is not valid in section '" + sec + "'", where, std::string(name), std::string(raw));
        }
    }
    if (failed) return;
    std::map<std::string, size_t> group;
    std::vector<std::vector<SettingEntry>> groups;
    for (const auto& it : tracker.items()) {
        auto g = group.find(it.first.first);
        if (g == group.end()) {
            g = group.emplace(it.first.first, groups.size()).first;
            groups.emplace_back();
        }
        groups[g->second].push_back({it.first.first, it.first.second, it.second});
    }
    for (auto& g : groups)
        for (auto& e : g) settings.push_back(std::move(e));
}

}  // namespace ph::cfg
