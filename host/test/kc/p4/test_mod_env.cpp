// SPDX-License-Identifier: GPL-3.0-only
// Mod MD.1 (contract 3.7, 4.11, Changes 29): the test environment of the mod track (mod_testenv.h): MdFixture, the MdToolHead fake that stands for the
// ToolHead until HO-A, md_run that stands for the dispatch loop, and md_num. Unit prefix p4mod_env_.
#include "../kctest.h"
#include "mod_testenv.h"
#include <ph/kc/units/toolhead.h>
#include <cstddef>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4mod_env_fixture_and_fakes) {   // the fixtures stand for ToolHead and the dispatcher until HO-A
  MdFixture f(kMdMcu); auto th = md_toolhead(f); th->last_move_time = 1.5;
  CHECK(f.printer->lookup_as<ToolHead>("toolhead").get() == th.get());
  KC_CHECK_BITS_EQ(th->get_last_move_time(), 1.5); th->dwell(0.1); th->wait_moves();
  KC_CHECK_EQ(th->log, (std::vector<std::string>{"get_last_move_time", "dwell 0.1", "wait_moves"})); KC_CHECK_EQ(th->dwells.size(), (size_t)1);
  KC_CHECK_EQ(md_run(f, "NOSUCH").error, std::string("<no such command>")); KC_CHECK_EQ(md_num(0.27), std::string("0.27"));
}
