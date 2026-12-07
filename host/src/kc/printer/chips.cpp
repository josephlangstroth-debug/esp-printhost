// SPDX-License-Identifier: GPL-3.0-only
// ChipRegistry (contract 4.9, pins.py:60-138) over the PinSpace of the library: the space makes the checks and holds the texts, the registry adds the chip
// objects and the one shared KcPinParams record per "<chip_name>:<pin>" (the dict that pins.py hands to every user of a shared pin).
#include <ph/kc/chips.h>
#include <ph/kc/errors.h>
#include "ph/cfg/pyrules.h"
#include <stdexcept>
#include <utility>

namespace ph::kc {

namespace {
std::string pin_key(const ph::cfg::PinParams& p) { return p.chip_name + ":" + p.pin; }
}  // namespace

ChipRegistry::ChipRegistry(ph::cfg::PinSpace& space) : space_(space) {}

ph::cfg::PinSpace& ChipRegistry::space() { return space_; }

void ChipRegistry::register_chip(const std::string& name, PinChip* chip, ph::cfg::ChipKind kind) {
    translate_errors([&] { space_.register_chip(name, kind); });   // the name is stripped by the library; a duplicate throws before anything is stored
    chips_[std::string(ph::cfg::py_strip(name))] = chip;
}

void ChipRegistry::attach_chip(const std::string& name, PinChip* chip) {
    if (!space_.has_chip(name)) throw PinError("Unknown chip name '" + name + "'");
    chips_[name] = chip;
}

PinChip* ChipRegistry::chip(const std::string& name) const {
    auto it = chips_.find(name);
    return it == chips_.end() ? nullptr : it->second;
}

KcPinParams& ChipRegistry::lookup_pin(const std::string& desc, bool can_invert, bool can_pullup, std::optional<std::string> share_type) {
    ph::cfg::PinParams p = translate_errors([&] { return space_.lookup_pin(desc, can_invert, can_pullup, std::move(share_type)); });
    auto ins = pins_.try_emplace(pin_key(p));   // a shared pin finds the record of its first user; the node stays where it is
    if (ins.second) ins.first->second.p = std::move(p);
    if (ins.first->second.chip == nullptr) ins.first->second.chip = chip(ins.first->second.p.chip_name);   // a chip attached after the first lookup (attach_chip) is picked up by the next one
    return ins.first->second;
}

KcPinParams ChipRegistry::parse_pin(const std::string& desc, bool can_invert, bool can_pullup) const {
    KcPinParams r;
    r.p = translate_errors([&] { return space_.parse_pin(desc, can_invert, can_pullup); });
    r.chip = chip(r.p.chip_name);
    return r;
}

std::shared_ptr<PinObject> ChipRegistry::setup_pin(const std::string& pin_type, const std::string& desc) {
    const bool can_invert = pin_type == "endstop" || pin_type == "digital_out" || pin_type == "pwm";   // pins.py:114-118
    const bool can_pullup = pin_type == "endstop";
    KcPinParams& params = lookup_pin(desc, can_invert, can_pullup);
    if (params.chip == nullptr) throw std::logic_error("chip '" + params.p.chip_name + "' has no object");
    return params.chip->setup_pin(pin_type, params);
}

void ChipRegistry::reset_pin_sharing(const KcPinParams& params) {
    const std::string key = pin_key(params.p);   // params may be the record that the erase below destroys
    translate_errors([&] { space_.reset_pin_sharing(params.p); });   // a key that is not there is Python's KeyError, as a PinError
    pins_.erase(key);
}

void ChipRegistry::allow_multi_use_pin(const std::string& desc) {
    translate_errors([&] { space_.allow_multi_use_pin(desc); });
}

ph::cfg::PinResolver& ChipRegistry::get_pin_resolver(const std::string& chip_name) {
    return translate_errors([&]() -> ph::cfg::PinResolver& { return space_.get_pin_resolver(chip_name); });
}

}  // namespace ph::kc
