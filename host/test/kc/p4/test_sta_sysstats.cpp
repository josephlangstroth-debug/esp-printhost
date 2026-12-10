// SPDX-License-Identifier: GPL-3.0-only
// p4sta_sysstats_* (contract 4.2, 7.1, 7.3; K/extras/statistics.py 20-23, 47-50; F7 3.1.1 row system_stats, 3.11 e): PrinterSysStats::get_status, the Dict
// `sysload` (real), `cputime` (real), `memavail` (int); file mode never runs stats(), so the three keep their initial values.
#include "../kctest.h"
#include "sta_testenv.h"
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/status.h>
#include <cstdint>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4sta_sysstats_status_constants_and_kinds) {   // statistics.py:47-50; the split between a real 0.0 and an int 0 is compared (F7 3.1.1)
  StaMisc t("[printer]\n[statistics]\n"); t.load("statistics"); ModulePtr o = t.p().lookup_object("system_stats"); CHECK(o != nullptr); if (!o) return;
  StatusVal s = o->get_status(0.0); const std::vector<std::string> want = {"sysload", "cputime", "memavail"}; KC_CHECK_EQ(s.entries().size(), want.size());
  for (size_t i = 0; i < want.size(); i++) KC_CHECK_EQ(s.entries()[i].first, want[i]);
  CHECK(s.find("sysload")->kind() == StatusVal::Kind::Float); CHECK(s.find("cputime")->kind() == StatusVal::Kind::Float); CHECK(s.find("memavail")->kind() == StatusVal::Kind::Int);
  KC_CHECK_BITS_EQ(s.find("sysload")->as_real(), 0.0); KC_CHECK_BITS_EQ(s.find("cputime")->as_real(), 0.0); KC_CHECK_EQ(s.find("memavail")->as_int(), (int64_t)0); }

KC_TEST(p4sta_sysstats_disconnect_handler_returns) {   // statistics.py:20-23: closing a closed file is a no-op, so the event may be sent twice; the test pins that the handler is registered under its owner label and that the second call raises nothing
  StaMisc t("[printer]\n[statistics]\n"); t.load("statistics"); ModulePtr o = t.p().lookup_object("system_stats"); CHECK(o != nullptr); if (!o) return;
  KC_CHECK_EQ(sta_what([&] { t.p().send_event("klippy:disconnect"); t.p().send_event("klippy:disconnect"); }), std::string()); auto rows = t.e_rows(); CHECK(!rows.empty() && rows.back().find("PrinterSysStats._disconnect") != std::string::npos); }

KC_TEST(p4sta_sysstats_status_survives_disconnect) {   // a status call after the event still answers (the closed file only matters to stats(), which file mode never runs)
  StaMisc t("[printer]\n[statistics]\n"); t.load("statistics"); ModulePtr o = t.p().lookup_object("system_stats"); CHECK(o != nullptr); if (!o) return;
  t.p().send_event("klippy:disconnect"); KC_CHECK_EQ(o->get_status(2.0).find("memavail")->as_int(), (int64_t)0); }
