// SPDX-License-Identifier: GPL-3.0-only
// ModuleRegistry (contract 4.6): Klipper's printer.objects dict with its insertion order (klippy.py:70-113). The entries keep the order, the
// index finds a name; a replacement keeps the position, as a Python dict does.
#include <ph/kc/errors.h>
#include <ph/kc/registry.h>
#include <utility>

namespace ph::kc {

bool ModuleRegistry::contains(std::string_view name) const { return index_.find(name) != index_.end(); }

void ModuleRegistry::add(const std::string& name, ModulePtr obj) {
    if (contains(name)) throw ConfigError("Printer object '" + name + "' already created");   // klippy.py:73
    set(name, std::move(obj));
}

void ModuleRegistry::set(const std::string& name, ModulePtr obj) {
    auto it = index_.find(name);
    if (it != index_.end()) { entries_[it->second].obj = std::move(obj); return; }
    index_.emplace(name, entries_.size());
    entries_.push_back(ObjectEntry{name, std::move(obj)});
}

ModulePtr ModuleRegistry::get(std::string_view name) const {
    auto it = index_.find(name);
    return it == index_.end() ? ModulePtr() : entries_[it->second].obj;
}

const std::vector<ObjectEntry>& ModuleRegistry::entries() const { return entries_; }

std::vector<ObjectEntry> ModuleRegistry::with_module_prefix(std::string_view module) const {   // klippy.py:81-89
    std::vector<ObjectEntry> out;
    auto it = index_.find(module);
    if (it != index_.end()) out.push_back(entries_[it->second]);
    const std::string prefix = std::string(module) + ' ';
    for (const ObjectEntry& e : entries_)
        if (e.name.compare(0, prefix.size(), prefix) == 0) out.push_back(e);
    return out;
}

std::set<std::string> ModuleRegistry::names() const {
    std::set<std::string> out;
    for (const ObjectEntry& e : entries_) out.insert(e.name);
    return out;
}

void ModuleRegistry::destroy_back_to_front() {
    while (!entries_.empty()) {
        ObjectEntry e = std::move(entries_.back());   // the entry is out of the registry before its destructor runs
        entries_.pop_back();
        index_.erase(e.name);
    }
}

const char* ModuleRegistry::class_of(const ObjectEntry& e) { return e.obj ? e.obj->class_label() : "NoneType"; }

}  // namespace ph::kc
