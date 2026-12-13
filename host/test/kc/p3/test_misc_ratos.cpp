// SPDX-License-Identifier: GPL-3.0-only
// ratos (R/ratos.py:103-178, 226-244; F2c 3.2, 6.6; contract 6.4): the two rounds of four reads around the 18 command registrations, the two handlers and
// the lookups of _connect.
#include "../kctest.h"
#include "p3_testenv.h"
#include "ph/gcode_rt/registry.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/gcode_move.h>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

using Root = TestRoot;

// a GCodeMove that registers nothing (the real one is the motion track's): print_stats, loaded by the real virtual_sdcard, looks it up
struct FakeGCodeMove : GCodeMove {
    const char* class_label() const override { return kLabel; }
    MoveTransform* set_move_transform(MoveTransform*, bool) override { return nullptr; }
    void reset_last_position() override {}
};

ModulePtr make_fake_gcode_move(Printer&, Config&) { return std::make_shared<FakeGCodeMove>(); }

// an object of another track that _connect only looks up
struct FakeObj : Module {
    const char* class_label() const override { return "Fake"; }
};

void add_rows(FactoryTable& f) {
    register_misc_factories(f);
    f.add({"gcode_move", UnitStatus::Implemented, &make_fake_gcode_move, nullptr, "Test"});
}

ModulePtr load(TestPrinter& t, Root& r, const std::string& section) {
    return t.printer->load_object(r.cfg, section, Printer::OnMissing::ReturnNull, "Printer._read_config");
}

std::string lo(const std::string& name, const std::string& module, const std::string& by) {
    return "\"ev\":\"load_object\",\"name\":\"" + name + "\",\"module\":\"" + module + "\",\"by\":\"" + by + "\"";
}
std::string gc(const std::string& op, const std::string& cmd, const std::string& owner) {
    return "\"ev\":\"gcode_cmd\",\"op\":\"" + op + "\",\"cmd\":\"" + cmd + "\",\"owner\":\"" + owner + "\"";
}
std::string eh(const std::string& event, const std::string& owner) { return "\"ev\":\"event_handler\",\"event\":\"" + event + "\",\"owner\":\"" + owner + "\""; }
std::string inv(const std::string& event, const std::string& owner) { return "\"ev\":\"invoke\",\"event\":\"" + event + "\",\"owner\":\"" + owner + "\""; }

// the rows from `from` on, each with its `{"i":N,` prefix cut off
std::vector<std::string> bare_rows(const TestPrinter& t, size_t from) {
    std::vector<std::string> out;
    const auto all = t.e_rows();
    for (size_t i = from; i < all.size(); i++) out.push_back(all[i].substr(all[i].find("\"ev\"")));
    return out;
}

// index of the first row from `from` that contains the needle, else -1
int at(const std::vector<std::string>& rows, const std::string& needle, size_t from = 0) {
    for (size_t i = from; i < rows.size(); i++)
        if (rows[i].find(needle) != std::string::npos) return static_cast<int>(i);
    return -1;
}

// the tracker entry at `i` is (section, option) with a value of the same kind and value as `v`
bool entry_is(const TestRoot& r, size_t i, const char* section, const char* option, const PyVal& v) {
    const auto& items = r.cf->tracker().items();
    return i < items.size() && items[i].first.first == section && items[i].first.second == option && items[i].second.same_as(v);
}

// one of the 18 commands in registration order: the name, the owner ("RatOS.cmd_" plus the name without a leading underscore) and the description that
// R/ratos.py holds in the desc_ attribute of the command
struct Cmd { std::string name; std::string help; };

std::string owner_of(const std::string& name) { return "RatOS.cmd_" + (name[0] == '_' ? name.substr(1) : name); }

