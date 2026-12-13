// SPDX-License-Identifier: GPL-3.0-only
// The schema-replay engine (contract 4.15; F2c 6.1, 6.4) and gcode_shell_command (R/gcode_shell_command.py:13-27; F2c 3.6, 6.1, 7.2): the engine is
// proved on a StubSpec of its own whose rows are the five rows of the host temperature sensor, then the shell command stub through load_object.
#include "../kctest.h"
#include "p3_testenv.h"
#include <ph/kc/errors.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/stubs.h>
#include <exception>
#include <functional>
#include <map>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

using Root = TestRoot;

void add_misc(FactoryTable& f) { register_misc_factories(f); }

ModulePtr load(TestPrinter& t, Root& r, const std::string& section) {
    return t.printer->load_object(r.cfg, section, Printer::OnMissing::ReturnNull, "Printer._read_config");
}

std::string gc(const std::string& op, const std::string& cmd, const std::string& owner) {
    return "\"ev\":\"gcode_cmd\",\"op\":\"" + op + "\",\"cmd\":\"" + cmd + "\",\"owner\":\"" + owner + "\"";
}

// how many E rows contain the needle
int count_rows(const std::vector<std::string>& rows, const std::string& needle) {
    int n = 0;
    for (const std::string& r : rows)
        if (r.find(needle) != std::string::npos) n++;
    return n;
}

// "<type>|<what>" of the exception that f throws, "" when none
std::string thrown(const std::function<void()>& f) {
    try { f(); } catch (const ConfigError& e) { return std::string("ConfigError|") + e.what(); }
    catch (const std::exception& e) { return std::string("other|") + e.what(); }
    return std::string();
}

struct FakeModule : Module {
    const char* class_label() const override { return "FakeModule"; }
};

std::map<std::string, PyVal> g_seen;   // the results map that the last finish call received

ModulePtr finish_probe(Printer&, Config&, const std::map<std::string, PyVal>& results) {
    g_seen = results;
    return std::make_shared<FakeModule>();
}

StubRead row(const char* section, const char* option, ReadKind kind, Dflt dflt) {
    StubRead r{};
    r.section = section;
    r.option = option;
    r.kind = kind;
    r.dflt = std::move(dflt);
    return r;
}

StubSpec probe_spec(std::vector<StubRead> rows) { return StubSpec{"stubprobe", "stub", UnitStatus::Stub, std::move(rows), &finish_probe}; }

// the tracker entry at `i` is (section, option) with a value of the same kind and value as `v`
bool entry_is(const TestRoot& r, size_t i, const char* section, const char* option, const PyVal& v) {
    const auto& items = r.cf->tracker().items();
    return i < items.size() && items[i].first.first == section && items[i].first.second == option && items[i].second.same_as(v);
}

}  // namespace

KC_TEST(misc_stub_replay_records_in_order) {   // F2c 6.4: the five rows of temperature_sensor raspberry_pi
    const char* cfg = "[stubprobe x]\nsensor_type: temperature_host\n";
    TestPrinter t(cfg, add_misc);
    Root r = t.root(cfg);
    StubRead min_temp = row(nullptr, "min_temp", ReadKind::GetFloat, PyVal::real(-273.15));
    min_temp.minval = PyNum::real(-273.15);
    StubRead max_temp = row(nullptr, "max_temp", ReadKind::GetFloat, PyVal::real(99999999.9));
    max_temp.above = PyNum::real(-273.15);
    const StubSpec spec = probe_spec({row(nullptr, "sensor_type", ReadKind::Get, std::nullopt),
                                      row(nullptr, "sensor_path", ReadKind::Get, PyVal::str("/sys/class/thermal/thermal_zone0/temp")),
                                      min_temp, max_temp, row(nullptr, "gcode_id", ReadKind::Get, PyVal::none())});
    g_seen.clear();
    Config s = r.cfg.getsection("stubprobe x");
    ModulePtr obj = replay_stub(spec, *t.printer, s);
    CHECK(obj != nullptr);
    if (obj) KC_CHECK_EQ(std::string(obj->class_label()), "FakeModule");
    KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)4);   // gcode_id has default None and is absent: untracked
    CHECK(entry_is(r, 0, "stubprobe x", "sensor_type", PyVal::str("temperature_host")));
    CHECK(entry_is(r, 1, "stubprobe x", "sensor_path", PyVal::str("/sys/class/thermal/thermal_zone0/temp")));
    CHECK(entry_is(r, 2, "stubprobe x", "min_temp", PyVal::real(-273.15)));
    CHECK(entry_is(r, 3, "stubprobe x", "max_temp", PyVal::real(99999999.9)));
    KC_CHECK_EQ(g_seen.size(), (size_t)5);
    CHECK(g_seen.count("sensor_type") == 1 && g_seen.at("sensor_type").same_as(PyVal::str("temperature_host")));
    CHECK(g_seen.count("gcode_id") == 1 && g_seen.at("gcode_id").same_as(PyVal::none()));
}

