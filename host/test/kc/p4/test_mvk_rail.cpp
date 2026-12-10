// SPDX-License-Identifier: GPL-3.0-only
// The PrinterRail aliases of steppers[0] and set_position (contract 4.17), and the endstop dispatch through PinObject::as_endstop() (contract 4.12, rule 6) of the
// mvk track: K/stepper.py:299-421 on the MkFixture.
#include "../kctest.h"
#include "mvk_testenv.h"
#include "../../../src/kc/motion/rail_impl.h"
#include <ph/kc/chips.h>
#include <ph/kc/config.h>
#include <ph/kc/endstop.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/reactor.h>
#include <ph/kc/units/stepper.h>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

// an endstop object that records add_stepper and answers its position from `pos`
struct MkEndstop : EndstopObject {
  explicit MkEndstop(McuModel& mcu) : m(mcu) {}
  McuModel& m;
  std::vector<McuStepper*> added;
  std::optional<double> pos;
  McuModel& get_mcu() override { return m; }
  void add_stepper(McuStepper& stepper) override { added.push_back(&stepper); }
  std::vector<McuStepper*> get_steppers() const override { return added; }
  std::shared_ptr<Completion> home_start(double, double, int, double, bool) override { return nullptr; }
  double home_wait(double home_end_time) override { return home_end_time; }
  int query_endstop(double) override { return 0; }
  std::optional<double> get_position_endstop() const override { return pos; }
};

// a pin object that is no endstop: as_endstop() answers nullptr
struct MkPlainPin : PinObject {};

}  // namespace

KC_TEST(p4mvk_rail_set_position_every_stepper) {   // K/stepper.py:419-421
  MkFixture f(kMkMcu + kMkStepperX + kMkX1 + kMkStepperY); Config c = f.root.getsection("stepper_x"); auto rail = lookup_multi_rail(c); rail->setup_itersolve_cartesian('x');
  rail->set_position({1.5, 7.0, 9.0, 0.}); auto st = rail->get_steppers(); KC_CHECK_EQ(st.size(), (size_t)2);
  KC_CHECK_BITS_EQ(st[0]->get_commanded_position(), 1.5); KC_CHECK_BITS_EQ(st[1]->get_commanded_position(), 1.5);
}

KC_TEST(p4mvk_rail_aliases_use_the_primary_stepper) {   // K/stepper.py:309-311 bind steppers[0]
  MkFixture f(kMkMcu + kMkStepperX + kMkX1 + kMkStepperY); Config c = f.root.getsection("stepper_x"); auto rail = lookup_multi_rail(c); rail->setup_itersolve_cartesian('x');
  rail->set_position({1.5, 7.0, 9.0, 0.}); auto st = rail->get_steppers(); st[1]->set_position({5.0, 0., 0.});
  KC_CHECK_BITS_EQ(rail->get_commanded_position(), 1.5); KC_CHECK_BITS_EQ(rail->calc_position_from_coord({2.0, 3.0, 4.0}), 2.0);
}

KC_TEST(p4mvk_rail_endstop_dispatch_through_the_virtual_accessor) {   // contract 4.12: no cast; K/stepper.py:313-320, 409
  MkFixture f(kMkMcu); auto s = mk_stepper(f); MkEndstop e(f.mcu()); PinObject& pin = e;
  endstop_add_stepper(pin, *s); KC_CHECK_EQ(e.added.size(), (size_t)1); CHECK(e.added[0] == s.get());
  CHECK(!endstop_position(pin).has_value()); e.pos = 1.25; KC_CHECK_BITS_EQ(*endstop_position(pin), 1.25);
}

KC_TEST(p4mvk_rail_endstop_unknown_pin_type_text) {   // the plan 2 text stays
  MkFixture f(kMkMcu); auto s = mk_stepper(f); MkPlainPin plain; const std::string want = "PrinterRail: the endstop object of this pin type is not supported";
  KC_CHECK_EQ(mk_what_of([&] { endstop_add_stepper(plain, *s); }), want); KC_CHECK_EQ(mk_what_of([&] { endstop_position(plain); }), want);
}
