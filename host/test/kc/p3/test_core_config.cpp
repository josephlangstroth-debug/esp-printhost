// SPDX-License-Identifier: GPL-3.0-only
// core_hostenv_expanduser (contract 4.7) and the three core_config_ tests of the Config getters (contract 4.8), which need the Printer of C.6.
#include "../kctest.h"
#include "p3_testenv.h"
#include <ph/kc/errors.h>
#include <functional>
#include <optional>
#include <string>

using namespace ph::kc;

namespace {

// the what() of the std::exception that f throws, "" when none
std::string what_of(const std::function<void()>& f) {
    try { f(); } catch (const std::exception& e) { return e.what(); }
    return std::string();
}

const char* const kText = "[sec]\nbad_int: x\ni: 5\nf: 2.5\nchoice: b\nil: 1,2,3\nb: yes\nbb: maybe\nlst: a=b=c\nfl: 1.5,2\nnl: x=1,y=2\n";

}  // namespace

KC_TEST(core_hostenv_expanduser) { TestHostEnv env;   // home() is /home/pi; "~root/x", "a~", "" and "/x~" are returned unchanged
  KC_CHECK_EQ(env.expanduser("~"), std::string("/home/pi")); KC_CHECK_EQ(env.expanduser("~/a/b"), std::string("/home/pi/a/b")); KC_CHECK_EQ(env.expanduser("~root/x"), std::string("~root/x"));
  KC_CHECK_EQ(env.expanduser("a~"), std::string("a~")); KC_CHECK_EQ(env.expanduser(""), std::string("")); KC_CHECK_EQ(env.expanduser("/x~"), std::string("/x~")); }
KC_TEST(core_config_texts_and_recording) { TestPrinter tp(""); auto loaded = load_text(tp.env, kText); ph::cfg::AccessTracker tr; Config c(*tp.printer, ph::cfg::ConfigWrapper(*loaded->config, tr, "sec"));   // texts: F1 3.2 measured; order of checks and recording: contract 4.8
  KC_CHECK_EQ(what_of([&] { c.getint("bad_int"); }), std::string("Unable to parse option 'bad_int' in section 'sec'")); KC_CHECK_EQ(what_of([&] { c.getint("missing"); }), std::string("Option 'missing' in section 'sec' must be specified"));
  bool is_kc_error = false; try { c.getint("missing"); } catch (const ConfigError&) { is_kc_error = true; } CHECK(is_kc_error);   // the kc class, not ph::cfg::ConfigError: Printer::connect catches the kc classes only (contract 4.1, D11)
  KC_CHECK_EQ(what_of([&] { c.getint("i", std::nullopt, PyNum::integer(6)); }), std::string("Option 'i' in section 'sec' must have minimum of 6"));
  CHECK(tr.contains("sec", "i") && tr.items().back().second.kind == PyVal::Kind::Int && tr.items().back().second.i == 5);   // recorded BEFORE the bound check
  KC_CHECK_EQ(what_of([&] { c.getint("i", std::nullopt, {}, PyNum::integer(4)); }), std::string("Option 'i' in section 'sec' must have maximum of 4"));
  KC_CHECK_EQ(what_of([&] { c.getfloat("f", std::nullopt, {}, {}, PyNum::real(2.5)); }), std::string("Option 'f' in section 'sec' must be above 2.5")); KC_CHECK_EQ(what_of([&] { c.getfloat("f", std::nullopt, {}, {}, {}, PyNum::real(2.5)); }), std::string("Option 'f' in section 'sec' must be below 2.5"));
  KC_CHECK_EQ(what_of([&] { c.getchoice("choice", {{PyVal::str("a"), PyVal::str("a")}}); }), std::string("Choice 'b' for option 'choice' in section 'sec' is not a valid choice"));
  KC_CHECK_EQ(what_of([&] { c.getchoice("i", {{PyVal::integer(1), PyVal::integer(1)}}); }), std::string("Choice '5' for option 'i' in section 'sec' is not a valid choice")); KC_CHECK_EQ(what_of([&] { c.getintlist("il", std::nullopt, ",", 2); }), std::string("Option 'il' in section 'sec' must have 2 elements"));
  CHECK(c.getint("d1", PyVal::integer(1), PyNum::integer(6)).i == 1);   // a default is never bound-checked
  c.getint("d2", PyVal::integer(7)); CHECK(tr.items().back().second.kind == PyVal::Kind::Int);   // recorded with the literal's type
  c.getfloat("d3", PyVal::integer(0)); CHECK(tr.items().back().second.kind == PyVal::Kind::Int); c.getfloat("d4", PyVal::real(1.0)); CHECK(tr.items().back().second.kind == PyVal::Kind::Float);
  c.get("d5", PyVal::none()); c.get("d6", PyVal::str("z"), false); CHECK(!tr.contains("sec", "d5") && !tr.contains("sec", "d6"));   // None and note_valid=false record nothing
  PyVal ch = c.getchoice("choice", {{PyVal::str("b"), PyVal::str("B")}}); CHECK(ch.s == "B"); for (auto& it : tr.items()) if (it.first.second == "choice") CHECK(it.second.s == "b");   /* the KEY is recorded, the call returns the mapped value "B" */ }
