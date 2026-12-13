// SPDX-License-Identifier: GPL-3.0-only
// io_tmcfields_* (contract 6.3, F2b 3.11): the tmc2208 and tmc2209 register and field tables in dict order, FieldHelper of tmc.py and the
// maxval rule of set_config_field.
#include "../kctest.h"
#include "../../../src/kc/io/tmc_fields.h"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(io_tmcfields_table_counts) {   // counts measured over the two sources by awk (F2b 3.11)
  auto total = [](const std::vector<RegFields>& v) { size_t n = 0; for (auto& r : v) n += r.fields.size(); return n; };
  KC_CHECK_EQ(tmc2208_registers().size(), 20u); KC_CHECK_EQ(tmc2208_read_registers().size(), 14u); KC_CHECK_EQ(tmc2208_fields().size(), 21u); KC_CHECK_EQ(total(tmc2208_fields()), 98u);
  KC_CHECK_EQ(tmc2209_registers().size(), 24u); KC_CHECK_EQ(tmc2209_read_registers().size(), 15u); KC_CHECK_EQ(tmc2209_fields().size(), 26u); KC_CHECK_EQ(total(tmc2209_fields()), 115u);
  KC_CHECK_EQ(tmc_signed_fields().size(), 3u); }
KC_TEST(io_tmcfields_masks_and_order) {   // spot masks and the order the dicts have in the source
  auto mask = [](const std::vector<RegFields>& t, std::string r, std::string f) { for (auto& x : t) if (r == x.reg) for (auto& d : x.fields) if (f == d.name) return d.mask; return 0xdeadu; };
  const auto& t9 = tmc2209_fields();
  KC_CHECK_EQ(mask(t9, "GCONF", "pdn_disable"), 0x40u); KC_CHECK_EQ(mask(t9, "GCONF", "mstep_reg_select"), 0x80u); KC_CHECK_EQ(mask(t9, "CHOPCONF", "mres"), 0x0fu << 24);
  KC_CHECK_EQ(mask(t9, "DRV_STATUS", "cs_actual"), 0x1fu << 16); KC_CHECK_EQ(mask(t9, "IOIN", "spread_en"), 0x100u); KC_CHECK_EQ(mask(t9, "IOIN", "version"), 0xffu << 24);
  KC_CHECK_EQ(mask(t9, "COOLCONF", "seimin"), 0x8000u); KC_CHECK_EQ(mask(t9, "SGTHRS", "sgthrs"), 0xffu); KC_CHECK_EQ(mask(t9, "SG_RESULT", "sg_result"), 0x3ffu); KC_CHECK_EQ(mask(t9, "TCOOLTHRS", "tcoolthrs"), 0xfffffu);
  KC_CHECK_EQ(std::string(t9[21].reg), "COOLCONF"); KC_CHECK_EQ(std::string(t9[22].reg), "IOIN"); KC_CHECK_EQ(std::string(t9[25].reg), "TCOOLTHRS");
  KC_CHECK_EQ(std::string(tmc2209_registers()[20].first), "TCOOLTHRS"); KC_CHECK_EQ(tmc2209_registers()[20].second, 0x14u); KC_CHECK_EQ(tmc2209_registers()[23].second, 0x41u);
  KC_CHECK_EQ(std::string(tmc2209_read_registers().back()), "SG_RESULT"); }
KC_TEST(io_tmcfields_helper_get_set) {
  FieldHelper f9(tmc2209_fields(), tmc_signed_fields()), f8(tmc2208_fields(), tmc_signed_fields());
  auto lr_enn = f9.lookup_register("enn"); auto lr_ver = f9.lookup_register("version"); auto lr_enn8 = f8.lookup_register("enn"); auto lr_sel = f9.lookup_register("sel_a");   // named locals: KC_CHECK_EQ keeps a reference (Track conventions)
  CHECK(lr_enn && lr_ver && lr_enn8 && lr_sel);
  KC_CHECK_EQ(*lr_enn, "IOIN"); KC_CHECK_EQ(*lr_ver, "IOIN"); KC_CHECK_EQ(*lr_enn8, "IOIN@TMC220x");   // last register wins
  KC_CHECK_EQ(*lr_sel, "IOIN@TMC220x"); CHECK(!f9.lookup_register("en_pwm_mode")); CHECK(!f9.lookup_register("diag0_stall"));
  f9.set_field("pdn_disable", 1); f9.set_field("senddelay", 2); f9.set_field("mres", 2); f9.set_field("irun", 25); f9.set_field("ihold", 25); f9.set_field("iholddelay", 8);
  KC_CHECK_EQ(f9.registers()[0].first, "GCONF"); KC_CHECK_EQ(f9.registers()[0].second, 0x40u); KC_CHECK_EQ(f9.registers()[1].second, 0x200u); KC_CHECK_EQ(f9.registers()[2].second, 0x02000000u);
  KC_CHECK_EQ(f9.registers()[3].first, "IHOLD_IRUN"); KC_CHECK_EQ(f9.registers()[3].second, 0x00081919u); KC_CHECK_EQ(f9.get_field("irun"), 25);
  KC_CHECK_EQ(f9.get_field("cur_a", 0x1ffu, std::string("MSCURACT")), -1); KC_CHECK_EQ(f9.get_field("cur_a", 0x0ffu, std::string("MSCURACT")), 255); KC_CHECK_EQ(f9.get_field("cur_a", 0x100u, std::string("MSCURACT")), -256); }
KC_TEST(io_tmcfields_config_kind) {   // tmc.py:52-65: maxval = mask >> ffs(mask); 1 is the boolean path
  auto k = [](uint32_t m, bool s) { return FieldHelper::config_kind(m, s); };
  CHECK(k(0x8000, false).is_bool); CHECK(k(0x1u << 18, false).is_bool); CHECK(!k(0x0f, false).is_bool);
  KC_CHECK_EQ(k(0x0f, false).maxval, 15); KC_CHECK_EQ(k(0x0f, false).minval, 0); KC_CHECK_EQ(k(0xffu, false).maxval, 255); KC_CHECK_EQ(k(0x0fu << 16, false).maxval, 15);
  KC_CHECK_EQ(k(0x1ff, true).minval, -256); KC_CHECK_EQ(k(0x1ff, true).maxval, 255); }
