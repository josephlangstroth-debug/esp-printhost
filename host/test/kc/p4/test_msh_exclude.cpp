// SPDX-License-Identifier: GPL-3.0-only
// msh: ExcludeObject of K/extras/exclude_object.py:75-83, 172-178, 195-299 (B.14): the state, the object definitions (CENTER and POLYGON through py_json_loads,
// contract 4.18), the four commands and their texts, the status and the two resets (EXCLUDE_OBJECT_DEFINE RESET=1 and virtual_sdcard:reset_file), against the
// chain of fakes (MsRig); no transform is registered here (B.15), no integration.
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
