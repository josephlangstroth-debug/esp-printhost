// SPDX-License-Identifier: GPL-3.0-only
// virtual_sdcard, print_stats and pause_resume (K/extras/virtual_sdcard.py:17-48, print_stats.py:8-17, pause_resume.py:8-32; F2c 3.8, 3.9; contract 6.4).
#include "../kctest.h"
#include "p3_testenv.h"
#include "../../../src/kc/misc/pathutil.h"
#include "../../../src/kc/misc/virtual_sdcard.h"
#include <ph/gcode_rt/registry.h>
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/gcode_move.h>
#include <ph/kc/units/webhooks.h>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

using Root = TestRoot;

// a GCodeMove that registers nothing (the real one is the motion track's)
struct FakeGCodeMove : GCodeMove {
    const char* class_label() const override { return kLabel; }
    MoveTransform* set_move_transform(MoveTransform*, bool) override { return nullptr; }
    void reset_last_position() override {}
};

ModulePtr make_fake_gcode_move(Printer&, Config&) { return std::make_shared<FakeGCodeMove>(); }

void add_rows(FactoryTable& f) {
    register_misc_factories(f);
    f.add({"gcode_move", UnitStatus::Implemented, &make_fake_gcode_move, nullptr, "Test"});
}

ModulePtr load(TestPrinter& t, Root& r, const std::string& section) {
    return t.printer->load_object(r.cfg, section, Printer::OnMissing::ReturnNull, "Printer._read_config");
}

std::string hit(const std::string& name, const std::string& by) { return "\"ev\":\"load_hit\",\"name\":\"" + name + "\",\"by\":\"" + by + "\""; }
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

// the help text of a command once the printer is ready; "<none>" when the command has no help and "<missing>" when it is not registered
std::string help_of(TestPrinter& t, const std::string& cmd) {
    const ph::gc::Entry* e = t.printer->gcode().registry().find(cmd);
    if (!e) return "<missing>";
    return e->help ? *e->help : std::string("<none>");
}

// true when registering the path throws the WebRequestError of a path that is taken
bool path_is_taken(WebHooks& wh, const std::string& path) {
    try { wh.register_endpoint(path, [] {}); } catch (const WebRequestError& e) { return std::string(e.what()) == "Path already registered to an endpoint"; }
    return false;
}

}  // namespace

