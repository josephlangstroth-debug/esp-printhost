// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <map>
#include <memory>
#include <optional>
#include <string>
#include "ph/cfg/pins.h"
#include <ph/kc/module.h>
namespace ph::kc {
// what chip.setup_pin returns (McuEndstop, McuDigitalOut, McuPwm, McuAdc, the probe's endstop wrapper). Plan 3 (contract 4.12, rule 6): the virtual accessor
// as_endstop() reaches the endstop protocol of endstop.h without a cast
class EndstopObject;
class PinObject { public: virtual ~PinObject() = default; virtual EndstopObject* as_endstop() { return nullptr; } virtual const EndstopObject* as_endstop() const { return nullptr; } };
class PinChip;
struct KcPinParams {                  // the params dict of pins.py: chip, chip_name, pin, invert, pullup, share_type, and a free slot
    ph::cfg::PinParams p;             // chip_name, pin, invert (0/1), pullup (0, 1 or -1), share_type
    PinChip* chip = nullptr;
    std::shared_ptr<void> user;       // params['class'] (tmc_uart.py:191-206, stepper_enable.py:32-41): shared by every user of the pin
};
class PinChip {
public:
    virtual ~PinChip() = default;
    virtual std::shared_ptr<PinObject> setup_pin(const std::string& pin_type, KcPinParams& params) = 0;
};
class ChipRegistry : public Module {   // PrinterPins, registry name "pins"
public:
    static constexpr const char* kLabel = "PrinterPins";
    explicit ChipRegistry(ph::cfg::PinSpace& space);          // the PinSpace belongs to Printer (member), not to the registry
    const char* class_label() const override { return kLabel; }
    ph::cfg::PinSpace& space();
    // pins.py:126-131: PinSpace::register_chip (throws PinError "Duplicate chip name '%s'") plus the object. Chips that modules register
    // (tmc2209_<stepper>, probe) are ChipKind::Virtual; [mcu] chips are registered by ph::cfg::load_mcu and attached afterwards.
    void register_chip(const std::string& name, PinChip* chip, ph::cfg::ChipKind kind = ph::cfg::ChipKind::Virtual);
    void attach_chip(const std::string& name, PinChip* chip);
    PinChip* chip(const std::string& name) const;              // nullptr if none
    // pins.py:96-113: the checks and texts of PinSpace::lookup_pin (PinError); the returned record is the SAME object for every user of a shared
    // pin (key "<chip_name>:<pin>" as written, aliases not resolved, P1-level rule of pins.cpp:33), so `user` set by the first user is seen by the second.
    KcPinParams& lookup_pin(const std::string& desc, bool can_invert = false, bool can_pullup = false, std::optional<std::string> share_type = std::nullopt);
    KcPinParams parse_pin(const std::string& desc, bool can_invert = false, bool can_pullup = false) const;   // pins.py:67-95; no side effect (the rail calls it before setup_pin)
    std::shared_ptr<PinObject> setup_pin(const std::string& pin_type, const std::string& desc);   // pins.py:114-118: can_invert for endstop/digital_out/pwm, can_pullup for endstop; then chip->setup_pin
    void reset_pin_sharing(const KcPinParams& params);   // erases the record of the pin: a caller must not read `params` (a reference into pins_) afterwards
    void allow_multi_use_pin(const std::string& desc);
    ph::cfg::PinResolver& get_pin_resolver(const std::string& chip_name);   // PinError "Unknown chip name '%s'"
private:
    ph::cfg::PinSpace& space_;
    std::map<std::string, PinChip*> chips_;        // by stripped name; [mcu] chips are attached after the space registered them
    std::map<std::string, KcPinParams> pins_;      // "<chip_name>:<pin>" -> the shared record (node-based: references stay valid, except that reset_pin_sharing erases the node it is given)
};
}
