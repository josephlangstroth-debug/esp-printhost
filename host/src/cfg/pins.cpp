// SPDX-License-Identifier: GPL-3.0-only
// klippy/pins.py at the pin (Rat-OS/klipper 2817b348e23c779b68ae5f27f2b9b9af8cfcf0da), string work only.
#include "ph/cfg/pins.h"

#include "ph/cfg/pyrules.h"

namespace ph::cfg {

namespace {

std::string S(std::string_view v) { return std::string(v); }

// ''.join(s.split()) != s: the text has a whitespace code point (str.split() splits on exactly the str.isspace set).
bool has_py_space(std::string_view s) {
    for (size_t i = 0; i < s.size();) {
        char32_t cp = 0;
        size_t n = utf8_decode(s, i, cp);
        if (n == 0) {
            ++i;  // an invalid byte is never whitespace
            continue;
        }
        if (is_py_space(cp)) return true;
        i += n;
    }
    return false;
}

// `[c for c in '^~!:' if c in pin] or ''.join(pin.split()) != pin` (pins.py:37, :95)
bool bad_pin_text(std::string_view pin) {
    return pin.find_first_of("^~!:") != std::string_view::npos || has_py_space(pin);
}

std::string share_key(const std::string& chip, const std::string& pin) { return chip + ":" + pin; }

}  // namespace

void PinResolver::reserve_pin(std::string_view pin, std::string_view reserve_name) {
    auto it = reserved_.find(S(pin));
    if (it != reserved_.end() && it->second != reserve_name)
        throw PinError("Pin " + S(pin) + " reserved for " + it->second + " - can't reserve for " + S(reserve_name));
    reserved_[S(pin)] = S(reserve_name);
}

void PinResolver::alias_pin(std::string_view alias, std::string_view pin_in) {
    auto it = aliases_.find(S(alias));
    if (it != aliases_.end() && it->second != pin_in)
        throw PinError("Alias " + S(alias) + " mapped to " + it->second + " - can't alias to " + S(pin_in));
    if (bad_pin_text(pin_in)) throw PinError("Invalid pin alias '" + S(pin_in) + "'\n");
    std::string pin = S(pin_in);
    auto target = aliases_.find(pin);
    if (target != aliases_.end()) pin = target->second;
    aliases_[S(alias)] = pin;
    for (auto& kv : aliases_)
        if (kv.second == alias) kv.second = pin;
}

std::string PinResolver::claim(std::string_view name_v) {
    const std::string name = S(name_v);
    auto a = aliases_.find(name);
    const std::string pin_id = a == aliases_.end() ? name : a->second;
    auto ins = active_pins_.emplace(pin_id, name);  // setdefault: runs whether or not validation is on
    if (name != ins.first->second && validate_aliases_) throw PinError("pin " + name + " is an alias for " + ins.first->second);
    auto r = reserved_.find(pin_id);
    if (r != reserved_.end()) throw PinError("pin " + name + " is reserved for " + r->second);
    return pin_id;
}

std::string PinResolver::update_command(std::string_view cmd) {
    std::string out;
    size_t i = 0, copied = 0;
    while (i < cmd.size()) {
        if ((cmd[i] == ' ' || cmd[i] == '_') && cmd.compare(i + 1, 4, "pin=") == 0) {
            const size_t name_at = i + 5;
            size_t end = name_at;
            while (end < cmd.size() && cmd[end] != ' ') ++end;
            out.append(cmd.substr(copied, name_at - copied));  // the text before the match and the prefix
            out += claim(cmd.substr(name_at, end - name_at));
            copied = i = end;
        } else {
            ++i;
        }
    }
    out.append(cmd.substr(copied));
    return out;
}

void PinSpace::register_chip(std::string_view name, ChipKind kind) {
    const std::string n = S(py_strip(name));
    if (chips_.count(n)) throw PinError("Duplicate chip name '" + n + "'");
    chips_[n] = kind;
    chip_order_.push_back(n);
    resolvers_.emplace(n, PinResolver());
}

bool PinSpace::has_chip(std::string_view name) const { return chips_.count(S(name)) != 0; }

ChipKind PinSpace::chip_kind(std::string_view name) const {
    auto it = chips_.find(S(name));
    return it == chips_.end() ? ChipKind::Virtual : it->second;
}

PinParams PinSpace::parse_pin(std::string_view pin_desc, bool can_invert, bool can_pullup) const {
    std::string_view desc = py_strip(pin_desc);
    PinParams p;
    if (can_pullup && !desc.empty() && (desc[0] == '^' || desc[0] == '~')) {
        p.pullup = desc[0] == '~' ? -1 : 1;
        desc = py_strip(desc.substr(1));
    }
    if (can_invert && !desc.empty() && desc[0] == '!') {
        p.invert = 1;
        desc = py_strip(desc.substr(1));
    }
    std::string_view chip = "mcu", pin = desc;
    const size_t colon = desc.find(':');
    if (colon != std::string_view::npos) {
        chip = py_strip(desc.substr(0, colon));
        pin = py_strip(desc.substr(colon + 1));
    }
    if (!has_chip(chip)) throw PinError("Unknown pin chip name '" + S(chip) + "'");
    if (bad_pin_text(pin)) {
        std::string format;
        if (can_pullup) format += "[^~] ";
        if (can_invert) format += "[!] ";
        throw PinError("Invalid pin description '" + S(pin_desc) + "'\nFormat is: " + format + "[chip_name:] pin_name");
    }
    p.chip_name = S(chip);
    p.pin = S(pin);
    return p;
}

PinParams PinSpace::lookup_pin(std::string_view pin_desc, bool can_invert, bool can_pullup, std::optional<std::string> share_type) {
    PinParams p = parse_pin(pin_desc, can_invert, can_pullup);
    const std::string key = share_key(p.chip_name, p.pin);
    auto it = active_pins_.find(key);
    if (it != active_pins_.end()) {
        const PinParams& share = it->second;
        if (allow_multi_.count(key)) {
            // allowed: the first pin's parameters are returned
        } else if (!share_type || share_type != share.share_type) {
            throw PinError("pin " + p.pin + " used multiple times in config");
        } else if (p.invert != share.invert || p.pullup != share.pullup) {
            throw PinError("Shared pin " + p.pin + " must have same polarity");
        }
        return share;
    }
    p.share_type = std::move(share_type);
    active_pins_[key] = p;
    return p;
}

PinParams PinSpace::setup_pin(std::string_view pin_type, std::string_view desc) {
    const bool can_invert = pin_type == "endstop" || pin_type == "digital_out" || pin_type == "pwm";
    const bool can_pullup = pin_type == "endstop";
    return lookup_pin(desc, can_invert, can_pullup);
}

void PinSpace::reset_pin_sharing(const PinParams& p) {
    const std::string key = share_key(p.chip_name, p.pin);
    if (active_pins_.erase(key) == 0) throw PinError("KeyError: " + py_repr_str(key).text);
}

void PinSpace::allow_multi_use_pin(std::string_view desc) {
    PinParams p = parse_pin(desc);
    allow_multi_.insert(share_key(p.chip_name, p.pin));
}

PinResolver& PinSpace::get_pin_resolver(std::string_view chip) {
    auto it = resolvers_.find(S(chip));
    if (it == resolvers_.end()) throw PinError("Unknown chip name '" + S(chip) + "'");
    return it->second;
}

}  // namespace ph::cfg
