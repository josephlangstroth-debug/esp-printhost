// SPDX-License-Identifier: GPL-3.0-only
// K/extras/bus.py (SPI half); see spi_bus.h.
#include "spi_bus.h"

#include <utility>
#include <vector>
#include <ph/kc/errors.h>
#include <ph/kc/printer.h>

namespace ph::kc {

namespace {
// str.split(","): empty pieces are kept
std::vector<std::string> split_commas(const std::string& text) {
    std::vector<std::string> out;
    size_t start = 0;
    for (;;) {
        size_t at = text.find(',', start);
        if (at == std::string::npos) { out.push_back(text.substr(start)); return out; }
        out.push_back(text.substr(start, at - start));
        start = at + 1;
    }
}
}  // namespace

std::string resolve_bus_name(const Dictionary& dict, const std::string& mcu_name, ph::cfg::PinResolver& resolver, const std::string& param,
                             const std::optional<std::string>& bus) {
    // bus.py:10-14: enumerations.get(param, enumerations.get('bus'))
    std::string enum_name = param;
    const auto* enums = dict.enumeration(enum_name);
    if (!enums) { enum_name = "bus"; enums = dict.enumeration(enum_name); }
    if (!enums) return bus ? *bus : std::string("0");
    std::string chosen;
    if (!bus) {   // bus.py:20-24: the key of value 0
        if (!dict.enum_key_exact(enum_name, 0, chosen)) throw PinError("Must specify " + param + " on mcu '" + mcu_name + "'");
    } else {
        chosen = *bus;
    }
    if (enums->find(chosen) == enums->end()) throw PinError("Unknown " + param + " '" + chosen + "'");
    // bus.py:27-32: the reserved bus pins
    std::string reserve_pins;
    if (dict.config_str("BUS_PINS_" + chosen, reserve_pins)) {
        for (const std::string& pin : split_commas(reserve_pins)) translate_errors([&] { resolver.reserve_pin(pin, chosen); });
    }
    return chosen;
}

struct SpiUnit::State {
    Printer* printer = nullptr;
    McuModel* mcu = nullptr;
    std::optional<std::string> bus;
    std::string config_fmt;            // the bus line; for a hardware bus it keeps a "%s" for the bus name until build_config
    bool needs_bus = false;
    int oid = 0;
    uint32_t cmd_queue = 0;
    std::optional<CommandWrapper> spi_send_cmd;
    std::optional<QueryCommand> spi_transfer_cmd;

    // bus.py:77-87
    void build_config() {
        if (needs_bus) {
            std::string resolved = resolve_bus_name(mcu->dictionary(), mcu->name(), printer->pins().get_pin_resolver(mcu->name()), "spi_bus", bus);
            config_fmt.replace(config_fmt.find("%s"), 2, resolved);
            needs_bus = false;
        }
        mcu->add_config_cmd(config_fmt);
        spi_send_cmd = mcu->lookup_command("spi_send oid=%c data=%*s", cmd_queue);
        spi_transfer_cmd = mcu->lookup_query_command("spi_transfer oid=%c data=%*s", "spi_transfer_response oid=%c response=%*s", oid, cmd_queue);
    }
};

SpiUnit::SpiUnit(Printer& printer, McuModel& mcu, std::optional<std::string> bus, std::optional<std::string> pin, int mode, int speed,
                 const std::optional<std::array<std::string, 3>>& sw_pins, bool cs_active_high) : state_(std::make_shared<State>()) {
    State& s = *state_;
    s.printer = &printer;
    s.mcu = &mcu;
    s.bus = std::move(bus);
    s.oid = mcu.create_oid();
    const std::string oid_text = std::to_string(s.oid);
    if (!pin) mcu.add_config_cmd("config_spi_without_cs oid=" + oid_text);
    else mcu.add_config_cmd("config_spi oid=" + oid_text + " pin=" + *pin + " cs_active_high=" + std::to_string(cs_active_high ? 1 : 0));
    if (sw_pins) {
        s.config_fmt = "spi_set_software_bus oid=" + oid_text + " miso_pin=" + (*sw_pins)[0] + " mosi_pin=" + (*sw_pins)[1] + " sclk_pin=" + (*sw_pins)[2] +
                       " mode=" + std::to_string(mode) + " rate=" + std::to_string(speed);
    } else {
        s.config_fmt = "spi_set_bus oid=" + oid_text + " spi_bus=%s mode=" + std::to_string(mode) + " rate=" + std::to_string(speed);
        s.needs_bus = true;
    }
    s.cmd_queue = mcu.alloc_command_queue();
    std::shared_ptr<State> keep = state_;
    mcu.register_config_callback([keep] { keep->build_config(); });
}

int SpiUnit::get_oid() const { return state_->oid; }
McuModel& SpiUnit::get_mcu() const { return *state_->mcu; }
uint32_t SpiUnit::get_command_queue() const { return state_->cmd_queue; }

SpiUnit SpiUnit::from_config(Config& config, int mode, int default_speed) {
    Printer& printer = config.get_printer();
    ChipRegistry& ppins = printer.pins();
    std::string cs_pin = as_str(config.get("cs_pin"));
    KcPinParams& cs_pin_params = ppins.lookup_pin(cs_pin, false, false, std::nullopt);
    std::optional<std::string> pin = cs_pin_params.p.pin;
    // everything the record holds is read before the reset: reset_pin_sharing erases the very map node that cs_pin_params refers to, while Klipper's dict
    // (bus.py:113-119) stays alive (early review EF1)
    PinChip* chip = cs_pin_params.chip;
    if (cs_pin_params.p.pin == "None") {
        ppins.reset_pin_sharing(cs_pin_params);
        pin = std::nullopt;
    }
    McuModel* mcu = dynamic_cast<McuModel*>(chip);
    if (!mcu) throw KcError("spi pin " + cs_pin + " is not on an mcu");
    int speed = static_cast<int>(as_int(config.getint("spi_speed", PyVal::integer(default_speed), PyNum::integer(100000))));
    std::optional<std::string> bus;
    std::optional<std::array<std::string, 3>> sw_pins;
    if (!is_none(config.get("spi_software_sclk_pin", PyVal::none()))) {
        static const char* const names[3] = {"spi_software_miso_pin", "spi_software_mosi_pin", "spi_software_sclk_pin"};
        std::array<PinChip*, 3> chips{};
        std::array<std::string, 3> pins;
        for (size_t i = 0; i < 3; i++) {
            KcPinParams& p = ppins.lookup_pin(as_str(config.get(names[i])), false, false, std::string(names[i]));
            chips[i] = p.chip;
            pins[i] = p.p.pin;
        }
        for (PinChip* c : chips)
            if (c != chip) throw PinError(config.get_name() + ": spi pins must be on same mcu");
        sw_pins = pins;
    } else {
        PyVal b = config.get("spi_bus", PyVal::none());
        if (!is_none(b)) bus = as_str(b);
    }
    return SpiUnit(printer, *mcu, std::move(bus), std::move(pin), mode, speed, sw_pins);
}

}  // namespace ph::kc
