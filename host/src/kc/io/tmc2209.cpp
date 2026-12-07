// SPDX-License-Identifier: GPL-3.0-only
// K/extras/tmc2209.py and the helpers of K/extras/tmc.py and K/extras/tmc2130.py that its constructor calls; see tmc2209.h.
#include "tmc2209.h"

#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <ph/cfg/modules.h>
#include <ph/kc/errors.h>
#include <ph/kc/labels_io.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/force_move.h>
#include "tmc_current.h"

namespace ph::kc {

// TMCVirtualPinHelper (tmc.py:465-495) as the pin chip `tmc2209_<stepper>`: setup_pin validates the pin and then needs the homing machinery of plan 4
class Tmc2209::VirtualPinChip : public PinChip {
public:
    explicit VirtualPinChip(std::optional<std::string> diag_pin) : diag_pin_(std::move(diag_pin)) {}
    std::shared_ptr<PinObject> setup_pin(const std::string& pin_type, KcPinParams& params) override {
        if (pin_type != "endstop" || params.p.pin != "virtual_endstop") throw PinError("tmc virtual endstop only useful as endstop");
        if (params.p.invert || params.p.pullup) throw PinError("Can not pullup/invert tmc virtual pin");
        if (!diag_pin_) throw PinError("tmc virtual endstop requires diag pin config");
        throw NotPortedError("TMCVirtualPinHelper.setup_pin", 3);
    }
private:
    std::optional<std::string> diag_pin_;
};

namespace {

// tmc.py:52-65 (FieldHelper.set_config_field): the option is driver_<FIELD>; a 1-bit field reads a boolean, a signed one a signed range, the rest 0..maxval
uint32_t field_mask(const std::string& reg, const std::string& field) {
    for (const RegFields& r : tmc2209_fields()) {
        if (reg != r.reg) continue;
        for (const FieldDef& d : r.fields)
            if (field == d.name) return d.mask;
    }
    throw std::out_of_range("tmc field " + field);
}

void set_config_field(Config& config, FieldHelper& fields, const std::string& field_name, const Dflt& dflt) {
    std::string config_name = "driver_";
    for (char c : field_name) config_name += static_cast<char>(c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c);
    std::optional<std::string> reg_name = fields.lookup_register(field_name);
    if (!reg_name) throw std::out_of_range("tmc field " + field_name);
    bool is_signed = false;
    for (const char* s : tmc_signed_fields())
        if (field_name == s) is_signed = true;
    FieldHelper::ConfigKind kind = FieldHelper::config_kind(field_mask(*reg_name, field_name), is_signed);
    int64_t val;
    if (kind.is_bool) val = as_bool(config.getboolean(config_name, dflt)) ? 1 : 0;
    else val = as_int(config.getint(config_name, dflt, PyNum::integer(kind.minval), PyNum::integer(kind.maxval)));
    fields.set_field(field_name, val);
}

// TMCVirtualPinHelper.__init__ (tmc.py:465-486) for a driver without diag0_stall: diag_pin is read (None, so not recorded), then the chip is registered under
// "<first word>_<last word>" of the section name
std::unique_ptr<Tmc2209::VirtualPinChip> virtual_pin_step(Config& config) {
    PyVal diag = config.get("diag_pin", PyVal::none());
    std::optional<std::string> diag_pin;
    if (!is_none(diag)) diag_pin = as_str(diag);
    std::unique_ptr<Tmc2209::VirtualPinChip> chip = std::make_unique<Tmc2209::VirtualPinChip>(std::move(diag_pin));
    std::vector<std::string> name_parts = ph::cfg::py_split_words(config.get_name());
    config.get_printer().pins().register_chip(name_parts.front() + "_" + name_parts.back(), chip.get(), ph::cfg::ChipKind::Virtual);
    return chip;
}

// TMCCurrentHelper.__init__ (tmc2130.py:121-136)
void current_step(Config& config, FieldHelper& fields) {
    double run_current = as_real(config.getfloat("run_current", std::nullopt, std::nullopt, PyNum::real(kTmcMaxCurrent), PyNum::real(0.0)));
    double hold_current = as_real(config.getfloat("hold_current", PyVal::real(kTmcMaxCurrent), std::nullopt, PyNum::real(kTmcMaxCurrent), PyNum::real(0.0)));
    double sense_resistor = as_real(config.getfloat("sense_resistor", PyVal::real(0.110), std::nullopt, std::nullopt, PyNum::real(0.0)));
    CurrentBits bits = tmc_calc_current(run_current, hold_current, sense_resistor);
    fields.set_field("vsense", bits.vsense ? 1 : 0);
    fields.set_field("ihold", bits.ihold);
    fields.set_field("irun", bits.irun);
}

// The DRV_STATUS entry of TMCErrorCheck.__init__ (tmc.py:112-130); no config reads
Tmc2209::RegInfo error_check_step() {
    // the 2209 has no adc_temp field, so the heaters are not touched
    Tmc2209::RegInfo info{0, "DRV_STATUS", 0, 0, 0};
    for (const RegFields& r : tmc2209_fields()) {
        if (std::string(r.reg) != info.reg) continue;
        for (const char* f : {"ot", "s2ga", "s2gb", "s2vsa", "s2vsb"})
            for (const FieldDef& d : r.fields)
                if (std::string(f) == d.name) {
                    info.mask |= d.mask;
                    info.err_mask |= d.mask;
                }
        for (const char* f : {"otpw", "t120", "t143", "t150", "t157"})
            for (const FieldDef& d : r.fields)
                if (std::string(f) == d.name) info.mask |= d.mask;
    }
    return info;
}

// TMCMicrostepHelper (tmc.py:581-592)
void microstep_step(Config& config, FieldHelper& fields, const std::string& stepper_name) {
    if (!config.has_section(stepper_name)) throw ConfigError("Could not find config section '[" + stepper_name + "]' required by tmc driver");
    Config sconfig = config.getsection(stepper_name);
    const std::vector<std::pair<PyVal, PyVal>> steps = {{PyVal::integer(256), PyVal::integer(0)}, {PyVal::integer(128), PyVal::integer(1)}, {PyVal::integer(64), PyVal::integer(2)},
                                                        {PyVal::integer(32), PyVal::integer(3)},  {PyVal::integer(16), PyVal::integer(4)},  {PyVal::integer(8), PyVal::integer(5)},
                                                        {PyVal::integer(4), PyVal::integer(6)},   {PyVal::integer(2), PyVal::integer(7)},   {PyVal::integer(1), PyVal::integer(8)}};
    PyVal mres = sconfig.getchoice("microsteps", steps);
    fields.set_field("mres", as_int(mres));
    fields.set_field("intpol", as_bool(config.getboolean("interpolate", PyVal::boolean(true))) ? 1 : 0);
}

// TMCtstepHelper (tmc.py:595-609): a velocity of 0 or less is 0xfffff at once; a positive one needs the step distance of the stepper section (plan 4)
int64_t tstep_step(double velocity) {
    if (velocity <= 0.) return 0xfffff;
    throw NotPortedError("TMCtstepHelper", 4);
}

// TMCStealthchopHelper (tmc.py:612-628)
void stealthchop_step(Config& config, FieldHelper& fields) {
    bool en_pwm_mode = false;
    PyVal velocity = config.getfloat("stealthchop_threshold", PyVal::none(), PyNum::real(0.0));
    int64_t tpwmthrs = 0xfffff;
    if (!is_none(velocity)) {
        en_pwm_mode = true;
        tpwmthrs = tstep_step(as_real(velocity));
    }
    fields.set_field("tpwmthrs", tpwmthrs);
    if (fields.lookup_register("en_pwm_mode")) fields.set_field("en_pwm_mode", en_pwm_mode ? 1 : 0);
    else fields.set_field("en_spreadcycle", en_pwm_mode ? 0 : 1);   // TMC2208 uses en_spreadCycle
}

// TMCVcoolthrsHelper (tmc.py:631-637)
void vcoolthrs_step(Config& config, FieldHelper& fields) {
    PyVal velocity = config.getfloat("coolstep_threshold", PyVal::none(), PyNum::real(0.0));
    int64_t tcoolthrs = 0;
    if (!is_none(velocity)) tcoolthrs = tstep_step(as_real(velocity));
    fields.set_field("tcoolthrs", tcoolthrs);
}

// TMCCommandHelper.__init__ (tmc.py:229-261) after the TMCErrorCheck data, then setup_register_dump (:422-428): stepper_enable, the four handlers, the microstep
// helper and the mux commands. Returns the stepper_enable object that the helper keeps.
std::shared_ptr<PrinterStepperEnable> command_helper_step(Tmc2209& self, Config& config, FieldHelper& fields, const std::string& stepper_name, const std::string& name) {
    Printer& printer = config.get_printer();
    std::shared_ptr<PrinterStepperEnable> stepper_enable = printer.load_as<PrinterStepperEnable>(config, "stepper_enable", lbl::TMCCommandHelperInit);
    // the body of _handle_sync_mcu_pos queries the driver phase: it runs after the cut
    printer.register_event_handler("stepper:sync_mcu_position", lbl::TMCCommandHelperHandleSyncMcuPos,
                                   [](const EventArgs&) { throw NotPortedError("TMCCommandHelper._handle_sync_mcu_pos", 4); });
    printer.register_event_handler("stepper:set_sdir_inverted", lbl::TMCCommandHelperHandleSyncMcuPos,
                                   [](const EventArgs&) { throw NotPortedError("TMCCommandHelper._handle_sync_mcu_pos", 4); });
    printer.register_event_handler("klippy:mcu_identify", lbl::TMCCommandHelperHandleMcuIdentify, [&self](const EventArgs&) { self.handle_mcu_identify(); });
    printer.register_event_handler("klippy:connect", lbl::TMCCommandHelperHandleConnect, [&self](const EventArgs&) { self.handle_connect(); });
    microstep_step(config, fields, stepper_name);
    GCodeDispatch& gcode = printer.gcode();
    gcode.register_mux_command("SET_TMC_FIELD", "STEPPER", name, [&self](ph::gc::GCodeCommand&) -> ph::gc::Step { self.cmd_SET_TMC_FIELD(); },
                               std::string("Set a register field of a TMC driver"));
    gcode.register_mux_command("INIT_TMC", "STEPPER", name, [&self](ph::gc::GCodeCommand&) -> ph::gc::Step { self.cmd_INIT_TMC(); },
                               std::string("Initialize TMC stepper driver registers"));
    gcode.register_mux_command("SET_TMC_CURRENT", "STEPPER", name, [&self](ph::gc::GCodeCommand&) -> ph::gc::Step { self.cmd_SET_TMC_CURRENT(); },
                               std::string("Set the current of a TMC driver"));
    gcode.register_mux_command("DUMP_TMC", "STEPPER", name, [&self](ph::gc::GCodeCommand&) -> ph::gc::Step { self.cmd_DUMP_TMC(); },
                               std::string("Read and display TMC stepper driver registers"));
    return stepper_enable;
}

}  // namespace

Tmc2209::Tmc2209(Config& config) : printer_(&config.get_printer()), fields_(tmc2209_fields(), tmc_signed_fields()), uart_(lookup_tmc_uart_bitbang(config, 3)) {
    std::vector<std::string> name_parts = ph::cfg::py_split_words(config.get_name());
    name_ = name_parts.empty() ? std::string() : name_parts.back();
    for (size_t i = 1; i < name_parts.size(); i++) stepper_name_ += (i > 1 ? " " : "") + name_parts[i];
    // Setup fields for UART
    fields_.set_field("pdn_disable", 1);
    fields_.set_field("senddelay", 2);   // Avoid tx errors on shared uart
    // Allow virtual pins to be created
    virtual_pin_ = virtual_pin_step(config);
    // Register commands
    current_step(config, fields_);
    drv_status_ = error_check_step();
    stepper_enable_ = command_helper_step(*this, config, fields_, stepper_name_, name_);
    // Setup basic register values
    fields_.set_field("mstep_reg_select", 1);
    stealthchop_step(config, fields_);
    vcoolthrs_step(config, fields_);
    // Allow other registers to be set from the config
    struct Row { const char* field; Dflt dflt; };
    const std::vector<Row> rows = {
        {"multistep_filt", PyVal::boolean(true)},                                                                   // GCONF
        {"toff", PyVal::integer(3)}, {"hstrt", PyVal::integer(5)}, {"hend", PyVal::integer(0)}, {"tbl", PyVal::integer(2)},   // CHOPCONF
        {"semin", PyVal::integer(0)}, {"seup", PyVal::integer(0)}, {"semax", PyVal::integer(0)}, {"sedn", PyVal::integer(0)},
        {"seimin", PyVal::integer(0)},                                                                              // COOLCONF (the int default stays int on the boolean path)
        {"iholddelay", PyVal::integer(8)},                                                                          // IHOLD_IRUN
        {"pwm_ofs", PyVal::integer(36)}, {"pwm_grad", PyVal::integer(14)}, {"pwm_freq", PyVal::integer(1)}, {"pwm_autoscale", PyVal::boolean(true)},
        {"pwm_autograd", PyVal::boolean(true)}, {"pwm_reg", PyVal::integer(8)}, {"pwm_lim", PyVal::integer(12)},    // PWMCONF
        {"tpowerdown", PyVal::integer(20)},                                                                         // TPOWERDOWN
        {"sgthrs", PyVal::integer(0)}};                                                                             // SGTHRS
    for (const Row& row : rows) set_config_field(config, fields_, row.field, row.dflt);
}

Tmc2209::~Tmc2209() = default;   // out of line: VirtualPinChip is complete here

// TMCCommandHelper._handle_mcu_identify (tmc.py:379-384)
void Tmc2209::handle_mcu_identify() {
    std::shared_ptr<ForceMove> force_move = printer_->lookup_as<ForceMove>("force_move");
    stepper_ = &force_move->lookup_stepper(stepper_name_);
    // Note pulse duration and step_both_edge optimizations available
    stepper_->setup_default_pulse_duration(.000000100, true);
}

// TMCCommandHelper._handle_connect (tmc.py:391-408); the final _init_registers sends nothing in file mode
void Tmc2209::handle_connect() {
    if (!stepper_) throw KcError("TMCCommandHelper._handle_connect: the stepper was not looked up (klippy:mcu_identify did not run)");
    // Check if using step on both edges optimization
    std::pair<double, bool> pulse = stepper_->get_pulse_duration();
    if (pulse.second) fields_.set_field("dedge", 1);
    // Check for soft stepper enable/disable
    EnableTracking& enable_line = stepper_enable_->lookup_enable(stepper_name_);
    enable_line.register_state_callback([this](double, bool is_enable) {   // _handle_stepper_enable (tmc.py:386-390)
        printer_->register_callback([this, is_enable](double) -> Value {
            if (is_enable) do_enable();
            else do_disable();
        });
    });
    if (!enable_line.has_dedicated_enable()) {
        toff_ = fields_.get_field("toff");
        fields_.set_field("toff", 0);
    }
}

void Tmc2209::reg_read() { throw NotPortedError("MCU_TMC_uart.get_register", 4); }
void Tmc2209::reg_write() { throw NotPortedError("MCU_TMC_uart.set_register", 4); }
void Tmc2209::do_enable() { throw NotPortedError("TMCCommandHelper._do_enable", 4); }
void Tmc2209::do_disable() { throw NotPortedError("TMCCommandHelper._do_disable", 4); }
void Tmc2209::start_checks() { throw NotPortedError("TMCErrorCheck.start_checks", 4); }
void Tmc2209::cmd_SET_TMC_FIELD() { throw NotPortedError("TMCCommandHelper.cmd_SET_TMC_FIELD", 4); }
void Tmc2209::cmd_INIT_TMC() { throw NotPortedError("TMCCommandHelper.cmd_INIT_TMC", 4); }
void Tmc2209::cmd_SET_TMC_CURRENT() { throw NotPortedError("TMCCommandHelper.cmd_SET_TMC_CURRENT", 4); }
void Tmc2209::cmd_DUMP_TMC() { throw NotPortedError("TMCCommandHelper.cmd_DUMP_TMC", 4); }

ModulePtr tmc2209_load_config_prefix(Printer&, Config& config) { return std::make_shared<Tmc2209>(config); }

}  // namespace ph::kc