KC_TEST(misc_stub_replay_when_phantom_and_required) {   // contract 4.15: phantom sections, `when`, GetChoice, required, repeated options
    const char* cfg = "[stubprobe x]\nsensor_type: temperature_host\n";
    {
        TestPrinter t(cfg, add_misc);
        Root r = t.root(cfg);
        StubRead phantom = row("phantom_sec", "a", ReadKind::GetFloat, PyVal::real(1.5));
        StubRead skipped = row(nullptr, "skipped", ReadKind::Get, PyVal::str("d"));
        skipped.when = [](const std::map<std::string, PyVal>&) { return false; };
        StubRead follow = row(nullptr, "follow", ReadKind::Get, PyVal::str("f"));
        follow.when = [](const std::map<std::string, PyVal>& earlier) {
            auto it = earlier.find("sensor_type");
            return it != earlier.end() && it->second.same_as(PyVal::str("temperature_host"));
        };
        StubRead choice = row(nullptr, "mode", ReadKind::GetChoice, PyVal::str("k1"));
        choice.choices = {{PyVal::str("k1"), PyVal::integer(7)}};
        const StubSpec spec = probe_spec({row(nullptr, "sensor_type", ReadKind::Get, std::nullopt), phantom, skipped, follow, choice});
        Config s = r.cfg.getsection("stubprobe x");
        replay_stub(spec, *t.printer, s);
        KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)4);
        CHECK(entry_is(r, 0, "stubprobe x", "sensor_type", PyVal::str("temperature_host")));
        CHECK(entry_is(r, 1, "phantom_sec", "a", PyVal::real(1.5)));   // no such section exists
        CHECK(entry_is(r, 2, "stubprobe x", "follow", PyVal::str("f")));
        CHECK(entry_is(r, 3, "stubprobe x", "mode", PyVal::str("k1")));   // the choice KEY is recorded
        CHECK(g_seen.count("skipped") == 0);
    }
    {
        TestPrinter t(cfg, add_misc);
        Root r = t.root(cfg);
        const StubSpec spec = probe_spec({row(nullptr, "zz", ReadKind::Get, std::nullopt)});
        Config s = r.cfg.getsection("stubprobe x");
        KC_CHECK_EQ(thrown([&] { replay_stub(spec, *t.printer, s); }), "ConfigError|Option 'zz' in section 'stubprobe x' must be specified");
    }
    {
        TestPrinter t(cfg, add_misc);
        Root r = t.root(cfg);
        const StubSpec spec = probe_spec({row(nullptr, "accel", ReadKind::GetFloat, PyVal::real(75.0)), row(nullptr, "other", ReadKind::Get, PyVal::str("o")),
                                          row(nullptr, "accel", ReadKind::GetFloat, PyVal::real(60.0))});
        Config s = r.cfg.getsection("stubprobe x");
        replay_stub(spec, *t.printer, s);
        KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)2);
        CHECK(entry_is(r, 0, "stubprobe x", "accel", PyVal::real(60.0)));   // first position, last value
        CHECK(entry_is(r, 1, "stubprobe x", "other", PyVal::str("o")));
        CHECK(g_seen.at("accel").same_as(PyVal::real(60.0)));
    }
}

