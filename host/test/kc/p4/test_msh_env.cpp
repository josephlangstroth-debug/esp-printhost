// SPDX-License-Identifier: GPL-3.0-only
// msh: the test environment of the track (msh_testenv.h, B.3): the fixture, the chain of fakes that stand for ToolHead, GCodeMove and TuningTower until the
// merges, the command helper and the yield counter.
#include "../kctest.h"
#include "msh_testenv.h"
#include <ph/kc/units/gcode_move.h>
#include <ph/kc/units/toolhead.h>
#include <cstddef>
#include <string>

namespace {
using namespace ph::kc;
}  // namespace

KC_TEST(p4msh_env_fixture_and_fakes) {   // the fakes stand for ToolHead and GCodeMove until the merges
  MsRig r(ms_cfg()); auto &f = r.f, &c = r.c; c.th->pos = {1., 2., 3., 4.};
  CHECK(f.printer->lookup_as<ToolHead>("toolhead").get() == c.th.get()); KC_CHECK_EQ(c.th->get_extruder_name(), std::string("extruder"));
  MoveTransform* t = c.th.get(); CHECK(c.gm->set_move_transform(nullptr, true) == t); KC_CHECK_EQ(c.gm->calls, 1);
  c.th->move({5., 6., 7., 8.}, 9.); KC_CHECK_EQ(c.th->moves.size(), (size_t)1); KC_CHECK_EQ(ms_run(f, "NOSUCH").error, std::string("<no such command>"));
  MsYields y; y.fn()(); y.fn()(); KC_CHECK_EQ(y.n, 2);
}
