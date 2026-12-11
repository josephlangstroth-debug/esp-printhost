// SPDX-License-Identifier: GPL-3.0-only
// msh: ExcludeObject of K/extras/exclude_object.py:38-83, 94-193, 195-299 (B.14, B.15): the state, the object definitions (CENTER and POLYGON through
// py_json_loads, contract 4.18), the four commands and their texts, the status and the two resets (EXCLUDE_OBJECT_DEFINE RESET=1 and virtual_sdcard:reset_file),
// then the move transform (B.15: registration, the tuning-tower test, the swallowed moves and the extrusion offset), against the chain of fakes (MsRig); no
// integration, except the nesting cap of the final review (Changes 158), whose two tests run their lines through the real dispatch loop.
#include "../kctest.h"
#include "msh_testenv.h"
#include <cstddef>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4msh_exclude_object_define_sorted_and_list) {   // :245-271, RES/base:exclude_define: names are upper-cased, the list is sorted, JSON=1 prints json.dumps
  MsRig r(ms_cfg()); auto &f = r.f; auto ex = r.exclude(); ms_run(f, "EXCLUDE_OBJECT_DEFINE NAME=obj2 EXTRA=abc CENTER=120.5,120 POLYGON=[[110,110],[130,110]]"); ms_run(f, "EXCLUDE_OBJECT_DEFINE NAME=obj1");
  KC_CHECK_EQ(ms_run(f, "EXCLUDE_OBJECT_DEFINE").out, (std::vector<std::string>{"// Known objects: OBJ1 OBJ2"}));
  KC_CHECK_EQ(ms_run(f, "EXCLUDE_OBJECT_DEFINE JSON=1").out, (std::vector<std::string>{"// Known objects: [{\"name\": \"OBJ1\"}, {\"name\": \"OBJ2\", \"EXTRA\": \"abc\", \"center\": [120.5, 120], \"polygon\": [[110, 110], [130, 110]]}]"}));
}
KC_TEST(p4msh_exclude_object_status_kinds) {   // contract 4.18: Int and Float stay apart in the status; center and polygon follow the raw FOO=bar
  MsRig r(ms_cfg()); auto ex = r.exclude(); ms_run(r.f, "EXCLUDE_OBJECT_DEFINE NAME=part FOO=bar CENTER=100,100.5 POLYGON=[[90,90],[110.5,90],[110,110]]"); StatusVal st = ex->get_status(0.); const StatusVal& o = st.find("objects")->items()[0];
  const char* keys[] = {"name", "FOO", "center", "polygon"}; for (size_t i = 0; i < 4; i++) KC_CHECK_EQ(o.entries()[i].first, std::string(keys[i]));
  CHECK(o.find("center")->items()[0].kind() == StatusVal::Kind::Int); CHECK(o.find("center")->items()[1].kind() == StatusVal::Kind::Float); CHECK(o.find("polygon")->items()[1].items()[0].kind() == StatusVal::Kind::Float); CHECK(o.find("polygon")->items()[1].items()[1].kind() == StatusVal::Kind::Int);
  KC_CHECK_EQ(st.entries()[0].first, std::string("objects")); KC_CHECK_EQ(st.entries()[1].first, std::string("excluded_objects")); KC_CHECK_EQ(st.entries()[2].first, std::string("current_object")); CHECK(st.find("current_object")->kind() == StatusVal::Kind::None);
}
KC_TEST(p4msh_exclude_object_start_end_texts) {   // :195-216: START of an unknown name defines it; END with another name says so and still ends; with no transform and no current object END is silent
  MsRig r(ms_cfg()); auto &f = r.f; auto ex = r.exclude(); ms_run(f, "EXCLUDE_OBJECT_START NAME=a"); StatusVal st = ex->get_status(0.); KC_CHECK_EQ(st.find("current_object")->as_str(), std::string("A")); KC_CHECK_EQ(st.find("objects")->items().size(), (size_t)1);
  KC_CHECK_EQ(ms_run(f, "EXCLUDE_OBJECT_END NAME=b").out, (std::vector<std::string>{"// EXCLUDE_OBJECT_END NAME=B does not match the current object NAME=A"})); CHECK(ex->get_status(0.).find("current_object")->kind() == StatusVal::Kind::None); CHECK(ms_run(f, "EXCLUDE_OBJECT_END").out.empty());
}
KC_TEST(p4msh_exclude_object_list_current_and_unexclude) {   // :218-243 without a transform: no argument lists, CURRENT with no current object is an error, RESET with a NAME unexcludes (K through the dispatcher)
  MsRig r(ms_cfg()); auto &f = r.f; auto ex = r.exclude(); KC_CHECK_EQ(ms_run(f, "EXCLUDE_OBJECT").out, (std::vector<std::string>{"// Excluded objects:"})); KC_CHECK_EQ(ms_run(f, "EXCLUDE_OBJECT CURRENT=1").error, std::string("There is no current object to cancel"));
  const size_t k0 = f.printer->recorders().k.size(); ms_run(f, "EXCLUDE_OBJECT RESET=1 NAME=x"); KC_CHECK_EQ(ms_k(f, k0), (std::vector<std::string>{"// Unexcluding object X"})); ms_run(f, "EXCLUDE_OBJECT RESET=1"); KC_CHECK_EQ(ex->get_status(0.).find("excluded_objects")->items().size(), (size_t)0);
}
KC_TEST(p4msh_exclude_object_define_reset_and_reset_file) {   // :81-83, 245-251: DEFINE RESET=1 and the virtual_sdcard:reset_file event both clear objects, excluded objects and the current object
  MsRig r(ms_cfg()); auto &f = r.f; auto ex = r.exclude(); ms_run(f, "EXCLUDE_OBJECT_DEFINE NAME=a"); ms_run(f, "EXCLUDE_OBJECT_START NAME=a"); ms_run(f, "EXCLUDE_OBJECT_DEFINE RESET=1"); StatusVal s = ex->get_status(0.); KC_CHECK_EQ(s.find("objects")->items().size(), (size_t)0); CHECK(s.find("current_object")->kind() == StatusVal::Kind::None);
  ms_run(f, "EXCLUDE_OBJECT_DEFINE NAME=b"); f.printer->send_event("virtual_sdcard:reset_file"); KC_CHECK_EQ(ex->get_status(0.).find("objects")->items().size(), (size_t)0);
  ms_run(f, "EXCLUDE_OBJECT_DEFINE NAME=c"); ms_run(f, "EXCLUDE_OBJECT_DEFINE RESET=0"); KC_CHECK_EQ(ex->get_status(0.).find("objects")->items().size(), (size_t)0);   // :248-250 RESET is tested as a non-empty STRING: "0" still resets
}
KC_TEST(p4msh_exclude_object_define_bad_json_is_internal_error) {   // :263, 266: json.loads raises a plain exception (the bare-except path, D10), not a CommandError: ms_run lets it propagate
  MsRig r(ms_cfg()); auto ex = r.exclude(); KC_CHECK_EQ(ms_what_of([&] { ms_run(r.f, "EXCLUDE_OBJECT_DEFINE NAME=a POLYGON=[1,"); }).rfind("json: ", 0), (size_t)0);
}
KC_TEST(p4msh_exclude_object_define_nesting_cap_internal_error) {   // Changes 158, :262-266 through GCodeDispatch::process_commands: a POLYGON of 32 levels is defined; 33 levels stop the parse with a non-CommandError, so gcode.py:218-224's bare except answers (no object is added)
  MsRig r(ms_cfg()); auto &f = r.f; auto ex = r.exclude(); GCodeDispatch& g = f.printer->gcode(); g.registry().set_ready(true); const size_t k0 = f.printer->recorders().k.size();
  g.process_commands({"EXCLUDE_OBJECT_DEFINE NAME=a POLYGON=" + std::string(32, '[') + std::string(32, ']')}); KC_CHECK_EQ(ms_k(f, k0), (std::vector<std::string>{"ok"})); CHECK(!f.printer->is_shutdown()); KC_CHECK_EQ(ex->get_status(0.).find("objects")->items().size(), (size_t)1);
  const size_t k1 = f.printer->recorders().k.size(); g.process_commands({"EXCLUDE_OBJECT_DEFINE NAME=b POLYGON=" + std::string(33, '[') + std::string(33, ']')});
  KC_CHECK_EQ(ms_k(f, k1), (std::vector<std::string>{"!! Internal error on command:\"EXCLUDE_OBJECT_DEFINE\"", "ok"})); CHECK(f.printer->is_shutdown()); CHECK(ms_has_row(f, "Internal error on command")); KC_CHECK_EQ(ex->get_status(0.).find("objects")->items().size(), (size_t)1);
}
KC_TEST(p4msh_exclude_object_list_json_deepest_polygon_and_center) {   // Changes 158, :290-295 through GCodeDispatch::process_commands: JSON=1 lists every tree the parser accepted, as Klipper's json.dumps prints it; the deepest POLYGON (32) and CENTER (31, 32 with its '[...]' wrapper) sit inside objects > object, 34 levels in all
  MsRig r(ms_cfg()); auto &f = r.f; auto ex = r.exclude(); GCodeDispatch& g = f.printer->gcode(); g.registry().set_ready(true); const std::string l32 = std::string(32, '[') + std::string(32, ']');
  g.process_commands({"EXCLUDE_OBJECT_DEFINE NAME=a POLYGON=" + l32, "EXCLUDE_OBJECT_DEFINE NAME=b CENTER=" + std::string(31, '[') + std::string(31, ']')}); KC_CHECK_EQ(ex->get_status(0.).find("objects")->items().size(), (size_t)2);
  const size_t k0 = f.printer->recorders().k.size(); g.process_commands({"EXCLUDE_OBJECT_DEFINE JSON=1"});
  KC_CHECK_EQ(ms_k(f, k0), (std::vector<std::string>{"// Known objects: [{\"name\": \"A\", \"polygon\": " + l32 + "}, {\"name\": \"B\", \"center\": " + l32 + "}]", "ok"})); CHECK(!f.printer->is_shutdown()); CHECK(!ms_has_row(f, "Internal error on command"));
}