KC_TEST(misc_stub_shell_command_rows_and_mux) {   // F2c 3.6, 6.1, 7.2
    const char* cfg =
        "[gcode_shell_command g1]\ncommand: echo one\ntimeout: 5\nverbose: False\n"
        "[gcode_shell_command g2]\ncommand: ls ~\n"
        "[gcode_shell_command g3]\ncommand: pwd\n";
    TestPrinter t(cfg, add_misc);
    Root r = t.root(cfg);
    const size_t m = t.e_rows().size();
    ModulePtr o1 = load(t, r, "gcode_shell_command g1");
    ModulePtr o2 = load(t, r, "gcode_shell_command g2");
    ModulePtr o3 = load(t, r, "gcode_shell_command g3");
    CHECK(o1 != nullptr && o2 != nullptr && o3 != nullptr);
    if (!o1 || !o2 || !o3) return;
    KC_CHECK_EQ(std::string(o1->class_label()), "ShellCommand");
    CHECK(!o1->has_get_status());
    KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)9);
    CHECK(entry_is(r, 0, "gcode_shell_command g1", "command", PyVal::str("echo one")));
    CHECK(entry_is(r, 1, "gcode_shell_command g1", "timeout", PyVal::real(5.0)));
    CHECK(entry_is(r, 2, "gcode_shell_command g1", "verbose", PyVal::boolean(false)));
    CHECK(entry_is(r, 3, "gcode_shell_command g2", "command", PyVal::str("ls ~")));
    CHECK(entry_is(r, 4, "gcode_shell_command g2", "timeout", PyVal::real(2.0)));
    CHECK(entry_is(r, 5, "gcode_shell_command g2", "verbose", PyVal::boolean(true)));
    CHECK(entry_is(r, 6, "gcode_shell_command g3", "command", PyVal::str("pwd")));
    CHECK(entry_is(r, 7, "gcode_shell_command g3", "timeout", PyVal::real(2.0)));
    CHECK(entry_is(r, 8, "gcode_shell_command g3", "verbose", PyVal::boolean(true)));
    const std::vector<std::string> all = t.e_rows();
    const std::vector<std::string> rows(all.begin() + static_cast<std::ptrdiff_t>(m), all.end());
    KC_CHECK_EQ(count_rows(rows, gc("register", "RUN_SHELL_COMMAND", "<anon>")), 1);   // the first value of the mux only
    KC_CHECK_EQ(count_rows(rows, "\"ev\":\"gcode_cmd\""), 1);
    t.printer->gcode().registry().set_ready(true);
    const auto* e = t.printer->gcode().registry().find("RUN_SHELL_COMMAND");
    CHECK(e != nullptr);
    if (e) KC_CHECK_EQ(e->help.value_or("<none>"), "Run a linux shell command");
    // the reference chain also sets `above` on timeout: zero is refused
    const char* bad = "[gcode_shell_command g1]\ncommand: echo one\ntimeout: 0\n";
    TestPrinter t2(bad, add_misc);
    Root r2 = t2.root(bad);
    KC_CHECK_EQ(thrown([&] { load(t2, r2, "gcode_shell_command g1"); }), "ConfigError|Option 'timeout' in section 'gcode_shell_command g1' must be above 0.0");
}

KC_TEST(misc_stub_shell_command_duplicate_name) {   // gcode.py:155-158: both sections end in the word g1
    const char* cfg = "[gcode_shell_command g1]\ncommand: a\n[gcode_shell_command other g1]\ncommand: b\n";
    TestPrinter t(cfg, add_misc);
    Root r = t.root(cfg);
    CHECK(load(t, r, "gcode_shell_command g1") != nullptr);
    KC_CHECK_EQ(thrown([&] { load(t, r, "gcode_shell_command other g1"); }), "ConfigError|mux command RUN_SHELL_COMMAND CMD g1 already registered ({'g1'})");
}

namespace {

// index of the first row from `from` that contains the needle, else -1
int at(const std::vector<std::string>& rows, const std::string& needle, size_t from = 0) {
    for (size_t i = from; i < rows.size(); i++)
        if (rows[i].find(needle) != std::string::npos) return static_cast<int>(i);
    return -1;
}

// the help text of a registered command, "<none>" when the command or its help is absent
std::string help_of(TestPrinter& t, const char* cmd) {
    t.printer->gcode().registry().set_ready(true);
    const auto* e = t.printer->gcode().registry().find(cmd);
    return e ? e->help.value_or("<none>") : std::string("<missing>");
}

}  // namespace

KC_TEST(misc_stub_resonance_phantom_reads) {   // F2c 6.3: six entries of the section that the file does not hold
    const char* cfg = "[resonance_generator]\n";
    TestPrinter t(cfg, add_misc);
    Root r = t.root(cfg);
    ModulePtr o = load(t, r, "resonance_generator");
    CHECK(o != nullptr);
    KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)6);
    CHECK(entry_is(r, 0, "resonance_tester", "accel_per_hz", PyVal::real(60.0)));   // first position, last value
    CHECK(entry_is(r, 1, "resonance_tester", "min_freq", PyVal::real(5.0)));
    CHECK(entry_is(r, 2, "resonance_tester", "max_freq", PyVal::real(135.0)));
    CHECK(entry_is(r, 3, "resonance_tester", "hz_per_sec", PyVal::real(1.0)));
    CHECK(entry_is(r, 4, "resonance_tester", "sweeping_accel", PyVal::real(400.0)));
    CHECK(entry_is(r, 5, "resonance_tester", "sweeping_period", PyVal::real(1.2)));
    for (const auto& it : r.cf->tracker().items()) CHECK(it.first.first != "resonance_generator");
}

