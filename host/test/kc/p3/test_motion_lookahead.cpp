// SPDX-License-Identifier: GPL-3.0-only
// Motion N.9 (contract 6.2; K/toolhead.py:113-128, 134-137): the look-ahead queue of the ToolHead, the empty-queue part. Unit prefix motion_lookahead_.
#include "../kctest.h"
#include "motion_testenv.h"
#include "../../../src/kc/motion/toolhead_impl.h"
#include <memory>

using namespace ph::kc;

KC_TEST(motion_lookahead_empty_queue) {
  MotionFixture f(kMcu + "[idle_timeout]\n" + kProbe + kPrinter + kStepperX + kStepperY + kStepperZ, true);
  std::shared_ptr<ToolHeadImpl> th = f.printer->lookup_as<ToolHeadImpl>("toolhead");
  CHECK(th != nullptr);
  if (!th) return;
  LookAheadQueue q(*th);
  CHECK(q.get_last() == nullptr);
  KC_CHECK_BITS_EQ(q.junction_flush(), 0.25);
  q.set_flush_time(2.0);
  KC_CHECK_BITS_EQ(q.junction_flush(), 2.0);
  q.flush();   // an empty queue: nothing is processed and nothing is thrown
  KC_CHECK_BITS_EQ(q.junction_flush(), 0.25);
  CHECK(q.get_last() == nullptr);
}
