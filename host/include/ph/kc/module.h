// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <ph/kc/status.h>
namespace ph::kc {
class Printer; class Config;

// Every object of printer.objects derives from Module (a Python object that has a class name). Helper objects that are not in the registry
// (Heater, McuStepper, ...) need not.
class Module {
public:
    virtual ~Module() = default;
    virtual const char* class_label() const = 0;            // type(obj).__name__; written to objects.jsonl ("cls"); a null registry entry is "NoneType"
    virtual bool has_get_status() const { return false; }   // Klipper's object has get_status (the S channel, plans 3 and 4)
    // klippy get_status(eventtime) of the object (D13). Called only when has_get_status() is true. Keys in Klipper's dict order; the value is a Dict. The default
    // throws NotPortedError("<class_label>.get_status", 3), a shell like every other (the dispatch loop does not turn it into a Klipper error, 4.4), so a class that
    // returns true from has_get_status() and has no body fails loudly at its first S record (the S writer is off unless channel `s` is listed, 4.3).
    virtual StatusVal get_status(double eventtime);
};
using ModulePtr = std::shared_ptr<Module>;                  // nullptr = Python None

// THE UNIT INTERFACE every constructor implements: the factory is Klipper's load_config(config) or load_config_prefix(config) of one module.
// It reads the section through `config`, registers what the Python registers (in the same order), and returns the object (nullptr = None).
// It runs inside Printer::load_object, which stores the result AFTER the factory returns (klippy.py:112). A unit that adds a helper object
// itself calls printer.add_object(name, obj, by) (the Python's printer.add_object).
using FactoryFn = ModulePtr (*)(Printer& printer, Config& config);
using ConstructionFn = void (*)(Printer& printer);          // <module>.add_early_printer_objects(printer)   (klippy.py:39-40): Klipper says "early", the table says "construction" (it runs inside Printer.__init__)
using ObjectsFn = void (*)(Printer& printer, Config& config);   // <module>.add_printer_objects(config)      (klippy.py:120-125)
enum class UnitStatus { Implemented, Stub, Out };           // SPEC 5.5 module table

struct FactoryEntry {
    const char* module;               // first word of the section = the Python module name (extras/<module>.py)
    UnitStatus status;
    FactoryFn load_config;            // the module's load_config (one-word section); nullptr if it has none
    FactoryFn load_config_prefix;     // its load_config_prefix (section with more words); nullptr if it has none
    const char* unit;                 // C++ unit name, the text of the waiver reason "ported in ph_kc: <unit>"
};                                    // both functions nullptr = a kind Klipper has no module for (printer, stepper_x, ...): load_object answers None

class FactoryTable {
public:
    void add(const FactoryEntry& e);                        // throws std::logic_error on a duplicate module name
    void add_construction_hook(const char* name, int order, ConstructionFn fn);   // Printer.__init__ hooks, ascending order
    void add_early_hook(const char* name, int order, ObjectsFn fn);         // before the section loop
    void add_late_hook(const char* name, int order, ObjectsFn fn);          // after the section loop
    const FactoryEntry* find(std::string_view module) const;                // nullptr = no row
    const std::vector<FactoryEntry>& entries() const;                       // sorted by module name
    struct ConstructionHook { const char* name; int order; ConstructionFn fn; };
    struct ObjectsHook { const char* name; int order; ObjectsFn fn; };      // early and late hooks
    const std::vector<ConstructionHook>& construction_hooks() const;        // sorted by order
    const std::vector<ObjectsHook>& early_hooks() const;
    const std::vector<ObjectsHook>& late_hooks() const;
private:
    std::vector<FactoryEntry> entries_; std::vector<ConstructionHook> construction_; std::vector<ObjectsHook> early_, late_;
};
void register_core_factories(FactoryTable&);      // factories_core.cpp:   hooks gcode (construction, 10), pins (early, 10); rows board_pins, ...
void register_mcu_factories(FactoryTable&);       // factories_mcu.cpp:    hook mcu (early, 20); row mcu
void register_motion_factories(FactoryTable&);    // factories_motion.cpp: hook toolhead (late, 10); rows of contract 6.2
void register_io_factories(FactoryTable&);        // factories_io.cpp:     rows of contract 6.3
void register_misc_factories(FactoryTable&);      // factories_misc.cpp:   hook webhooks (construction, 20); rows of contract 6.4
const FactoryTable& full_factory_table();         // factories.cpp: the five calls above, in this order, once (function-local static)
}  // namespace ph::kc