KC_TEST(misc_printpath_sdcard_rows_and_settings) {   // F2c 3.8, 7.2; virtual_sdcard.py:17-48
    const char* cfg = "[virtual_sdcard]\npath: ~/gcodes\n";
    TestPrinter t(cfg, add_rows);
    Root r = t.root(cfg);
    CHECK(load(t, r, "gcode_macro") != nullptr);
    const size_t m = t.e_rows().size();
    ModulePtr obj = load(t, r, "virtual_sdcard");
    CHECK(obj != nullptr);
    if (!obj) return;
    KC_CHECK_EQ(std::string(obj->class_label()), "VirtualSD");
    CHECK(obj->has_get_status());
    try { static_cast<VirtualSd&>(*obj).work_handler(0.0); CHECK(false); } catch (const NotPortedError& e) { KC_CHECK_EQ(std::string(e.what()), "VirtualSD.work_handler: plan 4"); }   // virtual_sdcard.py:225, contract 6.4 row virtual_sdcard
    const std::vector<std::string> rows = bare_rows(t, m);
    // the rows in the order of the Python: shutdown handler, print_stats (which loads gcode_move and registers its command), the macro module hit, twelve commands
    const char* const kTwelve[][2] = {{"M20", "VirtualSD.cmd_M20"}, {"M21", "VirtualSD.cmd_M21"}, {"M23", "VirtualSD.cmd_M23"}, {"M24", "VirtualSD.cmd_M24"},
                                      {"M25", "VirtualSD.cmd_M25"}, {"M26", "VirtualSD.cmd_M26"}, {"M27", "VirtualSD.cmd_M27"}, {"M28", "VirtualSD.cmd_error"},
                                      {"M29", "VirtualSD.cmd_error"}, {"M30", "VirtualSD.cmd_error"}, {"SDCARD_RESET_FILE", "VirtualSD.cmd_SDCARD_RESET_FILE"},
                                      {"SDCARD_PRINT_FILE", "VirtualSD.cmd_SDCARD_PRINT_FILE"}};
    int prev = at(rows, lo("virtual_sdcard", "virtual_sdcard", "Printer._read_config"));
    CHECK(prev == 0);
    std::vector<std::string> needles = {eh("klippy:shutdown", "VirtualSD.handle_shutdown"), lo("print_stats", "print_stats", "VirtualSD.__init__"),
                                        lo("gcode_move", "gcode_move", "PrintStats.__init__"),
                                        gc("register", "SET_PRINT_STATS_INFO", "PrintStats.cmd_SET_PRINT_STATS_INFO"), hit("gcode_macro", "VirtualSD.__init__")};
    for (const auto& c : kTwelve) needles.push_back(gc("register", c[0], c[1]));
    for (const std::string& n : needles) {
        const int i = at(rows, n);
        if (i <= prev) printf("order broken at %s (row %d after %d)\n", n.c_str(), i, prev);
        CHECK(i > prev);
        prev = i;
    }
    KC_CHECK_EQ(rows.size(), needles.size() + 1);   // nothing else: the load_object row of the section itself and the thirteen rows above
    // the tracker: path, then the error template with its default text; print_stats reads nothing
    KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)2);
    CHECK(entry_is(r, 0, "virtual_sdcard", "path", PyVal::str("~/gcodes")));
    CHECK(entry_is(r, 1, "virtual_sdcard", "on_error_gcode", PyVal::str("\n{% if 'heaters' in printer %}\n   TURN_OFF_HEATERS\n{% endif %}\n")));
    // registry order: print_stats loaded gcode_move first, then was added itself, then virtual_sdcard
    const auto objs = t.printer->lookup_objects();
    KC_CHECK_EQ(objs.size() >= 3, true);
    if (objs.size() >= 3) {
        KC_CHECK_EQ(objs[objs.size() - 3].name, "gcode_move");
        KC_CHECK_EQ(objs[objs.size() - 2].name, "print_stats");
        KC_CHECK_EQ(objs[objs.size() - 1].name, "virtual_sdcard");
    }
    t.printer->gcode().registry().set_ready(true);
    KC_CHECK_EQ(help_of(t, "SDCARD_RESET_FILE"), "Clears a loaded SD File. Stops the print if necessary");
    KC_CHECK_EQ(help_of(t, "SDCARD_PRINT_FILE"), "Loads a SD file and starts the print.  May include files in subdirectories.");
    KC_CHECK_EQ(help_of(t, "M20"), "<none>");
    KC_CHECK_EQ(help_of(t, "M30"), "<none>");
}

KC_TEST(misc_printpath_sdcard_path_expanded_and_normalised) {   // virtual_sdcard.py:25; os.path.normpath(os.path.expanduser(path))
    const char* cfg = "[virtual_sdcard]\npath: ~/printer_data//gcodes/../gcodes/\n";
    TestPrinter t(cfg, add_rows);
    Root r = t.root(cfg);
    ModulePtr obj = load(t, r, "virtual_sdcard");
    CHECK(obj != nullptr);
    if (obj) KC_CHECK_EQ(static_cast<VirtualSd&>(*obj).sdcard_dirname(), "/home/pi/printer_data/gcodes");
    // the lexical normaliser on its own: os.path.normpath of the same texts
    KC_CHECK_EQ(py_normpath(""), ".");
    KC_CHECK_EQ(py_normpath("."), ".");
    KC_CHECK_EQ(py_normpath("/"), "/");
    KC_CHECK_EQ(py_normpath("//"), "//");
    KC_CHECK_EQ(py_normpath("///a"), "/a");
    KC_CHECK_EQ(py_normpath("//a//b"), "//a/b");
    KC_CHECK_EQ(py_normpath("/a/./b/../c/"), "/a/c");
    KC_CHECK_EQ(py_normpath("/.."), "/");
    KC_CHECK_EQ(py_normpath("a/../.."), "..");
    KC_CHECK_EQ(py_normpath("../a"), "../a");
    KC_CHECK_EQ(py_normpath("a/.."), ".");
    KC_CHECK_EQ(py_normpath("../../a/b/../.."), "../..");
    KC_CHECK_EQ(py_normpath("gcodes"), "gcodes");
}

