// SPDX-License-Identifier: GPL-3.0-only
// Klipper's pin name handling (klippy/pins.py at the pin, 138 lines): PinResolver (aliases, reserved pins, `pin=` rewriting of
// commands) and PrinterPins (chips, pin descriptions, sharing). The chip objects are reduced to a kind (design 7, 11.1).
#pragma once
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace ph::cfg {

// pins.py:8-9: `class error(Exception)`. NOT a ConfigError (plan P8): a getter that raised it would not pass `except self.error`.
struct PinError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct PinParams {
    std::string chip_name, pin;
    int invert = 0, pullup = 0;                // pullup: 1 for '^', -1 for '~'
    std::optional<std::string> share_type;     // nullopt: Python None (parse_pin leaves the key out, lookup_pin sets it)
};

class PinResolver {  // pins.py:18-53
  public:
    explicit PinResolver(bool validate_aliases = true) : validate_aliases_(validate_aliases) {}
    void reserve_pin(std::string_view pin, std::string_view reserve_name);  // "Pin %s reserved for %s - can't reserve for %s"
    // "Alias %s mapped to %s - can't alias to %s"; "Invalid pin alias '%s'\n"; an alias of an alias is resolved and every alias
    // that pointed at `alias` is moved to the target (back-propagation).
    void alias_pin(std::string_view alias, std::string_view pin);
    // pin_fixup of update_command for one name: the pin id. "pin %s is an alias for %s", "pin %s is reserved for %s".
    std::string claim(std::string_view name);
    // re_pin.sub: every `[ _]pin=<run of non-space>` (a space is only U+0020) replaced by the claimed id; a throw leaves the matches
    // before it claimed.
    std::string update_command(std::string_view cmd);
    const std::map<std::string, std::string>& aliases() const { return aliases_; }  // content only: Python's dict order is not observable here
    const std::map<std::string, std::string>& reserved() const { return reserved_; }

  private:
    bool validate_aliases_;
    std::map<std::string, std::string> reserved_, aliases_, active_pins_;
};

enum class ChipKind { UartMcu, Absent, Virtual };

class PinSpace {  // pins.py:60-135
  public:
    void register_chip(std::string_view name, ChipKind kind);  // the name is stripped (Python str.strip); "Duplicate chip name '%s'"
    bool has_chip(std::string_view name) const;
    ChipKind chip_kind(std::string_view name) const;           // Virtual for an unknown name
    const std::vector<std::string>& chip_names() const { return chip_order_; }  // registration order
    PinParams parse_pin(std::string_view desc, bool can_invert = false, bool can_pullup = false) const;
    PinParams lookup_pin(std::string_view desc, bool can_invert = false, bool can_pullup = false,
                         std::optional<std::string> share_type = std::nullopt);
    // pins.py:114-118 without the chip: can_invert for endstop|digital_out|pwm, can_pullup for endstop; the lookup is not shared.
    PinParams setup_pin(std::string_view pin_type, std::string_view desc);
    void reset_pin_sharing(const PinParams&);  // a key that is not there is Python's KeyError: throws PinError "KeyError: '<key>'"
    void allow_multi_use_pin(std::string_view desc);
    PinResolver& get_pin_resolver(std::string_view chip);  // "Unknown chip name '%s'"

  private:
    std::map<std::string, ChipKind> chips_;
    std::vector<std::string> chip_order_;
    std::map<std::string, PinResolver> resolvers_;
    std::map<std::string, PinParams> active_pins_;
    std::set<std::string> allow_multi_;
};

}  // namespace ph::cfg
