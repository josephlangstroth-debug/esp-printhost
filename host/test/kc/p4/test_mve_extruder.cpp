// SPDX-License-Identifier: GPL-3.0-only
// mve ME.4 (contract 6.2 row m23, 10.2 and Changes 36; itersolve.c:146-212, kin_extruder.c:100-107): the zero guard of the first extruder flush. The first flush of
// m23 holds an extrude-only move with no SET_KINEMATIC_POSITION before it, so the extruder's last_flush_time is 0 when the move is generated and the pressure-advance
// walk of pa_range_integrate steps back past the trapq head sentinel; plan 1's kTrapqPad puts zeros there. The test drives that call sequence on the facade Trapq
// without a Move, asserts the preconditions of the walk and the zeroed pad, then checks that the generated steps are finite and end at the commanded 5 mm.
#include "../kctest.h"
#include "mve_testenv.h"
#include "../../../src/kc/motion/extruder_impl.h"
#include <ph/kc/chelper.h>
#include <cmath>
#include <cstddef>

extern "C" {
#include "list.h"
#include "trapq.h"
#include "itersolve.h"
}

using namespace ph::kc;

namespace {

// the zeroed bytes in front of every facade Trapq (chelper.cpp kTrapqPad: sizeof(struct move) rounded up to 16)
constexpr size_t kMeTrapqPad = (sizeof(::move) + 15) & ~static_cast<size_t>(15);

// the struct move that holds the list node n (list_entry of list.h)
::move* me_move_of(::list_node* n) { return reinterpret_cast<::move*>(reinterpret_cast<char*>(n) - offsetof(::move, node)); }

}  // namespace

KC_TEST(p4mve_extruder_zero_guard_first_flush) {   // m23; itersolve.c:146-176: the null move [0, 0.27] is generated up to force_steps_time = 0 + post_active, so move_time < hst and pa_range_integrate walks back past the head sentinel
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto ex = f.ex(); CHECK(ex && ex->extruder_stepper()); if (!ex || !ex->extruder_stepper()) return;
  chelper::StepperKinematics* sk = ex->extruder_stepper()->stepper().get_stepper_kinematics(); const double hst = 0.02 * .5;   // kMeExt: smooth time 0.02
  CHECK(sk->raw()->last_flush_time < hst); CHECK(sk->raw()->gen_steps_post_active > 0.);   // the connect-time call was itersolve_generate_steps(sk, 0.0) (TAPE/m05 row 83)
  ex->get_trapq()->append(0x1.147ae147ae148p-2, 0x1.9a805e60598b0p-8, 0x1.fccaff433f4d0p-1, 0x1.9a805e60598b0p-8, 0., 0., 0., 1., 0., 0., 0., 0x1.4p+2, 0x1.8f1f22864cbbdp+9);   // TAPE/m04 row 114: G1 E5 F300
  ::trapq* tq = ex->get_trapq()->raw(); ::move* head = me_move_of(tq->moves.root.next); ::move* nul = me_move_of(head->node.next);
  KC_CHECK_BITS_EQ(head->move_t, 0.0); KC_CHECK_BITS_EQ(nul->print_time, 0.0); KC_CHECK_BITS_EQ(nul->move_t, 0x1.147ae147ae148p-2); KC_CHECK_BITS_EQ(nul->axes_r.y, 0.0);   // the null move that the walk starts from
  const unsigned char* pad = reinterpret_cast<const unsigned char*>(tq) - kMeTrapqPad; for (size_t i = 0; i < kMeTrapqPad; i++) CHECK(pad[i] == 0);   // kin_extruder.c is built without ASan (p1.cmake:33-41): this read is where a missing pad fails the sanitizer run
  KC_CHECK_EQ(sk->generate_steps(1.3), 0); CHECK(std::fabs(sk->commanded_pos() - 5.0) < 0.001); }   // finite steps ending at 5 mm (a NaN half_accel gave garbage on the ESP heap)
