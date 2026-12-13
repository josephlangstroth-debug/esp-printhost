// SPDX-License-Identifier: GPL-3.0-only
// The additive edits A1, A2 and A7 of ph_cfg and ph_gcode_rt (contract 4.16): the per-section macro readers equal macro_specs, GCodeRuntime hands out its
// connect and ready handlers, and CommandRegistry reports register, take and put to a listener.
#include "../kctest.h"
#include "p3_testenv.h"
#include "ph/gcode_rt/registry.h"
#include "ph/gcode_rt/runtime.h"
#include "ph/cfg/modules.h"
#include "ph/cfg/specs.h"
#include "ph/cfg/wrapper.h"
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace {

struct AdditiveHost : ph::gc::RuntimeHost {
    std::vector<std::string> raw;
    ph::gc::WaitState wait_done(const ph::gc::Wait&, double, std::string*) override { return ph::gc::WaitState::Done; }
    void respond_raw(const std::string& text) override { raw.push_back(text); }
    double now() override { return 0.0; }
    std::string state_message(bool, const std::string&) override { return std::string(); }
};

bool same_specs(const ph::gc::MacroSpec& a, const ph::gc::MacroSpec& b) {
    return a.section == b.section && a.gcode == b.gcode && a.variables == b.variables && a.rename_existing == b.rename_existing &&
           a.description == b.description;
}

bool same_delayed(const ph::gc::DelayedSpec& a, const ph::gc::DelayedSpec& b) {
    return a.section == b.section && a.gcode == b.gcode && kct::bits_of(a.initial_duration) == kct::bits_of(b.initial_duration);
}

}  // namespace

KC_TEST(core_additive_read_macro_spec_equals_macro_specs) {
    const std::string text =
        "[gcode_macro M_ONE]\ngcode:\n  G28\nvariable_a: 1\nvariable_b: 'x'\ndescription: first\n"
        "[gcode_macro M_TWO]\ngcode: M117 hi\nrename_existing: M_TWO_BASE\n"
        "[delayed_gcode D_ONE]\ngcode: M118 d\ninitial_duration: 0.5\n";
    TestHostEnv env;
    auto loaded = load_text(env, text);

    // path A: the whole-file reader
    ph::cfg::AccessTracker t1;
    std::vector<ph::gc::MacroSpec> macros;
    std::vector<ph::gc::DelayedSpec> delayed;
    ph::cfg::LoadReport report;
    ph::cfg::macro_specs(*loaded, t1, macros, delayed, report);

    // path B: the per-section readers, one section at a time in sections() order
    ph::cfg::AccessTracker t2;
    std::vector<ph::gc::MacroSpec> macros_b;
    std::vector<ph::gc::DelayedSpec> delayed_b;
    for (const ph::cfg::SectionRec& rec : loaded->config->sections()) {
        const std::string name(loaded->config->name_of(rec));
        const std::vector<std::string> words = ph::cfg::py_split_words(name);
        if (words.empty()) continue;
        if (words[0] == "gcode_macro") {
            ph::cfg::ConfigWrapper w(*loaded->config, t2, name);
            macros_b.push_back(ph::cfg::read_macro_spec(w, name, words.size()));
        } else if (words[0] == "delayed_gcode") {
            ph::cfg::ConfigWrapper w(*loaded->config, t2, name);
            delayed_b.push_back(ph::cfg::read_delayed_spec(w, name));
        }
    }

    KC_CHECK_EQ(macros.size(), 2u);
    KC_CHECK_EQ(delayed.size(), 1u);
    if (macros.size() == 2 && delayed.size() == 1) {
        KC_CHECK_EQ(macros[0].section, std::string("gcode_macro M_ONE"));
        const std::vector<std::pair<std::string, std::string>> vars{{"a", "1"}, {"b", "'x'"}};
        CHECK(macros[0].variables == vars);
        KC_CHECK_EQ(macros[0].description, std::string("first"));
        CHECK(macros[1].rename_existing.has_value());
        KC_CHECK_EQ(macros[1].rename_existing.value_or(""), std::string("M_TWO_BASE"));
        KC_CHECK_BITS_EQ(delayed[0].initial_duration, 0.5);
    }
    KC_CHECK_EQ(macros_b.size(), macros.size());
    KC_CHECK_EQ(delayed_b.size(), delayed.size());
    for (size_t i = 0; i < macros.size() && i < macros_b.size(); i++) CHECK(same_specs(macros[i], macros_b[i]));
    for (size_t i = 0; i < delayed.size() && i < delayed_b.size(); i++) CHECK(same_delayed(delayed[i], delayed_b[i]));

    KC_CHECK_EQ(t1.items().size(), t2.items().size());
    for (size_t i = 0; i < t1.items().size() && i < t2.items().size(); i++) {
        const auto& x = t1.items()[i];
        const auto& y = t2.items()[i];
        CHECK(x.first == y.first);
        CHECK(x.second.kind == y.second.kind);
        CHECK(x.second.same_as(y.second));
    }
}

KC_TEST(core_additive_take_connect_handlers_moves_and_clears) {
    AdditiveHost host;
    ph::gc::GCodeRuntime rt(host);
    int a = 0;
    rt.on_connect([&] { a += 1; });
    rt.on_connect([&] { a += 10; });
    rt.on_ready([&] { a += 100; });

    auto c = rt.take_connect_handlers();
    KC_CHECK_EQ(c.size(), 2u);
    rt.connect();
    KC_CHECK_EQ(a, 0);  // the runtime's own list is cleared
    if (c.size() == 2) { c[0](); c[1](); }
    KC_CHECK_EQ(a, 11);
    CHECK(rt.take_connect_handlers().empty());

    auto r = rt.take_ready_handlers();
    KC_CHECK_EQ(r.size(), 1u);
    rt.set_ready();
    KC_CHECK_EQ(a, 11);
    if (r.size() == 1) r[0]();
    KC_CHECK_EQ(a, 111);
    CHECK(rt.take_ready_handlers().empty());
}

KC_TEST(core_additive_registry_listener_ops) {
    ph::gc::CommandRegistry r;
    std::vector<std::string> log;
    r.set_listener([&log](const char* op, const std::string& name) { log.push_back(std::string(op) + " " + name); });
    auto h = [](ph::gc::GCodeCommand&) { return ph::gc::Step::done(); };
    r.register_command("AA", h);
    auto e = r.take_command("AA");
    CHECK(e.has_value());
    if (e) r.put_command("AA", *e);
    CHECK(!r.take_command("NOPE").has_value());
    r.register_mux_command("MM", "K", std::string("1"), h);
    r.register_mux_command("MM", "K", std::string("2"), h);
    const std::vector<std::string> want{"register AA", "take AA", "put AA", "take NOPE", "register MM"};
    CHECK(log == want);
}
