// SPDX-License-Identifier: GPL-3.0-only
// The chelper tape seam (contract 4.5, 5.2): the rows of every facade class and of SinkQueue::alloc_command_queue, written after the C call
// returns with the arguments in the C order; no row without an installed and begun log; the frees are never logged; a muted call writes nothing.
#include "../kctest.h"
#include "p4_testenv.h"
#include "wrt_testenv.h"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <ph/kc/chan_t.h>
#include <ph/kc/chelper.h>
#include <ph/kc/mcu_msg.h>
using namespace ph::kc;

namespace {
// a begun log in the slot for the life of the object; t is the virtual clock of the rows
struct Seam {
    chan::TapeLog tape;
    double t = 0.0;
    Seam() { tape.begin("x", "d", [this] { return t; }); chelper::set_tape_log(&tape); }
    ~Seam() { chelper::set_tape_log(nullptr); }
};
}  // namespace

KC_TEST(p4wrt_seam_no_log_is_noop) { chelper::set_tape_log(nullptr); KC_CHECK_EQ(chelper::tape_log() == nullptr, true); { chelper::Trapq tq; chelper::StepCompress sc(0); sc.set_invert_sdir(0); }
  chan::TapeLog idle; chelper::set_tape_log(&idle); { chelper::Trapq tq; } KC_CHECK_EQ(idle.size(), size_t{0}); chelper::set_tape_log(nullptr); }   // not begun: no row
// TAPE/m01 rows 1 (trapq_alloc), 4 (trapq_append) and 99 (trapq_finalize_moves), with n and the handle numbers as this test makes them; 0x1.4000000000000p+2 is 5.0
KC_TEST(p4wrt_seam_trapq_rows) { Seam s; chelper::Trapq tq; tq.append(0.25, 0.0, 0.5, 0.0, 1.0, 2.0, 3.0, 1.0, 0.0, 0.0, 0.0, 10.0, 0.0); s.t = 5.0; tq.finalize_moves(wr_hx("0x1.eb851eb851eb9p-6"), -30.0); tq.set_position(0.25, 0.0, 0.0, 0.0);
  KC_CHECK_EQ(s.tape.lines(), (std::vector<std::string>{s.tape.lines()[0], wr_row(0, "0x0.0p+0", "\"fn\":\"trapq_alloc\",\"a\":[],\"r\":\"trapq:0\""),
    wr_row(1, "0x0.0p+0", "\"fn\":\"trapq_append\",\"a\":[\"trapq:0\",\"0x1.0000000000000p-2\",\"0x0.0p+0\",\"0x1.0000000000000p-1\",\"0x0.0p+0\",\"0x1.0000000000000p+0\",\"0x1.0000000000000p+1\",\"0x1.8000000000000p+1\",\"0x1.0000000000000p+0\",\"0x0.0p+0\",\"0x0.0p+0\",\"0x0.0p+0\",\"0x1.4000000000000p+3\",\"0x0.0p+0\"]"),
    wr_row(2, "0x1.4000000000000p+2", "\"fn\":\"trapq_finalize_moves\",\"a\":[\"trapq:0\",\"0x1.eb851eb851eb9p-6\",\"-0x1.e000000000000p+4\"]"),   // TAPE/m01 row 99
    wr_row(3, "0x1.4000000000000p+2", "\"fn\":\"trapq_set_position\",\"a\":[\"trapq:0\",\"0x1.0000000000000p-2\",\"0x0.0p+0\",\"0x0.0p+0\",\"0x0.0p+0\"]")})); }
