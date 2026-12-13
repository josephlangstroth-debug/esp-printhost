// SPDX-License-Identifier: GPL-3.0-only
#include "tmc_fields.h"
#include <stdexcept>

namespace ph::kc {

namespace {

// ffs of tmc.py:14-15 for a non-zero mask
unsigned ffs_of(uint64_t mask) {
    unsigned n = 0;
    while (mask && !(mask & 1u)) { mask >>= 1; ++n; }
    return n;
}

// tmc2208.py:11-17
std::vector<std::pair<const char*, uint32_t>> build_registers_2208() {
    return {
    {"GCONF", 0x00},
    {"GSTAT", 0x01},
    {"IFCNT", 0x02},
    {"SLAVECONF", 0x03},
    {"OTP_PROG", 0x04},
    {"OTP_READ", 0x05},
    {"IOIN", 0x06},
    {"FACTORY_CONF", 0x07},
    {"IHOLD_IRUN", 0x10},
    {"TPOWERDOWN", 0x11},
    {"TSTEP", 0x12},
    {"TPWMTHRS", 0x13},
    {"VACTUAL", 0x22},
    {"MSCNT", 0x6a},
    {"MSCURACT", 0x6b},
    {"CHOPCONF", 0x6c},
    {"DRV_STATUS", 0x6f},
    {"PWMCONF", 0x70},
    {"PWM_SCALE", 0x71},
    {"PWM_AUTO", 0x72},
    };
}

std::vector<RegFields> build_fields_2208() {
    return {
    {"GCONF", {
        {"i_scale_analog", 0x01u},
        {"internal_rsense", 0x01u << 1},
        {"en_spreadcycle", 0x01u << 2},
        {"shaft", 0x01u << 3},
        {"index_otpw", 0x01u << 4},
        {"index_step", 0x01u << 5},
        {"pdn_disable", 0x01u << 6},
        {"mstep_reg_select", 0x01u << 7},
        {"multistep_filt", 0x01u << 8},
        {"test_mode", 0x01u << 9},
    }},
    {"GSTAT", {
        {"reset", 0x01u},
        {"drv_err", 0x01u << 1},
        {"uv_cp", 0x01u << 2},
    }},
    {"IFCNT", {
        {"ifcnt", 0xffu},
    }},
    {"SLAVECONF", {
        {"senddelay", 0x0fu << 8},
    }},
    {"OTP_PROG", {
        {"otpbit", 0x07u},
        {"otpbyte", 0x03u << 4},
        {"otpmagic", 0xffu << 8},
    }},
    {"OTP_READ", {
        {"otp_fclktrim", 0x1fu},
        {"otp_ottrim", 0x01u << 5},
        {"otp_internalrsense", 0x01u << 6},
        {"otp_tbl", 0x01u << 7},
        {"otp_pwm_grad", 0x0fu << 8},
        {"otp_pwm_autograd", 0x01u << 12},
        {"otp_tpwmthrs", 0x07u << 13},
        {"otp_pwm_ofs", 0x01u << 16},
        {"otp_pwm_reg", 0x01u << 17},
        {"otp_pwm_freq", 0x01u << 18},
        {"otp_iholddelay", 0x03u << 19},
        {"otp_ihold", 0x03u << 21},
        {"otp_en_spreadcycle", 0x01u << 23},
    }},
    {"IOIN@TMC222x", {
        {"pdn_uart", 0x01u << 1},
        {"spread", 0x01u << 2},
        {"dir", 0x01u << 3},
        {"enn", 0x01u << 4},
        {"step", 0x01u << 5},
        {"ms1", 0x01u << 6},
        {"ms2", 0x01u << 7},
        {"sel_a", 0x01u << 8},
        {"version", 0xffu << 24},
    }},
    {"IOIN@TMC220x", {
        {"enn", 0x01u},
        {"ms1", 0x01u << 2},
        {"ms2", 0x01u << 3},
        {"diag", 0x01u << 4},
        {"pdn_uart", 0x01u << 6},
        {"step", 0x01u << 7},
        {"sel_a", 0x01u << 8},
        {"dir", 0x01u << 9},
        {"version", 0xffu << 24},
    }},
    {"FACTORY_CONF", {
        {"fclktrim", 0x1fu},
        {"ottrim", 0x03u << 8},
    }},
    {"IHOLD_IRUN", {
        {"ihold", 0x1fu},
        {"irun", 0x1fu << 8},
        {"iholddelay", 0x0fu << 16},
    }},
    {"TPOWERDOWN", {
        {"tpowerdown", 0xffu},
    }},
    {"TSTEP", {
        {"tstep", 0xfffffu},
    }},
    {"TPWMTHRS", {
        {"tpwmthrs", 0xfffffu},
    }},
    {"VACTUAL", {
        {"vactual", 0xffffffu},
    }},
    {"MSCNT", {
        {"mscnt", 0x3ffu},
    }},
    {"MSCURACT", {
        {"cur_a", 0x1ffu},
        {"cur_b", 0x1ffu << 16},
    }},
    {"CHOPCONF", {
        {"toff", 0x0fu},
        {"hstrt", 0x07u << 4},
        {"hend", 0x0fu << 7},
        {"tbl", 0x03u << 15},
        {"vsense", 0x01u << 17},
        {"mres", 0x0fu << 24},
        {"intpol", 0x01u << 28},
        {"dedge", 0x01u << 29},
        {"diss2g", 0x01u << 30},
        {"diss2vs", 0x01u << 31},
    }},
    {"DRV_STATUS", {
        {"otpw", 0x01u},
        {"ot", 0x01u << 1},
        {"s2ga", 0x01u << 2},
        {"s2gb", 0x01u << 3},
        {"s2vsa", 0x01u << 4},
        {"s2vsb", 0x01u << 5},
        {"ola", 0x01u << 6},
        {"olb", 0x01u << 7},
        {"t120", 0x01u << 8},
        {"t143", 0x01u << 9},
        {"t150", 0x01u << 10},
        {"t157", 0x01u << 11},
        {"cs_actual", 0x1fu << 16},
        {"stealth", 0x01u << 30},
        {"stst", 0x01u << 31},
    }},
    {"PWMCONF", {
        {"pwm_ofs", 0xffu},
        {"pwm_grad", 0xffu << 8},
        {"pwm_freq", 0x03u << 16},
        {"pwm_autoscale", 0x01u << 18},
        {"pwm_autograd", 0x01u << 19},
        {"freewheel", 0x03u << 20},
        {"pwm_reg", 0xfu << 24},
        {"pwm_lim", 0xfu << 28},
    }},
    {"PWM_SCALE", {
        {"pwm_scale_sum", 0xffu},
        {"pwm_scale_auto", 0x1ffu << 16},
    }},
    {"PWM_AUTO", {
        {"pwm_ofs_auto", 0xffu},
        {"pwm_grad_auto", 0xffu << 16},
    }},
    };
}

}  // namespace

const std::vector<std::pair<const char*, uint32_t>>& tmc2208_registers() {
    static const auto v = build_registers_2208();
    return v;
}

// tmc2209.py:10-16: dict(tmc2208.Registers) with four more keys
const std::vector<std::pair<const char*, uint32_t>>& tmc2209_registers() {
    static const auto v = [] {
        auto r = build_registers_2208();
        r.insert(r.end(), {{"TCOOLTHRS", 0x14}, {"COOLCONF", 0x42}, {"SGTHRS", 0x40}, {"SG_RESULT", 0x41}});
        return r;
    }();
    return v;
}

// tmc2208.py:19-23
const std::vector<const char*>& tmc2208_read_registers() {
    static const std::vector<const char*> v = {
    "GCONF",
    "GSTAT",
    "IFCNT",
    "OTP_READ",
    "IOIN",
    "FACTORY_CONF",
    "TSTEP",
    "MSCNT",
    "MSCURACT",
    "CHOPCONF",
    "DRV_STATUS",
    "PWMCONF",
    "PWM_SCALE",
    "PWM_AUTO",
    };
    return v;
}

// tmc2209.py:18
const std::vector<const char*>& tmc2209_read_registers() {
    static const auto v = [] {
        auto r = tmc2208_read_registers();
        r.push_back("SG_RESULT");
        return r;
    }();
    return v;
}

// tmc2208.py:25-169
const std::vector<RegFields>& tmc2208_fields() {
    static const auto v = build_fields_2208();
    return v;
}

// tmc2209.py:20-47: dict(tmc2208.Fields); none of the five keys exists in it (the tmc2208 IOIN has the two keys IOIN@TMC222x and
// IOIN@TMC220x), so each is a new key, appended in source order
const std::vector<RegFields>& tmc2209_fields() {
    static const auto v = [] {
        auto t = build_fields_2208();
        t.push_back({"COOLCONF", {{"semin", 0x0Fu << 0}, {"seup", 0x03u << 5}, {"semax", 0x0Fu << 8}, {"sedn", 0x03u << 13}, {"seimin", 0x01u << 15}}});
        t.push_back({"IOIN", {{"enn", 0x01u << 0}, {"ms1", 0x01u << 2}, {"ms2", 0x01u << 3}, {"diag", 0x01u << 4}, {"pdn_uart", 0x01u << 6},
                              {"step", 0x01u << 7}, {"spread_en", 0x01u << 8}, {"dir", 0x01u << 9}, {"version", 0xffu << 24}}});
        t.push_back({"SGTHRS", {{"sgthrs", 0xFFu << 0}}});
        t.push_back({"SG_RESULT", {{"sg_result", 0x3FFu << 0}}});
        t.push_back({"TCOOLTHRS", {{"tcoolthrs", 0xfffffu}}});
        return t;
    }();
    return v;
}

// tmc2208.py:171
const std::vector<const char*>& tmc_signed_fields() {
    static const std::vector<const char*> v = {"cur_a", "cur_b", "pwm_scale_auto"};
    return v;
}

FieldHelper::FieldHelper(const std::vector<RegFields>& tables, const std::vector<const char*>& signed_fields) : tables_(tables) {
    for (const char* s : signed_fields) signed_.emplace_back(s);
    for (const RegFields& r : tables_)
        for (const FieldDef& d : r.fields) field_to_register_.emplace_back(d.name, r.reg);
}

std::optional<std::string> FieldHelper::lookup_register(std::string_view field) const {
    for (auto it = field_to_register_.rbegin(); it != field_to_register_.rend(); ++it)
        if (it->first == field) return it->second;
    return std::nullopt;
}

const FieldDef* FieldHelper::find_def(const std::string& reg, std::string_view field) const {
    for (const RegFields& r : tables_) {
        if (reg != r.reg) continue;
        for (const FieldDef& d : r.fields)
            if (field == d.name) return &d;
    }
    return nullptr;
}

bool FieldHelper::is_signed(std::string_view field) const {
    for (const std::string& s : signed_)
        if (s == field) return true;
    return false;
}

int64_t FieldHelper::get_field(std::string_view field, std::optional<uint32_t> reg_value, std::optional<std::string> reg_name) const {
    if (!reg_name) {
        reg_name = lookup_register(field);
        if (!reg_name) throw std::out_of_range("tmc field " + std::string(field));
    }
    if (!reg_value) {
        uint32_t cur = 0;
        for (const auto& kv : registers_)
            if (kv.first == *reg_name) cur = kv.second;
        reg_value = cur;
    }
    const FieldDef* d = find_def(*reg_name, field);
    if (!d) throw std::out_of_range("tmc field " + std::string(field));
    uint64_t mask = d->mask;
    uint64_t masked = static_cast<uint64_t>(*reg_value) & mask;
    int64_t value = static_cast<int64_t>(masked >> ffs_of(mask));
    if (is_signed(field) && (masked << 1) > mask) {
        unsigned bits = 0;   // int.bit_length of the (positive) field value
        for (uint64_t v = static_cast<uint64_t>(value); v; v >>= 1) ++bits;
        value -= static_cast<int64_t>(uint64_t{1} << bits);
    }
    return value;
}

uint32_t FieldHelper::set_field(std::string_view field, int64_t value, std::optional<uint32_t> reg_value, std::optional<std::string> reg_name) {
    if (!reg_name) {
        reg_name = lookup_register(field);
        if (!reg_name) throw std::out_of_range("tmc field " + std::string(field));
    }
    std::pair<std::string, uint32_t>* slot = nullptr;
    for (auto& kv : registers_)
        if (kv.first == *reg_name) slot = &kv;
    if (!reg_value) reg_value = slot ? slot->second : 0u;
    const FieldDef* d = find_def(*reg_name, field);
    if (!d) throw std::out_of_range("tmc field " + std::string(field));
    uint64_t mask = d->mask;
    uint64_t nv = (static_cast<uint64_t>(*reg_value) & ~mask) | ((static_cast<uint64_t>(value) << ffs_of(mask)) & mask);
    uint32_t out = static_cast<uint32_t>(nv);   // every mask lies within the low 32 bits
    if (slot) slot->second = out;
    else registers_.emplace_back(*reg_name, out);
    return out;
}

FieldHelper::ConfigKind FieldHelper::config_kind(uint32_t mask, bool is_signed) {
    int64_t maxval = static_cast<int64_t>(static_cast<uint64_t>(mask) >> ffs_of(mask));
    if (maxval == 1) return {true, 0, 1};
    if (is_signed) return {false, -(maxval / 2 + 1), maxval / 2};
    return {false, 0, maxval};
}

}  // namespace ph::kc