namespace {
// EXCLUDE_OBJECT NAME=A, START NAME=A, five extruding moves (initial_extrusion_moves counts down), two moves inside A that are swallowed (X offsets 10, 20 and E offsets 1, 2), START NAME=B, one move out of the region
void ms_ex_leave_region(MsRig& r, MoveTransform& t) {
  ms_run(r.f, "EXCLUDE_OBJECT NAME=A"); ms_run(r.f, "EXCLUDE_OBJECT_START NAME=A");
  for (int i = 1; i <= 5; i++) { t.move({10. * i, 0., 0., (double)i}, 50.); } t.move({60., 0., 0., 6.}, 50.); t.move({70., 0., 0., 7.}, 50.);
  ms_run(r.f, "EXCLUDE_OBJECT_START NAME=B"); t.move({80., 0., 0., 8.}, 50.);
}
}  // namespace
KC_TEST(p4msh_exclude_object_register_and_unregister_transform) {   // :38-73: EXCLUDE_OBJECT registers the transform (force) BEFORE the K line; _reset_file puts the next one back and resets the position
  MsRig r(ms_cfg()); auto &f = r.f; auto &c = r.c; auto ex = r.exclude(); const size_t k0 = f.printer->recorders().k.size(); ms_run(f, "EXCLUDE_OBJECT NAME=obj1"); KC_CHECK_EQ(ms_k(f, k0), (std::vector<std::string>{"// Excluding object OBJ1"}));
  CHECK(c.gm->last == static_cast<MoveTransform*>(ex.get())); CHECK(c.gm->last_force); StatusVal st = ex->get_status(0.); KC_CHECK_EQ(st.find("excluded_objects")->items()[0].as_str(), std::string("OBJ1"));
  const int r0 = c.gm->resets; f.printer->send_event("virtual_sdcard:reset_file"); CHECK(c.gm->last == static_cast<MoveTransform*>(c.th.get())); KC_CHECK_EQ(c.gm->resets, r0 + 1);
}
KC_TEST(p4msh_exclude_object_tuning_tower_active_skips_transform) {   // :39-44: no transform; the text and the list still happen
  MsRig r(ms_cfg()); auto &f = r.f; auto &c = r.c; auto ex = r.exclude(); c.tt->active = true; const size_t k0 = f.printer->recorders().k.size(); ms_run(f, "EXCLUDE_OBJECT NAME=obj1"); KC_CHECK_EQ(c.gm->calls, 0); KC_CHECK_EQ(ms_k(f, k0), (std::vector<std::string>{"// Excluding object OBJ1"}));
}
KC_TEST(p4msh_exclude_object_ignore_and_leave_region) {   // the five extruding moves go out unchanged, the two inside A are swallowed (six moves in all: the 6th is the 80 move); the first move after START NAME=B goes out with E 8 - 2 = 6
  MsRig r(ms_cfg()); auto &c = r.c; auto ex = r.exclude(); MoveTransform& t = *ex; ms_ex_leave_region(r, t);
  KC_CHECK_EQ(c.th->moves.size(), (size_t)6); CHECK(ms_bits_eq(c.th->moves[4].first, {50., 0., 0., 5.})); CHECK(ms_bits_eq(c.th->moves[5].first, {80., 0., 0., 6.})); KC_CHECK_BITS_EQ(c.th->moves[5].second, 50.0);
}
KC_TEST(p4msh_exclude_object_get_position_adds_extrusion_offset) {   // :94-100 after the same sequence: the next position [80,0,0,6] plus the offset (0,0,0,2)
  MsRig r(ms_cfg()); auto &c = r.c; auto ex = r.exclude(); MoveTransform& t = *ex; ms_ex_leave_region(r, t);
  c.th->pos = {80., 0., 0., 6.}; CHECK(ms_bits_eq(t.get_position(), {80., 0., 0., 8.}));
}
KC_TEST(p4msh_exclude_object_end_with_transform_message) {   // :204-208: with the transform registered and no current object, END says so
  MsRig r(ms_cfg()); auto ex = r.exclude(); ms_run(r.f, "EXCLUDE_OBJECT NAME=A"); KC_CHECK_EQ(ms_run(r.f, "EXCLUDE_OBJECT_END").out, (std::vector<std::string>{"// EXCLUDE_OBJECT_END called, but no object is currently active"}));
}