// each line is taken as a std::string value (lines() returns a copy); TAPE/m01 row 41 is stepcompress_fill
KC_TEST(p4wrt_seam_stepcompress_rows) { Seam s; chelper::StepCompress sc(0); sc.fill(4200, 22, 21); sc.set_invert_sdir(0); int r3 = sc.reset(0); int r4 = sc.set_last_position(0, 0); int64_t r5 = sc.find_past_position(0); const uint32_t m[2] = {1, 2}; int r6 = sc.queue_msg(m, 2);
  const auto L = s.tape.lines(); KC_CHECK_EQ(L.at(1), wr_row(0, "0x0.0p+0", "\"fn\":\"stepcompress_alloc\",\"a\":[0],\"r\":\"stepcompress:0\"")); KC_CHECK_EQ(L.at(2), wr_row(1, "0x0.0p+0", "\"fn\":\"stepcompress_fill\",\"a\":[\"stepcompress:0\",4200,22,21]"));   // TAPE/m01 row 41
  KC_CHECK_EQ(L.at(3), wr_row(2, "0x0.0p+0", "\"fn\":\"stepcompress_set_invert_sdir\",\"a\":[\"stepcompress:0\",0]")); KC_CHECK_EQ(L.at(4), wr_row(3, "0x0.0p+0", ("\"fn\":\"stepcompress_reset\",\"a\":[\"stepcompress:0\",0],\"r\":" + std::to_string(r3)).c_str()));
  KC_CHECK_EQ(L.at(5), wr_row(4, "0x0.0p+0", ("\"fn\":\"stepcompress_set_last_position\",\"a\":[\"stepcompress:0\",0,0],\"r\":" + std::to_string(r4)).c_str())); KC_CHECK_EQ(L.at(6), wr_row(5, "0x0.0p+0", ("\"fn\":\"stepcompress_find_past_position\",\"a\":[\"stepcompress:0\",0],\"r\":" + std::to_string(r5)).c_str()));
  KC_CHECK_EQ(L.at(7), wr_row(6, "0x0.0p+0", ("\"fn\":\"stepcompress_queue_msg\",\"a\":[\"stepcompress:0\",[1,2],2],\"r\":" + std::to_string(r6)).c_str())); }
KC_TEST(p4wrt_seam_sinkqueue_commandqueue_rows) { Seam s; RecordingSink sink; chelper::SinkQueue q(sink); ::command_queue* a = q.alloc_command_queue(); ::command_queue* b = q.alloc_command_queue(); q.free_command_queue(a); q.free_command_queue(b);
  KC_CHECK_EQ(s.tape.lines(), (std::vector<std::string>{s.tape.lines()[0], wr_row(0, "0x0.0p+0", "\"fn\":\"serialqueue_alloc_commandqueue\",\"a\":[],\"r\":\"command_queue:0\""), wr_row(1, "0x0.0p+0", "\"fn\":\"serialqueue_alloc_commandqueue\",\"a\":[],\"r\":\"command_queue:1\"")})); }   // frees are never logged
KC_TEST(p4wrt_seam_extract_old_rows_and_mute) { Seam s; chelper::Trapq tq; tq.append(0.25, 0.0, 0.5, 0.0, 1.0, 2.0, 3.0, 1.0, 0.0, 0.0, 0.0, 10.0, 0.0); chelper::PullMove pm[4]; int n = tq.extract_old(pm, 4, 0.0, 10.0);
  KC_CHECK_EQ(std::string(s.tape.lines().at(3)), wr_row(2, "0x0.0p+0", ("\"fn\":\"trapq_extract_old\",\"a\":[\"trapq:0\",{\"buf\":4},4,\"0x0.0p+0\",\"0x1.4000000000000p+3\"],\"r\":" + std::to_string(n)).c_str()));
  { chan::TapeLog::Mute m(s.tape); tq.extract_old(pm, 4, 0.0, 10.0); } KC_CHECK_EQ(s.tape.size(), size_t{3}); }   // motion_report's status call, muted by write_s_record, writes no row
