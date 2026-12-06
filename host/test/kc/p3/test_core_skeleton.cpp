// SPDX-License-Identifier: GPL-3.0-only
// core_skeleton_links (contract 3.1): the skeleton links, the five label arrays hold no common text, all_labels() is sorted and unique and holds the
// seeds, and every list of FactoryTable keeps its order. module.cpp is frozen with real bodies, so every hook list is tested here.
#include "../kctest.h"
#include <ph/kc/labels.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/labels_io.h>
#include <ph/kc/labels_mcu.h>
#include <ph/kc/labels_misc.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/config.h>
#include "p3_testenv.h"
#include <algorithm>
#include <initializer_list>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
struct Named { const char* name; const char* const* items; size_t n; };

// "" or "label '<text>' is held by <array> and <array>" for the first text found in two arrays (a text that occurs twice in one array counts too)
std::string find_dup(const std::vector<Named>& arrays) {
    std::map<std::string, std::string> first;
    for (const Named& a : arrays) {
        for (size_t i = 0; i < a.n; i++) {
            auto ins = first.emplace(a.items[i], a.name);
            if (!ins.second) return "label '" + std::string(a.items[i]) + "' is held by " + ins.first->second + " and " + a.name;
        }
    }
    return std::string();
}
}  // namespace

KC_TEST(core_skeleton_links) {
  using namespace ph::kc;
  KC_CHECK_EQ(find_dup({{"kLabelsCore", lbl::kLabelsCore, std::size(lbl::kLabelsCore)}, {"kLabelsMcu", lbl::kLabelsMcu, std::size(lbl::kLabelsMcu)},
                        {"kLabelsMotion", lbl::kLabelsMotion, std::size(lbl::kLabelsMotion)}, {"kLabelsIo", lbl::kLabelsIo, std::size(lbl::kLabelsIo)},
                        {"kLabelsMisc", lbl::kLabelsMisc, std::size(lbl::kLabelsMisc)}}), std::string());
  const char* const a[] = {"x", "y"}; const char* const b[] = {"y"};
  KC_CHECK_EQ(find_dup({{"A", a, 2}, {"B", b, 1}}), std::string("label 'y' is held by A and B"));
  auto all = all_labels(); CHECK(std::is_sorted(all.begin(), all.end())); CHECK(std::adjacent_find(all.begin(), all.end()) == all.end());
  for (const char* seed : {"<anon>", "ReactorCallback.invoke", "add_printer_objects", "add_early_printer_objects", "load_config", "load_config_prefix",
       "MCU._mcu_identify", "ToolHead.__init__", "PrinterHeaters.load_config", "GCodeMacro.cmd"}) CHECK(std::binary_search(all.begin(), all.end(), std::string(seed)));
  { const auto& e = full_factory_table().entries(); CHECK(std::is_sorted(e.begin(), e.end(), [](const FactoryEntry& x, const FactoryEntry& y) { return std::string(x.module) < std::string(y.module); })); }   // holds when tracks add rows
  { const auto& h = full_factory_table().construction_hooks(); CHECK(std::is_sorted(h.begin(), h.end(), [](const FactoryTable::ConstructionHook& x, const FactoryTable::ConstructionHook& y) { return x.order < y.order; })); }
  FactoryTable t; auto f = [](Printer&, Config&) -> ModulePtr { return nullptr; };
  t.add({"zz", UnitStatus::Stub, f, nullptr, "U1"}); t.add({"aa", UnitStatus::Implemented, f, nullptr, "U2"});
  KC_CHECK_EQ(std::string(t.entries()[0].module), std::string("aa")); CHECK(t.find("zz") && !t.find("nope"));
  bool dup = false; try { t.add({"aa", UnitStatus::Out, nullptr, nullptr, "U3"}); } catch (const std::logic_error&) { dup = true; } CHECK(dup);
  t.add_construction_hook("b", 20, [](Printer&) {}); t.add_construction_hook("a", 10, [](Printer&) {});
  KC_CHECK_EQ(std::string(t.construction_hooks()[0].name), "a");
  t.add_early_hook("e2", 20, [](Printer&, Config&) {}); t.add_early_hook("e1", 10, [](Printer&, Config&) {});   // module.cpp is frozen with real bodies: every hook list is tested here
  t.add_late_hook("l2", 20, [](Printer&, Config&) {}); t.add_late_hook("l1", 10, [](Printer&, Config&) {});
  KC_CHECK_EQ(t.early_hooks().size(), (size_t)2); KC_CHECK_EQ(std::string(t.early_hooks()[0].name) + t.early_hooks()[1].name, std::string("e1e2"));
  KC_CHECK_EQ(t.late_hooks().size(), (size_t)2); KC_CHECK_EQ(std::string(t.late_hooks()[0].name) + t.late_hooks()[1].name, std::string("l1l2"));
  { TestHostEnv env; env.put("a/b.txt", "x"); CHECK(env.vfs().write_replace("/home/pi/a/c.txt", "y") == ph::cfg::kFsOk); }   // the sink of TestHostEnv (contract Changes 45)
}
