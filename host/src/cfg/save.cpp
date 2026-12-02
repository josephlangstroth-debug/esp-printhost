// SPDX-License-Identifier: GPL-3.0-only
// ConfigAutoSave.set / remove_section / cmd_SAVE_CONFIG (klippy/configfile.py:317-394 at the pin).
#include "ph/cfg/save.h"

#include "ph/cfg/loader.h"
#include "ph/cfg/path.h"
#include "ph/cfg/pyrules.h"

#include <algorithm>
#include <cstdio>
#include <utility>

namespace ph::cfg {

AutoSave::AutoSave(const ConfigStore& loaded_autosave) : state_(loaded_autosave) {}

int AutoSave::set(std::string_view section, std::string_view option, std::string value) {
    if (section == "DEFAULT") return -1;
    if (!is_ascii(option)) return -3;
    // all or nothing: a limit leaves the state exactly as it was (see ConfigStore::set_checked)
    if (!state_.set_checked(section, ascii_lower(option), value, Origin{})) return -2;
    // pending: a section that is absent or None starts over, an existing one keeps its position
    std::string sec(section), opt(option);
    auto it = std::find_if(pending_.items.begin(), pending_.items.end(), [&](const auto& p) { return p.first == sec; });
    if (it == pending_.items.end()) {
        pending_.items.emplace_back(sec, std::vector<std::pair<std::string, std::string>>{});
        it = pending_.items.end() - 1;
    } else if (!it->second) {
        it->second = std::vector<std::pair<std::string, std::string>>{};
    }
    auto& opts = *it->second;
    auto o = std::find_if(opts.begin(), opts.end(), [&](const auto& p) { return p.first == opt; });
    if (o == opts.end()) opts.emplace_back(opt, std::move(value));
    else o->second = std::move(value);
    pending_.pending = true;
    return 0;
}

void AutoSave::remove_section(std::string_view section) {
    std::string sec(section);
    auto it = std::find_if(pending_.items.begin(), pending_.items.end(), [&](const auto& p) { return p.first == sec; });
    if (state_.remove_section(section)) {
        if (it == pending_.items.end()) pending_.items.emplace_back(sec, std::nullopt);
        else it->second = std::nullopt;
        pending_.pending = true;
    } else if (it != pending_.items.end() && it->second) {
        pending_.items.erase(it);
        pending_.pending = true;
    }
}

PendingStatus AutoSave::pending() const { return pending_; }

namespace {

SavePlan fail(const char* code, const char* text) {
    SavePlan p;
    p.error.code = code;
    p.error.klipper_text = text;
    p.error.text = text;
    return p;
}

bool ends_with(std::string_view s, std::string_view suffix) { return s.size() >= suffix.size() && s.substr(s.size() - suffix.size()) == suffix; }

}  // namespace

SavePlan AutoSave::plan(std::string_view main_path, FileSource& fs, const Clock& clock, const Limits& limits) const {
    SavePlan out;
    if (state_.sections().empty()) {
        out.noop = true;
        return out;
    }
    // the autosave block: '\n'.join(("#*# " + l).strip() per line) behind "\n" + header.rstrip(), followed by ""
    std::string cfgname(main_path);
    if (cfgname.empty() || cfgname[0] != '/') cfgname = py_join("/", cfgname);
    std::string body = state_.write_config_string();
    std::string block = "\n";
    block.append(py_rstrip(kAutosaveHeader));
    block += '\n';
    size_t i = 0;
    for (;;) {
        size_t nl = body.find('\n', i);
        std::string line = "#*# ";
        line.append(nl == std::string::npos ? std::string_view(body).substr(i) : std::string_view(body).substr(i, nl - i));
        block.append(py_strip(line));
        block += '\n';
        if (nl == std::string::npos) break;
        i = nl + 1;
    }
    // (the final "" of the list joins to the trailing newline already added above)
    std::string data;
    int rc = read_config_file(fs, cfgname, limits, data);
    if (rc == kReadTooBig) {
        SavePlan p;
        p.error.code = "ph-limit-file";
        p.error.text = "[host] config file '" + cfgname + "' is larger than " + std::to_string(limits.max_file_bytes) + " bytes";
        return p;
    }
    if (rc != kReadOk) return fail("save.unreadable", "Unable to read existing config on SAVE_CONFIG");
    AutosaveSplit old = find_autosave_data_inplace(std::move(data));
    std::string regular = strip_duplicates(old.regular, state_);
    std::string().swap(old.regular);  // B2: release the intermediate copies of a large top file as soon as they are dead
    std::string merged(py_rstrip(regular));
    std::string().swap(regular);
    merged += block;
    if (merged.size() > limits.max_file_bytes) {  // the loader would refuse to read it back (kReadTooBig)
        SavePlan p;
        p.error.code = "ph-limit-file";
        p.error.text = "[host] config file '" + cfgname + "' is larger than " + std::to_string(limits.max_file_bytes) + " bytes";
        return p;
    }
    AutosaveSplit again = find_autosave_data(merged);
    if (again.autosave.empty()) return fail("save.corrupt", "Existing config autosave is corrupted. Can't complete SAVE_CONFIG");
    ConfigStore regular_store(limits);
    LoadReport rep;
    build_fileconfig_with_includes_moved(fs, std::move(again.regular), cfgname, regular_store, rep, limits);
    for (const Diag& d : rep.diags) {
        if (d.sev != Sev::Error) continue;
        if (d.klipper_text.empty()) {  // a host limit: not a Klipper outcome
            SavePlan p;
            p.error = d;
            return p;
        }
        return fail("save.unparsable", "Unable to parse existing config on SAVE_CONFIG");
    }
    // _disallow_include_conflicts
    std::vector<std::string_view> opts;
    for (const SectionRec& s : state_.sections()) {
        std::string_view sname = state_.name_of(s);
        state_.options(sname, opts);
        for (std::string_view o : opts) {
            if (regular_store.has_option(sname, o)) {
                std::string msg = "SAVE_CONFIG section '" + std::string(sname) + "' option '" + std::string(o) + "' conflicts with included value";
                SavePlan p = fail("save.conflict", "");
                p.error.klipper_text = msg;
                p.error.text = msg;
                p.error.section = std::string(sname);
                p.error.option = std::string(o);
                return p;
            }
        }
    }
    std::string stamp = clock.stamp(fs, cfgname);
    out.main_name = cfgname;
    if (ends_with(cfgname, ".cfg")) {
        std::string stem = cfgname.substr(0, cfgname.size() - 4);
        out.backup_name = stem + stamp + ".cfg";
        out.temp_name = stem + "_autosave.cfg";
    } else {
        out.backup_name = cfgname + stamp;
        out.temp_name = cfgname + "_autosave";
    }
    out.new_text = std::move(merged);
    out.ok = true;
    return out;
}

int AutoSave::apply(const SavePlan& plan, FileSink& sink) const {
    if (!plan.ok) return kFsIo;
    if (int r = sink.copy(plan.main_name, plan.backup_name)) return r;
    if (int r = sink.write_replace(plan.temp_name, plan.new_text)) return r;
    return sink.rename(plan.temp_name, plan.main_name);
}

std::string SeqClock::stamp(FileSource& fs, std::string_view main_path) const {
    std::string head, tail;
    py_split(main_path, head, tail);
    const bool cfg = ends_with(tail, ".cfg");
    const std::string stem = cfg ? tail.substr(0, tail.size() - 4) : tail;
    const std::string prefix = stem + "-seq";
    const std::string suffix = cfg ? ".cfg" : "";
    std::vector<std::string> names;
    long long best = 0;
    if (fs.list(head.empty() ? "/" : head, names)) {
        for (const std::string& n : names) {
            if (n.size() <= prefix.size() + suffix.size() || n.compare(0, prefix.size(), prefix) != 0 || !ends_with(n, suffix)) continue;
            std::string digits = n.substr(prefix.size(), n.size() - prefix.size() - suffix.size());
            if (digits.empty() || digits.size() > 9 || !std::all_of(digits.begin(), digits.end(), [](char c) { return c >= '0' && c <= '9'; })) continue;
            best = std::max(best, std::stoll(digits));
        }
    }
    char buf[32];
    std::snprintf(buf, sizeof buf, "-seq%06lld", best + 1);
    return buf;
}

}  // namespace ph::cfg