// The second half: the rows of StepperKinematics, StepperSync and TrDispatch; each row text is a fixed prefix, then "r": and the facade's own return
KC_TEST(p4wrt_seam_kinematics_rows) { Seam s; chelper::Trapq tq; chelper::StepCompress sc(0); auto x = chelper::StepperKinematics::cartesian('x'); auto e = chelper::StepperKinematics::extruder();
  x.set_trapq(&tq); x.set_stepcompress(&sc, 0.0125); x.set_trapq(nullptr); x.set_trapq(&tq); int g = x.generate_steps(wr_hx("0x1.999999999999ap-5")); double c = x.check_active(0.05); int a = x.is_active_axis('x'); double p = x.calc_position_from_coord(1.0, 2.0, 3.0); x.set_position(1.0, 2.0, 3.0); double q = x.commanded_pos(); e.set_pressure_advance(0.25, 0.05, 0.04);
  const auto L = s.tape.lines();   // rows 2..14 after the header and rows 0, 1 (trapq, stepcompress)
  KC_CHECK_EQ(L.at(3), wr_row(2, "0x0.0p+0", "\"fn\":\"cartesian_stepper_alloc\",\"a\":[120],\"r\":\"stepper_kinematics:0\"")); KC_CHECK_EQ(L.at(4), wr_row(3, "0x0.0p+0", "\"fn\":\"extruder_stepper_alloc\",\"a\":[],\"r\":\"stepper_kinematics:1\""));
  KC_CHECK_EQ(L.at(5), wr_row(4, "0x0.0p+0", "\"fn\":\"itersolve_set_trapq\",\"a\":[\"stepper_kinematics:0\",\"trapq:0\"]")); KC_CHECK_EQ(L.at(6), wr_row(5, "0x0.0p+0", "\"fn\":\"itersolve_set_stepcompress\",\"a\":[\"stepper_kinematics:0\",\"stepcompress:0\",\"0x1.999999999999ap-7\"]"));
  KC_CHECK_EQ(L.at(7), wr_row(6, "0x0.0p+0", "\"fn\":\"itersolve_set_trapq\",\"a\":[\"stepper_kinematics:0\",null]"));   // TAPE/m01 row 36 shape
  KC_CHECK_EQ(L.at(9), wr_row(8, "0x0.0p+0", ("\"fn\":\"itersolve_generate_steps\",\"a\":[\"stepper_kinematics:0\",\"0x1.999999999999ap-5\"],\"r\":" + std::to_string(g)).c_str()));   // TAPE/m01 row 92
  KC_CHECK_EQ(L.at(10), wr_row(9, "0x0.0p+0", ("\"fn\":\"itersolve_check_active\",\"a\":[\"stepper_kinematics:0\",\"0x1.999999999999ap-5\"],\"r\":\"" + hexfloat(c) + "\"").c_str()));   // row 91
  KC_CHECK_EQ(L.at(11), wr_row(10, "0x0.0p+0", ("\"fn\":\"itersolve_is_active_axis\",\"a\":[\"stepper_kinematics:0\",120],\"r\":" + std::to_string(a)).c_str()));
  KC_CHECK_EQ(L.at(12), wr_row(11, "0x0.0p+0", ("\"fn\":\"itersolve_calc_position_from_coord\",\"a\":[\"stepper_kinematics:0\",\"0x1.0000000000000p+0\",\"0x1.0000000000000p+1\",\"0x1.8000000000000p+1\"],\"r\":\"" + hexfloat(p) + "\"").c_str()));
  KC_CHECK_EQ(L.at(13), wr_row(12, "0x0.0p+0", "\"fn\":\"itersolve_set_position\",\"a\":[\"stepper_kinematics:0\",\"0x1.0000000000000p+0\",\"0x1.0000000000000p+1\",\"0x1.8000000000000p+1\"]"));
  KC_CHECK_EQ(L.at(14), wr_row(13, "0x0.0p+0", ("\"fn\":\"itersolve_get_commanded_pos\",\"a\":[\"stepper_kinematics:0\"],\"r\":\"" + hexfloat(q) + "\"").c_str()));
  KC_CHECK_EQ(L.at(15), wr_row(14, "0x0.0p+0", "\"fn\":\"extruder_set_pressure_advance\",\"a\":[\"stepper_kinematics:1\",\"0x1.0000000000000p-2\",\"0x1.999999999999ap-5\",\"0x1.47ae147ae147bp-5\"]")); }   // TAPE/m01 row 87
KC_TEST(p4wrt_seam_input_shaper_rows) { Seam s; auto x = chelper::StepperKinematics::cartesian('x'); auto sh = chelper::StepperKinematics::input_shaper(); int r2 = sh.set_sk(x); int r3 = sh.set_shaper_params('x', 0, nullptr, nullptr); double w = sh.step_generation_window();
  const auto L = s.tape.lines(); KC_CHECK_EQ(L.at(2), wr_row(1, "0x0.0p+0", "\"fn\":\"input_shaper_alloc\",\"a\":[],\"r\":\"stepper_kinematics:1\"")); KC_CHECK_EQ(L.at(3), wr_row(2, "0x0.0p+0", ("\"fn\":\"input_shaper_set_sk\",\"a\":[\"stepper_kinematics:1\",\"stepper_kinematics:0\"],\"r\":" + std::to_string(r2)).c_str()));
  KC_CHECK_EQ(L.at(4), wr_row(3, "0x0.0p+0", ("\"fn\":\"input_shaper_set_shaper_params\",\"a\":[\"stepper_kinematics:1\",120,0,[],[]],\"r\":" + std::to_string(r3)).c_str())); KC_CHECK_EQ(L.at(5), wr_row(4, "0x0.0p+0", ("\"fn\":\"input_shaper_get_step_generation_window\",\"a\":[\"stepper_kinematics:1\"],\"r\":\"" + hexfloat(w) + "\"").c_str())); }
