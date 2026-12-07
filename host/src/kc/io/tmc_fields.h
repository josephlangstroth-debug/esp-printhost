// SPDX-License-Identifier: GPL-3.0-only
// The register and field tables of K/extras/tmc2208.py:11-175 and tmc2209.py:11-52, and FieldHelper of K/extras/tmc.py:11-65 (contract 6.3,
// F2b 3.11). Tables keep the order of the Python dicts. No FieldFormatters: the DUMP_TMC text is out of scope (F2b Q4).
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ph::kc {

struct FieldDef {
    const char* name;
    uint32_t mask;
};
struct RegFields {
    const char* reg;
    std::vector<FieldDef> fields;
};

// Registers / ReadRegisters / Fields of the two modules, in dict order (tmc2209 = tmc2208 plus its own entries appended)
const std::vector<std::pair<const char*, uint32_t>>& tmc2208_registers();
const std::vector<std::pair<const char*, uint32_t>>& tmc2209_registers();
const std::vector<const char*>& tmc2208_read_registers();
const std::vector<const char*>& tmc2209_read_registers();
const std::vector<RegFields>& tmc2208_fields();
const std::vector<RegFields>& tmc2209_fields();
const std::vector<const char*>& tmc_signed_fields();   // tmc2208.SignedFields: cur_a cur_b pwm_scale_auto

class FieldHelper {
public:
    FieldHelper(const std::vector<RegFields>& tables, const std::vector<const char*>& signed_fields);
    // tmc.py:27-28: the register of a field, the last register of the table that lists it wins
    std::optional<std::string> lookup_register(std::string_view field) const;
    // tmc.py:29-39; an unknown field or register is Python's KeyError (std::out_of_range)
    int64_t get_field(std::string_view field, std::optional<uint32_t> reg_value = {}, std::optional<std::string> reg_name = {}) const;
    // tmc.py:40-50: stores the new value in registers() and returns it
    uint32_t set_field(std::string_view field, int64_t value, std::optional<uint32_t> reg_value = {}, std::optional<std::string> reg_name = {});
    // the OrderedDict of tmc.py:19-21, in first-set order
    const std::vector<std::pair<std::string, uint32_t>>& registers() const { return registers_; }

    struct ConfigKind {
        bool is_bool;
        int64_t minval, maxval;
    };
    // tmc.py:52-65 (set_config_field without the config read): maxval = mask >> ffs(mask); 1 is the boolean path
    static ConfigKind config_kind(uint32_t mask, bool is_signed);

private:
    const FieldDef* find_def(const std::string& reg, std::string_view field) const;
    bool is_signed(std::string_view field) const;
    std::vector<RegFields> tables_;
    std::vector<std::string> signed_;
    std::vector<std::pair<std::string, std::string>> field_to_register_;   // (field, register) in table order; last match wins
    std::vector<std::pair<std::string, uint32_t>> registers_;
};

}  // namespace ph::kc