KC_TEST(core_config_sections) { TestPrinter tp(""); auto loaded = load_text(tp.env, kText); ph::cfg::AccessTracker tr; Config c(*tp.printer, ph::cfg::ConfigWrapper(*loaded->config, tr, "sec"));
  CHECK(c.getsection("nope").get_name() == "nope");   // no existence check
  size_t n = tr.items().size(); CHECK(c.has_section("sec") && !c.has_section("nope") && tr.items().size() == n);   // records nothing
  KC_CHECK_EQ(what_of([&] { c.getsection("nope").get_prefix_options(""); }), std::string("No section: 'nope'")); KC_CHECK_EQ(c.get_prefix_sections("s").size(), (size_t)1); CHECK(&c.get_printer() == tp.printer.get()); }
KC_TEST(core_config_getter_kinds) { TestPrinter tp(""); auto loaded = load_text(tp.env, kText); ph::cfg::AccessTracker tr; Config c(*tp.printer, ph::cfg::ConfigWrapper(*loaded->config, tr, "sec"));   // one line per forwarded getter: the kind of the value and of the recorded value pins each mapping (a getfloatlist forwarded as ElemKind::Int, a getboolean as getint, a dropped sep all fail here)
  PyVal b = c.getboolean("b"); CHECK(b.kind == PyVal::Kind::Bool && b.b); CHECK(c.getboolean("nb", PyVal::boolean(false)).kind == PyVal::Kind::Bool); CHECK(tr.items().back().second.kind == PyVal::Kind::Bool && !tr.items().back().second.b);
  KC_CHECK_EQ(what_of([&] { c.getboolean("bb"); }), std::string("Unable to parse option 'bb' in section 'sec'"));   // "maybe" is not a boolean
  PyVal l = c.getlist("lst", std::nullopt, "="); CHECK(l.kind == PyVal::Kind::Tuple && l.t.size() == 3 && l.t[2].kind == PyVal::Kind::Str && l.t[2].s == "c");   // sep is honoured, elements stay text
  PyVal il = c.getintlist("il"); CHECK(il.t.size() == 3 && il.t[0].kind == PyVal::Kind::Int && il.t[2].i == 3);
  PyVal fl = c.getfloatlist("fl"); CHECK(fl.t.size() == 2 && fl.t[0].kind == PyVal::Kind::Float && fl.t[1].kind == PyVal::Kind::Float); KC_CHECK_BITS_EQ(fl.t[1].f, 2.0);   // "2" parses as a float
  PyVal nl = c.getlists("nl", std::nullopt, {"=", ","}, 2, ElemKind::Str);   // the board_pins shape: (("x", "1"), ("y", "2"))
  CHECK(nl.kind == PyVal::Kind::Tuple && nl.t.size() == 2 && nl.t[0].kind == PyVal::Kind::Tuple && nl.t[0].t.size() == 2 && nl.t[0].t[0].s == "x" && nl.t[1].t[1].s == "2"); CHECK(tr.items().back().second.kind == PyVal::Kind::Tuple);
  KC_CHECK_EQ(what_of([&] { c.getlists("nl", std::nullopt, {"=", ","}, 3, ElemKind::Str); }), std::string("Option 'nl' in section 'sec' must have 3 elements")); }
