// SPDX-License-Identifier: GPL-3.0-only
// io_tmc_* (contract 6.3, F2b 3.11): tmc_uart and the tmc2209 constructor with its register image, over the io test rig.
#include "../../../src/kc/io/tmc2209.h"
#include "../../../src/kc/io/tmc_uart.h"
#include "../kctest.h"
#include "test_io_util.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/registry.h>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace ph::kc;

namespace {

const std::string kMcu = "[mcu]\nserial: /dev/example\n";
const std::string kTmcCommon = "run_current: 0.8\ninterpolate: False\nstealthchop_threshold: 0\ndriver_TOFF: 3\ndriver_HSTRT: 0\ndriver_HEND: 3\ndriver_TBL: 1\nsense_resistor: 0.11\n";
const std::string kTmc = kMcu + "[stepper_x]\nmicrosteps: 64\n[stepper_y]\nmicrosteps: 64\n" +
                         "[tmc2209 stepper_x]\nuart_pin: PE0\n" + kTmcCommon + "[tmc2209 stepper_y]\nuart_pin: PD3\n" + kTmcCommon;

}  // namespace

KC_TEST(io_tmc_rows_settings_registers) { IoRig r(kTmc); size_t m = r.mark(); auto t = std::static_pointer_cast<Tmc2209>(r.p().load_object(*r.root, "tmc2209 stepper_x", Printer::OnMissing::Raise, ph::kc::lbl::Anon));
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("tmc2209 stepper_x", "tmc2209", "<anon>"), e_add("tmc_uart", "lookup_tmc_uart_mutex"), e_load("stepper_enable", "stepper_enable", "TMCCommandHelper.__init__"),
    e_handler("stepper:sync_mcu_position", "TMCCommandHelper._handle_sync_mcu_pos"), e_handler("stepper:set_sdir_inverted", "TMCCommandHelper._handle_sync_mcu_pos"),
    e_handler("klippy:mcu_identify", "TMCCommandHelper._handle_mcu_identify"), e_handler("klippy:connect", "TMCCommandHelper._handle_connect"),
    e_cmd("SET_TMC_FIELD", "<anon>"), e_cmd("INIT_TMC", "<anon>"), e_cmd("SET_TMC_CURRENT", "<anon>"), e_cmd("DUMP_TMC", "<anon>")}));
  CHECK(r.help_of("SET_TMC_FIELD") == std::optional<std::string>("Set a register field of a TMC driver")); CHECK(r.help_of("INIT_TMC") == std::optional<std::string>("Initialize TMC stepper driver registers"));
  CHECK(r.help_of("SET_TMC_CURRENT") == std::optional<std::string>("Set the current of a TMC driver")); CHECK(r.help_of("DUMP_TMC") == std::optional<std::string>("Read and display TMC stepper driver registers"));
  CHECK(!r.p().registry().get("tmc_uart")->has_get_status());   // tmc_uart.py has no get_status; the TMC2209 object's flag is true (tmc2209.py:73)
  std::vector<std::string> names; for (auto& s : settings_of(r.tracker, "tmc2209 stepper_x")) names.push_back(s.substr(0, s.find('=')));
  KC_CHECK_EQ(names.size(), 27u); KC_CHECK_EQ(names[0], "uart_pin"); KC_CHECK_EQ(names[4], "sense_resistor"); KC_CHECK_EQ(names[5], "interpolate"); KC_CHECK_EQ(names[6], "stealthchop_threshold"); KC_CHECK_EQ(names[7], "driver_multistep_filt"); KC_CHECK_EQ(names[26], "driver_sgthrs");
  auto s = settings_of(r.tracker, "tmc2209 stepper_x"); KC_CHECK_EQ(s[1], "uart_address=0"); KC_CHECK_EQ(s[3], "hold_current=2.0"); KC_CHECK_EQ(s[16], "driver_seimin=0"); KC_CHECK_EQ(s[7], "driver_multistep_filt=True");   // the default object is stored as given: int 0, not False
  KC_CHECK_EQ(settings_of(r.tracker, "stepper_x"), (std::vector<std::string>{"microsteps=64"}));   // the TMC is the first reader of microsteps
  const auto& reg = t->fields().registers(); std::vector<std::pair<std::string, uint32_t>> want = {{"GCONF", 0x1c0}, {"SLAVECONF", 0x200}, {"CHOPCONF", 0x02028183}, {"IHOLD_IRUN", 0x00081919}, {"TPWMTHRS", 0xfffff},
    {"TCOOLTHRS", 0}, {"COOLCONF", 0}, {"PWMCONF", 0xc80d0e24}, {"TPOWERDOWN", 0x14}, {"SGTHRS", 0}};   // F2b 3.11 register image of stepper_x
  KC_CHECK_EQ(reg.size(), want.size()); for (size_t i = 0; i < want.size(); i++) { KC_CHECK_EQ(reg[i].first, want[i].first); KC_CHECK_EQ(reg[i].second, want[i].second); }
  KC_CHECK_EQ(t->drv_status_info().mask, 3903u); KC_CHECK_EQ(t->drv_status_info().err_mask, 62u);
  CHECK(r.p().pins().chip("tmc2209_stepper_x") != nullptr); KC_CHECK_EQ(r.p().lookup_as<McuModel>("mcu")->create_oid(), 1);   // one UART oid in the constructor
  auto& es = r.p().registry().entries(); KC_CHECK_EQ(es[es.size() - 3].name, "tmc_uart"); KC_CHECK_EQ(es[es.size() - 2].name, "stepper_enable"); KC_CHECK_EQ(es.back().name, "tmc2209 stepper_x"); KC_CHECK_EQ(std::string(ModuleRegistry::class_of(es.back())), "TMC2209");   // tmc_uart is added first (MCU_TMC_uart), stepper_enable is stored when its load returns (TMCCommandHelper.__init__), the driver last
  CHECK(r.p().registry().get("tmc2209 stepper_x")->has_get_status());
  KC_CHECK_EQ(tmc_uart_baud("atmega2560"), 9000); KC_CHECK_EQ(tmc_uart_baud("at90usb1286"), 9000); KC_CHECK_EQ(tmc_uart_baud("stm32f429xx"), 40000); KC_CHECK_EQ(tmc_uart_baud(""), 40000); }   // tmc_uart.py:94-98: the AVR branch is reached through the pure function (the owner dictionaries are stm32 and linux)