const std::vector<Cmd>& commands() {
    static const std::vector<Cmd> table = {
        {"HELLO_RATOS", "RatOS mainsail welcome message"},
        {"CACHE_IS_GRAPH_FILES", "Caches the current is graph files"},
        {"SHOW_IS_GRAPH_FILES", "Shows the last generated IS graph in the console"},
        {"CONSOLE_ECHO", "Multiline console output"},
        {std::string("RATOS") + "_LOG", "G-code logging command "},
        {"PROCESS_GCODE_FILE", "G-code post-processor for IDEX and RMMU"},
        {"ALLOW_UNKNOWN_GCODE_GENERATOR", "Temporarily allow gcode from generators that cannot be identified by the postprocessor"},
        {"BYPASS_GCODE_PROCESSING", "Disables postprocessor for the next print."},
        {"_SYNC_GCODE_POSITION", "Syncs the toolhead position to the printer position, used internally to correct positioning errors caused by sweeping in resonance tests."},
        {"_CHECK_BED_MESH_PROFILE_EXISTS", "Sets status last_check_bed_mesh_profile_exists_result to True if [bed_mesh] is configured and the specified profile exists, otherwise False."},
        {"_RAISE_ERROR", "Raises an error when the macro is executed, unlike {action_raise_error()} which is executed when the macro is evaluated (rendered)"},
        {"_TRY", "Implements the try/except/finally pattern"},
        {"_DEBUG_ECHO_STACK_TRACE", "Logs a gcode command stack trace when debug is enabled. Add comments to template macros formatted exactly {';$some-short-text-without-whitespace'} to enhance callsite identification."},
        {"_MOVE_TO_SAFE_Z_HOME", "Move to safe home position with optional Z_HOP (pass Z_HOP=True as parameter)"},
        {"_BEACON_CHECK_DIRECTIONAL_REPEATABILITY", "For diagnostics: perform a series of probe points to check the repeatability of the Beacon probe."},
        {"_CAMERA_SNAPSHOT", "For development use only. Take a snapshot from crowsnest snapshot URL and save it to the snapshots subdirectory of the Klipper config directory. Optionally specify SUBDIR to save in a subdirectory of snapshots. Optionally specify URL (default is 'localhost:8080/snapshot')."},
        {"BEACON_PROBE_CLEAN", "Perform a series of beacon contact probes to displace filament from the nozzle tip."},
        {"SET_ZERO_REFERENCE_POSITION", "Sets the zero reference position for the currently loaded bed mesh."},
    };
    return table;
}

const char* const kBaseCfg = "[virtual_sdcard]\npath: ~/gcodes\n[ratos]\n";

// the registry names that _connect looks up and that this test replaces by an object that only exists (the first one is the init macro: adjacent literals)
const std::vector<std::string>& fake_names() {
    static const std::vector<std::string> names = {std::string("gcode_macro ") + "Rat" "OS", "gcode_macro CALCULATE_PRINTABLE_AREA", "toolhead", "display_status"};
    return names;
}

// Loads the real virtual_sdcard (through its factory over the fake gcode_move) and ratos, then puts a fake of every object of fake_names() into the registry,
// except the one that `omit` names; `omit` == "virtual_sdcard" leaves the real one out too.
void setup(TestPrinter& t, Root& r, const std::string& omit) {
    if (omit != "virtual_sdcard") CHECK(load(t, r, "virtual_sdcard") != nullptr);
    CHECK(load(t, r, "ratos") != nullptr);
    for (const std::string& n : fake_names())
        if (n != omit) t.printer->registry().set(n, std::make_shared<FakeObj>());
}

// "no error" when the connect pass runs through, else "<ConfigError or KcError>|<text>" of what the handler threw
std::string connect_result(TestPrinter& t) {
    try { t.printer->events().run_loop("klippy:connect", [] { return true; }); }
    catch (const ConfigError& e) { return std::string("ConfigError|") + e.what(); }
    catch (const KcError& e) { return std::string("KcError|") + e.what(); }
    return "no error";
}

}  // namespace

KC_TEST(misc_ratos_reads_once_recorded) {   // F2c 3.2 items 2 and 5, 6.6: T#4085-4088 new, T#4109-4112 re-read
    const char* cfg = "[ratos]\nallow_unknown_gcode_generator: True\n";
    TestPrinter t(cfg, add_rows);
    Root r = t.root(cfg);
    ModulePtr obj = load(t, r, "ratos");
    CHECK(obj != nullptr);
    KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)4);
    CHECK(entry_is(r, 0, "ratos", "enable_gcode_transform", PyVal::boolean(false)));
    CHECK(entry_is(r, 1, "ratos", "bypass_post_processing", PyVal::boolean(false)));
    CHECK(entry_is(r, 2, "ratos", "allow_unknown_gcode_generator", PyVal::boolean(true)));
    CHECK(entry_is(r, 3, "ratos", "allow_unsupported_slicer_versions", PyVal::boolean(false)));
}

