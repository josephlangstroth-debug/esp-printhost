// SPDX-License-Identifier: GPL-3.0-only
// msh: ProfileManager of K/extras/bed_mesh.py:1676-1816 (B.17): save_profile (the pending items of configfile.set, the K text, the yields), load_profile,
// remove_profile (configfile.remove_section on the autosave block and on the regular text) and the BED_MESH_PROFILE command (LOAD, SAVE, REMOVE in that
// order, the blank value, the reserved name, the syntax text), against the chain of fakes (MsRig); no integration.
#include "../kctest.h"
#include "msh_testenv.h"
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace {
using namespace ph::kc;
}  // namespace

KC_TEST(p4msh_profile_save_pending_items) {   // :1728-1766, F4 3.7: str(value) strings in the mesh's param order, the rounded matrix, save_config_pending true
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsStoredProfile)); auto &f = r.f; auto bm = r.bed_mesh(); bm->set_mesh(ms_mesh(kMsParams4, kMsM4)); ms_run(f, "BED_MESH_PROFILE SAVE=prof2"); StatusVal cs = f.cf->get_status(0.); CHECK(cs.find("save_config_pending")->as_bool());
  const StatusVal& p = *cs.find("save_config_pending_items")->find("bed_mesh prof2"); const char* keys[] = {"version", "points", "x_count", "y_count", "mesh_x_pps", "mesh_y_pps", "algo", "tension", "min_x", "max_x", "min_y", "max_y"}; for (size_t i = 0; i < 12; i++) KC_CHECK_EQ(p.entries()[i].first, std::string(keys[i]));
  KC_CHECK_EQ(p.find("points")->as_str(), std::string("\n  0.010000, 0.020000, 0.035000, 0.050000\n  0.015000, 0.022000, 0.040000, 0.061000\n  0.005000, 0.018000, 0.033000, 0.047000\n  -0.010000, 0.000000, 0.021000, 0.039000"));
  KC_CHECK_EQ(p.find("version")->as_str(), std::string("1")); KC_CHECK_EQ(p.find("tension")->as_str(), std::string("0.2")); KC_CHECK_EQ(p.find("min_x")->as_str(), std::string("20.0")); KC_CHECK_EQ(p.find("x_count")->as_str(), std::string("4"));
}
KC_TEST(p4msh_profile_save_status_text_and_pauses) {   // :1750-1766: the 3-line text, the new profile in the status, 3 * yc + my + 10 yields (4x4 bicubic pps 2: 12 + 10 + 10 = 32); without a mesh the unable text
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsStoredProfile)); auto &f = r.f; auto bm = r.bed_mesh(); MsYields y; bm->set_yield_hook(y.fn()); bm->set_mesh(ms_mesh(kMsParams4, kMsM4)); const size_t k0 = f.printer->recorders().k.size(); y.n = 0; ms_run(f, "BED_MESH_PROFILE SAVE=prof2"); KC_CHECK_EQ(y.n, 32);
  KC_CHECK_EQ(ms_k(f, k0), (std::vector<std::string>{"// Bed Mesh state has been saved to profile [prof2]\n// for the current session.  The SAVE_CONFIG command will\n// update the printer config file and restart the printer."})); CHECK(bm->get_status(0.).find("profiles")->find("prof2") != nullptr);
  bm->set_mesh(nullptr); const size_t k1 = f.printer->recorders().k.size(); ms_run(f, "BED_MESH_PROFILE SAVE=x"); KC_CHECK_EQ(ms_k(f, k1), (std::vector<std::string>{"// Unable to save to profile [x], the bed has not been probed"}));
}
KC_TEST(p4msh_profile_load_and_unknown) {   // :1767-1779: LOAD of the stored lagrange 3x3 profile: build_mesh 17 + update_status 3 + 7 = 27 yields, no K text; unknown is gcode.error
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsStoredProfile)); auto &f = r.f; auto bm = r.bed_mesh(); MsYields y; bm->set_yield_hook(y.fn()); auto o = ms_run(f, "BED_MESH_PROFILE LOAD=prof1"); CHECK(o.error.empty() && o.out.empty()); KC_CHECK_EQ(y.n, 27); KC_CHECK_EQ(bm->get_mesh()->get_profile_name(), std::string("prof1"));
  KC_CHECK_EQ(ms_run(f, "BED_MESH_PROFILE LOAD=nosuch").error, std::string("bed_mesh: Unknown profile [nosuch]"));
}
KC_TEST(p4msh_profile_remove_texts) {   // :1780-1794; contract 4.9, Changes 26: remove_section acts on the AUTOSAVE BLOCK alone, so the stored profile sits there (ms_cfg_saved); the section becomes null in the pending items, the profile leaves the status, the 3-line text
  MsRig r(ms_cfg_saved(kMsBedMeshDefault, kMsStoredProfile)); auto &f = r.f; auto bm = r.bed_mesh(); const size_t k0 = f.printer->recorders().k.size(); ms_run(f, "BED_MESH_PROFILE REMOVE=prof1");
  KC_CHECK_EQ(ms_k(f, k0), (std::vector<std::string>{"// Profile [prof1] removed from storage for this session.\n// The SAVE_CONFIG command will update the printer\n// configuration and restart the printer"})); CHECK(bm->get_status(0.).find("profiles")->find("prof1") == nullptr);
  StatusVal cs = f.cf->get_status(0.); CHECK(cs.find("save_config_pending")->as_bool()); const StatusVal* pend = cs.find("save_config_pending_items")->find("bed_mesh prof1"); CHECK(pend != nullptr && pend->kind() == StatusVal::Kind::None);
  const size_t k1 = f.printer->recorders().k.size(); ms_run(f, "BED_MESH_PROFILE REMOVE=nosuch"); KC_CHECK_EQ(ms_k(f, k1), (std::vector<std::string>{"// No profile named [nosuch] to remove"}));
  MsRig q(ms_cfg(kMsBedMeshDefault, kMsStoredProfile)); auto b2 = q.bed_mesh(); ms_run(q.f, "BED_MESH_PROFILE REMOVE=prof1"); CHECK(b2->get_status(0.).find("profiles")->find("prof1") == nullptr);   // a profile of the REGULAR text leaves the status but is no change of the saved config: no pending entry, no pending flag
  StatusVal qs = q.f.cf->get_status(0.); CHECK(!qs.find("save_config_pending")->as_bool()); CHECK(qs.find("save_config_pending_items")->find("bed_mesh prof1") == nullptr);
}
KC_TEST(p4msh_profile_command_branches) {   // :1796-1816: LOAD, SAVE, REMOVE in that order, the blank value, the reserved name, the syntax text
  MsRig r(ms_cfg(kMsBedMeshDefault, kMsStoredProfile)); auto &f = r.f; auto bm = r.bed_mesh(); KC_CHECK_EQ(ms_run(f, "BED_MESH_PROFILE").out, (std::vector<std::string>{"// Invalid syntax 'BED_MESH_PROFILE'"})); KC_CHECK_EQ(ms_run(f, "BED_MESH_PROFILE SAVE=default").out, (std::vector<std::string>{"// Profile 'default' is reserved, please choose another profile name."}));
  KC_CHECK_EQ(ms_run(f, "BED_MESH_PROFILE LOAD=").error, std::string("Value for parameter 'LOAD' must be specified")); KC_CHECK_EQ(ms_run(f, "BED_MESH_PROFILE LOAD=nosuch SAVE=x").error, std::string("bed_mesh: Unknown profile [nosuch]"));
}
KC_TEST(p4msh_profile_nan_sign_saved_points) {   // NaN-sign rule, :1741-1745: round(z, 6) keeps a NaN and "%.6f" writes Python's 'nan' into the pending points text
  MsRig r(ms_cfg()); auto &f = r.f; auto bm = r.bed_mesh(); Matrix m = kMsM3; m[1][2] = -std::nan(""); bm->set_mesh(ms_mesh(kMsParamsL3, m)); ms_run(f, "BED_MESH_PROFILE SAVE=p2"); StatusVal cs = f.cf->get_status(0.);
  const StatusVal* p = cs.find("save_config_pending_items")->find("bed_mesh p2"); CHECK(p != nullptr);
  if (p != nullptr) KC_CHECK_EQ(p->find("points")->as_str(), std::string("\n  0.010000, 0.020000, 0.035000\n  0.015000, 0.022000, nan\n  0.005000, 0.018000, 0.033000"));
}