KC_TEST(io_tmc_identify_connect) { IoRig r(kTmc); auto fm = std::make_shared<FakeForceMove>(); auto fs = std::make_shared<FakeStepper>("stepper_x", r.p().lookup_as<McuModel>("mcu").get()); fm->add(fs); r.p().registry().set("force_move", fm);
  auto en = std::make_shared<FakeStepperEnable>(std::vector<std::string>{"stepper_x"}); r.p().registry().set("stepper_enable", en);
  auto t = std::static_pointer_cast<Tmc2209>(r.p().load_object(*r.root, "tmc2209 stepper_x", Printer::OnMissing::Raise, ph::kc::lbl::Anon));
  t->handle_mcu_identify(); KC_CHECK_BITS_EQ(fs->default_pulse(), 0.0000001); CHECK(fs->default_both_edges());
  t->handle_connect(); KC_CHECK_EQ(t->fields().get_field("dedge"), 1); KC_CHECK_EQ(t->fields().registers()[2].second, 0x22028183u); KC_CHECK_EQ(en->enable("stepper_x").callbacks(), 1u); KC_CHECK_EQ(t->toff(), 0);   // dedicated enable: toff stays 3 in the image
  IoRig q(kTmc); auto fm2 = std::make_shared<FakeForceMove>(); auto fs2 = std::make_shared<FakeStepper>("stepper_x", q.p().lookup_as<McuModel>("mcu").get()); fm2->add(fs2); q.p().registry().set("force_move", fm2);
  auto en2 = std::make_shared<FakeStepperEnable>(std::vector<std::string>{"stepper_x"}); en2->enable("stepper_x").dedicated = false; q.p().registry().set("stepper_enable", en2);   // shared enable pin (tmc.py:402-406)
  auto t2 = std::static_pointer_cast<Tmc2209>(q.p().load_object(*q.root, "tmc2209 stepper_x", Printer::OnMissing::Raise, ph::kc::lbl::Anon)); t2->handle_mcu_identify(); t2->handle_connect();
  KC_CHECK_EQ(t2->toff(), 3); KC_CHECK_EQ(t2->fields().get_field("toff"), 0); KC_CHECK_EQ(t2->fields().registers()[2].second, 0x22028180u); }   // toff saved and cleared, dedge set