KC_TEST(misc_ratos_registers_18_commands_then_two_handlers) {   // F2c 3.2 items 3 and 4; R/ratos.py:148-151, 156-158, 226-244
    const char* cfg = "[ratos]\n";
    TestPrinter t(cfg, add_rows);
    Root r = t.root(cfg);
    const size_t m = t.e_rows().size();
    ModulePtr obj = load(t, r, "ratos");
    CHECK(obj != nullptr);
    if (!obj) return;
    KC_CHECK_EQ(std::string(obj->class_label()), "RatOS");
    const std::vector<std::string> rows = bare_rows(t, m);
    const int first = at(rows, lo("ratos", "ratos", "Printer._read_config"));
    KC_CHECK_EQ(first, 0);
    // the 18 register rows, consecutive and in the order of the table, then the two handlers
    const std::vector<Cmd>& cmds = commands();
    KC_CHECK_EQ(cmds.size(), (size_t)18);
    for (size_t i = 0; i < cmds.size(); i++) {
        const int idx = at(rows, gc("register", cmds[i].name, owner_of(cmds[i].name)));
        if (idx != first + 1 + static_cast<int>(i)) printf("command %s is at row %d, expected %d\n", cmds[i].name.c_str(), idx, first + 1 + static_cast<int>(i));
        CHECK(idx == first + 1 + static_cast<int>(i));
    }
    CHECK(at(rows, eh("klippy:connect", "RatOS._connect")) == first + 19);
    CHECK(at(rows, eh("klippy:shutdown", "RatOS._handle_shutdown")) == first + 20);
    KC_CHECK_EQ(rows.size(), (size_t)21);
    // the help texts equal the desc_ literals of R/ratos.py, and their sizes are those of F2c T#4089-4106
    const size_t sizes[18] = {30, 33, 48, 24, 23, 39, 86, 42, 137, 140, 130, 41, 182, 77, 97, 273, 83, 67};
    t.printer->gcode().registry().set_ready(true);
    for (size_t i = 0; i < cmds.size(); i++) {
        const ph::gc::Entry* e = t.printer->gcode().registry().find(cmds[i].name);
        CHECK(e != nullptr);
        if (!e) continue;
        CHECK(e->help.has_value());
        if (!e->help) continue;
        if (*e->help != cmds[i].help) printf("help of %s differs\n", cmds[i].name.c_str());
        CHECK(*e->help == cmds[i].help);
        KC_CHECK_EQ(cmds[i].help.size(), sizes[i]);
    }
}

KC_TEST(misc_ratos_connect_lookups_and_errors) {   // F2c 3.2 connect handler; R/ratos.py:160-178; K/klippy.py:76-78
    {   // every object is there and the config has none of the four optional sections: the pass runs through and writes only its invoke row
        TestPrinter t(kBaseCfg, add_rows);
        Root r = t.root(kBaseCfg);
        setup(t, r, "");
        const size_t m = t.e_rows().size();
        KC_CHECK_EQ(connect_result(t), "no error");
        const std::vector<std::string> after = bare_rows(t, m);
        CHECK(at(after, inv("klippy:connect", "RatOS._connect")) == 0);
        KC_CHECK_EQ(after.size(), (size_t)1);
    }
    {   // the first lookup: virtual_sdcard is None, and the attribute read on it fails
        TestPrinter t(kBaseCfg, add_rows);
        Root r = t.root(kBaseCfg);
        setup(t, r, "virtual_sdcard");
        KC_CHECK_EQ(connect_result(t), "KcError|'NoneType' object has no attribute 'sdcard_dirname'");
    }
    // the required lookups, in the order of the source: the two macro objects, toolhead, display_status
    for (const std::string& n : fake_names()) {
        TestPrinter t(kBaseCfg, add_rows);
        Root r = t.root(kBaseCfg);
        setup(t, r, n);
        KC_CHECK_EQ(connect_result(t), "ConfigError|Unknown config object '" + n + "'");
    }
    {   // a [bed_mesh] section makes the bed_mesh lookup required
        const std::string cfg = std::string(kBaseCfg) + "[bed_mesh]\n";
        TestPrinter t(cfg, add_rows);
        Root r = t.root(cfg);
        setup(t, r, "");
        KC_CHECK_EQ(connect_result(t), "ConfigError|Unknown config object 'bed_mesh'");
    }
    {   // dual_carriage and rmmu_hub are default-None lookups, beacon is required: with the sections and none of the objects only beacon fails
        const std::string cfg = std::string(kBaseCfg) + "[dual_carriage]\n[rmmu_hub]\n[beacon]\n";
        TestPrinter t(cfg, add_rows);
        Root r = t.root(cfg);
        setup(t, r, "");
        KC_CHECK_EQ(connect_result(t), "ConfigError|Unknown config object 'beacon'");
    }
}
