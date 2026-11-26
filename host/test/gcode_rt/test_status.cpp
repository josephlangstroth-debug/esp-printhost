// SPDX-License-Identifier: GPL-3.0-only
// The status registry and the lazy printer object (Klipper's GetStatusWrapper, gcode_macro.py:15-48). Expected
// renders were checked against GetStatusWrapper under Jinja2 2.11.3 (the oracle venv) when the plan was written.
#include "tests.h"

#include "ph/gcode_rt/status.h"

#include <kjinja/kjinja.h>

#include <stdexcept>
#include <string>
#include <vector>

using namespace ph::gc;

namespace gcrt {
namespace {

struct Fixture {
    StatusRegistry reg;
    double clock = 100.0;
    int toolhead_calls = 0;
    int macro_calls = 0;
    std::vector<double> toolhead_times, macro_times;

    Fixture() {
        reg.add("toolhead", [this](double t) {
            toolhead_calls++;
            toolhead_times.push_back(t);
            return jinja::value(kj_obj({{"homed_axes", kj_str("xyz")}, {"position", kj_obj({{"x", kj_float(1.5)}})}}));
        });
        reg.add_prefix("gcode_macro ", [this](const std::string& name, double t) -> jinja::value {
            if (name != "gcode_macro A") return jinja::value();
            macro_calls++;
            macro_times.push_back(t);
            return kj_obj({{"n", kj_int(3)}});
        });
    }
    KjResult render(const std::string& tmpl) {
        return kj_render(tmpl, kj_obj({{"printer", make_printer_object(reg, [this] { return clock += 1.0; })}}));
    }
    // a render that is expected to work; a failure is reported through CHECK and yields a marker
    std::string ok(const std::string& tmpl) {
        KjResult r = render(tmpl);
        if (!r.ok) {
            printf("render of '%s' failed: %s\n", tmpl.c_str(), r.error.c_str());
            CHECK(r.ok);
            return "<error>";
        }
        return r.out;
    }
};

}  // namespace

void test_printer_lookup_basics() {
    Fixture f;
    CHECK(f.ok("{printer.toolhead.homed_axes}") == "xyz");
    CHECK(f.ok("{printer.toolhead.position.x}") == "1.5");
    CHECK(f.ok("{printer[\"gcode_macro A\"].n}") == "3");
    CHECK(f.ok("{printer[\"  toolhead \"].homed_axes}") == "xyz");
}

void test_printer_missing_is_undefined() {
    Fixture f;
    CHECK(f.ok("{printer.nothing is defined}") == "False");
    CHECK(f.ok("{printer[\"gcode_macro B\"] is defined}") == "False");
    CHECK(f.ok("{printer[5] is defined}") == "False");
    CHECK(f.ok("{printer.toolhead.nokey is defined}") == "False");
    CHECK(f.ok("{printer.nothing|default(\"d\")}") == "d");
    CHECK(f.ok("{printer.toolhead.nokey|default(7)}") == "7");
    CHECK(f.ok("{\"gcode_macro A\" in printer}") == "True");
    CHECK(f.ok("{\"x\" in printer}") == "False");
    CHECK(!f.render("{printer.nothing.sub}").ok);
}

void test_printer_cache_and_eventtime() {
    Fixture f;
    CHECK(f.ok("{printer.toolhead.homed_axes}{printer.toolhead.position.x}") == "xyz1.5");
    CHECK(f.toolhead_calls == 1);
    CHECK(f.clock == 101.0);

    Fixture g;
    CHECK(g.ok("{printer.toolhead.homed_axes}{printer[\"gcode_macro A\"].n}") == "xyz3");
    CHECK(g.clock == 101.0);
    CHECK(g.toolhead_times.size() == 1 && g.toolhead_times[0] == 101.0);
    CHECK(g.macro_times.size() == 1 && g.macro_times[0] == 101.0);
    CHECK(g.ok("{printer.toolhead.homed_axes}") == "xyz");
    CHECK(g.toolhead_calls == 2);
    CHECK(g.toolhead_times.back() == 102.0);

    // the cached tree is the very tree a template mutates: it sees its own change
    Fixture h;
    CHECK(h.ok("{% set _ = printer.toolhead.position.update({'x': 9}) %}{printer.toolhead.position.x}") == "9");
    CHECK(h.toolhead_calls == 1);
}

void test_printer_builder_throw_fails_render() {
    StatusRegistry reg;
    reg.add("bad", [](double) -> jinja::value { throw std::runtime_error("x"); });
    KjResult r = kj_render("{printer.bad.k}", kj_obj({{"printer", make_printer_object(reg, [] { return 1.0; })}}));
    CHECK(!r.ok);
    CHECK(!r.error.empty());
}

void test_printer_iteration_unsupported_and_attribute_quirk_documented() {
    Fixture f;
    CHECK(!f.render("{% for n in printer %}{n}{% endfor %}").ok);
    // documented deviation: Python's GetStatusWrapper has a `cache` attribute, so there this renders True
    CHECK(f.ok("{printer.cache is defined}") == "False");
    // documented deviation: the engine answers dict method names with a bound method; Python (Jinja2 2.11.3
    // over GetStatusWrapper) renders False for this
    CHECK(f.ok("{printer.items is defined}") == "True");
}

}  // namespace gcrt
