// SPDX-License-Identifier: GPL-3.0-only
// The exception hierarchy and the PyVal helpers of the core track (contract 4.1 and 4.2): the class split, the texts, the library boundary
// translate_errors, and the payload rule of as_real, as_int, as_bool, as_str, as_list and type_tag.
#include "../kctest.h"
#include <ph/kc/errors.h>
#include <ph/kc/fiber.h>
#include <ph/kc/pyval.h>
#include <functional>
#include <stdexcept>
#include <string>

using namespace ph::kc;

namespace {

// the what() of the std::exception that f throws, "" when none
std::string what_of(const std::function<void()>& f) {
    try { f(); } catch (const std::exception& e) { return e.what(); }
    return std::string();
}

}  // namespace

KC_TEST(core_errors_hierarchy_and_texts) {   // contract 4.1 class split; texts of F2c webhooks and msgproto
    try { throw WebRequestError("Path already registered to an endpoint"); } catch (const CommandError& e) { KC_CHECK_EQ(std::string(e.what()), "Path already registered to an endpoint"); }
    EnumerationError ee("Unknown value 'PZ9' in enumeration 'pin'", "pin", "PZ9"); CHECK(dynamic_cast<ProtocolError*>(&ee) && ee.enum_name == "pin" && ee.enum_value == "PZ9");
    KC_CHECK_EQ(what_of([] { throw DripModeEndSignal(); }), std::string());   // Python str(DripModeEndSignal()) is empty
    McuError me("m"); StepperError se("s"); const KcError& kme = me; CHECK(dynamic_cast<const KcError*>(&me) && dynamic_cast<const KcError*>(&se) && !dynamic_cast<const ConfigError*>(&kme));   // the classes of 4.1 are siblings under KcError
}
KC_TEST(core_errors_not_ported_text) { NotPortedError e("PrinterFan._apply_speed", 4); KC_CHECK_EQ(std::string(e.what()), "PrinterFan._apply_speed: plan 4"); KC_CHECK_EQ(e.site, std::string("PrinterFan._apply_speed")); KC_CHECK_EQ(e.plan, 4); }
KC_TEST(core_errors_translate_library_types) {   // contract 4.1 boundary
  KC_CHECK_EQ(what_of([] { translate_errors([] { throw ph::cfg::ConfigError("Option 'x' in section 's' must be specified"); }); }), std::string("Option 'x' in section 's' must be specified"));
  auto kind = [](const std::function<void()>& thrower) -> std::string {   // the kc class that arrives, by dynamic type
    try { translate_errors(thrower); } catch (const ConfigError&) { return "config"; } catch (const PinError&) { return "pin"; } catch (const CommandError& e) { return std::string("command:") + e.what(); }
    catch (const FiberKilled&) { return "killed"; } catch (const std::runtime_error& e) { return std::string("runtime:") + e.what(); } return "none"; };
  KC_CHECK_EQ(kind([] { throw ph::cfg::ConfigError("a"); }), std::string("config")); KC_CHECK_EQ(kind([] { throw ph::cfg::PinError("b"); }), std::string("pin")); KC_CHECK_EQ(kind([] { throw ph::gc::ConfigError("c"); }), std::string("config"));
  KC_CHECK_EQ(kind([] { throw ph::gc::CommandError("d"); }), std::string("command:d"));   // the text is .text() of the library type
  KC_CHECK_EQ(kind([] { throw std::runtime_error("r"); }), std::string("runtime:r")); KC_CHECK_EQ(kind([] { throw FiberKilled{}; }), std::string("killed")); KC_CHECK_EQ(kind([] {}), std::string("none"));   // everything else passes unchanged
}
KC_TEST(core_pyval_helpers_read_own_payload) {   // contract 4.2; F3 0 item 13
  KC_CHECK_BITS_EQ(as_real(PyVal::integer(3)), 3.0); KC_CHECK_BITS_EQ(as_real(PyVal::boolean(true)), 1.0); KC_CHECK_EQ(as_int(PyVal::boolean(true)), (int64_t)1);
  PyVal f = PyVal::real(2.5); f.i = 7; KC_CHECK_EQ(what_of([&] { as_int(f); }), std::string("not an integer"));   // an unused payload field is never read
  KC_CHECK_EQ(what_of([] { as_real(PyVal::str("x")); }), std::string("not a number")); CHECK(!as_bool(PyVal::integer(0))); CHECK(as_bool(PyVal::integer(2)));
  KC_CHECK_EQ(what_of([] { as_bool(PyVal::str("x")); }).empty(), false); PyVal sv = PyVal::str("a"); KC_CHECK_EQ(as_str(sv), std::string("a")); PyVal lv = PyVal::tuple({PyVal::integer(1)}); KC_CHECK_EQ(as_list(lv).size(), (size_t)1);   // bound first: as_str and as_list return references into the value
  KC_CHECK_EQ(type_tag(PyVal::none()), std::string("none")); KC_CHECK_EQ(type_tag(PyVal::boolean(false)), std::string("bool")); KC_CHECK_EQ(type_tag(PyVal::integer(1)), std::string("int"));
  KC_CHECK_EQ(type_tag(PyVal::str("")), std::string("str")); KC_CHECK_EQ(type_tag(PyVal::tuple({})), std::string("tuple")); KC_CHECK_EQ(type_tag(PyVal::real(1.0)), std::string("flo") + "at");
}