KC_TEST(misc_printpath_printstats_rows) {   // F2c 3.8; print_stats.py:8-17
    const char* cfg = "[print_stats]\n";
    TestPrinter t(cfg, add_rows);
    Root r = t.root(cfg);
    const size_t m = t.e_rows().size();
    ModulePtr obj = load(t, r, "print_stats");
    CHECK(obj != nullptr);
    if (!obj) return;
    KC_CHECK_EQ(std::string(obj->class_label()), "PrintStats");
    CHECK(obj->has_get_status());
    const std::vector<std::string> rows = bare_rows(t, m);
    const int a = at(rows, lo("print_stats", "print_stats", "Printer._read_config"));
    const int b = at(rows, lo("gcode_move", "gcode_move", "PrintStats.__init__"));
    const int c = at(rows, gc("register", "SET_PRINT_STATS_INFO", "PrintStats.cmd_SET_PRINT_STATS_INFO"));
    CHECK(a == 0 && b == 1 && c == 2);
    KC_CHECK_EQ(rows.size(), (size_t)3);
    CHECK(r.cf->tracker().items().empty());   // reads no option
    t.printer->gcode().registry().set_ready(true);
    KC_CHECK_EQ(help_of(t, "SET_PRINT_STATS_INFO"), "Pass slicer info like layer act and total to klipper");
}

KC_TEST(misc_printpath_pause_rows_and_endpoints) {   // F2c 3.9; pause_resume.py:8-32, 41
    const char* cfg = "[pause_resume]\n";
    TestPrinter t(cfg, add_rows);
    Root r = t.root(cfg);
    const size_t m = t.e_rows().size();
    ModulePtr obj = load(t, r, "pause_resume");
    CHECK(obj != nullptr);
    if (!obj) return;
    KC_CHECK_EQ(std::string(obj->class_label()), "PauseResume");
    CHECK(obj->has_get_status());
    KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)1);
    CHECK(entry_is(r, 0, "pause_resume", "recover_velocity", PyVal::real(50.0)));
    const std::vector<std::string> rows = bare_rows(t, m);
    const int a = at(rows, eh("klippy:connect", "PauseResume.handle_connect"));
    const int b = at(rows, gc("register", "PAUSE", "PauseResume.cmd_PAUSE"));
    const int c = at(rows, gc("register", "RESUME", "PauseResume.cmd_RESUME"));
    const int d = at(rows, gc("register", "CLEAR_PAUSE", "PauseResume.cmd_CLEAR_PAUSE"));
    const int e = at(rows, gc("register", "CANCEL_PRINT", "PauseResume.cmd_CANCEL_PRINT"));
    CHECK(a == 1 && b == 2 && c == 3 && d == 4 && e == 5);
    KC_CHECK_EQ(rows.size(), (size_t)6);   // the section's own load_object row, the handler, four commands
    // the three endpoints are taken now
    std::shared_ptr<WebHooks> wh = t.printer->lookup_as<WebHooks>("webhooks");
    CHECK(path_is_taken(*wh, "pause_resume/cancel"));
    CHECK(path_is_taken(*wh, "pause_resume/pause"));
    CHECK(path_is_taken(*wh, "pause_resume/resume"));
    t.printer->gcode().registry().set_ready(true);
    KC_CHECK_EQ(help_of(t, "PAUSE"), "Pauses the current print");
    KC_CHECK_EQ(help_of(t, "RESUME"), "Resumes the print from a pause");
    KC_CHECK_EQ(help_of(t, "CLEAR_PAUSE"), "Clears the current paused state without resuming the print");
    KC_CHECK_EQ(help_of(t, "CANCEL_PRINT"), "Cancel the current print");
    // handle_connect is real: it looks virtual_sdcard up (None when the printer has none) and writes no load row
    const size_t m2 = t.e_rows().size();
    t.printer->events().run_loop("klippy:connect", [] { return true; });
    const std::vector<std::string> after = bare_rows(t, m2);
    CHECK(at(after, inv("klippy:connect", "PauseResume.handle_connect")) >= 0);
    CHECK(at(after, "\"ev\":\"load_object\"") < 0 && at(after, "\"ev\":\"load_hit\"") < 0);
}
