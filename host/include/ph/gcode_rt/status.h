// SPDX-License-Identifier: GPL-3.0-only
// The status registry (what Klipper's printer objects answer to get_status) and the lazy `printer` object a
// template sees (Klipper's GetStatusWrapper, gcode_macro.py:15-48). Includes the engine only through kjinja.h.
#pragma once
#include <kjinja/kjinja.h>

#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace ph::gc {

// A fresh value tree per call (the printer object caches it for the rest of a render). May throw std::exception.
using StatusBuilder = std::function<jinja::value(double eventtime)>;
// Answers for every object name that starts with a registered prefix; returns an empty jinja::value (a null
// pointer) when it knows no such object.
using PrefixBuilder = std::function<jinja::value(const std::string& object, double eventtime)>;

class StatusRegistry {
public:
    // A second add() of the same name replaces the first.
    void add(const std::string& object, StatusBuilder b);
    void add_prefix(const std::string& prefix, PrefixBuilder b);
    // Exact names first, then the prefixes in registration order (a prefix builder that answers with an empty
    // value hands over to the next one). An empty jinja::value when nothing answers.
    jinja::value get(const std::string& object, double eventtime) const;

private:
    std::map<std::string, StatusBuilder> exact_;
    std::vector<std::pair<std::string, PrefixBuilder>> prefixes_;
};

// One per render. Holds `reg` by reference: it must outlive every render that uses the returned value.
// Behaviour of GetStatusWrapper: the key is str(key).strip(); a missing object is Undefined; the first
// successful lookup of an object builds its tree once and keeps it for the render; now() is called once, at the
// first lookup of any object, and that value is the eventtime of every builder call of the render; a builder
// that throws fails the render; iterating the object is not supported (raises).
// Documented deviations from Python: the wrapper's own attributes (printer.cache, printer.eventtime,
// printer.printer) are Undefined, where Python has them; and the engine answers printer.get, printer.items
// and the other dict method names with a bound method, where Python's wrapper has none of them (Undefined);
// strip() removes ASCII whitespace and \x1c-\x1f only, not other Unicode spaces.
jinja::value make_printer_object(const StatusRegistry& reg, std::function<double()> now);

}  // namespace ph::gc
