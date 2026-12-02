// SPDX-License-Identifier: GPL-3.0-only
// PyVal, ConfigWrapper, AccessTracker, DeprecationLog and check_unused against the oracle vectors and by hand.
#include "tests.h"
#include "testkit.h"
#include "replay.h"
#include "result_json.h"

#include "ph/cfg/autosave.h"
#include "ph/cfg/loader.h"
#include "ph/cfg/validate.h"
#include "ph/cfg/vfs.h"
#include "ph/cfg/wrapper.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <set>
#include <string>
#include <vector>

namespace cfgt {

using namespace ph::cfg;
using nlohmann::json;

namespace {

struct Fx {
    MemBackend mem;
    Vfs vfs;
    Loaded l;
    AccessTracker tr;
    DeprecationLog dep;
    explicit Fx(const std::string& text) {
        vfs.mount("/v", &mem);
        mem.put("/printer.cfg", text);
        l = load_main_config(vfs, "/v/printer.cfg");
    }
    ConfigWrapper w(const std::string& section = "a") { return ConfigWrapper(*l.config, tr, section, &dep); }
};

template <class F>
std::string err(F f) {
    try {
        f();
    } catch (const ConfigError& e) {
        return e.what();
    }
    return "<no throw>";
}

PyVal I(int64_t i) { return PyVal::integer(i); }

}  // namespace

void test_getter_vectors() {
    auto cases = read_jsonl(std::string(vector_dir()) + "/unit/wrapper.jsonl");
    CHECK(cases.size() >= 220);
    int bad = 0;
    for (const json& c : cases) {
        json got = run_wrapper_case(c);
        CHECK(!got.contains("load_failed"));
        if (got.contains("load_failed")) continue;
        const json& exp = c["expect"];
        for (const char* part : {"results", "tracker", "warnings", "check"}) {
            if (got[part] == exp[part]) {
                CHECK(true);
                continue;
            }
            CHECK(false);
            if (++bad <= 10) std::printf("  case %s, %s\n    expected %s\n    got      %s\n", c["id"].get<std::string>().c_str(), part,
                                         exp[part].dump().c_str(), got[part].dump().c_str());
        }
    }
}

void test_getter_default_object_kept_int_zero() {
    Fx fx("[a]\ny = 1\n");
    ConfigWrapper w = fx.w();
    PyVal v = w.getfloat("x", I(0));
    CHECK(v.kind == PyVal::Kind::Int);
    CHECK(v.repr() == "0");
    CHECK(fx.tr.items().size() == 1);
    CHECK(fx.tr.items()[0].second.kind == PyVal::Kind::Int);
    CHECK(fx.tr.items()[0].second.repr() == "0");
}

void test_getter_default_none_is_returned_but_not_recorded() {
    Fx fx("[a]\ny = 1\n");
    ConfigWrapper w = fx.w();
    PyVal v = w.get("x", PyVal::none());
    CHECK(v.kind == PyVal::Kind::None);
    CHECK(fx.tr.items().empty());
    w.get("x", PyVal::str("d"), false);
    CHECK(fx.tr.items().empty());
    w.get("x", PyVal::str("d"));
    CHECK(fx.tr.items().size() == 1);
}

void test_getter_records_before_bounds() {
    Fx fx("[a]\nx = 5\n");
    ConfigWrapper w = fx.w();
    CHECK(err([&] { w.getint("x", std::nullopt, {}, PyNum::integer(1)); }) == "Option 'x' in section 'a' must have maximum of 1");
    CHECK(fx.tr.items().size() == 1);
    CHECK(fx.tr.items()[0].second.same_as(I(5)));
    Fx fy("[a]\nx = 5\n");
    ConfigWrapper wy = fy.w();
    CHECK(err([&] { wy.getfloat("x", std::nullopt, {}, PyNum::integer(1)); }) == "Option 'x' in section 'a' must have maximum of 1");
    CHECK(fy.tr.items()[0].second.same_as(PyVal::real(5.0)));
}

void test_getter_nan_passes_bounds() {
    Fx fx("[a]\nx = nan\n");
    ConfigWrapper w = fx.w();
    PyVal v = w.getfloat("x", std::nullopt, PyNum::integer(0), PyNum::integer(1), PyNum::integer(0), PyNum::integer(1));
    CHECK(v.kind == PyVal::Kind::Float);
    CHECK(std::isnan(v.f));
}

void test_getter_bound_text_int_vs_float() {
    Fx fx("[a]\nx = -3\n");
    ConfigWrapper w = fx.w();
    CHECK(err([&] { w.getfloat("x", std::nullopt, PyNum::integer(0)); }) == "Option 'x' in section 'a' must have minimum of 0");
    CHECK(err([&] { w.getfloat("x", std::nullopt, PyNum::real(0.0)); }) == "Option 'x' in section 'a' must have minimum of 0.0");
    CHECK(err([&] { w.getfloat("x", std::nullopt, PyNum::real(0.5)); }) == "Option 'x' in section 'a' must have minimum of 0.5");
    Fx fy("[a]\nx = 3\n");
    ConfigWrapper wy = fy.w();
    CHECK(err([&] { wy.getfloat("x", std::nullopt, {}, {}, PyNum::real(3.0)); }) == "Option 'x' in section 'a' must be above 3.0");
    CHECK(err([&] { wy.getfloat("x", std::nullopt, {}, {}, {}, PyNum::integer(3)); }) == "Option 'x' in section 'a' must be below 3");
}

void test_getter_list_count_error_records_nothing() {
    Fx fx("[a]\nl = a, b, c\n");
    ConfigWrapper w = fx.w();
    CHECK(err([&] { w.getlist("l", std::nullopt, ",", 2); }) == "Option 'l' in section 'a' must have 2 elements");
    CHECK(fx.tr.items().empty());
}

void test_getlists_two_separators_split_comma_first() {
    Fx fx("[a]\nx = a=1, b=2\n");
    ConfigWrapper w = fx.w();
    PyVal v = w.getlists("x", std::nullopt, {"=", ","}, 2, ElemKind::Str);
    CHECK(v.repr() == "(('a', '1'), ('b', '2'))");
}

void test_getchoice_int_keys_use_getint() {
    Fx fx("[a]\nx = 2\ny = 1.0\n");
    ConfigWrapper w = fx.w();
    std::vector<std::pair<PyVal, PyVal>> ch = {{I(1), PyVal::str("one")}, {I(2), PyVal::str("two")}};
    CHECK(w.getchoice("x", ch).s == "two");
    CHECK(fx.tr.items()[0].second.same_as(I(2)));  // the inner value, not the mapped result
    CHECK(err([&] { w.getchoice("y", ch); }) == "Unable to parse option 'y' in section 'a'");
    CHECK(err([&] { w.getchoice("x", {{I(5), PyVal::none()}}); }) == "Choice '2' for option 'x' in section 'a' is not a valid choice");
}

void test_getchoice_none_key_default_none() {
    Fx fx("[a]\ny = 1\n");
    ConfigWrapper w = fx.w();
    std::vector<std::pair<PyVal, PyVal>> ch = {{PyVal::none(), PyVal::str("m")}, {PyVal::str("firmware_restart"), PyVal::str("f")}};
    PyVal v = w.getchoice("x", ch, PyVal::none());
    CHECK(v.kind == PyVal::Kind::Str && v.s == "m");
    CHECK(fx.tr.items().empty());
    CHECK(err([&] { w.getchoice("x", ch, PyVal::str("zzz")); }) == "Choice 'zzz' for option 'x' in section 'a' is not a valid choice");
}

void test_has_option_missing_section_is_must_be_specified() {
    Fx fx("[a]\nx = 1\n");
    ConfigWrapper w = fx.w("nosuch");
    CHECK(err([&] { w.get("x"); }) == "Option 'x' in section 'nosuch' must be specified");
    CHECK(w.get("x", PyVal::str("d")).s == "d");
    CHECK(!w.has_section("nosuch"));
    CHECK(w.has_section("a"));
}

void test_prefix_options_include_defaults() {
    Fx fx("[DEFAULT]\ndx = 1\nay = 2\n[a]\nax = 1\nby = 2\nay = 3\n");
    ConfigWrapper w = fx.w();
    std::vector<std::string> all = w.get_prefix_options("");
    CHECK((all == std::vector<std::string>{"ax", "by", "ay", "dx"}));
    CHECK((w.get_prefix_options("a") == std::vector<std::string>{"ax", "ay"}));
    CHECK(err([&] { fx.w("nosuch").get_prefix_options(""); }) == "No section: 'nosuch'");
}

void test_tracker_reassign_keeps_first_position() {
    AccessTracker t;
    t.note("A", "X", I(1));
    t.note("a", "y", I(2));
    t.note("a", "x", PyVal::str("new"));
    CHECK(t.items().size() == 2);
    CHECK(t.items()[0].first.first == "a" && t.items()[0].first.second == "x");
    CHECK(t.items()[0].second.same_as(PyVal::str("new")));
    CHECK(t.contains("a", "y") && !t.contains("a", "z"));
    t.clear();
    CHECK(t.items().empty() && !t.contains("a", "y"));
}

void test_check_unused_errors_and_exemptions() {
    // unknown section, name lower-cased in the text
    Fx fx("[a]\nx = 1\n[ZzTop]\nq = 1\n");
    ConfigWrapper w = fx.w();
    w.getint("x");
    LoadReport rep;
    std::vector<SettingEntry> st;
    check_unused(*fx.l.config, fx.tr, *fx.l.autosave, {"a"}, rep, st);
    CHECK(rep.klipper_first() && rep.klipper_first()->text == "Section 'zztop' is not a valid config section");
    CHECK(rep.klipper_first()->code == "config.section-unknown");
    // two errors: only the first is the Klipper one
    Fx fy("[a]\nx = 1\nQrS = 5\n[zz]\nq = 1\n");
    fy.w().getint("x");
    LoadReport r2;
    check_unused(*fy.l.config, fy.tr, *fy.l.autosave, {"a"}, r2, st);
    CHECK(r2.diags.size() == 2);
    CHECK(r2.klipper_first() && r2.klipper_first()->text == "Option 'qrs' is not valid in section 'a'");
    CHECK(r2.diags[0].klipper_first && !r2.diags[1].klipper_first);
    // autosave_default_key_exempt_only_for_named_sections: block [DEFAULT] x plus [a] k; config [a] and [b]
    Fx fz("[a]\n[b]\n\n#*# <---------------------- SAVE_CONFIG ---------------------->\n"
          "#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.\n#*#\n#*# [DEFAULT]\n#*# x = 1\n#*# [a]\n#*# k = 5\n");
    CHECK(fz.l.report.loaded());
    LoadReport r3;
    check_unused(*fz.l.config, fz.tr, *fz.l.autosave, {"a", "b"}, r3, st);
    CHECK(r3.klipper_first() && r3.klipper_first()->text == "Option 'x' is not valid in section 'b'");
    CHECK(r3.diags.size() == 1);  // (a, k) and (a, x) are exempt
    // a [DEFAULT] key of a block that names no section is exempt for none
    Fx fq("[a]\nq = 1\n\n#*# <---------------------- SAVE_CONFIG ---------------------->\n"
          "#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.\n#*#\n#*# [DEFAULT]\n#*# q = 1\n");
    LoadReport r4;
    check_unused(*fq.l.config, fq.tr, *fq.l.autosave, {"a"}, r4, st);
    CHECK(r4.klipper_first() && r4.klipper_first()->text == "Option 'q' is not valid in section 'a'");
}

void test_check_unused_object_names_are_not_lowercased() {
    Fx fx("[Foo]\nx = 1\n");
    std::vector<SettingEntry> st;
    LoadReport r1;
    check_unused(*fx.l.config, fx.tr, *fx.l.autosave, {"Foo"}, r1, st);  // registered with a capital: never matches the lower-cased section
    CHECK(r1.klipper_first() && r1.klipper_first()->text == "Section 'foo' is not a valid config section");
    LoadReport r2;
    fx.w("Foo").getint("x");
    check_unused(*fx.l.config, fx.tr, *fx.l.autosave, {"Foo"}, r2, st);  // read through a wrapper: the tracker makes it valid
    CHECK(r2.loaded());
}

void test_check_unused_builds_settings_only_without_error() {
    Fx fx("[a]\nx = 1\ny = 2\n[b]\nz = 3\n");
    fx.w().getint("x");
    fx.w("b").getint("z");
    fx.w().getint("y");
    std::vector<SettingEntry> st;
    LoadReport r;
    check_unused(*fx.l.config, fx.tr, *fx.l.autosave, {}, r, st);
    CHECK(r.loaded());
    CHECK(st.size() == 3);
    // grouped by section in first-appearance order: a.x, a.y, b.z
    CHECK(st.size() == 3 && st[0].option == "x" && st[1].option == "y" && st[2].section == "b");
    Fx fy("[a]\nx = 1\nz = 1\n");
    fy.w().getint("x");
    LoadReport r2;
    st.push_back({"old", "old", PyVal::none()});
    check_unused(*fy.l.config, fy.tr, *fy.l.autosave, {"a"}, r2, st);
    CHECK(!r2.loaded());
    CHECK(st.empty());
}

void test_deprecate_changed_message_replaces_in_place() {
    DeprecationLog log;
    log.runtime_warning("rt");
    log.deprecate("a", "x", std::nullopt, "m1");
    log.deprecate("a", "y", std::nullopt, "m2");
    log.deprecate("a", "x", std::nullopt, "m1");  // same key and message: no change
    CHECK(log.status_warnings().size() == 3);
    log.deprecate("a", "x", std::nullopt, "m3");  // same key, new message: in place
    CHECK(log.status_warnings().size() == 3);
    CHECK(log.status_warnings()[0].type == "runtime_warning");
    CHECK(log.status_warnings()[1].option == "x" && log.status_warnings()[1].message == "m3");
    CHECK(log.status_warnings()[2].option == "y");
    log.deprecate("a", "x", std::string("v"), "m4");  // a value makes a different key
    CHECK(log.status_warnings().size() == 4 && log.status_warnings()[3].type == "deprecated_value");
    // through the wrapper: the message texts
    Fx fx("[a]\nx = 1\n");
    ConfigWrapper w = fx.w();
    w.deprecate("x");
    w.deprecate("x", std::string("v"));
    w.deprecate("nope");
    CHECK(fx.dep.status_warnings().size() == 2);
    CHECK(fx.dep.status_warnings()[0].message == "Option 'x' in section 'a' is deprecated.");
    CHECK(fx.dep.status_warnings()[1].message == "Value 'v' in option 'x' in section 'a' is deprecated.");
}

void test_py_num_cmp_exact_int_vs_float() {
    const double two63 = 9223372036854775808.0;
    CHECK(py_num_cmp(I(INT64_MAX), PyNum::real(two63)) == -1);  // 2^63 - 1 < 2^63, though (double)INT64_MAX == 2^63
    CHECK(py_num_cmp(I(INT64_MAX), PyNum::real(9223372036854774784.0)) == 1);
    CHECK(py_num_cmp(I(INT64_MIN), PyNum::real(-two63)) == 0);
    CHECK(py_num_cmp(I(-1), PyNum::real(-0.0)) == -1);
    CHECK(py_num_cmp(I(0), PyNum::real(-0.0)) == 0);
    CHECK(py_num_cmp(PyVal::real(-0.0), PyNum::integer(0)) == 0);
    CHECK(py_num_cmp(PyVal::real(2.5), PyNum::integer(2)) == 1);
    CHECK(py_num_cmp(PyVal::real(-2.5), PyNum::integer(-2)) == -1);
    CHECK(py_num_cmp(PyVal::real(two63), PyNum::integer(INT64_MAX)) == 1);
    CHECK(py_num_cmp(PyVal::real(std::numeric_limits<double>::infinity()), PyNum::integer(INT64_MAX)) == 1);
    CHECK(py_num_cmp(PyVal::real(-std::numeric_limits<double>::infinity()), PyNum::integer(INT64_MIN)) == -1);
    CHECK(py_num_cmp(PyVal::real(std::nan("")), PyNum::integer(0)) == 2);
    CHECK(py_num_cmp(I(0), PyNum::real(std::nan(""))) == 2);
    CHECK(py_num_cmp(PyVal::real(std::nan("")), PyNum::real(1.0)) == 2);
    CHECK(py_num_cmp(I(3), PyNum::integer(3)) == 0);
}

void test_pyval_repr_str_eq_and_same_as() {
    CHECK(PyVal::none().repr() == "None");
    CHECK(PyVal::boolean(true).repr() == "True");
    CHECK(PyVal::real(0.0).repr() == "0.0");
    CHECK(PyVal::str("it's").repr() == "\"it's\"");
    CHECK(PyVal::tuple({I(1), PyVal::str("a")}).repr() == "(1, 'a')");
    CHECK(PyVal::tuple({I(1)}).repr() == "(1,)");
    CHECK(PyVal::tuple({}).repr() == "()");
    CHECK(PyVal::str("abc").to_str() == "abc");
    CHECK(PyVal::none().to_str() == "None");
    CHECK(!I(0).same_as(PyVal::real(0.0)));
    CHECK(PyVal::real(std::nan("")).same_as(PyVal::real(std::nan(""))));
    CHECK(!PyVal::real(0.0).same_as(PyVal::real(-0.0)));
    CHECK(py_eq(PyVal::boolean(true), I(1)) && py_eq(I(1), PyVal::real(1.0)) && !py_eq(PyVal::real(std::nan("")), PyVal::real(std::nan(""))));
    CHECK(!py_eq(PyVal::str("1"), I(1)) && py_eq(PyVal::none(), PyVal::none()) && !py_eq(PyVal::none(), I(0)));
}

void test_pyval_same_as_none_bool_and_tuple_branches() {
    CHECK(PyVal::none().same_as(PyVal::none()));
    CHECK(!PyVal::none().same_as(PyVal::boolean(false)));
    CHECK(PyVal::boolean(true).same_as(PyVal::boolean(true)) && !PyVal::boolean(true).same_as(PyVal::boolean(false)));
    CHECK(!PyVal::boolean(true).same_as(I(1)));  // type-exact: True is not 1
    const PyVal t1 = PyVal::tuple({I(1), PyVal::str("a")});
    CHECK(t1.same_as(PyVal::tuple({I(1), PyVal::str("a")})));
    CHECK(!t1.same_as(PyVal::tuple({I(1), PyVal::str("b")})));
    CHECK(!t1.same_as(PyVal::tuple({I(1)})));
    CHECK(PyVal::tuple({}).same_as(PyVal::tuple({})));
    CHECK(!PyVal::tuple({PyVal::tuple({I(1)})}).same_as(PyVal::tuple({PyVal::tuple({PyVal::real(1.0)})})));
}

void test_pyval_py_eq_str_and_tuple_branches() {
    CHECK(py_eq(PyVal::str("a"), PyVal::str("a")) && !py_eq(PyVal::str("a"), PyVal::str("b")));
    CHECK(py_eq(PyVal::tuple({I(1), PyVal::real(2.0)}), PyVal::tuple({PyVal::boolean(true), I(2)})));  // 1 == True, 2.0 == 2, element by element
    CHECK(!py_eq(PyVal::tuple({I(1)}), PyVal::tuple({I(1), I(2)})));
    CHECK(!py_eq(PyVal::tuple({I(1)}), PyVal::tuple({I(2)})));
    CHECK(!py_eq(PyVal::tuple({}), PyVal::str("")));  // different kinds are never equal
    CHECK(py_eq(PyVal::tuple({}), PyVal::tuple({})));
}

void test_wrapper_where_finds_section_default_and_absent_options() {
    MemBackend mem;
    Vfs vfs;
    vfs.mount("/v", &mem);
    mem.put("/printer.cfg", "[DEFAULT]\ndflt: 1\n[a]\nx: 1\ny: 2\n[include i.cfg]\n");
    mem.put("/i.cfg", "[a]\n\nz: 3\n");
    Loaded l = load_main_config(vfs, "/v/printer.cfg");
    CHECK(l.report.loaded());
    AccessTracker tr;
    ConfigWrapper w(*l.config, tr, "a");
    CHECK(w.where("x").file == 0 && w.where("x").line == 4);
    CHECK(w.where("Y").line == 5);                            // names are compared lower-cased
    CHECK(w.where("z").file == 1 && w.where("z").line == 3);  // the true line of the included file
    CHECK(w.where("dflt").line == 2);                         // a [DEFAULT] option is found for every section
    CHECK(w.where("missing").file == 0 && w.where("missing").line == 0);
    ConfigWrapper nosec(*l.config, tr, "nosuch");
    CHECK(nosec.where("dflt").line == 2 && nosec.where("x").line == 0);
}

void test_getfloat_above_and_below_error_texts() {
    Fx f("[a]\nx = 1.0\ny = 5\n");
    ConfigWrapper w = f.w("a");
    CHECK(err([&] { w.getfloat("x", std::nullopt, {}, {}, PyNum::real(1.0)); }) == "Option 'x' in section 'a' must be above 1.0");
    CHECK(err([&] { w.getfloat("y", std::nullopt, {}, {}, {}, PyNum::integer(5)); }) == "Option 'y' in section 'a' must be below 5");
    CHECK(err([&] { w.getfloat("y", std::nullopt, {}, {}, PyNum::integer(4), PyNum::integer(6)); }) == "<no throw>");
    CHECK(err([&] { w.getfloat("y", std::nullopt, {}, {}, {}, PyNum::integer(4)); }) == "Option 'y' in section 'a' must be below 4");
}

void test_wrapper_empty_section_get_is_no_section() {
    Fx fx("[DEFAULT]\nd = 1\n[a]\nk = 2\n");
    ConfigWrapper w = fx.w("a").getsection("");
    CHECK(err([&] { w.get("d"); }) == "No section: ''");
    CHECK(err([&] { w.getint("d"); }) == "No section: ''");
}

}  // namespace cfgt
