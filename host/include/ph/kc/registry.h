// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>
#include <ph/kc/module.h>
namespace ph::kc {
struct ObjectEntry { std::string name; ModulePtr obj; };     // obj == nullptr is Python None (module-only sections: adc_temperature, thermistor <name>, ...)
class ModuleRegistry {
public:
    bool contains(std::string_view name) const;
    // printer.add_object: appends; throws ConfigError("Printer object '<name>' already created") (klippy.py:73). No E row (Printer writes it).
    void add(const std::string& name, ModulePtr obj);
    // self.objects[name] = obj (klippy.py:112, :115): inserts at the end or replaces IN PLACE. No error, no E row.
    void set(const std::string& name, ModulePtr obj);
    ModulePtr get(std::string_view name) const;               // nullptr when absent OR None: use contains() to tell
    const std::vector<ObjectEntry>& entries() const;          // insertion order = printer.objects order
    // lookup_objects(module=...) (klippy.py:81-89): the entry named `module` first when present, then the names that start with module + ' ', in order
    std::vector<ObjectEntry> with_module_prefix(std::string_view module) const;
    std::set<std::string> names() const;                      // the exact registered names (check_unused, C17)
    void destroy_back_to_front();                             // destroys the objects from the last registered to the first (Printer::~Printer): a later-built unit that shares objects of an earlier one dies first
    static const char* class_of(const ObjectEntry& e);        // e.obj->class_label(), "NoneType" for nullptr
private:
    std::vector<ObjectEntry> entries_;
    std::map<std::string, size_t, std::less<>> index_;        // name -> position in entries_
};
}
