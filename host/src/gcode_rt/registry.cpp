// SPDX-License-Identifier: GPL-3.0-only
#include "ph/gcode_rt/registry.h"

#include <algorithm>
#include <utility>

namespace ph::gc {

bool CommandRegistry::is_traditional(std::string_view cmd) { return is_traditional_gcode(cmd); }

// the name rule for a non-traditional command: cmd.upper() == cmd, cmd.replace('_', 'A').isalnum(),
// cmd[0] and cmd[1] not digits (ASCII only)
static bool legal_extended_name(const std::string& n) {
    if (n.empty()) return false;
    for (char c : n) {
        bool ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok) return false;
    }
    if (n[0] >= '0' && n[0] <= '9') return false;
    if (n.size() > 1 && n[1] >= '0' && n[1] <= '9') return false;
    return true;
}

void CommandRegistry::insert(const std::string& name, Entry e, bool when_not_ready) {
    if (ready_table_.count(name)) throw ConfigError("gcode command " + name + " already registered");
    if (!is_traditional(name)) {
        if (!legal_extended_name(name)) throw ConfigError("Can't register '" + name + "' as it is an invalid name");
        e.extended = true;
    }
    ++seq_;
    if (when_not_ready) {
        base_table_[name] = e;
        base_seq_[name] = seq_;
    }
    ready_seq_[name] = seq_;
    ready_table_[name] = std::move(e);
}

void CommandRegistry::register_command(const std::string& name, Handler fn, bool when_not_ready,
                                       std::optional<std::string> help) {
    Entry e;
    e.fn = std::move(fn);
    e.help = std::move(help);
    insert(name, std::move(e), when_not_ready);
    if (listener_) listener_("register", name);
}

std::optional<Entry> CommandRegistry::take_command(const std::string& name) {
    std::optional<Entry> old;
    auto it = ready_table_.find(name);
    if (it != ready_table_.end()) {
        old = std::move(it->second);
        ready_table_.erase(it);
    }
    base_table_.erase(name);
    ready_seq_.erase(name);
    base_seq_.erase(name);
    if (listener_) listener_("take", name);
    return old;
}

void CommandRegistry::put_command(const std::string& name, Entry e) {
    // an entry that was wrapped for extended parsing stays wrapped, whatever the new name is
    insert(name, std::move(e), false);
    if (listener_) listener_("put", name);
}

void CommandRegistry::register_mux_command(const std::string& cmd, const std::string& key,
                                           std::optional<std::string> value, Handler fn, std::optional<std::string> help) {
    auto it = mux_.find(cmd);
    if (it == mux_.end()) {
        register_command(cmd, [this, cmd](GCodeCommand& g) { return run_mux(cmd, g); }, false, std::move(help));
        it = mux_.emplace(cmd, Mux{key, {}}).first;
    }
    Mux& m = it->second;
    std::string vtxt = value ? *value : "None";
    if (m.key != key)
        throw ConfigError("mux command " + cmd + " " + key + " " + vtxt + " may have only one key (" + m.key + ")");
    if (m.values.count(value)) {
        std::string vals;
        for (const auto& kv : m.values) {
            if (!vals.empty()) vals += ", ";
            vals += kv.first ? "'" + *kv.first + "'" : std::string("None");
        }
        throw ConfigError("mux command " + cmd + " " + key + " " + vtxt + " already registered ({" + vals + "})");
    }
    m.values[value] = std::move(fn);
}

Step CommandRegistry::run_mux(const std::string& cmd, GCodeCommand& gcmd) {
    const Mux& m = mux_.at(cmd);
    std::optional<std::string> kp;
    if (m.values.count(std::nullopt))
        kp = gcmd.get_opt(m.key);
    else
        kp = gcmd.get(m.key);
    auto it = m.values.find(kp);
    if (it == m.values.end())
        throw CommandError("The value '" + (kp ? *kp : std::string("None")) + "' is not valid for " + m.key);
    Handler h = it->second;  // a copy: the handler may register more values
    return h(gcmd);
}

const Entry* CommandRegistry::find(const std::string& name) const {
    const auto& t = ready_flag_ ? ready_table_ : base_table_;
    auto it = t.find(name);
    return it == t.end() ? nullptr : &it->second;
}

std::vector<std::string> CommandRegistry::names() const {
    const auto& t = ready_flag_ ? ready_table_ : base_table_;
    std::vector<std::string> out;
    for (const auto& kv : t) out.push_back(kv.first);
    return out;
}

std::vector<std::string> CommandRegistry::names_in_order() const {
    const auto& seq = ready_flag_ ? ready_seq_ : base_seq_;
    std::vector<std::pair<uint64_t, std::string>> by_seq;
    for (const auto& kv : seq) by_seq.emplace_back(kv.second, kv.first);
    std::sort(by_seq.begin(), by_seq.end());
    std::vector<std::string> out;
    for (auto& p : by_seq) out.push_back(std::move(p.second));
    return out;
}

}  // namespace ph::gc