KC_TEST(io_tmc_second_driver_rows) { IoRig r(kTmc); r.p().load_object(*r.root, "tmc2209 stepper_x", Printer::OnMissing::Raise, ph::kc::lbl::Anon); size_t m = r.mark();
  r.p().load_object(*r.root, "tmc2209 stepper_y", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("tmc2209 stepper_y", "tmc2209", "<anon>"), e_hit("stepper_enable", "TMCCommandHelper.__init__"), e_handler("stepper:sync_mcu_position", "TMCCommandHelper._handle_sync_mcu_pos"),
    e_handler("stepper:set_sdir_inverted", "TMCCommandHelper._handle_sync_mcu_pos"), e_handler("klippy:mcu_identify", "TMCCommandHelper._handle_mcu_identify"), e_handler("klippy:connect", "TMCCommandHelper._handle_connect")}));   // the four mux commands are second values: no rows
  KC_CHECK_EQ(r.p().lookup_as<McuModel>("mcu")->create_oid(), 2); }
KC_TEST(io_tmc_shared_uart_errors) {   // two drivers on one uart pin share one TmcUartBitbang and take one oid; the same address twice is an error
  IoRig r(std::string(kMcu) + "[stepper_x]\nmicrosteps: 64\n[stepper_y]\nmicrosteps: 64\n[tmc2209 stepper_x]\nuart_pin: PE0\nrun_current: 0.8\n[tmc2209 stepper_y]\nuart_pin: PE0\nuart_address: 1\nrun_current: 0.8\n"
    "[stepper_z]\nmicrosteps: 64\n[tmc2209 stepper_z]\nuart_pin: PE0\nuart_address: 1\nrun_current: 0.8\n");
  r.p().load_object(*r.root, "tmc2209 stepper_x", Printer::OnMissing::Raise, ph::kc::lbl::Anon); r.p().load_object(*r.root, "tmc2209 stepper_y", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  try { r.p().load_object(*r.root, "tmc2209 stepper_z", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Shared TMC uarts need unique address or select_pins polarity"); }
  KC_CHECK_EQ(r.p().lookup_as<McuModel>("mcu")->create_oid(), 1); }
KC_TEST(io_tmc_error_texts) {
  IoRig r(std::string(kMcu) + "[tmc2209 stepper_q]\nuart_pin: PE0\nrun_current: 0.8\n[stepper_x]\nmicrosteps: 64\n[tmc2209 stepper_x]\nuart_pin: PE1\nrun_current: 3\n"
    "[stepper_s]\nmicrosteps: 64\n[tmc2209 stepper_s]\nuart_pin: PE2\nrun_current: 0.8\nstealthchop_threshold: 5\n[stepper_c]\nmicrosteps: 64\n[tmc2209 stepper_c]\nuart_pin: PE3\nrun_current: 0.8\ncoolstep_threshold: 5\n"
    "[tmc2209 stepper_p]\nuart_pin: PE4\nselect_pins: PA1, PA2\nrun_current: 0.8\n");
  try { r.p().load_object(*r.root, "tmc2209 stepper_q", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Could not find config section '[stepper_q]' required by tmc driver"); }
  try { r.p().load_object(*r.root, "tmc2209 stepper_x", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Option 'run_current' in section 'tmc2209 stepper_x' must have maximum of 2.0"); }
  struct N { const char* sec; const char* msg; };   // the three NotPortedError branches: a positive velocity (tmc.py:615-618, 633-635, TMCtstepHelper) and select_pins (tmc_uart.py:200-205)
  for (N n : {N{"tmc2209 stepper_s", "TMCtstepHelper: plan 4"}, N{"tmc2209 stepper_c", "TMCtstepHelper: plan 4"}, N{"tmc2209 stepper_p", "MCU_TMC_uart_bitbang.__init__ (select_pins): plan 4"}}) {
    try { r.p().load_object(*r.root, n.sec, Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::NotPortedError& e) { KC_CHECK_EQ(std::string(e.what()), std::string(n.msg)); } } }