KC_TEST(misc_stub_resonance_commands) {   // R/resonance_generator.py:88-94, 137-149
    const char* cfg = "[resonance_generator]\n";
    TestPrinter t(cfg, add_misc);
    Root r = t.root(cfg);
    const size_t m = t.e_rows().size();
    ModulePtr o = load(t, r, "resonance_generator");
    CHECK(o != nullptr);
    if (!o) return;
    KC_CHECK_EQ(std::string(o->class_label()), "ResonanceGenerator");
    CHECK(!o->has_get_status());
    const std::vector<std::string> all = t.e_rows();
    const std::vector<std::string> rows(all.begin() + static_cast<std::ptrdiff_t>(m), all.end());
    const int a = at(rows, gc("register", "OSCILLATE", "ResonanceGenerator.cmd_OSCILLATE"));
    const int b = at(rows, gc("register", "GENERATE_RESONANCES", "ResonanceGenerator.cmd_GENERATE_RESONANCES"));
    CHECK(a >= 0);
    CHECK(b > a);
    KC_CHECK_EQ(count_rows(rows, "\"ev\":\"gcode_cmd\""), 2);
    KC_CHECK_EQ(help_of(t, "OSCILLATE"), "Oscillate AXIS at the given FREQ for TIME amount of seconds.");
    KC_CHECK_EQ(help_of(t, "GENERATE_RESONANCES"), "Generate resonances for AXIS from FREQ_START to FREQ_END hz.");
}

KC_TEST(misc_stub_screws_rows_and_command) {   // F2c 3.16, 6.2, 7.2
    const char* cfg = "[screws_tilt_adjust]\nscrew1: 10,20\nscrew2: 30,40\nscrew3: 50,60\nscrew_thread: CCW-M4\nhorizontal_move_z: 10\nspeed: 200\n";
    TestPrinter t(cfg, add_misc);
    Root r = t.root(cfg);
    const size_t m = t.e_rows().size();
    ModulePtr o = load(t, r, "screws_tilt_adjust");
    CHECK(o != nullptr);
    if (!o) return;
    KC_CHECK_EQ(std::string(o->class_label()), "ScrewsTiltAdjust");
    CHECK(o->has_get_status());
    KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)9);
    CHECK(entry_is(r, 0, "screws_tilt_adjust", "screw1", PyVal::tuple({PyVal::real(10.0), PyVal::real(20.0)})));
    CHECK(entry_is(r, 1, "screws_tilt_adjust", "screw1_name", PyVal::str("screw at 10.000,20.000")));
    CHECK(entry_is(r, 2, "screws_tilt_adjust", "screw2", PyVal::tuple({PyVal::real(30.0), PyVal::real(40.0)})));
    CHECK(entry_is(r, 3, "screws_tilt_adjust", "screw2_name", PyVal::str("screw at 30.000,40.000")));
    CHECK(entry_is(r, 4, "screws_tilt_adjust", "screw3", PyVal::tuple({PyVal::real(50.0), PyVal::real(60.0)})));
    CHECK(entry_is(r, 5, "screws_tilt_adjust", "screw3_name", PyVal::str("screw at 50.000,60.000")));
    CHECK(entry_is(r, 6, "screws_tilt_adjust", "screw_thread", PyVal::str("CCW-M4")));
    CHECK(entry_is(r, 7, "screws_tilt_adjust", "horizontal_move_z", PyVal::real(10.0)));
    CHECK(entry_is(r, 8, "screws_tilt_adjust", "speed", PyVal::real(200.0)));
    const std::vector<std::string> all = t.e_rows();
    const std::vector<std::string> rows(all.begin() + static_cast<std::ptrdiff_t>(m), all.end());
    CHECK(at(rows, gc("register", "SCREWS_TILT_CALCULATE", "ScrewsTiltAdjust.cmd_SCREWS_TILT_CALCULATE")) >= 0);
    KC_CHECK_EQ(count_rows(rows, "\"ev\":\"gcode_cmd\""), 1);
    KC_CHECK_EQ(help_of(t, "SCREWS_TILT_CALCULATE"), "Tool to help adjust bed leveling screws by calculating the number of turns to level it.");
}

KC_TEST(misc_stub_screws_error_texts) {   // K/extras/screws_tilt_adjust.py:20-30
    {
        const char* cfg = "[screws_tilt_adjust]\nscrew1: 10,20\nscrew2: 30,40\nscrew_thread: CW-M4\n";
        TestPrinter t(cfg, add_misc);
        Root r = t.root(cfg);
        KC_CHECK_EQ(thrown([&] { load(t, r, "screws_tilt_adjust"); }), "ConfigError|screws_tilt_adjust: Must have at least three screws");
        for (const auto& it : r.cf->tracker().items()) CHECK(it.first.second != "screw_thread");
    }
    {
        const char* cfg = "[screws_tilt_adjust]\nscrew1: 10\n";
        TestPrinter t(cfg, add_misc);
        Root r = t.root(cfg);
        KC_CHECK_EQ(thrown([&] { load(t, r, "screws_tilt_adjust"); }), "ConfigError|Option 'screw1' in section 'screws_tilt_adjust' must have 2 elements");
    }
}
