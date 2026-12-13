// SPDX-License-Identifier: GPL-3.0-only
// Dictionary: Klipper's data dictionary (plain JSON text of the identify data) as the message tables of msgproto.py (contract section 3.2).
// Built from the JSON text rather than from the repo's MsgProto, which cannot decode commands and truncates VLQ values to 32 bits (F1 0.10).
// ph_kc_codec stays ESP-portable: the JSON is read with ph::json_parse (json_mini.h), never with nlohmann.
//
// json_mini keeps object members in key order, not file order, so the places where msgproto.py depends on file order are resolved by sorted
// key order here: the first enumeration whose name matches a parameter (lookup_params), the key kept when two keys of one enumeration share a
// value (reverse_enums), and the later of two messages with one name. The SKR2 dictionary has none of the three (test dict_order_independent).
#pragma once
#include <ph/kc/pyvlq.h>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <unordered_map>
#include <vector>

namespace ph::kc {

struct MsgParam {
    std::string name;
    PT type;
    std::string enum_name;   // empty if not enumerated (msgproto.py lookup_params: name == enum or ends with '_' + enum)
};

struct MsgDef {
    int id = 0;
    std::string name;
    std::string format;      // the dictionary key, e.g. "queue_step oid=%c interval=%u count=%hu add=%hi"
    enum class Kind { Command, Response, Output } kind = Kind::Response;
    std::vector<MsgParam> params;
    std::vector<uint8_t> id_bytes;   // msgid encoded with PyVlq (msgid_parser = PT_int32)
};

// plan 3 (contract 4.13, mcu): one `config` entry, typed as msgproto.get_constants() gives it (a JSON number is Int, a JSON string is Str)
struct DictConstant { std::string name; bool is_int; int64_t int_value; std::string str_value; };

class Dictionary {
public:
    Dictionary() = default;
    // Not copyable: by_id_, by_name_ and by_format_ hold raw pointers into this object's own defs_ deque, which a copy would keep pointing at
    // the original. Moving is safe (the standard keeps references into a moved deque valid, now owned by the destination) and is kept; a
    // moved-from Dictionary may only be destroyed or reloaded with load_json.
    Dictionary(const Dictionary&) = delete;
    Dictionary& operator=(const Dictionary&) = delete;
    Dictionary(Dictionary&&) = default;
    Dictionary& operator=(Dictionary&&) = default;

    // The dictionary file bytes (plain JSON, not zlib); includes the two DefaultMessages (msgproto.py:9-12). Replaces any earlier content;
    // on failure returns false with *err set and leaves the dictionary empty. Pointers returned by by_* stay valid until the next load_json.
    bool load_json(std::string_view json, std::string* err);

    const MsgDef* by_id(int id) const;
    const MsgDef* by_name(std::string_view name) const;
    const MsgDef* by_format(std::string_view format) const;

    // Ranges such as "PA0":[0,16] are expanded as fill_enumerations (msgproto.py:356-376).
    bool enum_value(std::string_view enum_name, std::string_view key, int64_t& out) const;
    // Reverse lookup (Enumeration.parse): false only when the enumeration does not exist; a value without a key decodes as "?<value>".
    bool enum_key(std::string_view enum_name, int64_t value, std::string& out) const;

    bool config_num(std::string_view name, double& out) const;   // CLOCK_FREQ, STEPPER_BOTH_EDGE, ... (a numeric constant, or a string that is wholly a number)
    const std::string& version() const { return version_; }
    // exactly the number of keys of the file's `commands` and `responses` objects (identify and identify_response are already keys)
    size_t command_count() const { return command_count_; }
    size_t response_count() const { return response_count_; }

    // Amendment of plan 2 (contract 4.12, C8), additive: the string constants and the exact enumeration views (config_num is unchanged).
    bool config_str(std::string_view name, std::string& out) const;      // a constant as text: a JSON string as it is, a JSON number as its integer decimal text (Python str(int)); false when absent
    const std::vector<std::pair<std::string, std::string>>& constants() const;   // every `config` entry (name, text), sorted-key order (json_mini order = file order for skr2 and linux)
    bool enum_exists(std::string_view enum_name) const;
    // false when the value has NO key (enum_key answers "?<value>" there): bus.py resolve_bus_name needs the difference (`0 not in rev_enums` raises "Must specify %s on mcu '%s'")
    bool enum_key_exact(std::string_view enum_name, int64_t value, std::string& out) const;
    const std::map<std::string, int64_t, std::less<>>* enumeration(std::string_view enum_name) const;   // nullptr if there is no such enumeration (bus.py:10)

    // Plan 3 (contract 4.13, mcu): two additions
    const std::vector<DictConstant>& typed_constants() const;   // every `config` entry typed, in dictionary file order: msgproto.get_constants() (a JSON number is Int, a JSON string is Str; a real number is a KcError, none occurs)
    const std::string& build_versions() const;                  // msgproto.get_version_info()[1]: the dictionary's build_versions text, "" when the key is absent

private:
    struct Enum {
        std::map<std::string, int64_t, std::less<>> by_key;
        std::map<int64_t, std::string> by_value;
    };
    bool add_message(const std::string& format, int id, MsgDef::Kind kind, std::string* err);

    std::deque<MsgDef> defs_;                                  // never erased from, so the pointers below are stable
    std::unordered_map<int, const MsgDef*> by_id_;
    std::unordered_map<std::string, const MsgDef*> by_name_;
    std::unordered_map<std::string, const MsgDef*> by_format_;
    std::map<std::string, Enum, std::less<>> enums_;
    std::map<std::string, double, std::less<>> config_;
    std::vector<std::pair<std::string, std::string>> constants_;   // every `config` entry as text, in the order of the parsed object (sorted by key)
    std::string version_;
    std::vector<DictConstant> typed_;                              // plan 3 (4.13): every `config` entry typed, in the order of constants_
    std::string build_versions_;                                   // the `build_versions` text, "" when the key is absent
    std::string bad_real_;                                         // the first `config` entry whose number is not integral (typed_constants throws)
    size_t command_count_ = 0, response_count_ = 0;
};

}  // namespace ph::kc
