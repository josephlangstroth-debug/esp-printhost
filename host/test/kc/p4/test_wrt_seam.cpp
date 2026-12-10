// SPDX-License-Identifier: GPL-3.0-only
// The chelper tape seam, first half (contract 4.5, 5.2): the rows of Trapq, StepCompress and SinkQueue::alloc_command_queue, written after the C call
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
