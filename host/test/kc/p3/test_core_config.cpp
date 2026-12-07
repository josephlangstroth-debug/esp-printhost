// SPDX-License-Identifier: GPL-3.0-only
// core_hostenv_expanduser (contract 4.7). The three core_config_ tests need a Printer and are added in C.6.
#include "../kctest.h"
#include "p3_testenv.h"
#include <string>

KC_TEST(core_hostenv_expanduser) { TestHostEnv env;   // home() is /home/pi; "~root/x", "a~", "" and "/x~" are returned unchanged
  KC_CHECK_EQ(env.expanduser("~"), std::string("/home/pi")); KC_CHECK_EQ(env.expanduser("~/a/b"), std::string("/home/pi/a/b")); KC_CHECK_EQ(env.expanduser("~root/x"), std::string("~root/x"));
  KC_CHECK_EQ(env.expanduser("a~"), std::string("a~")); KC_CHECK_EQ(env.expanduser(""), std::string("")); KC_CHECK_EQ(env.expanduser("/x~"), std::string("/x~")); }
