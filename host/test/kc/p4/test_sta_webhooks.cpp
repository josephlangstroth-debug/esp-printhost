// SPDX-License-Identifier: GPL-3.0-only
// p4sta_webhooks_* (contract 4.2, 7.3; K/webhooks.py 392-394, K/klippy.py 45-54; F7 3.1.1 row webhooks): WebHooks::get_status, the Dict `state` (the category of
// Printer::get_state_message) then `state_message` (its text).
#include "../kctest.h"
#include "sta_testenv.h"
#include <ph/kc/printer.h>
#include <ph/kc/status.h>
#include <ph/kc/units/webhooks.h>
#include <string>

using namespace ph::kc;

KC_TEST(p4sta_webhooks_status_ready_and_startup) {   // webhooks.py:392-394; F7 3.1.1: {state: ready, state_message: Printer is ready}
  StaMisc t("[printer]\n"); auto wh = t.p().lookup_as<WebHooks>("webhooks"); CHECK(wh != nullptr); if (!wh) return; StatusVal s = wh->get_status(0.0);
  KC_CHECK_EQ(s.entries()[0].first, std::string("state")); KC_CHECK_EQ(s.entries()[0].second.as_str(), std::string("startup")); KC_CHECK_EQ(s.entries()[1].first, std::string("state_message")); KC_CHECK_EQ(s.entries()[1].second.as_str(), std::string(Printer::kMessageStartup));
  t.p().set_state(Printer::kMessageReady); StatusVal r = wh->get_status(1.0); KC_CHECK_EQ(r.find("state")->as_str(), std::string("ready")); KC_CHECK_EQ(r.find("state_message")->as_str(), std::string("Printer is ready")); }
KC_TEST(p4sta_webhooks_status_after_shutdown) {   // klippy.py:45-54: category shutdown, the text is the shutdown message
  StaMisc t("[printer]\n"); auto wh = t.p().lookup_as<WebHooks>("webhooks"); if (!wh) return; t.p().set_state(Printer::kMessageReady); t.p().invoke_shutdown("boom");
  StatusVal s = wh->get_status(0.0); KC_CHECK_EQ(s.find("state")->as_str(), std::string("shutdown")); KC_CHECK_EQ(s.find("state_message")->as_str(), std::string("boom")); KC_CHECK_EQ(s.entries().size(), (size_t)2); }