KC_TEST(p4wrt_seam_steppersync_rows) { Seam s; RecordingSink sink; chelper::SinkQueue q(sink); chelper::StepCompress a(0), b(3); chelper::StepperSync ss(q.raw(), {&a, &b}, 495); ss.set_time(0.0, 1048576.0); int f = ss.flush(322000000, 0); const auto L = s.tape.lines();
  KC_CHECK_EQ(L.at(3), wr_row(2, "0x0.0p+0", "\"fn\":\"steppersync_alloc\",\"a\":[\"serialqueue:0\",[\"stepcompress:0\",\"stepcompress:1\"],2,495],\"r\":\"steppersync:0\"")); KC_CHECK_EQ(L.at(4), wr_row(3, "0x0.0p+0", "\"fn\":\"steppersync_set_time\",\"a\":[\"steppersync:0\",\"0x0.0p+0\",\"0x1.0000000000000p+20\"]"));
  KC_CHECK_EQ(L.at(5), wr_row(4, "0x0.0p+0", ("\"fn\":\"steppersync_flush\",\"a\":[\"steppersync:0\",322000000,0],\"r\":" + std::to_string(f)).c_str())); }   // TAPE/m01 row 178 shape
KC_TEST(p4wrt_seam_trdispatch_rows) { Seam s; RecordingSink sink; chelper::SinkQueue q(sink); ::command_queue* cq = q.alloc_command_queue();
  { chelper::TrDispatch td; auto m = td.mcu_alloc(q.raw(), cq, 2, 28, 27, 4294967279u); td.mcu_setup(m, 10, 20, 30, 40); td.start(1); td.stop(); }   // the pattern of chelper_trdispatch_trigger_reaches_sink
  const auto L = s.tape.lines(); KC_CHECK_EQ(L.at(2), wr_row(1, "0x0.0p+0", "\"fn\":\"trdispatch_alloc\",\"a\":[],\"r\":\"trdispatch:0\"")); KC_CHECK_EQ(L.at(3), wr_row(2, "0x0.0p+0", "\"fn\":\"trdispatch_mcu_alloc\",\"a\":[\"trdispatch:0\",\"serialqueue:0\",\"command_queue:0\",2,28,27,4294967279],\"r\":\"trdispatch_mcu:0\""));   // row 43
  KC_CHECK_EQ(L.at(4), wr_row(3, "0x0.0p+0", "\"fn\":\"trdispatch_mcu_setup\",\"a\":[\"trdispatch_mcu:0\",10,20,30,40]")); KC_CHECK_EQ(L.at(5), wr_row(4, "0x0.0p+0", "\"fn\":\"trdispatch_start\",\"a\":[\"trdispatch:0\",1]")); KC_CHECK_EQ(L.at(6), wr_row(5, "0x0.0p+0", "\"fn\":\"trdispatch_stop\",\"a\":[\"trdispatch:0\"]")); q.free_command_queue(cq); }
KC_TEST(p4wrt_seam_m01_prefix_rows) { Seam s; RecordingSink sink; chelper::SinkQueue q(sink); ::command_queue* c0 = q.alloc_command_queue(); chelper::Trapq t0; auto sk0 = chelper::StepperKinematics::cartesian('x'); chelper::Trapq t1; chelper::StepCompress sc0(0); sc0.set_invert_sdir(0); chelper::TrDispatch td0; ::command_queue* c1 = q.alloc_command_queue();
  const auto L = s.tape.lines(); const char* want[8] = {"\"fn\":\"serialqueue_alloc_commandqueue\",\"a\":[],\"r\":\"command_queue:0\"", "\"fn\":\"trapq_alloc\",\"a\":[],\"r\":\"trapq:0\"", "\"fn\":\"cartesian_stepper_alloc\",\"a\":[120],\"r\":\"stepper_kinematics:0\"", "\"fn\":\"trapq_alloc\",\"a\":[],\"r\":\"trapq:1\"",
    "\"fn\":\"stepcompress_alloc\",\"a\":[0],\"r\":\"stepcompress:0\"", "\"fn\":\"stepcompress_set_invert_sdir\",\"a\":[\"stepcompress:0\",0]", "\"fn\":\"trdispatch_alloc\",\"a\":[],\"r\":\"trdispatch:0\"", "\"fn\":\"serialqueue_alloc_commandqueue\",\"a\":[],\"r\":\"command_queue:1\""};   // TAPE/m01 rows 0-7 verbatim
  KC_CHECK_EQ(L.size(), size_t{9}); for (int k = 0; k < 8; k++) KC_CHECK_EQ(L.at(static_cast<size_t>(k) + 1), wr_row(k, "0x0.0p+0", want[k])); q.free_command_queue(c0); q.free_command_queue(c1); }
