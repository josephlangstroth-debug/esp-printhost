// SPDX-License-Identifier: GPL-3.0-only
// FactoryTable (contract 4.3): the rows sorted by module name, the hooks sorted by order. Landed by the base with real bodies because every
// track's test table and full_factory_table() use them before any hand-off.
// Module::get_status: the default of contract 4.2 (T0.7).
#include <ph/kc/module.h>
#include <ph/kc/errors.h>
#include <algorithm>
#include <stdexcept>
#include <string>

namespace ph::kc {
namespace {
// Insert before the first element whose order is greater: hooks of equal order keep their insertion order.
template <class V, class H>
void insert_by_order(V& v, const H& h) {
    auto it = std::upper_bound(v.begin(), v.end(), h, [](const H& a, const H& b) { return a.order < b.order; });
    v.insert(it, h);
}
}  // namespace

void FactoryTable::add(const FactoryEntry& e) {
    const std::string_view name(e.module);
    auto it = std::lower_bound(entries_.begin(), entries_.end(), name,
                               [](const FactoryEntry& x, std::string_view n) { return std::string_view(x.module) < n; });
    if (it != entries_.end() && std::string_view(it->module) == name)
        throw std::logic_error("FactoryTable: duplicate module '" + std::string(name) + "'");
    entries_.insert(it, e);
}

void FactoryTable::add_construction_hook(const char* name, int order, ConstructionFn fn) { insert_by_order(construction_, ConstructionHook{name, order, fn}); }
void FactoryTable::add_early_hook(const char* name, int order, ObjectsFn fn) { insert_by_order(early_, ObjectsHook{name, order, fn}); }
void FactoryTable::add_late_hook(const char* name, int order, ObjectsFn fn) { insert_by_order(late_, ObjectsHook{name, order, fn}); }

const FactoryEntry* FactoryTable::find(std::string_view module) const {
    auto it = std::lower_bound(entries_.begin(), entries_.end(), module,
                               [](const FactoryEntry& x, std::string_view n) { return std::string_view(x.module) < n; });
    return (it != entries_.end() && std::string_view(it->module) == module) ? &*it : nullptr;
}

const std::vector<FactoryEntry>& FactoryTable::entries() const { return entries_; }
const std::vector<FactoryTable::ConstructionHook>& FactoryTable::construction_hooks() const { return construction_; }
const std::vector<FactoryTable::ObjectsHook>& FactoryTable::early_hooks() const { return early_; }
const std::vector<FactoryTable::ObjectsHook>& FactoryTable::late_hooks() const { return late_; }

// contract 4.2 (frozen after T0.7): a class that says it has get_status and has no body is a shell, first reached at its first S record
StatusVal Module::get_status(double) { throw NotPortedError(std::string(class_label()) + ".get_status", 3); }

}  // namespace ph::kc
